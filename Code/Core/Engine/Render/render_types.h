#pragma once

#include "Core/Engine/Render/graphics.h"

struct RenderTarget
{
  GpuTexture    texture;
  GpuDescriptor rtv;

  // These have the same format as the texture. 
  // If you want a different format you'll need to alloc your own descriptor
  GpuDescriptor srv;
  GpuDescriptor uav;
};

struct DepthTarget
{
  GpuTexture    texture;
  GpuDescriptor dsv;

  // These have the same format as the texture
  // If you want a different format you'll need to alloc your own descriptor
  GpuDescriptor srv;

  // You can't access depth stencil buffers in unordered access because of
  // hardware limitations (compression of the depth buffer and stuff)
};

template <typename T, size_t BufferedFrameCount = kFramesInFlight>
struct TemporalResource
{
  T m_Resource[BufferedFrameCount];

  // idx: a number from (-BufferedFrameCount, 0] that represents how many frames
  // ago you want to access, for example:
  //   idx =  0 -> Current frame
  //   idx = -1 -> Previous frame
  //   idx = -2 -> Two frames ago
  // etc...
  T* get_temporal(s32 idx)
  {
    ASSERT_MSG_FATAL(idx <= 0, "get_temporal() specified idx %d but expected a number from (%d, 0]. \nThis idx represents how many frames ago you wanted to access. For example: \n  idx = 0 -> Current frame\n  idx = -1 -> Previous frame", idx, -(s32)BufferedFrameCount);
    ASSERT_MSG_FATAL(-idx < BufferedFrameCount, "get_temporal() specified idx %d but expected a number from (%d, 0]. \nThis idx represents how many frames ago you wanted to access. For example: \n  idx = 0 -> Current frame\n  idx = -1 -> Previous frame", idx, -(s32)BufferedFrameCount);

    s32 signed_frame_id = (u32)g_FrameId;
    signed_frame_id    += idx;
    s64 temporal_idx    = modulo(signed_frame_id, kFramesInFlight);
    ASSERT_MSG_FATAL(temporal_idx < BufferedFrameCount, "%lld >= %llu. This is a bug with TemporalResource::get_temporal", temporal_idx, BufferedFrameCount);
    return &m_Resource[temporal_idx];
  }

  // By default, pointer access goes to the current frame which is sensible
  T* operator->()
  {
    return get_temporal(0);
  }
};

template <typename T>
struct Texture2D
{
  GpuTexture    texture;
  GpuDescriptor srv;
  GpuDescriptor uav;

  operator Texture2DPtr<T>() const
  {
    return Texture2DPtr<T>{srv.index};
  }

  operator RWTexture2DPtr<T>() const
  {
    return RWTexture2DPtr<T>{uav.index};
  }
};

template <typename T>
struct Texture2DArray
{
  GpuTexture    texture;
  GpuDescriptor srv;
  GpuDescriptor uav;

  operator Texture2DArrayPtr<T>() const
  {
    return Texture2DArrayPtr<T>{srv.index};
  }

  operator RWTexture2DArrayPtr<T>() const
  {
    return RWTexture2DArrayPtr<T>{uav.index};
  }
};

template <typename T>
struct StructuredBuffer
{
  GpuBuffer     buffer;
  GpuDescriptor srv;
  GpuDescriptor uav;

  operator StructuredBufferPtr<T>() const
  {
    return StructuredBufferPtr<T>{srv.index};
  }

  operator RWStructuredBufferPtr<T>() const
  {
    return RWStructuredBufferPtr<T>{uav.index};
  }
};

template <typename T>
struct AppendStructuredBuffer
{
  GpuBuffer     buffer;
  GpuBuffer     counter;
  GpuDescriptor srv;
  GpuDescriptor uav;
  GpuDescriptor counter_uav;

  operator StructuredBufferPtr<T>() const
  {
    return StructuredBufferPtr<T>{srv.index};
  }

  operator RWStructuredBufferPtr<T>() const
  {
    return RWStructuredBufferPtr<T>{uav.index};
  }
};