#include "Core/Foundation/pool_allocator.h"
#include "Core/Foundation/bit_allocator.h"

#include "Core/Engine/scene.h"
#include "Core/Engine/asset_streaming.h"
#include "Core/Engine/memory.h"
#include "Core/Engine/constants.h"
#include "Core/Engine/Render/renderer.h"

#include "Core/Engine/Shaders/Include/rt_tlas_common.hlsli"

struct Scene
{
  ModelInst*         model_insts        = nullptr;
  LightInst*         light_insts        = nullptr;

  BitAllocator       model_inst_allocator;
  BitAllocator       light_inst_allocator;
  BitAllocator       gpu_rt_instance_allocator;

  Camera             camera;
  DirectionalLight   directional_light;
};

static Scene* g_Scene = nullptr;

void
init_scene()
{
  g_Scene                              = HEAP_ALLOC(Scene, g_InitHeap, 1);
  g_Scene->model_insts                 = HEAP_ALLOC(ModelInst, g_InitHeap, kMaxModelInsts);
  g_Scene->light_insts                 = HEAP_ALLOC(LightInst, g_InitHeap, kMaxLightInsts);

  zero_memory(g_Scene->model_insts, kMaxModelInsts * sizeof(ModelInst));
  zero_memory(g_Scene->light_insts, kMaxLightInsts * sizeof(LightInst));

  g_Scene->gpu_rt_instance_allocator   = init_bit_allocator(g_InitHeap, kMaxModelDraws);
  g_Scene->model_inst_allocator        = init_bit_allocator(g_InitHeap, kMaxModelDraws);
  g_Scene->light_inst_allocator        = init_bit_allocator(g_InitHeap, kMaxModelDraws);

  bit_alloc(&g_Scene->model_inst_allocator);
  bit_alloc(&g_Scene->light_inst_allocator);
}

ModelInstHandle
alloc_model_inst(ModelHandle model, u32 flags)
{
  Option<u32> id = bit_alloc(&g_Scene->model_inst_allocator);
  ASSERT_MSG_FATAL(id, "Too many model insts allocated %u! Bump kMaxModelInsts", kMaxModelInsts);

  if (id)
  {
    u32        model_inst_id = unwrap(id);
    ModelInst* model_inst    = g_Scene->model_insts + model_inst_id;

    model_inst->obj_to_world      = Mat4();
    model_inst->prev_obj_to_world = Mat4();
    model_inst->model             = model;
    model_inst->flags             = flags | ModelInst::kDirty;
    model_inst->generation++;
    return ModelInstHandle{ .id = model_inst_id, .generation = model_inst->generation };
  }

  return { 0 };
}

const ModelInst*
resolve_model_inst(ModelInstHandle handle)
{
  if (handle.id)
  {
    if (handle.id < g_Scene->model_inst_allocator.capacity)
    {
      const ModelInst* model_inst = g_Scene->model_insts + handle.id;
      if (handle.generation == model_inst->generation)
      {
        return model_inst;
      }
    }
  }

  return nullptr;
}

ModelInst* 
resolve_model_inst_mutable(ModelInstHandle handle)
{
  if (const ModelInst* model_inst = resolve_model_inst(handle))
  {
    ModelInst* model_inst_mut = (ModelInst*)model_inst;
    model_inst_mut->flags |= ModelInst::kDirty;
    return model_inst_mut;
  }

  return nullptr;
}

static u32
pick_subset_lod(const Vec3& ws_camera, const Mat4& proj, const ModelSubset* subset)
{
  u32 ret         = (u32)subset->lods.size - 1;

  if (g_Renderer.settings.forced_model_lod >= 0)
  {
    return MIN((u32)g_Renderer.settings.forced_model_lod, ret);
  }
  // TODO(bshihabi): We should use the transform here for this
  f32 camera_dist = MAX(length(ws_camera - subset->center) - subset->radius, 0.0f);
  f32 camera_proj = proj.entries[1][1];

  while (ret != 0)
  {
    f32 projected_error = subset->lods[ret].error / MAX(camera_dist, kZNear) * camera_proj;
    if (projected_error <= 1e-3f)
    {
      break;
    }
    ret--;
  }

  return ret;
}

