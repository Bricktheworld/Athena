#include "../interlop.hlsli"
#include "../root_signature.hlsli"

#include "../Include/debug_common.hlsli"

ConstantBuffer<DebugNormalSrt> g_DebugNormalSrt : register(b0);

[numthreads(8, 8, 1)]
void CS_DebugNormals(uint2 global_thread_id : SV_DispatchThreadID)
{
  Texture2D<float4>   gbuffer_normal_roughness = DEREF(g_DebugNormalSrt.gbuffer_normal_roughness);
  RWTexture2D<float4> dst                      = DEREF(g_DebugNormalSrt.dst);

  uint2 dimensions;
  dst.GetDimensions(dimensions.x, dimensions.y);


  if (all(global_thread_id >= dimensions))
  {
    return;
  }

  float3 normal = gbuffer_normal_roughness[global_thread_id].xyz;

  float3 debug_normal = normal * 0.5f + 0.5f;

  dst[global_thread_id] = float4(debug_normal, 1.0f);
}

ConstantBuffer<DebugDepthSrt> g_DebugDepthSrt : register(b0);
[numthreads(8, 8, 1)]
void CS_DebugDepth(uint2 global_thread_id : SV_DispatchThreadID)
{
  Texture2D<float>    gbuffer_depth = DEREF(g_DebugDepthSrt.gbuffer_depth);
  RWTexture2D<float4> dst           = DEREF(g_DebugDepthSrt.dst);

  uint2 dimensions;
  dst.GetDimensions(dimensions.x, dimensions.y);

  if (all(global_thread_id >= dimensions))
  {
    return;
  }

  float depth = gbuffer_depth[global_thread_id];

  float linear_depth = kZNear / depth;
  linear_depth /= 200.0f;

  float tonemapped_depth = pow(linear_depth, 1.0f / 2.2f);

  dst[global_thread_id] = float4(tonemapped_depth, 0.0f, 0.0f, 1.0f);
}

ConstantBuffer<DebugGiVarianceSrt> g_DebugGiVarianceSrt : register(b0);
[numthreads(8, 8, 1)]
void CS_DebugGiVariance(uint2 global_thread_id : SV_DispatchThreadID)
{
  Texture2D<float>                 gbuffer_depth            = DEREF(g_DebugGiVarianceSrt.gbuffer_depth);
  Texture2D<float4>                gbuffer_normal_roughness = DEREF(g_DebugGiVarianceSrt.gbuffer_normal_roughness);
  Texture2D<float4>                lighting                 = DEREF(g_DebugGiVarianceSrt.lighting);

  StructuredBuffer<DiffuseGiProbe> diffuse_gi_probes        = DEREF(g_DebugGiVarianceSrt.diffuse_gi_probes);
  Texture2DArray<u32>              diffuse_gi_page_table    = DEREF(g_DebugGiVarianceSrt.diffuse_gi_page_table);
  RWTexture2D<float4>              dst                      = DEREF(g_DebugGiVarianceSrt.dst);

  float2 screen_size;
  gbuffer_depth.GetDimensions(screen_size.x, screen_size.y);

  if (all(global_thread_id >= screen_size))
  {
    return;
  }

  float  depth    = gbuffer_depth[global_thread_id];
  float3 ws_pos   = screen_to_world(float3(float2(global_thread_id) + 0.5f, depth), screen_size).xyz;
  float3 normal   = gbuffer_normal_roughness[global_thread_id].xyz;

  float  variance = get_indirect_variance(ws_pos, normal, diffuse_gi_page_table, diffuse_gi_probes);

  dst[global_thread_id] = float4(lerp(float3(1.0f, 1.0f, 1.0f), float3(1.0f, 0.0f, 0.0f), variance), 1.0f);

}

