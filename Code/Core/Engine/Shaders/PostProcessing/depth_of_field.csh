#include "../root_signature.hlsli"
#include "../interlop.hlsli"
#include "../Include/math.hlsli"
#include "../Include/depth_of_field_common.hlsli"

static const int kKernelRadius = 8;

static const int kDilateSize = 3;

// In units of percentage of height of screen
// This is mostly for performance
// (so for example for a maximum gather of 32 pixels radius, kMaxCoC = 32 / 1080p)
static const float kMaxCoC = 20.0f / 1080.0f;

ConstantBuffer<DoFCocSrt> g_CoCSrt : register(b0);

float gauss(float d, float sigma)
{
  return exp(-1.0f * rcp((sigma * sigma) * (d * d)));
}

groupshared float4 g_CoCFullRes[8][8];
[RootSignature(BINDLESS_ROOT_SIGNATURE)]
[numthreads(8, 8, 1)]
void CS_DoFCoc( 
  uint2 wave_id          : SV_GroupID,
  uint2 local_thread_id  : SV_GroupThreadID,
  uint2 global_thread_id : SV_DispatchThreadID
) {
  // Full resolution
  Texture2D<float4>  hdr_buffer   = DEREF(g_CoCSrt.hdr_buffer);
  Texture2D<float>   depth_buffer = DEREF(g_CoCSrt.depth_buffer);

  // Half resolution
  RWTexture2D<float4> coc_depth_half = DEREF(g_CoCSrt.color_coc_half);


  float z_near            = g_CoCSrt.z_near;
  float aperture_diameter = g_RenderSettings.focal_length / g_RenderSettings.aperture;
  float focal_dist        = g_RenderSettings.focal_dist;
  float focal_length      = g_RenderSettings.focal_length;
  float sensor_height     = g_RenderSettings.sensor_height;
  float depth             = depth_buffer[global_thread_id];
  float z                 = z_near / depth;
  // CoC is stored relative to the dimensions of the buffer. 
  // So if you want in pixel dimensions multiply by the height of the resolution you're sampling at.
  float max_coc           = min(((aperture_diameter * focal_length) / (focal_dist - focal_length)) / sensor_height, kMaxCoC / sensor_height);

  float3 color           = hdr_buffer[global_thread_id].rgb;

  // CoC in meters
  float coc  = (1.0f - focal_dist / z) * max_coc;

  // -------------------------------------
  //  Store the CoC from full res to LDS
  // -------------------------------------
  g_CoCFullRes[local_thread_id.y][local_thread_id.x] = float4(color, coc);
  if (any(local_thread_id >= 4))
  {
    return;
  }

  // --------------------------------------
  //  Output everything at half resolution
  // --------------------------------------
  uint2 dst        = local_thread_id + wave_id * (8 >> 1);
  uint2 lds_src    = local_thread_id * 2;

  GroupMemoryBarrierWithGroupSync();
  // Average the output CoC
  float output_coc = g_CoCFullRes[lds_src.y + 0][lds_src.x + 0].w * 0.25f +
                     g_CoCFullRes[lds_src.y + 0][lds_src.x + 1].w * 0.25f +
                     g_CoCFullRes[lds_src.y + 1][lds_src.x + 0].w * 0.25f +
                     g_CoCFullRes[lds_src.y + 1][lds_src.x + 1].w * 0.25f;

  // Bilateral downsample the color based on the CoC
  float3 output_color = 0.0f;
  float  accum        = 0.0f;
  for (int x = 0; x <= 1; x++)
  {
    for (int y = 0; y <= 1; y++)
    {
      static const float kDist          = length(float2(0.5f, 0.5f));
      static const float kSigmaSpatial  = 0.5f;
      static const float kSigmaCoC      = 10.0f;
      static const float kSpatialWeight = gauss(kDist, kSigmaSpatial);
      float4 sample                     = g_CoCFullRes[lds_src.y + y][lds_src.x + x];

      float  coc_weight                 = gauss(saturate(1.0f - abs(output_coc - sample.w)), kSigmaCoC);
      float  weight                     = kSpatialWeight * coc_weight;
      output_color += sample.rgb * weight;
      accum        += weight;
    }
  }
  output_color /= accum;

  coc_depth_half[dst] = float4(output_color, output_coc);
}

