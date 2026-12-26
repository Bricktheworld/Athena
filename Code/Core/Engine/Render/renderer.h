#pragma once
#include "Core/Foundation/assets.h"
#include "Core/Foundation/threading.h"

#include "Core/Engine/scene.h"
#include "Core/Engine/job_system.h"

#include "Core/Engine/Render/graphics.h"
#include "Core/Engine/Render/frame_time.h"
#include "Core/Engine/Render/render_buffers.h"

#include "Core/Engine/Shaders/root_signature.hlsli"

#include "Core/Engine/Shaders/interlop.hlsli"
#include "Core/Engine/Shaders/Include/ddgi_common.hlsli"
#include "Core/Engine/Shaders/Include/gbuffer_common.hlsli"
#include "Core/Engine/Generated/shader_table.h"

static constexpr DepthFunc kDepthComparison = kDepthFuncGreater;

struct ShaderManager;
struct Scene;
struct Window;

extern ShaderManager*  g_ShaderManager;
extern DescriptorPool* g_DescriptorCbvSrvUavPool;

struct ShaderManager
{
  GpuShader shaders[kEngineShaderCount];
};

void init_shader_manager(const GpuDevice* device);
void destroy_shader_manager();
const GpuShader* get_engine_shader(u32 index);
void reload_engine_shader(const char* entry_point_name, const u8* bin, u64 bin_size);


enum ResolutionScale
{
  kFullRes,
  kHalfRes,
  kQuarterRes,
  kEigthRes,
};

static const GpuFormat kGBufferRenderTargetFormats[] = 
{
  kGpuFormatR32Uint,     // Material ID
  kGpuFormatRGBA8Unorm,  // RGB -> Diffuse, A -> Metallic
  kGpuFormatRGBA16Float, // RGB -> Normal,  A -> Roughness
  kGpuFormatRG32Float,   // RG -> Velocity
};

enum RenderDebugLayer : u32
{
  kRenderDebugDefault,
  kRenderDebugDiffuse,
  kRenderDebugNormal,

  kRenderDebugCoC,
  kRenderDebugDoFBilateralHalfColor,
  kRenderDebugDoFTilesMinCoC,
  kRenderDebugDoFTilesMaxCoC,
  kRenderDebugDoFTilesDilatedMinCoC,
  kRenderDebugDoFTilesDilatedMaxCoC,
  kRenderDebugDoFBackgroundHalf,
  kRenderDebugDoFForegroundHalf,
  kRenderDebugDoFBackgroundAlpha,
  kRenderDebugDoFForegroundAlpha,

  kRenderDebugDepth,
  kRenderDebugHZB0,
  kRenderDebugHZB1,
  kRenderDebugHZB2,
  kRenderDebugHZB3,

  kRenderDebugGiVariance,

  kRenderDebugLayerCount
};

static constexpr const char* kRenderDebugLayerNames[kRenderDebugLayerCount] =
{
  "Default",
  "GBuffer Albedo",
  "GBuffer Normals",

  "Depth of Field CoC",
  "Depth of Field Bilateral Half Color",
  "Depth of Field Tiles Min CoC",
  "Depth of Field Tiles Max CoC",
  "Depth of Field Tiles Dilated Min CoC",
  "Depth of Field Tiles Dilated Max CoC",
  "Depth of Field Background Half",
  "Depth of Field Foreground Half",
  "Depth of Field Background Alpha",
  "Depth of Field Foreground Alpha",

  "GBuffer Depth",
  "GBuffer HZB0",
  "GBuffer HZB1",
  "GBuffer HZB2",
  "GBuffer HZB3",

  "Gi Variance",
};
static_assert(ARRAY_LENGTH(kRenderDebugLayerNames) == kRenderDebugLayerCount, "Mismatched render debug layer names! Double check you added it correctly here (in the right order)");

// !!WARNING!! !!WARNING!! !!WARNING!!
// MUST BE KEPT IN SYNC WITH GpuRenderSettings and to_gpu_render_settings
struct RenderSettings
{
  // !!WARNING!! !!WARNING!! !!WARNING!!
  f32   focal_dist                = 8.0f;             // In meters
  f32   focal_length              = 50.0f / 1000.0f;  // In meters
  f32   sensor_height             = 3.0f / 1000.0f;  // In meters
  u32   dof_sample_count          = 32;

  f32   aperture                  = 16.0f;            // In f-stops
  f32   shutter_time              = 1.0 / 60.0f;      // In seconds
  f32   iso                       = 500.0f;
  u32   debug_layer               = kRenderDebugDefault;

