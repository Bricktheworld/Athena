#include "Core/Foundation/sort.h"

#include "Core/Engine/memory.h"
#include "Core/Engine/asset_streaming.h"

#include "Core/Engine/Render/renderer.h"
#include "Core/Engine/Render/blit.h"
#include "Core/Engine/Render/depth_of_field.h"
#include "Core/Engine/Render/ddgi.h"
#include "Core/Engine/Render/gbuffer.h"
#include "Core/Engine/Render/lighting.h"
#include "Core/Engine/Render/misc.h"
#include "Core/Engine/Render/post_processing.h"
#include "Core/Engine/Render/taa.h"
#include "Core/Engine/Render/visibility_buffer.h"
#include "Core/Engine/Render/blue_noise.h"

#include "Core/Engine/Platform/window.h"

#include "Core/Engine/Shaders/root_signature.hlsli"
#include "Core/Engine/Shaders/Include/clear_common.hlsli"
#include "Core/Engine/Shaders/Include/gbuffer_common.hlsli"
#include "Core/Engine/Shaders/Include/debug_common.hlsli"

#include "Core/Engine/Vendor/imgui/imgui.h"
#include "Core/Engine/Vendor/imgui/imgui_impl_win32.h"
#include "Core/Engine/Vendor/imgui/imgui_impl_dx12.h"

Renderer g_Renderer;
RenderHandlerState g_RenderHandlerState;

UnifiedGeometryBuffer g_UnifiedGeometryBuffer;
ShaderManager*  g_ShaderManager           = nullptr;
DescriptorPool* g_DescriptorCbvSrvUavPool = nullptr;

void
init_shader_manager(const GpuDevice* device)
{
  if (g_ShaderManager == nullptr)
  {
    g_ShaderManager = HEAP_ALLOC(ShaderManager, g_InitHeap, 1);
  }

  for (u32 i = 0; i < kEngineShaderCount; i++)
  {
    g_ShaderManager->shaders[i] = load_shader_from_memory(device, kEngineShaderBinSrcs[i], kEngineShaderBinSizes[i]);
  }
}

void
destroy_shader_manager()
{
  for (u32 i = 0; i < kEngineShaderCount; i++)
  {
    destroy_shader(&g_ShaderManager->shaders[i]);
  }

  zero_memory(g_ShaderManager, sizeof(ShaderManager));
}

void
reload_engine_shader(const char* entry_point_name, const u8* bin, u64 bin_size)
{
  for (u32 i = 0; i < kEngineShaderCount; i++)
  {
    if (_stricmp(entry_point_name, kEngineShaderNames[i]) == 0)
    {
      wait_for_gpu_device_idle(g_GpuDevice);
      reload_shader_from_memory(g_ShaderManager->shaders + i, bin, bin_size);
      dbgln("Hot reloaded shader %s", entry_point_name);
      return;
    }
  }
  ASSERT_MSG(false, "Failed to reload engine shader %s, not found!", entry_point_name);
}

const GpuShader*
get_engine_shader(u32 index)
{
  ASSERT(g_ShaderManager != nullptr);
  ASSERT(index < kEngineShaderCount);
  return &g_ShaderManager->shaders[index];
}

#define REGISTER_COMPUTE_PSO(pso_library, name) pso_library->compute_psos[k##name] = init_compute_pipeline(g_GpuDevice, get_engine_shader(k##name), #name)

