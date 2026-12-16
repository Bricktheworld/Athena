#include "Core/Engine/memory.h"

#include "Core/Engine/Render/renderer.h"
#include "Core/Engine/Render/depth_of_field.h"

#include "Core/Engine/Shaders/interlop.hlsli"
#include "Core/Engine/Shaders/Include/depth_of_field_common.hlsli"

void
render_handler_dof_generate_coc(const RenderEntry*, u32)
{
  if (g_RenderHandlerState.settings.disable_dof)
  {
    return;
  }

  CmdList*              cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers*        buffers  = &g_RenderHandlerState.buffers;
  const ViewCtx*        view     = &g_RenderHandlerState.main_view;

  gpu_texture_layout_transition(cmd, &buffers->color_coc_buffer_half.texture, kGpuTextureLayoutUnorderedAccess);

  DoFCocSrt srt;
  srt.hdr_buffer     = {buffers->hdr.srv.index};
  srt.depth_buffer   = {buffers->gbuffer.depth.srv.index};
  srt.color_coc_half = {buffers->color_coc_buffer_half.uav.index};
  srt.z_near         = kZNear;
  gpu_bind_compute_pso(cmd, kCS_DoFCoc);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, UCEIL_DIV(view->width, 8), UCEIL_DIV(view->height, 8), 1);

  gpu_memory_barrier(cmd);
  gpu_texture_layout_transition(cmd, &buffers->color_coc_buffer_half.texture, kGpuTextureLayoutShaderResource);
}

void
render_handler_dof_generate_coc_tiles(const RenderEntry*, u32)
{
  if (g_RenderHandlerState.settings.disable_dof)
  {
    return;
  }

  CmdList*              cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers*        buffers  = &g_RenderHandlerState.buffers;
  const ViewCtx*        view     = &g_RenderHandlerState.main_view;

  gpu_texture_layout_transition(cmd, &buffers->coc_tiles.texture, kGpuTextureLayoutUnorderedAccess);

  DoFGenerateTilesSrt srt;
  srt.color_coc_half = {buffers->color_coc_buffer_half.srv.index};
  srt.coc_tiles      = {buffers->coc_tiles.uav.index};
  gpu_bind_compute_pso(cmd, kCS_DoFGenerateTiles);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, UCEIL_DIV(view->width, 2 * 8), UCEIL_DIV(view->height, 2 * 8), 1);

  gpu_memory_barrier(cmd);
  gpu_texture_layout_transition(cmd, &buffers->coc_tiles.texture, kGpuTextureLayoutShaderResource);
}

void
render_handler_dof_dilate_coc_tiles(const RenderEntry*, u32)
{
  if (g_RenderHandlerState.settings.disable_dof)
  {
    return;
  }

  CmdList*              cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers*        buffers  = &g_RenderHandlerState.buffers;

  gpu_texture_layout_transition(cmd, &buffers->coc_tiles_dilated.texture, kGpuTextureLayoutUnorderedAccess);

  DoFDilateTilesSrt srt;
  srt.coc_tiles         = {buffers->coc_tiles.srv.index};
  srt.coc_tiles_dilated = {buffers->coc_tiles_dilated.uav.index};
  gpu_bind_compute_pso(cmd, kCS_DoFDilateTiles);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, UCEIL_DIV(buffers->coc_tiles.texture.desc.width, 8), UCEIL_DIV(buffers->coc_tiles.texture.desc.height, 8), 1);

  gpu_memory_barrier(cmd);
  gpu_texture_layout_transition(cmd, &buffers->coc_tiles_dilated.texture, kGpuTextureLayoutShaderResource);
}

void
render_handler_dof_bokeh_blur(const RenderEntry*, u32)
{
  if (g_RenderHandlerState.settings.disable_dof)
  {
    return;
  }

  CmdList*              cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers*        buffers  = &g_RenderHandlerState.buffers;
  const ViewCtx*        view     = &g_RenderHandlerState.main_view;
  const RenderSettings* settings = &g_RenderHandlerState.settings;

  gpu_texture_layout_transition(cmd, &buffers->dof_background_half.texture, kGpuTextureLayoutUnorderedAccess);
  gpu_texture_layout_transition(cmd, &buffers->dof_foreground_half.texture, kGpuTextureLayoutUnorderedAccess);

  // Do one for background
  DoFBokehBlurSrt srt;
  srt.color_coc_half = {buffers->color_coc_buffer_half.srv.index};
  srt.coc_tiles      = {buffers->coc_tiles_dilated.srv.index};
  srt.dst            = {buffers->dof_background_half.uav.index};
  srt.z_near         = kZNear;
  srt.sample_count   = settings->dof_sample_count;
  srt.is_background  = true;
  gpu_bind_compute_pso(cmd, kCS_DoFBokehBlur);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, UCEIL_DIV(view->width, 2 * 8), UCEIL_DIV(view->height, 2 * 8), 1);

  // Do one for foregound
  srt.dst            = {buffers->dof_foreground_half.uav.index};
  srt.is_background   = false;
  gpu_bind_compute_pso(cmd, kCS_DoFBokehBlur);
  gpu_bind_srt(cmd, srt);
  gpu_dispatch(cmd, UCEIL_DIV(view->width, 2 * 8), UCEIL_DIV(view->height, 2 * 8), 1);

  gpu_memory_barrier(cmd);
  gpu_texture_layout_transition(cmd, &buffers->dof_background_half.texture, kGpuTextureLayoutShaderResource);
  gpu_texture_layout_transition(cmd, &buffers->dof_foreground_half.texture, kGpuTextureLayoutShaderResource);
}

void
render_handler_dof_composite(const RenderEntry*, u32)
{
  CmdList*              cmd      = &g_RenderHandlerState.cmd_list;
  RenderBuffers*        buffers  = &g_RenderHandlerState.buffers;
  const ViewCtx*        view     = &g_RenderHandlerState.main_view;
  const RenderSettings* settings = &g_RenderHandlerState.settings;

  gpu_texture_layout_transition(cmd, &buffers->dof_composited.texture, kGpuTextureLayoutUnorderedAccess);

  if (settings->disable_dof)
  {
    TextureCopySrt srt;
    srt.src = {buffers->hdr.srv.index};
    srt.dst = {buffers->dof_composited.uav.index};
    gpu_bind_compute_pso(cmd, kCS_TextureCopy);
    gpu_bind_srt(cmd, srt);
    gpu_dispatch(cmd, UCEIL_DIV(view->width, 8), UCEIL_DIV(view->height, 8), 1);
  }
  else
  {
    DoFCompositeSrt srt;
    // Full resolution buffers
    srt.full_buffer     = {buffers->hdr.srv.index};
    // Quater resolution buffers
    srt.foreground_half = {buffers->dof_foreground_half.srv.index};
    srt.background_half = {buffers->dof_background_half.srv.index};
    // Output (full resolution) buffer
    srt.render_target   = {buffers->dof_composited.uav.index};

    gpu_bind_compute_pso(cmd, kCS_DoFComposite);
    gpu_bind_srt(cmd, srt);
    gpu_dispatch(cmd, UCEIL_DIV(view->width, 8), UCEIL_DIV(view->height, 8), 1);
  }

  gpu_memory_barrier(cmd);
  gpu_texture_layout_transition(cmd, &buffers->dof_composited.texture, kGpuTextureLayoutShaderResource);
}