  Vec2  mouse_pos                 = Vec2(0.0f, 0.0f);
  s32   forced_model_lod          = -1;
  u32   diffuse_gi_ray_budget     = 16448;

  Vec3  diffuse_gi_probe_spacing  = Vec3(1.0f, 1.8f, 1.0f);
  f32   scattering_anisotropy     = 0.8f;
  u32   scattering_step_count     = 10;

  Vec3  extinction_tint           = Vec3(0.0f, 0.0f, 0.0f);
  f32   extinction_scale          = 0.06f;
  Vec3  scattering_tint           = Vec3(0.0f, 0.0f, 0.0f);
  f32   scattering_scale          = 0.02f;
  f32   fog_density               = 1.0f;
  f32   water_level               = 0.0f;

  f32   caustic_animation_speed                = 0.024f;
  f32   caustic_size                           = 2.0f;
  f32   caustic_chromatic_aberration_intensity = 15.0f;
  f32   caustic_voronoi_smoothness             = 0.8f;
  f32   caustic_voronoi_falloff                = 3.75f;
  f32   caustic_focal_depth                    = 5.0f;
  f32   caustic_focal_falloff                  = 0.15f;

  bool  disable_taa               = false;
  bool  disable_diffuse_gi        = false;
  bool  disable_hdr               = false;
  bool  disable_dof               = false;

  bool  debug_gi_probes           = false;
  bool  debug_gi_sample_probes    = false;
  bool  enabled_debug_draw        = false;
  bool  freeze_probe_rotation     = false;
  bool  disable_frustum_culling   = false;
  bool  freeze_occlusion_culling  = false;
  bool  disable_occlusion_culling = false;
  bool  disable_ray_tracing       = false;
  bool  disable_caustics          = false;
};

inline RenderSettingsGpu to_gpu_render_settings(const RenderSettings& settings)
{
  RenderSettingsGpu ret;
  ret.focal_dist                = settings.focal_dist;
  ret.focal_length              = settings.focal_length;
  ret.sensor_height             = settings.sensor_height;
  ret.dof_sample_count          = settings.dof_sample_count;
  ret.aperture                  = settings.aperture;
  ret.shutter_time              = settings.shutter_time;
  ret.iso                       = settings.iso;
  ret.diffuse_gi_probe_spacing  = settings.diffuse_gi_probe_spacing;
  
  f32  extinction_scale         = CLAMP(settings.extinction_scale, 0.0f, 1.0f);
  f32  scattering_scale         = CLAMP(settings.scattering_scale, 0.0f, 1.0f);
  Vec3 extinction_coeffs        = (Vec3(1.0f, 1.0f, 1.0f) - settings.extinction_tint) * extinction_scale;
  Vec3 scattering_coeffs        = settings.scattering_tint * scattering_scale;
  // Energy conservation, scattering coeffs cannot be greater than the total extinction
       scattering_coeffs        = Vec3(MIN(extinction_coeffs.x, scattering_coeffs.x), MIN(extinction_coeffs.y, scattering_coeffs.y), MIN(extinction_coeffs.z, scattering_coeffs.z));
  ret.water_level               = settings.water_level;
  ret.scattering_coeffs         = scattering_coeffs;
  ret.extinction_coeffs         = extinction_coeffs;
  ret.fog_density               = settings.fog_density;
  ret.scattering_anisotropy     = settings.scattering_anisotropy;
  ret.scattering_step_count     = settings.scattering_step_count;

  ret.caustic_animation_speed                = settings.caustic_animation_speed;
  ret.caustic_size                           = settings.caustic_size;
  ret.caustic_chromatic_aberration_intensity = settings.caustic_chromatic_aberration_intensity;
  ret.caustic_voronoi_smoothness             = settings.caustic_voronoi_smoothness;
  ret.caustic_voronoi_falloff                = settings.caustic_voronoi_falloff;
  ret.caustic_focal_depth                    = settings.caustic_focal_depth;
  ret.caustic_focal_falloff                  = settings.caustic_focal_falloff;

  ret.disable_taa               = settings.disable_taa;
  ret.disable_diffuse_gi        = settings.disable_diffuse_gi;
  ret.disable_hdr               = settings.disable_hdr;
  ret.disable_dof               = settings.disable_dof;

  ret.debug_gi_probes           = settings.debug_gi_probes;
  ret.debug_gi_sample_probes    = settings.debug_gi_sample_probes;
  ret.enabled_debug_draw        = settings.enabled_debug_draw;
  ret.freeze_gi_probe_rotation  = settings.freeze_probe_rotation;
  ret.mouse_pos                 = settings.mouse_pos;
  ret.diffuse_gi_ray_budget     = settings.diffuse_gi_ray_budget;
  ret.disable_frustum_culling   = settings.disable_frustum_culling;
  ret.disable_occlusion_culling = settings.disable_occlusion_culling;
  ret.freeze_occlusion_culling  = settings.freeze_occlusion_culling;
  return ret;
}