static void
init_engine_psos(EnginePSOLibrary* library, const SwapChain* swap_chain)
{
  REGISTER_COMPUTE_PSO(library, CS_ClearStructuredBuffer);
  REGISTER_COMPUTE_PSO(library, CS_RtDiffuseGiPageTableInit);
  REGISTER_COMPUTE_PSO(library, CS_RtDiffuseGiPageTableReproject);
  REGISTER_COMPUTE_PSO(library, CS_RtDiffuseGiTraceRays);
  REGISTER_COMPUTE_PSO(library, CS_RtDiffuseGiProbeBlend);
  REGISTER_COMPUTE_PSO(library, CS_RtDiffuseGiAllocRays);
  REGISTER_COMPUTE_PSO(library, CS_DebugDrawInitMultiDrawIndirectArgs);
  REGISTER_COMPUTE_PSO(library, CS_DownsampleQtrResFloat4);
  REGISTER_COMPUTE_PSO(library, CS_DoFCoc);
  REGISTER_COMPUTE_PSO(library, CS_DoFGenerateTiles);
  REGISTER_COMPUTE_PSO(library, CS_DoFDilateTiles);
  REGISTER_COMPUTE_PSO(library, CS_DoFBokehBlur);
  REGISTER_COMPUTE_PSO(library, CS_DoFComposite);
  REGISTER_COMPUTE_PSO(library, CS_MaterialUpload);
  REGISTER_COMPUTE_PSO(library, CS_GBufferFillMultiDrawIndirectArgsPhaseOne);
  REGISTER_COMPUTE_PSO(library, CS_GBufferFillMultiDrawIndirectArgsPhaseTwo);
  REGISTER_COMPUTE_PSO(library, CS_GenerateHZB);
  REGISTER_COMPUTE_PSO(library, CS_RtTlasFillInstances);
  REGISTER_COMPUTE_PSO(library, CS_StandardBrdf);
  REGISTER_COMPUTE_PSO(library, CS_TAA);
  REGISTER_COMPUTE_PSO(library, CS_TextureCopy);
  REGISTER_COMPUTE_PSO(library, CS_TextureDownsampleHalf);
  REGISTER_COMPUTE_PSO(library, CS_DebugNormals);
  REGISTER_COMPUTE_PSO(library, CS_DebugDepth);
  REGISTER_COMPUTE_PSO(library, CS_DebugGiVariance);
  REGISTER_COMPUTE_PSO(library, CS_DebugCoC);
  REGISTER_COMPUTE_PSO(library, CS_DebugCoCTiles);
  REGISTER_COMPUTE_PSO(library, CS_DebugDoFAlpha);
  REGISTER_COMPUTE_PSO(library, CS_DebugColorPointOpaque);


  {
    GraphicsPipelineDesc fullscreen_pipeline_desc =
    {
      .vertex_shader = get_engine_shader(kVS_Fullscreen),
      .pixel_shader  = get_engine_shader(kPS_Fullscreen),
      .rtv_formats   = Span{swap_chain->format},
    };

    library->back_buffer_blit = init_graphics_pipeline(g_GpuDevice, fullscreen_pipeline_desc, "VS_Fullscreen__PS_Fullscreen");
  }

  {
    GraphicsPipelineDesc desc = 
    {
      .vertex_shader = get_engine_shader(kVS_DebugDrawLine),
      .pixel_shader  = get_engine_shader(kPS_DebugDrawLine),
      .rtv_formats   = Span{kGpuFormatRGBA16Float},
      .dsv_format    = kGpuFormatD32Float,
      .depth_func    = kDepthComparison,
      .topology      = kPrimitiveTopologyLine,
      .blend_enable  = true,
    };
    library->debug_draw_line_pso = init_graphics_pipeline(g_GpuDevice, desc, "Debug Line Draw");
  }

  {
    GraphicsPipelineDesc desc = 
    {
      .vertex_shader = get_engine_shader(kVS_DebugDrawSdf),
      .pixel_shader  = get_engine_shader(kPS_DebugDrawSdf),
      .rtv_formats   = Span{kGpuFormatRGBA16Float},
      .dsv_format    = kGpuFormatD32Float,
      .depth_func    = kDepthComparison,
      .blend_enable  = true,
    };
    library->debug_draw_sdf_pso  = init_graphics_pipeline(g_GpuDevice, desc, "Debug SDF Draw");
  }

  {
    GraphicsPipelineDesc gbuffer_static_desc =
    {
      .vertex_shader  = get_engine_shader(kVS_MultiDrawIndirectIndexed),
      .pixel_shader   = get_engine_shader(kPS_BasicNormalGloss),
      .rtv_formats    = kGBufferRenderTargetFormats,
      .dsv_format     = kGpuFormatD32Float,
      .depth_func     = kDepthComparison,
      .stencil_enable = false,
    };

    library->gbuffer_static = init_graphics_pipeline(g_GpuDevice, gbuffer_static_desc, "GBuffer Static");
  }

  {
    GraphicsPipelineDesc tonemapping_desc =
    {
      .vertex_shader = get_engine_shader(kVS_Fullscreen),
      .pixel_shader  = get_engine_shader(kPS_ToneMapping),
      .rtv_formats   = Span{kGpuFormatRGBA16Float},
    };

    library->tonemapping = init_graphics_pipeline(g_GpuDevice, tonemapping_desc, "Tone Mapping");
  }
}

void
init_renderer(
  const GpuDevice* device,
  const SwapChain* swap_chain,
  const Window*    window
) {
  zero_memory(&g_Renderer, sizeof(g_Renderer));

  g_DescriptorCbvSrvUavPool   = HEAP_ALLOC(DescriptorPool, g_InitHeap, 1);
  *g_DescriptorCbvSrvUavPool  = init_descriptor_pool(g_InitHeap, 2048, kDescriptorHeapTypeCbvSrvUav, kGrvTemporalCount * kBackBufferCount + kGrvCount);

  // const uint32_t kGraphMemory = MiB(32);
  // g_Renderer.graph_allocator  = init_linear_allocator(HEAP_ALLOC_ALIGNED(g_InitHeap, kGraphMemory, alignof(u64)), kGraphMemory);

  init_scene();

  g_RenderHandlerState.buffers = init_render_buffers(swap_chain);
  init_engine_psos(&g_Renderer.pso_library, swap_chain);
  // Initialize the first cmdbuffer
  g_RenderHandlerState.cmd_list = alloc_cmd_list(&g_GpuDevice->graphics_cmd_allocator);

  // init_renderer_dependency_graph(swap_chain, kRgDestroyAll);


  g_Renderer.imgui_descriptor_heap = init_descriptor_linear_allocator(device, 1, kDescriptorHeapTypeCbvSrvUav);
  init_imgui_ctx(device, kGpuFormatRGBA16Float, window->win32_hwnd, &g_Renderer.imgui_descriptor_heap);

  new (&g_Renderer.settings) RenderSettings();
}