ConstantBuffer<DebugCoCSrt> g_DebugCoCSrt : register(b0);
[numthreads(8, 8, 1)]
void CS_DebugCoC(uint2 global_thread_id : SV_DispatchThreadID)
{
  Texture2D<float4>   coc_buffer = DEREF(g_DebugCoCSrt.coc_buffer);
  RWTexture2D<float4> dst        = DEREF(g_DebugCoCSrt.dst);

  uint2 dimensions;
  dst.GetDimensions(dimensions.x, dimensions.y);

  if (all(global_thread_id >= dimensions))
  {
    return;
  }

  float2 uv    = float2(global_thread_id + 0.5f) / float2(dimensions);

  float  coc   = coc_buffer.Sample(g_PointSamplerWrap, uv).w;

  float3 linear_coc     = coc < 0.0f ? float3(abs(coc), 0.0f, 0.0f) : float3(0.0f, coc, 0.0f);
  float3 tonemapped_coc = pow(linear_coc, 1.0f / 2.2f);

  dst[global_thread_id] = float4(tonemapped_coc, 1.0f);
}

ConstantBuffer<DebugColorPointOpaqueSrt> g_DebugColorPointOpaqueSrt: register(b0);
[numthreads(8, 8, 1)]
void CS_DebugColorPointOpaque(uint2 global_thread_id : SV_DispatchThreadID)
{
  Texture2D<float4>   src = DEREF(g_DebugColorPointOpaqueSrt.src);
  RWTexture2D<float4> dst = DEREF(g_DebugColorPointOpaqueSrt.dst);

  uint2 dimensions;
  dst.GetDimensions(dimensions.x, dimensions.y);

  if (all(global_thread_id >= dimensions))
  {
    return;
  }

  float2 uv               = float2(global_thread_id + 0.5f) / float2(dimensions);
  float3 linear_color     = src.Sample(g_PointSamplerWrap, uv).rgb;
  float3 tonemapped_color = pow(linear_color, 1.0f / 2.2f);

  dst[global_thread_id] = float4(tonemapped_color, 1.0f);
}


ConstantBuffer<DebugCoCTilesSrt> g_DebugCoCTilesSrt : register(b0);
[numthreads(8, 8, 1)]
void CS_DebugCoCTiles(uint2 global_thread_id : SV_DispatchThreadID)
{
  Texture2D<float2>   coc_tiles = DEREF(g_DebugCoCTilesSrt.coc_tiles);
  RWTexture2D<float4> dst       = DEREF(g_DebugCoCTilesSrt.dst);

  uint2 dimensions;
  dst.GetDimensions(dimensions.x, dimensions.y);

  if (all(global_thread_id >= dimensions))
  {
    return;
  }

  float2 uv             = float2(global_thread_id + 0.5f) / float2(dimensions);
  float2 tile           = coc_tiles.Sample(g_PointSamplerWrap, uv).xy;
  float  coc            = g_DebugCoCTilesSrt.is_show_min ? tile.x : tile.y;
  float3 linear_coc     = coc < 0.0f ? float3(abs(coc), 0.0f, 0.0f) : float3(0.0f, coc, 0.0f);
  float3 tonemapped_coc = pow(linear_coc, 1.0f / 2.2f);

  dst[global_thread_id] = float4(tonemapped_coc, 1.0f);
}

ConstantBuffer<DebugDoFAlphaSrt> g_DebugDoFAlphaSrt : register(b0);
[numthreads(8, 8, 1)]
void CS_DebugDoFAlpha(uint2 global_thread_id : SV_DispatchThreadID)
{
  Texture2D<float4>   blur_buffer = DEREF(g_DebugDoFAlphaSrt.blur_buffer);
  RWTexture2D<float4> dst         = DEREF(g_DebugDoFAlphaSrt.dst);

  uint2 dimensions;
  dst.GetDimensions(dimensions.x, dimensions.y);

  if (all(global_thread_id >= dimensions))
  {
    return;
  }

  float2 uv    = float2(global_thread_id + 0.5f) / float2(dimensions);

  float  alpha = blur_buffer.Sample(g_PointSamplerWrap, uv).a;


  float3 linear_alpha     = alpha;
  float3 tonemapped_alpha = pow(linear_alpha, 1.0f / 2.2f);

  dst[global_thread_id] = float4(tonemapped_alpha, 1.0f);
}
