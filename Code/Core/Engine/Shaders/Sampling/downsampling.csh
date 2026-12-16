#include "../root_signature.hlsli"
#include "../interlop.hlsli"
#include "../Include/downsampling_common.hlsli"

groupshared float4 g_MipLocal[8][8];

ConstantBuffer<DownsampleQtrFloat4SRT> g_DownsampleQtrResFloat4Srt : register(b0); 

[RootSignature(BINDLESS_ROOT_SIGNATURE)]
[numthreads(8, 8, 1)]
void CS_DownsampleQtrResFloat4(
  uint2 wave_id          : SV_GroupID,
  uint2 local_thread_id  : SV_GroupThreadID,
  uint2 global_thread_id : SV_DispatchThreadID
) {
  Texture2D<float4>   src = DEREF(g_DownsampleQtrResFloat4Srt.src);
  RWTexture2D<float4> dst = DEREF(g_DownsampleQtrResFloat4Srt.dst);

  uint2 src_size;
  src.GetDimensions(src_size.x, src_size.y);

  if (any(global_thread_id > src_size))
  {
    return;
  }

  // Load all of the data into LDS
  float2 initial_sample_uv = float2(global_thread_id * 2 + 1) / float2(src_size);
  // g_MipLocal is now half res
  g_MipLocal[local_thread_id.y][local_thread_id.x] = src.Sample(g_BilinearSamplerClamp, initial_sample_uv);

  // Early out threads if possible
  if (any(local_thread_id >= 8U >> 1))
  {
    return;
  }

  uint2 idx = local_thread_id * 2;
  GroupMemoryBarrierWithGroupSync();
  // Bilinearly sample the values
  float4 s0 = g_MipLocal[idx.y + 0][idx.x + 0] * 0.25f;
  float4 s1 = g_MipLocal[idx.y + 0][idx.x + 1] * 0.25f;
  float4 s2 = g_MipLocal[idx.y + 1][idx.x + 0] * 0.25f;
  float4 s3 = g_MipLocal[idx.y + 1][idx.x + 1] * 0.25f;

  float4 m = s0 + s1 + s2 + s3;
  dst[local_thread_id + wave_id * (8U >> 1)] = m;
}