void
render_handler_debug_buffers(const RenderEntry*, u32)
{
  const ViewCtx* view_ctx = &g_RenderHandlerState.main_view;
  RenderBuffers* buffers  = &g_RenderHandlerState.buffers;
  RenderTarget*  dst      = &buffers->debug_buffer;
  gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &dst->texture, kGpuTextureLayoutUnorderedAccess);

  u32 layer = g_RenderHandlerState.settings.debug_layer;

  switch (layer)
  {
    case kRenderDebugNormal:
    {
      RenderTarget* src = &buffers->gbuffer.normal_roughness;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugNormalSrt srt;
      srt.gbuffer_normal_roughness = {src->srv.index};
      srt.dst                      = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugNormals);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugDiffuse:
    {
      // Not currently implemented
    } break;
    case kRenderDebugDepth:
    {
      DepthTarget* src = &buffers->gbuffer.depth;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugDepthSrt srt;
      srt.gbuffer_depth = {src->srv.index};
      srt.dst           = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugDepth);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugGiVariance:
    {
      DepthTarget*                      depth            = &buffers->gbuffer.depth;
      RenderTarget*                     normal           = &buffers->gbuffer.normal_roughness;
      Texture2D<Vec4f16>*               lighting         = &buffers->hdr;
      Texture2DArray<u32>*              probe_page_table = buffers->probe_page_table.get_temporal(0);
      StructuredBuffer<DiffuseGiProbe>* probe_buffer     = &buffers->probe_buffer;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &depth->texture,            kGpuTextureLayoutShaderResource);
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &normal->texture,           kGpuTextureLayoutShaderResource);
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &probe_page_table->texture, kGpuTextureLayoutShaderResource);
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &lighting->texture,         kGpuTextureLayoutShaderResource);

      DebugGiVarianceSrt srt;
      srt.gbuffer_depth            = {depth->srv.index};
      srt.gbuffer_normal_roughness = {normal->srv.index};
      srt.lighting                 = *lighting;
      srt.diffuse_gi_page_table    = *probe_page_table;
      srt.diffuse_gi_probes        = *probe_buffer;
      srt.dst                      = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugGiVariance);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugCoC:
    {
      Texture2D<Vec4f16>* src = &buffers->color_coc_buffer_half;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugCoCSrt srt;
      srt.coc_buffer = {src->srv.index};
      srt.dst        = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugCoC);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugDoFTilesMinCoC:
    case kRenderDebugDoFTilesMaxCoC:
    case kRenderDebugDoFTilesDilatedMinCoC:
    case kRenderDebugDoFTilesDilatedMaxCoC:
    {
      bool is_dilated = layer == kRenderDebugDoFTilesDilatedMinCoC || layer == kRenderDebugDoFTilesDilatedMaxCoC;
      bool is_min     = layer == kRenderDebugDoFTilesMinCoC        || layer == kRenderDebugDoFTilesDilatedMinCoC;
      Texture2D<Vec2f16>* src = is_dilated ? &buffers->coc_tiles_dilated : &buffers->coc_tiles;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugCoCTilesSrt srt;
      srt.coc_tiles   = {src->srv.index};
      srt.dst         = {dst->uav.index};
      srt.is_show_min = is_min;

      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugCoCTiles);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugDoFBilateralHalfColor:
    {
      Texture2D<Vec4f16>* src = &buffers->color_coc_buffer_half;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugColorPointOpaqueSrt srt;
      srt.src = {src->srv.index};
      srt.dst = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugColorPointOpaque);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugDoFBackgroundHalf:
    {
      Texture2D<Vec4f16>* src = &buffers->dof_background_half;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugColorPointOpaqueSrt srt;
      srt.src = {src->srv.index};
      srt.dst = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugColorPointOpaque);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugDoFForegroundHalf:
    {
      Texture2D<Vec4f16>* src = &buffers->dof_foreground_half;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugColorPointOpaqueSrt srt;
      srt.src = {src->srv.index};
      srt.dst = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugColorPointOpaque);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;

    case kRenderDebugDoFBackgroundAlpha:
    {
      Texture2D<Vec4f16>* src = &buffers->dof_background_half;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugDoFAlphaSrt srt;
      srt.blur_buffer = {src->srv.index};
      srt.dst         = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugDoFAlpha);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
    case kRenderDebugDoFForegroundAlpha:
    {
      Texture2D<Vec4f16>* src = &buffers->dof_foreground_half;
      gpu_texture_layout_transition(&g_RenderHandlerState.cmd_list, &src->texture, kGpuTextureLayoutShaderResource);

      DebugDoFAlphaSrt srt;
      srt.blur_buffer = {src->srv.index};
      srt.dst         = {dst->uav.index};
      gpu_bind_compute_pso(&g_RenderHandlerState.cmd_list, kCS_DebugDoFAlpha);
      gpu_bind_srt(&g_RenderHandlerState.cmd_list, srt);
      gpu_dispatch(&g_RenderHandlerState.cmd_list, UCEIL_DIV(view_ctx->width, 8), UCEIL_DIV(view_ctx->height, 8), 1);
    } break;
  }
}

void
render_handler_debug_buffer_blit(const RenderEntry*, u32)
{
  const ViewCtx* view_ctx = &g_RenderHandlerState.main_view;
  CmdList*       cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers* buffers  = &g_RenderHandlerState.buffers;
  RenderTarget*  dst      = &buffers->tonemapped_buffer;
  RenderTarget*  src      = &buffers->debug_buffer;

  gpu_texture_layout_transition(cmd, &src->texture, kGpuTextureLayoutShaderResource);

  gpu_bind_render_target(cmd, dst);
  gpu_clear_render_target(cmd, dst, Vec4(0.0f, 0.0f, 0.0f, 1.0f));
  gpu_set_viewports(cmd, 0.0f, 0.0f, (f32)view_ctx->width, (f32)view_ctx->height);

  // We do tonemapping on the debug buffer otherwise everything looks wrong
  ToneMappingSrt srt;
  srt.texture     = Texture2DPtr<Vec4>{src->srv.index};
  srt.disable_hdr = (u32)g_RenderHandlerState.settings.disable_hdr;
  gpu_bind_graphics_pso(cmd, g_Renderer.pso_library.tonemapping);
  gpu_bind_srt(cmd, srt);
  gpu_draw_instanced(cmd, 3, 1, 0, 0);
}

