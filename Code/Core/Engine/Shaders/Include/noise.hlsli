#ifndef __NOISE__
#define __NOISE__

uint2
pcg2d(uint2 v)
{
  v = v * 1664525u + 1013904223u;   

  v.x += v.y * 1664525u;
  v.y += v.x * 1664525u;

  v ^= v>>16u;
    
  v.x += v.y * 1664525u;
  v.y += v.x * 1664525u;
    
  v ^= v>>16u;

  return v;
}

uint3
pcg3d(uint3 v)
{
  v = v * 1664525u + 1013904223u;

  v.x += v.y * v.z;
  v.y += v.z * v.x;
  v.z += v.x * v.y;

  v ^= v >> 16u;

  v.x += v.y * v.z;
  v.y += v.z * v.x;
  v.z += v.x * v.y;

  return v;
}

float2
pcg2d_unorm(uint2 v)
{
  uint2 u = pcg2d(v);
  return float2(u >> 8u) * (1.0f / 16777216.0);
}

float3
pcg3d_unorm(float3 p)
{
  uint3 u = pcg3d(asuint(p));
  return float3(u) * (1.0 / 4294967296.0);
}

float
voronoi_noise_smooth_3d(float3 pos, float smoothness)
{
  float3 tile     = floor(pos);
  float3 frac_pos = frac (pos);

  float  min_dist = 8.0f;
  [unroll]
  for (int z = -1; z <= 1; z++)
  [unroll]
  for (int y = -2; y <= 2; y++)
  [unroll]
  for (int x = -2; x <= 2; x++)
  {
    float3 tile_offset   = float3(x, y, z);
    float3 frac_offset   = pcg3d_unorm(tile + tile_offset);
      
    float  dist          = length(tile_offset - frac_pos + frac_offset);

    float  s             = smoothstep(-1.0f, 1.0f, (min_dist - dist) / smoothness);
           min_dist      = lerp(min_dist, dist, s) - s * (1.0f - s) * smoothness / (1.0f + 3.0f * smoothness);
  }

  return min_dist;
}


#endif