struct EnginePSOLibrary
{
  ComputePSO  compute_psos[kEngineShaderCount];
  GraphicsPSO back_buffer_blit;
  GraphicsPSO debug_draw_line_pso;
  GraphicsPSO debug_draw_sdf_pso;
  GraphicsPSO gbuffer_static;
  GraphicsPSO tonemapping;
};

struct Renderer
{
  LinearAllocator graph_allocator;

  DescriptorLinearAllocator imgui_descriptor_heap;

  Camera camera;

  RenderSettings settings;

  DirectionalLight directional_light;

  EnginePSOLibrary pso_library;
};

enum RenderLayer : u32
{
  kRenderLayerInit,

  kRenderLayerRtDiffuseGi,
  kRenderLayerGBuffer,

  kRenderLayerLighting,

  kRenderLayerDepthOfField,

  kRenderLayerTemporalAA,

  kRenderLayerPost,

  kRenderLayerDebug,
  kRenderLayerDebugDraw,

  kRenderLayerUI,

  kRenderLayerSubmit,

  kRenderLayerCount,
};

static constexpr const char* kRenderLayerNames[kRenderLayerCount] =
{
  "Init",
  "RtDiffuseGi",
  "GBuffer",
  "Lighting",
  "Depth Of Field",
  "Temporal AA",
  "Post",
  "Debug",
  "DebugDraw",
  "UI",
  "Submit",
};
static_assert(ARRAY_LENGTH(kRenderLayerNames) == kRenderLayerCount, "Mismatched render layer names! Double check you added it correctly here (in the right order)");

enum RenderHandlerId : u32
{
  kRenderHandlerFrameInit,
  kRenderHandlerSceneUpload,
  kRenderHandlerBuildTlas,
  kRenderHandlerRtDiffuseGiInit,

  kRenderHandlerGBufferGenerateMultiDrawArgs,
  kRenderHandlerGBufferOpaque,
  kRenderHandlerGenerateHZB,
  kRenderHandlerRtDiffuseGiTraceRays,
  kRenderHandlerRtDiffuseGiProbeBlend,

  kRenderHandlerLighting,

  kRenderHandlerDoFGenerateCoC,
  kRenderHandlerDoFGenerateCoCTiles,
  kRenderHandlerDoFDilateCoCTiles,
  kRenderHandlerDoFBokehBlur,
  kRenderHandlerDoFComposite,

  kRenderHandlerTemporalAA,
  kRenderHandlerDownsampleAA,

  kRenderHandlerTonemapping,

  kRenderHandlerDebugUi,

  kRenderHandlerDebugBuffers,
  kRenderHandlerDebugBufferBlit,
  kRenderHandlerIndirectDebugDraw,

  kRenderHandlerBackBufferBlit,

  kRenderHandlerUploadBlueNoiseTexture,

  kRenderHandlerCount
};

static const char* kRenderHandlerNames[] =
{
  "FrameInit",
  "SceneUpload",
  "BuildTLAS",
  "RtDiffuseGiInit",
  "GBufferGenerateMultiDrawArgs",
  "GBufferOpaque",
  "GenerateHZB",
  "RtDiffuseGiTraceRays",
  "RtDiffuseGiProbeBlend",
  "Lighting",
  "DoFGenerateCoC",
  "DoFGenerateCoCTiles",
  "DoFDilateCoCTiles",
  "DoFBokehBlur",
  "DoFComposite",
  "TemporalAA",
  "DownsampleAA",
  "Tonemapping",
  "DebugUi",
  "DebugBuffers",
  "DebugBufferBlit",
  "DebugDrawIndirect",
  "BackBufferBlit",

  "UploadBlueNoiseTexture",
};
static_assert(ARRAY_LENGTH(kRenderHandlerNames) == kRenderHandlerCount, "Mismatched render handler names! Double check you added it correctly here (in the right order)");