void
render_handler_upload_blue_noise_texture(const RenderEntry*, u32)
{
  RenderBuffers* buffers = &g_RenderHandlerState.buffers;
  CmdList*       cmd     = &g_RenderHandlerState.cmd_list;

  auto upload_texture = [&]<typename T>(Texture2D<T>* texture, const u8* src, u32 src_size)
  {
    GpuTextureCopyableFootprint footprint    = gpu_get_texture_copyable_footprint(texture->texture.desc);
    GpuStagingAllocation        upload_alloc = gpu_alloc_staging_bytes(cmd, (u32)footprint.total_size);

    u32 src_width           = 128;
    u32 src_height          = 128;
    u32 bpp                 = src_size / (src_width * src_height);
    u32 src_row_pitch_bytes = bpp * src_width;

    u8* dst                 = upload_alloc.cpu_dst;

    dst                    += footprint.offset;
    u32 dst_row_pitch_padded_bytes = (u32)footprint.row_padded_byte_count;
    u32 dst_row_pitch_packed_bytes = (u32)footprint.row_byte_count;

    u64 min_height                 = MIN(src_height, footprint.row_count);
    u64 min_packed_row_pitch       = MIN(MIN(dst_row_pitch_padded_bytes, src_row_pitch_bytes), dst_row_pitch_packed_bytes);
    ASSERT_MSG_FATAL(min_packed_row_pitch == src_width * bpp, "Unsupported row pitch configuration!");
    for (u64 y = 0; y < min_height; y++)
    {
      u8* dst_row = ALLOC_OFF(dst, dst_row_pitch_padded_bytes);
      memcpy(dst_row, src + y * src_row_pitch_bytes, min_packed_row_pitch);
    }

    gpu_texture_layout_transition(cmd, &texture->texture, kGpuTextureLayoutGeneral, kGpuTextureLoadOpDiscard);
    gpu_copy_texture(cmd, &texture->texture, buffers->upload_buffer.buffer, upload_alloc.gpu_offset, dst - upload_alloc.cpu_dst);
    gpu_texture_layout_transition(cmd, &texture->texture, kGpuTextureLayoutGeneral);
  };

  auto upload_texture_array = [&]<typename T>(Texture2DArray<T>* texture, const u8* src, u32 slice_count, u32 src_width, u32 src_height)
  {
    GpuTextureCopyableFootprint slice_fp     = gpu_get_texture_copyable_footprint(texture->texture.desc);
    GpuStagingAllocation        upload_alloc = gpu_alloc_staging_bytes(cmd, (u32)(slice_fp.total_size * slice_count));

    u32 bpp            = (u32)(slice_fp.row_byte_count / src_width);
    u32 src_row_pitch  = src_width * bpp;
    u32 dst_row_pitch  = (u32)slice_fp.row_padded_byte_count;
    u32 copy_row_pitch = (u32)slice_fp.row_byte_count;
    u64 row_count      = MIN(src_height, slice_fp.row_count);

    for (u32 slice = 0; slice < slice_count; slice++)
    {
      u64       slice_offset = slice_fp.offset + slice * slice_fp.total_size;
      u8*       dst          = upload_alloc.cpu_dst + slice_offset;
      const u8* slice_src    = src + slice * src_width * src_height * bpp;

      for (u64 y = 0; y < row_count; y++)
      {
        memcpy(dst + y * dst_row_pitch, slice_src + y * src_row_pitch, copy_row_pitch);
      }
    }

    gpu_texture_layout_transition(cmd, &texture->texture, kGpuTextureLayoutGeneral, kGpuTextureLoadOpDiscard);
    for (u32 slice = 0; slice < slice_count; slice++)
    {
      u64 slice_gpu_offset = upload_alloc.gpu_offset + slice_fp.offset + slice * slice_fp.total_size;
      gpu_copy_texture(cmd, &texture->texture, buffers->upload_buffer.buffer, slice_gpu_offset, slice_fp.total_size, slice);
    }
    gpu_texture_layout_transition(cmd, &texture->texture, kGpuTextureLayoutGeneral);
  };

  upload_texture_array(&buffers->blue_noise_unorm, kBlueNoiseTextureScalar_128x128x64_R8Unorm, 64, 128, 128);
  upload_texture_array(&buffers->blue_noise_uvec2, kBlueNoiseTextureVec2_128x128x64_RG8Unorm, 64, 128, 128);
  upload_texture_array(&buffers->blue_noise_uvec3, kBlueNoiseTextureUnitVec3_128x128x64_RGBA8Unorm, 64, 128, 128);
}

static constexpr RenderHandler* kRenderHandlers[]
{
  &render_handler_frame_init,
  &render_handler_scene_upload,
  &render_handler_build_tlas,
  &render_handler_rt_diffuse_gi_init,
  &render_handler_gbuffer_generate_multidraw_args,
  &render_handler_gbuffer_opaque,
  &render_handler_generate_hzb,
  &render_handler_rt_diffuse_gi_trace_rays,
  &render_handler_rt_diffuse_gi_probe_blend,
  &render_handler_lighting,
  &render_handler_dof_generate_coc,
  &render_handler_dof_generate_coc_tiles,
  &render_handler_dof_dilate_coc_tiles,
  &render_handler_dof_bokeh_blur,
  &render_handler_dof_composite,
  &render_handler_temporal_aa,
  &render_handler_downsample_aa,
  &render_handler_tonemapping,
  &render_handler_debug_ui,
  &render_handler_debug_buffers,
  &render_handler_debug_buffer_blit,
  &render_handler_indirect_debug_draw,
  &render_handler_back_buffer_blit,

  &render_handler_upload_blue_noise_texture,
};
static_assert(ARRAY_LENGTH(kRenderHandlers) == kRenderHandlerCount, "Mismatched render handlers! Double check you added it correctly here (in the right order)");

static constexpr u32 kMaxRenderBatches = 2048;