ConstantBuffer<DoFGenerateTilesSrt> g_DoFGenerateTilesSrt : register(b0);

[RootSignature(BINDLESS_ROOT_SIGNATURE)]
[numthreads(8, 8, 1)]
void CS_DoFGenerateTiles(
  uint2 wave_id          : SV_GroupID,
  uint2 local_thread_id  : SV_GroupThreadID,
  uint2 global_thread_id : SV_DispatchThreadID
) {
  // Half resolution
  Texture2D<float4>   color_coc_half = DEREF(g_DoFGenerateTilesSrt.color_coc_half);

  // Sixteenth resolution
  RWTexture2D<float2> coc_tiles      = DEREF(g_DoFGenerateTilesSrt.coc_tiles);

  uint2 dst = global_thread_id / 8;

  float coc = color_coc_half[global_thread_id].w;

  float min_coc = WaveActiveMin(coc);
  float max_coc = WaveActiveMax(coc);

  if (all(local_thread_id == 0))
  {
    coc_tiles[dst] = float2(min_coc, max_coc);
  }
}

// 81 samples (4 rings)
static const float2 kOctaweb[81] =
{
  float2( 0.00000000,  0.00000000),
  float2( 0.92387953,  0.38268343),
  float2( 0.38268343,  0.92387953),
  float2(-0.38268343,  0.92387953),
  float2(-0.92387953,  0.38268343),
  float2(-0.92387953, -0.38268343),
  float2(-0.38268343, -0.92387953),
  float2( 0.38268343, -0.92387953),
  float2( 0.92387953, -0.38268343),
  float2( 1.96157056,  0.39018064),
  float2( 1.66293922,  1.11114047),
  float2( 1.11114047,  1.66293922),
  float2( 0.39018064,  1.96157056),
  float2(-0.39018064,  1.96157056),
  float2(-1.11114047,  1.66293922),
  float2(-1.66293922,  1.11114047),
  float2(-1.96157056,  0.39018064),
  float2(-1.96157056, -0.39018064),
  float2(-1.66293922, -1.11114047),
  float2(-1.11114047, -1.66293922),
  float2(-0.39018064, -1.96157056),
  float2( 0.39018064, -1.96157056),
  float2( 1.11114047, -1.66293922),
  float2( 1.66293922, -1.11114047),
  float2( 1.96157056, -0.39018064),
  float2( 2.97433458,  0.39157858),
  float2( 2.77163860,  1.14805030),
  float2( 2.38006002,  1.82628429),
  float2( 1.82628429,  2.38006002),
  float2( 1.14805030,  2.77163860),
  float2( 0.39157858,  2.97433458),
  float2(-0.39157858,  2.97433458),
  float2(-1.14805030,  2.77163860),
  float2(-1.82628429,  2.38006002),
  float2(-2.38006002,  1.82628429),
  float2(-2.77163860,  1.14805030),
  float2(-2.97433458,  0.39157858),
  float2(-2.97433458, -0.39157858),
  float2(-2.77163860, -1.14805030),
  float2(-2.38006002, -1.82628429),
  float2(-1.82628429, -2.38006002),
  float2(-1.14805030, -2.77163860),
  float2(-0.39157858, -2.97433458),
  float2( 0.39157858, -2.97433458),
  float2( 1.14805030, -2.77163860),
  float2( 1.82628429, -2.38006002),
  float2( 2.38006002, -1.82628429),
  float2( 2.77163860, -1.14805030),
  float2( 2.97433458, -0.39157858),
  float2( 3.98073891,  0.39206856),
  float2( 3.82776134,  1.16113871),
  float2( 3.52768506,  1.88558695),
  float2( 3.09204181,  2.53757314),
  float2( 2.53757314,  3.09204181),
  float2( 1.88558695,  3.52768506),
  float2( 1.16113871,  3.82776134),
  float2( 0.39206856,  3.98073891),
  float2(-0.39206856,  3.98073891),
  float2(-1.16113871,  3.82776134),
  float2(-1.88558695,  3.52768506),
  float2(-2.53757314,  3.09204181),
  float2(-3.09204181,  2.53757314),
  float2(-3.52768506,  1.88558695),
  float2(-3.82776134,  1.16113871),
  float2(-3.98073891,  0.39206856),
  float2(-3.98073891, -0.39206856),
  float2(-3.82776134, -1.16113871),
  float2(-3.52768506, -1.88558695),
  float2(-3.09204181, -2.53757314),
  float2(-2.53757314, -3.09204181),
  float2(-1.88558695, -3.52768506),
  float2(-1.16113871, -3.82776134),
  float2(-0.39206856, -3.98073891),
  float2( 0.39206856, -3.98073891),
  float2( 1.16113871, -3.82776134),
  float2( 1.88558695, -3.52768506),
  float2( 2.53757314, -3.09204181),
  float2( 3.09204181, -2.53757314),
  float2( 3.52768506, -1.88558695),
  float2( 3.82776134, -1.16113871),
  float2( 3.98073891, -0.39206856),
};