void 
render_handler_scene_upload(const RenderEntry* entries, u32 count)
{
  // TODO(bshihabi): We should handle this stuff earlier before the render handler I think, that would make more sense
  // and then we can just send all of the entries at once to the handler
  UNREFERENCED_PARAMETER(entries);
  UNREFERENCED_PARAMETER(count);

  CmdList* cmd = &g_RenderHandlerState.cmd_list;

  const StructuredBuffer<ModelInstGpu>&         model_inst_buffer     = g_RenderHandlerState.buffers.model_inst_buffer;
  const StructuredBuffer<ModelRtSubsetInstGpu>& rt_subset_inst_buffer = g_RenderHandlerState.buffers.rt_obj_buffer;
  const StructuredBuffer<ModelDrawGpu>&         model_draw_buffer     = g_RenderHandlerState.buffers.model_draws;

  u32 draw_count    = 0;
  u32 rt_inst_count = 0;
  for (u32 iinst = 0; iinst < kMaxModelInsts; iinst++)
  {
    if (bit_is_allocated(g_Scene->model_inst_allocator, iinst))
    {
      ModelInst*  model_inst = g_Scene->model_insts + iinst;
      ModelHandle model      = model_inst->model;

      // Skip the model if not loaded yet
      if (model.is_loaded())
      {
        // Update the instance if needed
        if (model_inst->flags & ModelInst::kDirty)
        {
          model_inst->flags &= ~ModelInst::kDirty;

          ModelInstGpu model_inst_gpu;
          model_inst_gpu.obj_to_world       = model_inst->obj_to_world;
          model_inst_gpu.prev_obj_to_world  = model_inst->prev_obj_to_world;

          GpuStagingAllocation upload_alloc = gpu_alloc_staging_bytes(cmd, sizeof(ModelInstGpu), alignof(ModelInstGpu));
          memcpy(upload_alloc.cpu_dst, &model_inst_gpu, sizeof(ModelInstGpu));
          gpu_copy_staging_bytes(cmd, model_inst_buffer.buffer, sizeof(ModelInstGpu) * iinst, upload_alloc, sizeof(ModelInstGpu));
        }

        // Fill out the model draws
        for (u32 isubset = 0; isubset < model->subsets.size; isubset++)
        {
          const ModelSubset* subset        = &model->subsets[isubset];

          const ViewCtx*     view          = &g_RenderHandlerState.main_view;
          u32 lod_idx                      = pick_subset_lod(view->camera.world_pos, view->proj, &model->subsets[isubset]);
          const ModelSubsetLod* subset_lod = &subset->lods[lod_idx];

          u32 subset_id                    = subset_lod->gpu_id;
          ASSERT_MSG_FATAL(draw_count < kMaxModelDraws, "Too many model draws! Please bump kMaxModelDraws");

          if (draw_count < kMaxModelDraws)
          {
            ModelDrawGpu model_draw_gpu;
            model_draw_gpu.instance_id = iinst;
            model_draw_gpu.subset_id   = subset_id;

            {
              GpuStagingAllocation upload_alloc = gpu_alloc_staging_bytes(cmd, sizeof(ModelDrawGpu), alignof(ModelDrawGpu));
              memcpy(upload_alloc.cpu_dst, &model_draw_gpu, sizeof(ModelDrawGpu));
              gpu_copy_staging_bytes(cmd, model_draw_buffer.buffer, sizeof(ModelDrawGpu) * draw_count, upload_alloc, sizeof(ModelDrawGpu));
            }

            draw_count++;
          }

          ASSERT_MSG_FATAL(rt_inst_count < kMaxRtInsts, "Too many RT instances! Please bump kMaxRtInsts");
          if (rt_inst_count < kMaxRtInsts)
          {
            const ModelSubsetLod* rt_subset  = &subset->lods[subset->rt_blas_lod];
            const GpuRtBlas*      rt_blas    = &model->subset_rt_blases[isubset];
            ModelRtSubsetInstGpu rt_subset_inst_gpu;
            rt_subset_inst_gpu.blas_addr     = rt_blas->buffer.gpu_addr;
            rt_subset_inst_gpu.model_inst_id = iinst;
            rt_subset_inst_gpu.subset_id     = rt_subset->gpu_id;

            {
              GpuStagingAllocation upload_alloc = gpu_alloc_staging_bytes(cmd, sizeof(ModelRtSubsetInstGpu), alignof(ModelRtSubsetInstGpu));
              memcpy(upload_alloc.cpu_dst, &rt_subset_inst_gpu, sizeof(ModelRtSubsetInstGpu));
              gpu_copy_staging_bytes(cmd, rt_subset_inst_buffer.buffer, sizeof(ModelRtSubsetInstGpu) * rt_inst_count, upload_alloc, sizeof(ModelRtSubsetInstGpu));
            }
            rt_inst_count++;
          }
        }
      }

      model_inst->prev_obj_to_world = model_inst->obj_to_world;
    }
  }

  g_RenderHandlerState.model_draw_count = draw_count;
}

void
render_handler_build_tlas(const RenderEntry*, u32)
{
  u32 instance_count = g_RenderHandlerState.settings.disable_ray_tracing ? 0 : g_RenderHandlerState.model_draw_count;

  // TODO(bshihabi): We really should have a nicer way of handling this
  static u32 s_PrevInstanceCount = UINT32_MAX;

  const GpuRtTlas& tlas                = g_RenderHandlerState.buffers.rt_tlas;
  const auto&      tlas_instance_descs = g_RenderHandlerState.buffers.rt_tlas_instances;
  const GpuBuffer& scratch             = g_RenderHandlerState.buffers.tlas_scratch;

  CmdList*         cmd                 = &g_RenderHandlerState.cmd_list;

  gpu_clear_buffer_u32(cmd, {tlas_instance_descs.counter_uav.index}, 1, 0, 0);
  gpu_memory_barrier(cmd);

  RtBuildTlasSrt srt;
  srt.rt_instance_count   = kMaxRtInsts;
  srt.tlas_instance_descs = tlas_instance_descs;
  gpu_bind_compute_pso(cmd, kCS_RtTlasFillInstances);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, ALIGN_POW2(kMaxRtInsts, 64) / 64, 1, 1);

  gpu_memory_barrier(cmd);

  u32 build_flags = (instance_count == s_PrevInstanceCount) ? kGpuRtasBuildIncremental : 0;
  build_rt_tlas(cmd, tlas, tlas_instance_descs.buffer, instance_count, scratch, 0, build_flags);
  if (build_flags == 0)
  {
    dbgln("Non-incremental build RT TLAS: %u", instance_count);
  }

  gpu_memory_barrier(cmd);

  s_PrevInstanceCount = instance_count;
}

Camera*
get_scene_camera()
{
  return &g_Scene->camera;
}

DirectionalLight*
get_scene_directional_light()
{
  return &g_Scene->directional_light;
}