static
Mat4 view_from_camera(Camera* camera)
{
  constexpr float kPitchLimit = kPI / 2.0f - 0.05f;
  camera->pitch = MIN(kPitchLimit, MAX(-kPitchLimit, camera->pitch));
  if (camera->yaw > kPI)
  {
    camera->yaw -= kPI * 2.0f;
  }
  else if (camera->yaw < -kPI)
  {
    camera->yaw += kPI * 2.0f;
  }

  f32 y = sinf(camera->pitch);
  f32 r = cosf(camera->pitch);
  f32 z = r * cosf(camera->yaw);
  f32 x = r * sinf(camera->yaw);

  Vec3 lookat = Vec3(x, y, z);
  return look_at_lh(camera->world_pos, lookat, Vec3(0.0f, 1.0f, 0.0f));
}

static Vec2
get_taa_jitter(u32 frame_id, u32 width, u32 height)
{
  static const Vec2 kHaltonSequence[] =
  {
    Vec2(0.500000f, 0.333333f),
    Vec2(0.250000f, 0.666667f),
    Vec2(0.750000f, 0.111111f),
    Vec2(0.125000f, 0.444444f),
    Vec2(0.625000f, 0.777778f),
    Vec2(0.375000f, 0.222222f),
    Vec2(0.875000f, 0.555556f),
    Vec2(0.062500f, 0.888889f),
    Vec2(0.562500f, 0.037037f),
    Vec2(0.312500f, 0.370370f),
    Vec2(0.812500f, 0.703704f),
    Vec2(0.187500f, 0.148148f),
    Vec2(0.687500f, 0.481481f),
    Vec2(0.437500f, 0.814815f),
    Vec2(0.937500f, 0.259259f),
    Vec2(0.031250f, 0.592593f),
  };

  u32  idx = frame_id % ARRAY_LENGTH(kHaltonSequence);
  Vec2 ret = kHaltonSequence[idx] - Vec2(0.5f, 0.5f);
  ret.x   /= (f32)width;
  ret.y   /= (f32)height;

  ret     *= 2.0f;
  return ret;
}

