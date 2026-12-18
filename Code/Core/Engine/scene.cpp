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
    }
  }

  g_RenderHandlerState.model_draw_count = draw_count;
#if 0
  auto fill_scene_obj_gpu = [](ModelInstGpu* dst, SceneObj* src) -> bool
  {
    ASSERT_MSG_FATAL(src->gpu_id < kMaxSceneObjs, "Invalid GPU ID 0x%x!", src->gpu_id);

    if (!src->model || !src->model.is_loaded())
    {
      return false;
    }

    ModelHandle model         = src->model;
    u32         subset_id     = src->subset_id;
    
    // If the subset ID is just straight up invalid, we're not gonna bother trying to do anything meaningful, just leave it as not drawing
    if (subset_id >= src->model->subsets.size)
    {
      // This actually is a nice safeguard because we would never render a 0 index count object anyway even if we did make a draw call for it
      dst->index_count  = 0;
      dst->start_index  = 0;
      dst->start_vertex = 0;

      return false;
    }

    if (src->needs_instance_data_gpu_upload)
    {
      ModelHandle model         = src->model;
      u32         subset_id     = src->subset_id;
      ASSERT_MSG_FATAL(subset_id < model->subsets.size, "Invalid subset ID on scene object %u", src->subset_id);

      // Add in the transformation to uncompress vertices correctly
      src->obj_to_world        *= model->subsets[subset_id].radius;
      src->obj_to_world.cols[3] = Vec4(model->subsets[subset_id].center, 1.0f);
      src->prev_obj_to_world    = src->obj_to_world;

      src->needs_instance_data_gpu_upload = false;
    }

    const ViewCtx* view        = &g_RenderHandlerState.main_view;
    src->lod_idx               = pick_subset_lod(view->camera.world_pos, view->proj, &model->subsets[subset_id]);
    const ModelSubsetLod& lod  = model->subsets[subset_id].lods[src->lod_idx];

    dst->obj_to_world          = src->obj_to_world;
    dst->prev_obj_to_world     = src->prev_obj_to_world;
    dst->mat_id                = src->mat_id;
    dst->index_count           = lod.index_count;
    dst->start_index           = lod.index_start;
    dst->start_vertex          = lod.vertex_start;
                                   
    src->index_count           = dst->index_count;
    src->start_index           = dst->start_index;

    src->needs_gpu_upload     = false;

    return true;
  };

  auto fill_rt_obj_gpu = [](ModelRtSubsetInstGpu* dst, SceneObj* src)
  {
    // This actually is a nice safeguard because we would never render a 0 index count object anyway even if we did make a draw call for it
    dst->model_inst_id        = src->gpu_id;
    dst->subset_id            = src->gpu_id;
    dst->blas_addr            = 0;

    ModelHandle model         = src->model;
    u32         subset_id     = src->subset_id;


    if (subset_id < src->model->subset_rt_blases.size)
    {
      const ModelSubset* subset = &model->subsets[subset_id];
      const ModelSubsetLod* lod = &subset->lods[subset->rt_blas_lod];
                              
      dst->mat_id               = subset->mat_gpu_id;
      dst->index_count          = lod->index_count;
      dst->start_index          = lod->index_start;
      dst->start_vertex         = lod->vertex_start;
      dst->blas_addr            = model->subset_rt_blases[subset_id].buffer.gpu_addr;

      src->needs_rt_upload = false;
    }
  };

  for (u32 iscene_obj = 0; iscene_obj < kMaxDynamicSceneObjs; iscene_obj++)
  {
    if (!bit_is_allocated(g_Scene->dynamic_scene_obj_allocator, iscene_obj))
    {
      continue;
    }

    SceneObj* obj = g_Scene->dynamic_scene_objs + iscene_obj;
    if (obj->needs_gpu_upload)
    {
      ModelInstGpu obj_gpu;
      if (fill_scene_obj_gpu(&obj_gpu, obj))
      {
        GpuStagingAllocation upload_alloc = gpu_alloc_staging_bytes(&g_RenderHandlerState.cmd_list, sizeof(obj_gpu));
        memcpy(upload_alloc.cpu_dst, &obj_gpu, sizeof(obj_gpu));
        gpu_copy_staging_bytes(&g_RenderHandlerState.cmd_list, model_inst_buffer.buffer, sizeof(ModelInstGpu) * obj->gpu_id, upload_alloc, sizeof(obj_gpu));
      }

    }

    if (obj->needs_rt_upload)
    {
      ModelRtSubsetInstGpu obj_gpu;
      fill_rt_obj_gpu(&obj_gpu, obj);

      GpuStagingAllocation upload_alloc = gpu_alloc_staging_bytes(&g_RenderHandlerState.cmd_list, sizeof(obj_gpu));
      memcpy(upload_alloc.cpu_dst, &obj_gpu, sizeof(obj_gpu));
      gpu_copy_staging_bytes(&g_RenderHandlerState.cmd_list, rt_subset_inst_buffer.buffer, sizeof(ModelRtSubsetInstGpu) * obj->gpu_id, upload_alloc, sizeof(obj_gpu));
    }
  }

  for (u32 iscene_obj = 0; iscene_obj < kMaxStaticSceneObjs; iscene_obj++)
  {
    if (!bit_is_allocated(g_Scene->static_scene_obj_allocator, iscene_obj))
    {
      continue;
    }


    SceneObj* obj = g_Scene->static_scene_objs + iscene_obj;

    const ViewCtx* view = &g_RenderHandlerState.main_view;
    u32 best_lod_idx = pick_subset_lod(view->camera.world_pos, view->proj, &obj->model->subsets[obj->subset_id]);
    if (best_lod_idx != obj->lod_idx)
    {
      obj->needs_gpu_upload     = true;
    }

    if (obj->needs_gpu_upload || obj->needs_instance_data_gpu_upload)
    {
      ModelInstGpu obj_gpu;
      if (fill_scene_obj_gpu(&obj_gpu, obj))
      {
        GpuStagingAllocation upload_alloc = gpu_alloc_staging_bytes(&g_RenderHandlerState.cmd_list, sizeof(obj_gpu));
        memcpy(upload_alloc.cpu_dst, &obj_gpu, sizeof(obj_gpu));
        gpu_copy_staging_bytes(&g_RenderHandlerState.cmd_list, model_inst_buffer.buffer, sizeof(ModelInstGpu) * obj->gpu_id, upload_alloc, sizeof(obj_gpu));
      }
    }

    if (obj->needs_rt_upload)
    {
      ModelRtSubsetInstGpu obj_gpu;
      fill_rt_obj_gpu(&obj_gpu, obj);

      GpuStagingAllocation upload_alloc = gpu_alloc_staging_bytes(&g_RenderHandlerState.cmd_list, sizeof(obj_gpu));
      memcpy(upload_alloc.cpu_dst, &obj_gpu, sizeof(obj_gpu));
      gpu_copy_staging_bytes(&g_RenderHandlerState.cmd_list, rt_subset_inst_buffer.buffer, sizeof(ModelRtSubsetInstGpu) * obj->gpu_id, upload_alloc, sizeof(obj_gpu));
    }
  }
#endif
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
