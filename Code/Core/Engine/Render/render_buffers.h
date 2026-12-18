#pragma once
#include "Core/Engine/Render/render_types.h"
#include "Core/Engine/Shaders/Include/gbuffer_common.hlsli"
#include "Core/Engine/Shaders/Include/ddgi_common.hlsli"

struct RenderBuffers
{
  struct GBuffer
  {
    RenderTarget                   material_id;
    RenderTarget                   diffuse_metallic;
    RenderTarget                   normal_roughness;
    TemporalResource<RenderTarget> velocity;
    DepthTarget                    depth;
    Texture2D<f32>                 hzb;
    GpuDescriptor                  hzb_mip_uavs[kHZBMipCount];
  } gbuffer;

  // Frame / misc
  TemporalResource<GpuBuffer> viewport_buffer;
  TemporalResource<GpuBuffer> render_settings;
  GpuBuffer debug_draw_args_buffer;
  StructuredBuffer<DebugLinePoint> debug_line_vert_buffer;
  StructuredBuffer<DebugSdf> debug_sdf_buffer;

  // Scene
  StructuredBuffer<ModelInstGpu> model_inst_buffer;
  StructuredBuffer<ModelDrawGpu> model_draws;
  StructuredBuffer<ModelRtSubsetInstGpu> rt_obj_buffer;
  AppendStructuredBuffer<D3D12RaytracingInstanceDesc> rt_tlas_instances;
  GpuRtTlas rt_tlas;
  GpuBuffer tlas_scratch;

  // GBuffer indirect
  AppendStructuredBuffer<MultiDrawIndirectIndexedArgs> indirect_args;
  StructuredBuffer<u32> draw_ids;
  StructuredBuffer<u64> occlusion_results;

  // Lighting
  Texture2D<Vec4f16> hdr;

  // Depth of Field
  Texture2D<Vec4f16> color_coc_buffer_half;
  Texture2D<Vec2f16> coc_tiles;
  Texture2D<Vec2f16> coc_tiles_dilated;
  Texture2D<Vec4f16> dof_foreground_half;
  Texture2D<Vec4f16> dof_background_half;
  Texture2D<Vec4f16> dof_composited;

  // Temporal AA
  TemporalResource<RenderTarget> taa;

  // Downsampled AA
  Texture2D<Vec4f16> qtr_aa;

  // Post-process
  RenderTarget tonemapped_buffer;

  // DDGI
  TemporalResource<Texture2DArray<u32>> probe_page_table;
  StructuredBuffer<DiffuseGiProbe> probe_buffer;
  StructuredBuffer<GiRayLuminance> ray_luminance;
  StructuredBuffer<GiRayAlloc> ray_allocs;
  StructuredBuffer<u32> probe_atomic_counters;

  // Blue Noise
  Texture2DArray<Unorm> blue_noise_unorm;
  Texture2DArray<Vec2Unorm> blue_noise_uvec2;
  Texture2DArray<Vec4Unorm> blue_noise_uvec3;

  // Due to issues with render target aliasing, blits must be done at different times
  // but they all end up in this buffer
  RenderTarget  debug_buffer;

  GpuRingBuffer upload_buffer;

  GpuDescriptor back_buffer_rtv;

};

RenderBuffers init_render_buffers(const SwapChain* swap_chain);