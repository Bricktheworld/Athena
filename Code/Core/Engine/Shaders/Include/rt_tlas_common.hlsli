#pragma once

struct RtBuildTlasSrt
{
  u32 rt_instance_count;
  RWStructuredBufferPtr<D3D12RaytracingInstanceDesc> tlas_instance_descs;
};