struct RenderEntry
{
  u32             sort_key = 0;
  RenderHandlerId handler  = kRenderHandlerFrameInit;
  const void*     data     = nullptr;
};

struct RenderBatch
{
  RenderLayer  layer       = kRenderLayerInit;
  u32          entry_count = 0;
  RenderEntry* entries     = nullptr;
};

struct ViewCtx
{
  Mat4    proj;
  Mat4    view;
  Mat4    view_proj;
  Mat4    inverse_view_proj;

  u32     width;
  u32     height;

  Vec2    taa_jitter;

  Camera  camera;
  DirectionalLight directional_light;
  Frustum frustum;

  RenderBatch* render_batches     = nullptr;
  u32          render_batch_count = 0;
};

void submit_render_entry  (ViewCtx* view_ctx, RenderLayer layer, RenderHandlerId handler, u32 sort_key, const void* data);
void submit_render_entries(ViewCtx* view_ctx, RenderLayer layer, RenderEntry* entries, u32 count);


void init_renderer(
  const GpuDevice* device,
  const SwapChain* swap_chain,
  const Window*    window
);
void renderer_on_resize(const SwapChain* swap_chain);
void destroy_renderer();



typedef void (RenderHandler)(const RenderEntry* entries, u32 entry_count);

struct RenderHandlerState
{
  ViewCtx        main_view;
  ViewCtx        prev_main_view;
  RenderSettings settings;
  CmdList        cmd_list;

  u32            frame_id;
  // TODO(bshihabi): Don't do this shit here
  u32            model_draw_count;

  RenderBuffers  buffers = {0};
};

extern RenderHandlerState g_RenderHandlerState;

extern Renderer g_Renderer;

ViewCtx* submit_scene(const SwapChain* swap_chain, GpuTexture* back_buffer);
void     render_view_ctx(ViewCtx* view_ctx);

struct UnifiedGeometryBuffer
{
  SpinLock  lock;
  // TODO(Brandon): In the future, we don't really want to linear allocate these buffers.
  // We want uber buffers, but we want to be able to allocate and free vertices as we need.
  GpuBuffer vertex_buffer;
  GpuBuffer index_buffer;
  u64       vertex_buffer_pos = 0;
  u64       index_buffer_pos  = 0;

  GpuLinearAllocator blas_allocator;
};


extern UnifiedGeometryBuffer g_UnifiedGeometryBuffer;

void init_unified_geometry_buffer(const GpuDevice* device);
void destroy_unified_geometry_buffer();

THREAD_SAFE u64       alloc_uber_vertex(u64 size);
THREAD_SAFE u64       alloc_uber_index(u64 size);
THREAD_SAFE GpuRtBlas alloc_uber_blas(u32 vertex_start, u32 vertex_count, u32 index_start, u32 index_count, const char* name);



/////////// HELPER GPU FUNCTIONS /////////////
inline void
gpu_bind_compute_pso(CmdList* cmd, EngineShaderIndex index)
{
  gpu_bind_compute_pso(cmd, g_Renderer.pso_library.compute_psos[index]);
}

template <typename T>
inline void
gpu_bind_srt(CmdList* cmd, const T& srt)
{
  gpu_bind_root_constants(cmd, 0, (const u32*)&srt, UCEIL_DIV(sizeof(srt), sizeof(u32)));
}

void gpu_clear_render_target(CmdList* cmd, RenderTarget* rtv, const Vec4& clear_color);
void gpu_clear_depth_target (CmdList* cmd, DepthTarget* target, DepthStencilClearFlags flags, f32 depth, u8 stencil);
void gpu_bind_render_targets(CmdList* cmd, RenderTarget** rtvs, u32 rtv_count, DepthTarget* dsv = nullptr);
inline void gpu_bind_render_target(CmdList* cmd, RenderTarget* rtv, DepthTarget* dsv = nullptr)
{
  gpu_bind_render_targets(cmd, &rtv, 1, dsv);
}

void gpu_clear_buffer_u32(CmdList* cmd, RWStructuredBufferPtr<u32> dst, u32 count, u32 offset, u32 value);

FenceValue gpu_flush_cmds();
struct GpuStagingAllocation
{
  u8* cpu_dst    = nullptr;
  u64 gpu_offset = 0;
};
GpuStagingAllocation gpu_alloc_staging_bytes(CmdList* cmd, u32 size, u32 alignment = 1);
void gpu_copy_staging_bytes(CmdList* cmd, const GpuBuffer& dst, u64 dst_offset, GpuStagingAllocation alloc, u32 size);