static void
gpu_bind_engine_defaults()
{
  set_descriptor_heaps(&g_RenderHandlerState.cmd_list, {g_DescriptorCbvSrvUavPool});

  set_graphics_root_signature(&g_RenderHandlerState.cmd_list);
  set_compute_root_signature(&g_RenderHandlerState.cmd_list);

  set_descriptor_table(&g_RenderHandlerState.cmd_list, g_DescriptorCbvSrvUavPool, (g_FrameId % kBackBufferCount) * kGrvTemporalCount, kGrvTemporalTableSlot);
  set_descriptor_table(&g_RenderHandlerState.cmd_list, g_DescriptorCbvSrvUavPool, kBackBufferCount * kGrvTemporalCount, kGrvTableSlot);

  gpu_ia_set_primitive_topology(&g_RenderHandlerState.cmd_list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

  // TODO(bshihabi): These REALLY don't belong here, they should be GRVs
  gpu_bind_root_srv(&g_RenderHandlerState.cmd_list, kIndexBufferSlot,  g_UnifiedGeometryBuffer.index_buffer);
  gpu_bind_root_srv(&g_RenderHandlerState.cmd_list, kVertexBufferSlot, g_UnifiedGeometryBuffer.vertex_buffer);
}

ViewCtx*
submit_scene(const SwapChain* swap_chain, GpuTexture* back_buffer)
{
  // Initialize the back buffer descriptor
  init_rtv(&g_RenderHandlerState.buffers.back_buffer_rtv, back_buffer);

  // Copy the render settings over
  memcpy(&g_RenderHandlerState.settings, &g_Renderer.settings, sizeof(g_RenderHandlerState.settings));
  // Copy the previous view context over
  memcpy(&g_RenderHandlerState.prev_main_view, &g_RenderHandlerState.main_view, sizeof(g_RenderHandlerState.prev_main_view));
  g_RenderHandlerState.frame_id = g_FrameId;
  g_RenderHandlerState.model_draw_count = 0;

  ViewCtx* view_ctx            = &g_RenderHandlerState.main_view;
  view_ctx->width              = swap_chain->width;
  view_ctx->height             = swap_chain->height;
  view_ctx->camera             = *get_scene_camera();
  view_ctx->directional_light  = *get_scene_directional_light();
  view_ctx->proj               = perspective_infinite_reverse_lh(kPI / 4.0f, (f32)view_ctx->width / (f32)view_ctx->height, kZNear);
  view_ctx->view               = view_from_camera(&view_ctx->camera);
  view_ctx->view_proj          = view_ctx->proj * view_ctx->view;
  view_ctx->inverse_view_proj  = inverse_mat4(view_ctx->view_proj);
  view_ctx->taa_jitter         = get_taa_jitter(g_RenderHandlerState.frame_id, view_ctx->width, view_ctx->height);
  view_ctx->frustum            = frustum_from_view_projection(view_ctx->view_proj);

  view_ctx->render_batches     = HEAP_ALLOC(RenderBatch, g_FrameHeap, kMaxRenderBatches);
  view_ctx->render_batch_count = 0;

  u32 sort_key = 0;
  if (g_RenderHandlerState.frame_id == 0)
  {
    submit_render_entry(view_ctx, kRenderLayerInit, kRenderHandlerUploadBlueNoiseTexture, sort_key++, nullptr);
  }

  // Submit frame init
  submit_render_entry(view_ctx, kRenderLayerInit,   kRenderHandlerFrameInit,       sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerInit,   kRenderHandlerSceneUpload,     sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerInit,   kRenderHandlerBuildTlas,       sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerInit,   kRenderHandlerRtDiffuseGiInit, sort_key++, nullptr);

  sort_key = 0;
  if (!g_RenderHandlerState.settings.disable_diffuse_gi)
  {
    submit_render_entry(view_ctx, kRenderLayerRtDiffuseGi, kRenderHandlerRtDiffuseGiTraceRays,        sort_key++, nullptr);
    submit_render_entry(view_ctx, kRenderLayerRtDiffuseGi, kRenderHandlerRtDiffuseGiProbeBlend,       sort_key++, nullptr);
  }

  // Two pass occlusion culling
  sort_key = 0;
  {
    auto* params_generate_multi_draw_args         = HEAP_ALLOC(GBufferGenerateMultiDrawArgsEntry, g_FrameHeap, 2);
    params_generate_multi_draw_args[0].phase      = 0;
    params_generate_multi_draw_args[0].draw_count = kMaxModelDraws;
    params_generate_multi_draw_args[1].phase      = 1;
    params_generate_multi_draw_args[1].draw_count = kMaxModelDraws;

    auto* params_gbuffer_opaque  = HEAP_ALLOC(GBufferOpaqueEntry, g_FrameHeap, 2);
    params_gbuffer_opaque[0].should_clear_targets = true;
    params_gbuffer_opaque[1].should_clear_targets = false;

    // Phase one
    submit_render_entry(view_ctx, kRenderLayerGBuffer, kRenderHandlerGBufferGenerateMultiDrawArgs, sort_key++, params_generate_multi_draw_args + 0);
    submit_render_entry(view_ctx, kRenderLayerGBuffer, kRenderHandlerGBufferOpaque,                sort_key++, params_gbuffer_opaque           + 0);

    // Generate HZB
    submit_render_entry(view_ctx, kRenderLayerGBuffer, kRenderHandlerGenerateHZB,                  sort_key++, nullptr);

    // Phase two
    submit_render_entry(view_ctx, kRenderLayerGBuffer, kRenderHandlerGBufferGenerateMultiDrawArgs, sort_key++, params_generate_multi_draw_args + 1);
    submit_render_entry(view_ctx, kRenderLayerGBuffer, kRenderHandlerGBufferOpaque,                sort_key++, params_gbuffer_opaque           + 1);

    // Generate HZB again
    submit_render_entry(view_ctx, kRenderLayerGBuffer, kRenderHandlerGenerateHZB,                  sort_key++, nullptr);
  }

  sort_key = 0;
  submit_render_entry(view_ctx, kRenderLayerLighting, kRenderHandlerLighting, sort_key++, nullptr);

  sort_key = 0;
  submit_render_entry(view_ctx, kRenderLayerTemporalAA,   kRenderHandlerTemporalAA,     sort_key++, nullptr);

  sort_key = 0;
  submit_render_entry(view_ctx, kRenderLayerDepthOfField, kRenderHandlerDownsampleAA,        sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerDepthOfField, kRenderHandlerDoFGenerateCoC,      sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerDepthOfField, kRenderHandlerDoFGenerateCoCTiles, sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerDepthOfField, kRenderHandlerDoFDilateCoCTiles,   sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerDepthOfField, kRenderHandlerDoFBokehBlur,        sort_key++, nullptr);
  submit_render_entry(view_ctx, kRenderLayerDepthOfField, kRenderHandlerDoFComposite,        sort_key++, nullptr);

  sort_key = 0;
  submit_render_entry(view_ctx, kRenderLayerPost,         kRenderHandlerTonemapping,    sort_key++, nullptr);

  sort_key = 0;
  if (g_RenderHandlerState.settings.enabled_debug_draw)
  {
    submit_render_entry(view_ctx, kRenderLayerDebugDraw, kRenderHandlerIndirectDebugDraw, sort_key++, nullptr);
  }

  sort_key = 0;
  if (g_RenderHandlerState.settings.debug_layer != kRenderDebugDefault)
  {
    switch (g_RenderHandlerState.settings.debug_layer)
    {
      case kRenderDebugDiffuse:
      case kRenderDebugNormal:
      case kRenderDebugDepth:
      case kRenderDebugHZB0:
      case kRenderDebugHZB1:
      case kRenderDebugHZB2:
      case kRenderDebugHZB3: 
      case kRenderDebugGiVariance: submit_render_entry(view_ctx, kRenderLayerGBuffer,      kRenderHandlerDebugBuffers, U32_MAX, nullptr); break;
      case kRenderDebugCoC:
      case kRenderDebugDoFTilesMinCoC:
      case kRenderDebugDoFTilesMaxCoC:
      case kRenderDebugDoFTilesDilatedMinCoC:
      case kRenderDebugDoFTilesDilatedMaxCoC:
      case kRenderDebugDoFBackgroundHalf:
      case kRenderDebugDoFForegroundHalf:
      case kRenderDebugDoFBilateralHalfColor:
      case kRenderDebugDoFBackgroundAlpha:
      case kRenderDebugDoFForegroundAlpha:   submit_render_entry(view_ctx, kRenderLayerDepthOfField, kRenderHandlerDebugBuffers, U32_MAX, nullptr); break;
      default: break;
    }

    submit_render_entry(view_ctx, kRenderLayerPost, kRenderHandlerDebugBufferBlit, U32_MAX, nullptr);
  }

  sort_key = 0;
  submit_render_entry(view_ctx, kRenderLayerUI, kRenderHandlerDebugUi, sort_key++, swap_chain);

  sort_key = 0;
  {
    BlitEntry* blit = HEAP_ALLOC(BlitEntry, g_FrameHeap, 1);
    blit->back_buffer = back_buffer;
    blit->src         = &g_RenderHandlerState.buffers.tonemapped_buffer;
    submit_render_entry(view_ctx, kRenderLayerSubmit, kRenderHandlerBackBufferBlit,  sort_key++, blit);
  }

  // Sort the batches/entries
  radix_sort(view_ctx->render_batches, view_ctx->render_batch_count, sizeof(RenderBatch), offsetof(RenderBatch, layer));
  for (u32 ibatch = 0; ibatch < view_ctx->render_batch_count; ibatch++)
  {
    const RenderBatch* batch = view_ctx->render_batches + ibatch;
    radix_sort(batch->entries, batch->entry_count, sizeof(RenderEntry), offsetof(RenderEntry, sort_key));
  }

  return view_ctx;
}

void
submit_render_entry  (ViewCtx* view_ctx, RenderLayer layer, RenderHandlerId handler, u32 sort_key, const void* data)
{
  RenderEntry* entry = HEAP_ALLOC(RenderEntry, g_FrameHeap, 1);
  entry->sort_key = sort_key;
  entry->handler  = handler;
  entry->data     = data;
  submit_render_entries(view_ctx, layer, entry, 1);
}

void
submit_render_entries(ViewCtx* view_ctx, RenderLayer layer, RenderEntry* entries, u32 count)
{
  ASSERT_MSG_FATAL(view_ctx->render_batch_count < kMaxRenderBatches, "Ran out of room for render batches at %llu! Bump kMaxRenderBatches", kMaxRenderBatches);
  if (view_ctx->render_batch_count >= kMaxRenderBatches)
  {
    return;
  }

  RenderBatch* dst = view_ctx->render_batches + view_ctx->render_batch_count++;
  dst->layer       = layer;
  dst->entry_count = count;
  dst->entries     = entries;
}


void
render_view_ctx(ViewCtx* view_ctx)
{
  {
    GPU_SCOPED_EVENT(PIX_COLOR_DEFAULT, &g_RenderHandlerState.cmd_list, "Frame %lu", g_RenderHandlerState.frame_id);

    begin_gpu_profiler_timestamp(&g_RenderHandlerState.cmd_list, kTotalFrameGpuMarker);
    defer { end_gpu_profiler_timestamp(&g_RenderHandlerState.cmd_list, kTotalFrameGpuMarker); };
    u32 tag = 0;

    RenderLayer layer = kRenderLayerCount;
    for (u32 ibatch = 0; ibatch < view_ctx->render_batch_count; ibatch++)
    {
      const RenderBatch* batch       = view_ctx->render_batches + ibatch;
      if (batch->layer != layer)
      {
        if (layer < kRenderLayerCount)
        {
          GPU_END_EVENT(&g_RenderHandlerState.cmd_list, kRenderLayerNames[layer]);
        }

        layer = batch->layer;
        GPU_BEGIN_EVENT(PIX_COLOR_DEFAULT, &g_RenderHandlerState.cmd_list, kRenderLayerNames[layer]);
      }
      const RenderEntry* start_entry = batch->entries;
      const RenderEntry* end_entry   = start_entry;

      while (end_entry < batch->entries + batch->entry_count)
      {
        end_entry++;
        if (end_entry >= batch->entries + batch->entry_count || end_entry->handler != start_entry->handler)
        {
          gpu_bind_engine_defaults();
          {
            GPU_SCOPED_EVENT_TAGGED(PIX_COLOR_DEFAULT, &g_RenderHandlerState.cmd_list, tag, kRenderHandlerNames[start_entry->handler]);
            (kRenderHandlers[start_entry->handler])(start_entry, (u32)(end_entry - start_entry));
          }
          tag++;
          start_entry = end_entry;
        }
      }
    }

    if (layer < kRenderLayerCount)
    {
      GPU_END_EVENT(&g_RenderHandlerState.cmd_list, kRenderLayerNames[layer]);
    }
  }
  gpu_flush_cmds();
}

void
renderer_on_resize(const SwapChain* swap_chain)
{
  UNREFERENCED_PARAMETER(swap_chain);
}

void
destroy_renderer()
{
  destroy_imgui_ctx();
  zero_memory(&g_Renderer, sizeof(g_Renderer));
}

void
init_unified_geometry_buffer(const GpuDevice* device)
{
  zero_memory(&g_UnifiedGeometryBuffer, sizeof(g_UnifiedGeometryBuffer));

  GpuBufferDesc vertex_uber_desc = {0};
  vertex_uber_desc.size = kVertexBufferSize;

  g_UnifiedGeometryBuffer.lock              = init_spin_lock();
  g_UnifiedGeometryBuffer.vertex_buffer     = alloc_gpu_buffer_no_heap(device, vertex_uber_desc, kGpuHeapGpuOnly, "Vertex Buffer");
  g_UnifiedGeometryBuffer.vertex_buffer_pos = 0;

  GpuBufferDesc index_uber_desc = {0};
  index_uber_desc.size = kIndexBufferSize;

  g_UnifiedGeometryBuffer.index_buffer     = alloc_gpu_buffer_no_heap(device, index_uber_desc, kGpuHeapGpuOnly, "Index Buffer");
  g_UnifiedGeometryBuffer.index_buffer_pos = 0;

  g_UnifiedGeometryBuffer.blas_allocator   = init_gpu_linear_allocator(MiB(256), kGpuHeapGpuOnly);
}

void
destroy_unified_geometry_buffer()
{
  free_gpu_buffer(&g_UnifiedGeometryBuffer.vertex_buffer);
  free_gpu_buffer(&g_UnifiedGeometryBuffer.index_buffer);

  zero_memory(&g_UnifiedGeometryBuffer, sizeof(g_UnifiedGeometryBuffer));
}

u64
alloc_uber_vertex(u64 size)
{
  spin_acquire(&g_UnifiedGeometryBuffer.lock);
  defer { spin_release(&g_UnifiedGeometryBuffer.lock); };

  u64 ret      = g_UnifiedGeometryBuffer.vertex_buffer_pos;
  u64 capacity = g_UnifiedGeometryBuffer.vertex_buffer.desc.size;
  ASSERT_MSG_FATAL(ret + size <= capacity, "Failed to allocate %llu bytes from uber vertex buffer which already has %llu/%llu bytes allocated (%f %%). Consider bumping kVertexBufferSize.", size, ret, capacity, ((f64)ret / (f64)capacity * 100.0));
  g_UnifiedGeometryBuffer.vertex_buffer_pos += size;
  return ret;
}

u64
alloc_uber_index(u64 size)
{
  spin_acquire(&g_UnifiedGeometryBuffer.lock);
  defer { spin_release(&g_UnifiedGeometryBuffer.lock); };

  u64 ret      = g_UnifiedGeometryBuffer.index_buffer_pos;
  u64 capacity = g_UnifiedGeometryBuffer.index_buffer.desc.size;
  ASSERT_MSG_FATAL(ret + size <= capacity, "Failed to allocate %llu bytes from uber index buffer which already has %llu/%llu bytes allocated (%f %%). Consider bumping kIndexBufferSize.", size, ret, capacity, ((f64)ret / (f64)capacity * 100.0));
  g_UnifiedGeometryBuffer.index_buffer_pos += size;
  return ret;
}

GpuRtBlas
alloc_uber_blas(u32 vertex_start, u32 vertex_count, u32 index_start, u32 index_count, const char* name)
{
  spin_acquire(&g_UnifiedGeometryBuffer.lock);
  defer { spin_release(&g_UnifiedGeometryBuffer.lock); };

  GpuRtBlasDesc desc;
  desc.vertex_start  = vertex_start;
  desc.vertex_count  = vertex_count;
  // TODO(bshihabi): When we add vertex buffer compression we'll need to figure out how to construct the BLAS with the compressed data
  desc.vertex_format = kGpuFormatRGBA16Snorm;
  desc.vertex_stride = sizeof(Vertex);
  desc.index_start   = index_start;
  desc.index_count   = index_count;

  return alloc_gpu_rt_blas(g_UnifiedGeometryBuffer.blas_allocator, g_UnifiedGeometryBuffer.vertex_buffer, g_UnifiedGeometryBuffer.index_buffer, desc, name);
}

/////////// HELPER GPU FUNCTIONS /////////////
void
gpu_clear_render_target(CmdList* cmd, RenderTarget* rtv, const Vec4& clear_color)
{
  gpu_clear_render_target(cmd, &rtv->rtv, clear_color);
}

void
gpu_clear_depth_target(CmdList* cmd, DepthTarget* target, DepthStencilClearFlags flags, f32 depth, u8 stencil)
{
  gpu_clear_depth_stencil(cmd, &target->dsv, flags, depth, stencil);
}

void
gpu_bind_render_targets(CmdList* cmd, RenderTarget** rtvs, u32 rtv_count, DepthTarget* dsv)
{
  gpu_set_viewports(cmd, 0.0f, 0.0f, (f32)rtvs[0]->texture.desc.width, (f32)rtvs[0]->texture.desc.height);

  // Issue the layout transitions for the textures
  GpuDescriptor rtv_descriptors[kMaxRenderTargetCount];
  for (u32 irtv = 0; irtv < rtv_count; irtv++)
  {
    gpu_texture_layout_transition(cmd, &rtvs[irtv]->texture, kGpuTextureLayoutRenderTarget);
    rtv_descriptors[irtv] = rtvs[irtv]->rtv;
  }

  if (dsv != nullptr)
  {
    gpu_texture_layout_transition(cmd, &dsv->texture, kGpuTextureLayoutDepthStencil);
    gpu_bind_render_targets(cmd, rtv_descriptors, rtv_count, dsv->dsv);
  }
  else
  {
    gpu_bind_render_targets(cmd, rtv_descriptors, rtv_count, None);
  }
}

FenceValue
gpu_flush_cmds()
{
  FenceValue ret = submit_cmd_lists(&g_GpuDevice->graphics_cmd_allocator, {g_RenderHandlerState.cmd_list});
  gpu_ring_buffer_commit(&g_RenderHandlerState.buffers.upload_buffer, &g_GpuDevice->graphics_cmd_allocator);

  g_RenderHandlerState.cmd_list = alloc_cmd_list(&g_GpuDevice->graphics_cmd_allocator);

  gpu_bind_engine_defaults();

  return ret;
}

GpuStagingAllocation
gpu_alloc_staging_bytes(CmdList* cmd, u32 size, u32 alignment)
{
  UNREFERENCED_PARAMETER(cmd);
  GpuStagingAllocation ret;
  GpuRingBuffer* upload_buffer = &g_RenderHandlerState.buffers.upload_buffer;
  while (true)
  {
    Result<u64, FenceValue> res = gpu_ring_buffer_alloc(upload_buffer, size, alignment);
    if (res)
    {
      ret.gpu_offset = res.value();
      ret.cpu_dst    = (u8*)unwrap(upload_buffer->buffer.mapped) + ret.gpu_offset;
      return ret;
    }

    // Flush and wait for the GPU to catch up
    gpu_flush_cmds();
    gpu_ring_buffer_wait(upload_buffer, size);
  }
}

void
gpu_copy_staging_bytes(CmdList* cmd, const GpuBuffer& dst, u64 dst_offset, GpuStagingAllocation alloc, u32 size)
{
  const GpuRingBuffer* upload_buffer = &g_RenderHandlerState.buffers.upload_buffer;
  gpu_copy_buffer(cmd, dst, dst_offset, upload_buffer->buffer, alloc.gpu_offset, size);
}

void
gpu_clear_buffer_u32(CmdList* cmd, RWStructuredBufferPtr<u32> dst, u32 count, u32 offset, u32 value)
{
  ClearStructuredBufferSrt srt;
  srt.clear_value = value;
  srt.count       = count;
  srt.offset      = offset;
  srt.dst         = dst;
  gpu_bind_compute_pso(cmd, g_Renderer.pso_library.compute_psos[kCS_ClearStructuredBuffer]);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, UCEIL_DIV(count, 64), 1, 1);
}


