#pragma once
#include "Core/Foundation/assets.h"
#include "Core/Engine/asset_streaming.h"

struct Camera
{
  Vec3 world_pos = Vec3(0, 0, -1);
  f32  pitch     = 0;
  f32  yaw       = 0;
};


struct ModelInst
{
  enum Flags : u32
  {
    kDirty = 0x1 << 0,
  };

  Mat4        obj_to_world;
  Mat4        prev_obj_to_world;

  ModelHandle model;

  u32         generation   = 0;
  u32         flags        = 0;
};

struct LightInst
{
};

struct alignas(u32x4) SceneObjHandle
{
  const u32 id         = 0;
  const u32 generation = 0;
  const u32 flags      = 0;
  const u32 __pad__;
};

struct alignas(u64) ModelInstHandle
{
  const u32 id         = 0;
  const u32 generation = 0;
};

struct alignas(u64) LightInstHandle
{
  const u32 id         = 0;
  const u32 generation = 0;
};

void                    init_scene();

ModelInstHandle         alloc_model_inst          (ModelHandle model, u32 flags);
const ModelInst*        resolve_model_inst        (ModelInstHandle handle);
ModelInst*              resolve_model_inst_mutable(ModelInstHandle handle);

Camera*                 get_scene_camera();
DirectionalLight*       get_scene_directional_light();

struct RenderEntry;
void                    render_handler_scene_upload(const RenderEntry* entries, u32 count);
void                    render_handler_build_tlas(const RenderEntry* entries, u32);
