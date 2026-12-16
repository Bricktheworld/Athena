#include "Core/Engine/memory.h"

#include "Core/Engine/Render/renderer.h"
#include "Core/Engine/Render/post_processing.h"

#include "Core/Engine/Shaders/interlop.hlsli"
#include "Core/Engine/Shaders/Include/downsampling_common.hlsli"

void
render_handler_downsample_aa(const RenderEntry*, u32)
{
  CmdList*              cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers*        buffers  = &g_RenderHandlerState.buffers;
  const ViewCtx*        view     = &g_RenderHandlerState.main_view;

  gpu_texture_layout_transition(cmd, &buffers->taa.get_temporal(0)->texture, kGpuTextureLayoutShaderResource );
  gpu_texture_layout_transition(cmd, &buffers->qtr_aa.texture,               kGpuTextureLayoutUnorderedAccess);

  DownsampleQtrFloat4SRT srt;
  srt.src =   Texture2DPtr<Vec4>{buffers->taa.get_temporal(0)->srv.index};
  srt.dst = RWTexture2DPtr<Vec4>{buffers->qtr_aa.uav.index};

  gpu_bind_compute_pso(cmd, kCS_DownsampleQtrResFloat4);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, UCEIL_DIV(view->width, 2 * 8), UCEIL_DIV(view->height, 2 * 8), 1);

  gpu_texture_layout_transition(cmd, &buffers->qtr_aa.texture,              kGpuTextureLayoutShaderResource);
}

void
render_handler_tonemapping(const RenderEntry*, u32)
{
  CmdList*              cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers*        buffers  = &g_RenderHandlerState.buffers;
  const ViewCtx*        view     = &g_RenderHandlerState.main_view;
  const RenderSettings* settings = &g_RenderHandlerState.settings;

  gpu_bind_render_target(cmd, &buffers->tonemapped_buffer);
  gpu_clear_render_target(cmd, &buffers->tonemapped_buffer, Vec4(0.0f, 0.0f, 0.0f, 1.0f));
  gpu_set_viewports(cmd, 0.0f, 0.0f, (f32)view->width, (f32)view->height);

  ToneMappingSrt srt;
  srt.texture     = Texture2DPtr<Vec4>{buffers->taa.get_temporal(0)->srv.index};
  srt.disable_hdr = (u32)settings->disable_hdr;
  gpu_bind_graphics_pso(cmd, g_Renderer.pso_library.tonemapping);
  gpu_bind_srt(cmd, srt);
  gpu_draw_instanced(cmd, 3, 1, 0, 0);
}