// You could always just skip the center sample as well
static int kOctawebRingIdxToSampleCount[4] =
{
  9,  // 1 ring
  16, // 2 ring
  24, // 3 ring
  32  // 4 ring
};

// You could always just skip the center sample as well
static int kOctawebRingsToSamples[4] =
{
  kOctawebRingIdxToSampleCount[0],                                                                                                      // 1 ring  =  9 samples
  kOctawebRingIdxToSampleCount[0] + kOctawebRingIdxToSampleCount[1],                                                                    // 2 rings = 25 samples
  kOctawebRingIdxToSampleCount[0] + kOctawebRingIdxToSampleCount[1] + kOctawebRingIdxToSampleCount[2],                                  // 3 rings = 49 samples
  kOctawebRingIdxToSampleCount[0] + kOctawebRingIdxToSampleCount[1] + kOctawebRingIdxToSampleCount[2] + kOctawebRingIdxToSampleCount[3] // 4 rings = 81 samples
};

static const uint kOctawebMaxRingCount = 4;

ConstantBuffer<DoFDilateTilesSrt> g_DoFDilateTilesSrt : register(b0);

[RootSignature(BINDLESS_ROOT_SIGNATURE)]
[numthreads(8, 8, 1)]
void CS_DoFDilateTiles(
  uint2 wave_id          : SV_GroupID,
  uint2 local_thread_id  : SV_GroupThreadID,
  uint2 global_thread_id : SV_DispatchThreadID
) {
  // Sixteenth resolution
  Texture2D<float2>   coc_tiles         = DEREF(g_DoFDilateTilesSrt.coc_tiles);
  RWTexture2D<float2> coc_tiles_dilated = DEREF(g_DoFDilateTilesSrt.coc_tiles_dilated);

  // float coc_min = coc_tiles[global_thread_id].x;
  // float coc_max = coc_tiles[global_thread_id].y;

  int2 tile_dimensions;
  coc_tiles.GetDimensions(tile_dimensions.x, tile_dimensions.y);

  // TODO(bshihabi): We should probably switch this to scatter-as-gather approach but it's okay for now to do the
  // Jiminez/Souza approach since it's cheaper.
  float coc_min = kMaxCoC;
  float coc_max = -kMaxCoC;
  [unroll]
  for (int y = -2; y <= 2; y++)
  {
    [unroll]
    for (int x = -2; x <= 2; x++)
    {
      uint2 sample_location = (uint2)clamp(int2(global_thread_id) + int2(x, y), int2(0, 0), tile_dimensions);
      coc_min = min(coc_min, coc_tiles[sample_location].x);
      coc_max = max(coc_max, coc_tiles[sample_location].y);
    }
  }

  coc_tiles_dilated[global_thread_id] = float2(coc_min, coc_max);
}