template <typename T>
struct GpuInitGrvHelper;

template <typename T>
struct GpuInitGrvHelper<ConstantBufferPtr<T>>
{
  static void init(u32 idx, const TemporalResource<GpuBuffer>& buffer)
  {
    for (u32 iframe = 0; iframe < kFramesInFlight; iframe++)
    {
      GpuDescriptor grv = alloc_table_descriptor(g_DescriptorCbvSrvUavPool, kGrvTemporalCount * iframe + idx);

      GpuBufferCbvDesc desc = {0};
      desc.buffer_offset    = 0;
      desc.size             = sizeof(T);
      init_buffer_cbv(&grv, &buffer.m_Resource[iframe], desc);
    }
  }
};

template <typename T>
struct GpuInitGrvHelper<StructuredBufferPtr<T>>
{
  static void init(u32 idx, const GpuBuffer& buffer)
  {
    GpuDescriptor grv = alloc_table_descriptor(g_DescriptorCbvSrvUavPool, kGrvTemporalCount * kBackBufferCount + idx);

    GpuBufferSrvDesc desc = {0};
    desc.first_element    = 0;
    desc.num_elements     = buffer.desc.size / sizeof(T);
    desc.stride           = sizeof(T);
    desc.format           = kGpuFormatUnknown;
    desc.is_raw           = false;
    init_buffer_srv(&grv, &buffer, desc);
  }
};

template <typename T>
struct GpuInitGrvHelper<RWStructuredBufferPtr<T>>
{
  static void init(u32 idx, const GpuBuffer& buffer)
  {
    GpuDescriptor grv = alloc_table_descriptor(g_DescriptorCbvSrvUavPool, kGrvTemporalCount * kBackBufferCount + idx);

    GpuBufferUavDesc desc = {0};
    desc.first_element    = 0;
    desc.num_elements     = buffer.desc.size / sizeof(T);
    desc.stride           = sizeof(T);
    desc.format           = kGpuFormatUnknown;
    desc.is_raw           = false;
    desc.counter_offset   = 0;
    init_buffer_uav(&grv, &buffer, desc);
  }
};

template <>
struct GpuInitGrvHelper<RaytracingAccelerationStructurePtr>
{
  static void init(u32 idx, const GpuRtTlas& tlas)
  {
    GpuDescriptor grv = alloc_table_descriptor(g_DescriptorCbvSrvUavPool, kGrvTemporalCount * kBackBufferCount + idx);
    init_bvh_srv(&grv, &tlas);
  }
};

template <typename T>
struct GpuInitGrvHelper<Texture2DPtr<T>>
{
  static void init(u32 idx, const GpuTexture& texture)
  {
    GpuDescriptor grv = alloc_table_descriptor(g_DescriptorCbvSrvUavPool, kGrvTemporalCount * kBackBufferCount + idx);
    GpuTextureSrvDesc desc;
    desc.mip_levels        = texture.desc.mip_levels;
    desc.most_detailed_mip = 0;
    desc.array_size        = texture.desc.array_size;
    desc.format            = gpu_format_from_type<T>();
    init_texture_srv(&grv, &texture, desc);
  }
};

template <typename T>
struct GpuInitGrvHelper<Texture2DArrayPtr<T>>
{
  static void init(u32 idx, const GpuTexture& texture)
  {
    GpuDescriptor grv = alloc_table_descriptor(g_DescriptorCbvSrvUavPool, kGrvTemporalCount * kBackBufferCount + idx);
    GpuTextureSrvDesc desc;
    desc.mip_levels        = texture.desc.mip_levels;
    desc.most_detailed_mip = 0;
    desc.array_size        = texture.desc.array_size;
    desc.format            = gpu_format_from_type<T>();
    init_texture_srv(&grv, &texture, desc);
  }
};

template <typename T>
inline void
gpu_init_grv(u32 idx, const GpuBuffer& buffer)
{
  GpuInitGrvHelper<T>::init(idx, buffer);
}

template <typename T>
inline void
gpu_init_grv(u32 idx, const GpuTexture& texture)
{
  GpuInitGrvHelper<T>::init(idx, texture);
}

template <typename T>
inline void
gpu_init_grv(u32 idx, const TemporalResource<GpuBuffer>& buffer)
{
  GpuInitGrvHelper<T>::init(idx, buffer);
}

template <typename T>
inline void
gpu_init_grv(u32 idx, const GpuRtTlas& tlas)
{
  GpuInitGrvHelper<T>::init(idx, tlas);
}