float coc_to_alpha(float coc)
{
  return saturate(min(rcp(kPI * coc * coc), rcp(kPI * 0.25f * 0.25f)));
}

float depth_cmp(float depth, float tile_closest_depth)
{
  static const float kDoFForegroundRange = 0.1f;
  float d = (tile_closest_depth - depth) / kDoFForegroundRange;
  return smoothstep(0.0, 1.0, d);
}


ConstantBuffer<DoFBokehBlurSrt> g_BokehBlurSrt : register(b0);

[RootSignature(BINDLESS_ROOT_SIGNATURE)]
[numthreads(8, 8, 1)]
void CS_DoFBokehBlur(uint2 global_thread_id : SV_DispatchThreadID)
{
  // Sixteenth res
  Texture2D<float2>   coc_tiles          = DEREF(g_BokehBlurSrt.coc_tiles);

  // Half res
  Texture2D<float4>   color_coc_half     = DEREF(g_BokehBlurSrt.color_coc_half);
  RWTexture2D<float4> dst                = DEREF(g_BokehBlurSrt.dst);

  float               z_near             = g_BokehBlurSrt.z_near;
  bool                is_background      = g_BokehBlurSrt.is_background;

  float2              tile_coc           = coc_tiles[global_thread_id / 8];
  float               tile_gather_radius = tile_coc[is_background];
  // The CoC is already normalized to the height so it's technically already "UV" space since 1 represents the entire screen
  float               gather_radius_uv   = min(abs(tile_gather_radius), kMaxCoC);

  // Early out if approximately no blur needed
#if 0
  if (max(abs(tile_coc.x), abs(tile_coc.y)) < 1.0f / 1080.0f )
  {
    dst[global_thread_id] = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return;
  }
#endif

  // Early out of the entire tile if we're processing a background tile and the largest COC is in the foreground
  if (is_background && tile_coc.y <= 0)
  {
    dst[global_thread_id] = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return;
  }
  // Early out of the entire tile if we're processing a foreground tile and the largest COC is in the background
  if (!is_background && tile_coc.x >= 0)
  {
    dst[global_thread_id] = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return;
  }

  float2 half_res;
  dst.GetDimensions(half_res.x, half_res.y);

  float2              center_uv        = float2(global_thread_id.xy) / half_res;

#if 0
  if (any(global_thread_id != g_RenderSettings.mouse_pos * half_res))
  {
    dst[global_thread_id] = float4(0.0f, 0.0f, 0.0f, 1.0f);
    return;
  }
#endif

  struct Bucket
  {
    float3 color;
    float  weight;
    float  avg_coc;
    float  translucency;
  };

  uint   sample_count = max(g_BokehBlurSrt.sample_count, 1);
  // TODO(bshihabi): Scale this for performance
  uint   ring_count   = min(3, kOctawebMaxRingCount);
  Bucket prev         = (Bucket)0;

  float3 color        = 0.0f;
  float  accum        = 0.0f;
  // Loop backwards so that we can start from the outer most ring. This approximates sorting the gathered samples by distance
  // from the camera (larger CoC first)
  for (int iring = ring_count - 1, isample = kOctawebRingsToSamples[iring] - 1; iring >= 0; iring--)
  {
    Bucket curr = (Bucket)0;
    int    ring_sample_count = kOctawebRingIdxToSampleCount[iring];
    for (; isample >= kOctawebRingsToSamples[iring] - ring_sample_count; isample--)
    {
      // Divide by 4 to normalize the results in a 0 to 1 radius
      float2 kernel           = kOctaweb[isample] / 4.0f;
      // Multiply by the gather radius
      float2 offset_uv        = kernel * gather_radius_uv;
      float  bordering_radius = (iring + 1.5f) * gather_radius_uv * rcp(0.5f + kOctawebMaxRingCount);

      // Sample at the correct location
      float4 sample           = color_coc_half.Sample(g_BilinearSamplerClamp, center_uv + offset_uv).rgba;

      // Get the color and CoC of the sample
      float  sample_coc       = sample.a * (is_background ? 1.0f : -1.0f);
      float3 sample_color     = sample.rgb;

      // Avoid double counting samples
      float  belongs_to_prev  = saturate(sample_coc - bordering_radius + 0.5f);
      float  belongs_to_curr  = 1.0f - belongs_to_prev;
      // Skip if it's not covering the center of the kernel
      float  covers_center    = length(offset_uv) <= sample_coc;
      float  sample_opacity   = coc_to_alpha(sample_coc);
      float  sample_weight    = covers_center * sample_opacity; //  * belongs_to_curr;


      curr.translucency += saturate(sample_coc - bordering_radius);
      curr.color        += sample_color * sample_weight;
      curr.avg_coc      += sample_coc   * sample_weight;
      curr.weight       += sample_weight;
    }

    float curr_opacity         = saturate(1.0f - curr.translucency * rcp((float)ring_sample_count));

    // Normalize the sample accumulation
    float prev_coc          = prev.avg_coc * rcp(prev.weight);
    float curr_coc          = curr.avg_coc * rcp(curr.weight);

    float is_not_occluding_coc = saturate(prev_coc - curr_coc);
    float prev_bucket_factor   = prev.weight == 0.0f ? 0.0f : (1.0f - curr_opacity * is_not_occluding_coc);
    prev.color                 = prev.color   * prev_bucket_factor + curr.color;
    prev.weight                = prev.weight  * prev_bucket_factor + curr.weight;
    prev.avg_coc               = prev.avg_coc * prev_bucket_factor + curr.avg_coc;
    prev.translucency          = prev.translucency * prev_bucket_factor + curr.translucency;
  }

  prev.color = prev.weight == 0.0f ? 0.0f : prev.color * rcp(prev.weight);
  float opacity = prev.translucency;

  dst[global_thread_id] = float4(prev.color, prev.weight);
}


ConstantBuffer<DoFCompositeSrt> g_CompositeSrt : register(b0);

[RootSignature(BINDLESS_ROOT_SIGNATURE)]
[numthreads(8, 8, 1)]
void CS_DoFComposite(uint2 global_thread_id : SV_DispatchThreadID)
{
  // Full res
  Texture2D<float4>   full_buffer       = DEREF(g_CompositeSrt.full_buffer);
  RWTexture2D<float4> render_target     = DEREF(g_CompositeSrt.render_target);

  // Half res
  Texture2D<float4>   foreground_buffer = DEREF(g_CompositeSrt.foreground_half);
  Texture2D<float4>   background_buffer = DEREF(g_CompositeSrt.background_half);

  float2 full_res;
  render_target.GetDimensions(full_res.x, full_res.y);

  float2 uv             = (float2(global_thread_id) + 0.5f) / full_res;
  float3 focused        = full_buffer[global_thread_id].rgb;
  float4 foreground     = foreground_buffer.Sample(g_PointSamplerWrap, uv).rgba;
  float4 background     = background_buffer.Sample(g_PointSamplerWrap, uv).rgba;

  float  focused_weight = saturate(1.0f - foreground.a);
  focused              *= focused_weight;


  render_target[global_thread_id] = float4(foreground.rgb + focused, 1.0f); // float4(filtered.rgb, 1.0f); // float4((filtered.rgb + (1.0f - filtered.a) * unblurred), 1.0f);
}
