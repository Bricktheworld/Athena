#include "Core/Foundation/math.h"
#include "Core/Foundation/threading.h"
#include "Core/Foundation/context.h"
#include "Core/Foundation/profiling.h"
#include "Core/Foundation/filesystem.h"

#include "Core/Engine/engine.h"
#include "Core/Engine/memory.h"
#include "Core/Engine/scene.h"
#include "Core/Engine/input.h"
#include "Core/Engine/job_system.h"
#include "Core/Engine/engine_settings.h"
#include "Core/Engine/Platform/window.h"
#include "Core/Engine/Platform/Win32/Win32.h"
#include "Core/Engine/asset_streaming.h"
#include "Core/Engine/asset_server.h"

#include "Core/Engine/Render/graphics.h"
#include "Core/Engine/Render/renderer.h"
#include "Core/Engine/Render/misc.h"

#include "Core/Engine/Vendor/imgui/imgui.h"

#include "Core/Engine/Shaders/interlop.hlsli"

enum GlobalInput : u32
{
  kCameraMoveEnable = 0,

  kMouseX,
  kMouseY,

  kCameraRotateX,
  kCameraRotateY,

  kCameraMoveForward,
  kCameraMoveBackward,
  kCameraMoveLeft,
  kCameraMoveRight,
  kCameraMoveUp,
  kCameraMoveDown,
  kCameraMoveFast,

  kGlobalInputCount
};

enum GameInput : u32
{
  kPlayerMoveForward = kGlobalInputCount,
  kPlayerMoveBackward,
  kPlayerMoveLeft,
  kPlayerMoveRight,
  kPlayerMoveBoost,
};

static bool
register_flycam_input()
{
  if (!input_map_digital(kCameraMoveEnable,   PhysicalMouseId::kRightButton )) { return false; }
  if (!input_map_analog (kCameraRotateX,      PhysicalMouseId::kRelPositionX)) { return false; }
  if (!input_map_analog (kCameraRotateY,      PhysicalMouseId::kRelPositionY)) { return false; }
  if (!input_map_analog (kMouseX,             PhysicalMouseId::kAbsPositionX)) { return false; }
  if (!input_map_analog (kMouseY,             PhysicalMouseId::kAbsPositionY)) { return false; }

  if (!input_map_digital(kCameraMoveForward,  PhysicalKeyboardId::kW        )) { return false; }
  if (!input_map_digital(kCameraMoveBackward, PhysicalKeyboardId::kS        )) { return false; }
  if (!input_map_digital(kCameraMoveLeft,     PhysicalKeyboardId::kA        )) { return false; }
  if (!input_map_digital(kCameraMoveRight,    PhysicalKeyboardId::kD        )) { return false; }
  if (!input_map_digital(kCameraMoveUp,       PhysicalKeyboardId::kE        )) { return false; }
  if (!input_map_digital(kCameraMoveDown,     PhysicalKeyboardId::kQ        )) { return false; }
  if (!input_map_digital(kCameraMoveFast,     PhysicalKeyboardId::kLeftShift)) { return false; }

  return true;
}

static bool
register_game_input()
{
  if (!input_map_digital(kPlayerMoveForward,  PhysicalKeyboardId::kW        )) { return false; }
  if (!input_map_digital(kPlayerMoveBackward, PhysicalKeyboardId::kS        )) { return false; }
  if (!input_map_digital(kPlayerMoveLeft,     PhysicalKeyboardId::kA        )) { return false; }
  if (!input_map_digital(kPlayerMoveRight,    PhysicalKeyboardId::kD        )) { return false; }
  if (!input_map_digital(kPlayerMoveBoost,    PhysicalKeyboardId::kLeftShift)) { return false; }

  return true;
}

static ModelInstHandle
init_sponza()
{
  Camera* camera = get_scene_camera();
  camera->world_pos = Vec3(8.28f, 4.866f, 0.685f);
  camera->pitch     = -0.203f;
  camera->yaw       = -1.61f;

  DirectionalLight* directional_light = get_scene_directional_light();
  directional_light->temperature = 5000;
  directional_light->direction = Vec3(-1.0f, -1.0f, 0.0f);
  directional_light->illuminance = 75000.0f;
  directional_light->direction.x = -0.380f;
  directional_light->direction.y = -1.0f;
  directional_light->direction.z = -0.180f;
  directional_light->sky_diffuse     = Vec3(0.529, 0.807, 0.921);
  directional_light->sky_illuminance = 20000;

  ModelHandle     sponza_model = kick_model_load(ASSET_ID("Assets/Source/sponza/Sponza.gltf"));
  ModelInstHandle sponza       = alloc_model_inst(sponza_model, 0);
  return sponza;
}

static bool
process_free_camera_input(const InputState* input)
{
  bool move_enabled = input_pressed_continuous(input, kCameraMoveEnable);
  input_set_mouse_visible(!move_enabled);
  Vec2 camera_look_input = Vec2(input_read_analog(input, kCameraRotateX), input_read_analog(input, kCameraRotateY));

  if (move_enabled)
  {
    Camera* camera = get_scene_camera();
    Vec2 delta = camera_look_input * 0.001f;
    camera->pitch -= delta.y;
    camera->yaw   += delta.x;

    Vec3 move;
    if (input_pressed_continuous(input, kCameraMoveForward))
    {
      move.z += 1.0f;
    }
    if (input_pressed_continuous(input, kCameraMoveBackward))
    {
      move.z -= 1.0f;
    }
    if (input_pressed_continuous(input, kCameraMoveRight))
    {
      move.x += 1.0f;
    }
    if (input_pressed_continuous(input, kCameraMoveLeft))
    {
      move.x -= 1.0f;
    }
    if (input_pressed_continuous(input, kCameraMoveUp))
    {
      move.y += 1.0f;
    }
    if (input_pressed_continuous(input, kCameraMoveDown))
    {
      move.y -= 1.0f;
    }
    // TODO(Brandon): Something is completely fucked with my quaternion math...
    Quat rot = quat_from_rotation_y(camera->yaw); // * quat_from_rotation_x(-scene.camera.pitch);  //quat_from_euler_yxz(scene.camera.yaw, 0, 0);
    move = rotate_vec3_by_quat(move, rot);
    move *= 2.0f / 60.0f;
    if (input_pressed_continuous(input, kCameraMoveFast))
    {
      move *= 5.0f;
    }

    camera->world_pos += move;
  }

  return move_enabled;
}

struct PlayerController
{
  Vec3 ws_pos      = Vec3(0.0f, 0.0f, 0.0f);
  Vec3 ws_velocity = Vec3(0.0f, 0.0f, 0.0f);
};

struct MiniSub
{
  ModelInstHandle model_inst;
};

static void
process_player_input(PlayerController* player, const InputState* input, f32 delta_time)
{
  Vec3 thrust_vector;
  if (input_pressed_continuous(input, kPlayerMoveForward))
  {
    thrust_vector.z += 1.0f;
  }
  if (input_pressed_continuous(input, kPlayerMoveBackward))
  {
    thrust_vector.z -= 1.0f;
  }
  if (input_pressed_continuous(input, kPlayerMoveRight))
  {
    thrust_vector.x += 1.0f;
  }
  if (input_pressed_continuous(input, kPlayerMoveLeft))
  {
    thrust_vector.x -= 1.0f;
  }

  thrust_vector *= 0.25f;
  if (input_pressed_continuous(input, kPlayerMoveBoost))
  {
    thrust_vector *= 2.0f;
  }

  // 20 m/s is the maximum velocity
  f32 kMaxVelocity = 5.0f;

  player->ws_velocity += thrust_vector;
  player->ws_velocity.x = CLAMP(player->ws_velocity.x, -kMaxVelocity, kMaxVelocity);
  player->ws_velocity.z = CLAMP(player->ws_velocity.z, -kMaxVelocity, kMaxVelocity);

  player->ws_pos += player->ws_velocity * delta_time;
}

static void
application_entry(Win32 win32)
{
  Window* window = HEAP_ALLOC(Window, g_InitHeap, 1);
  init_window(window, win32, 1920, 1080, g_EngineSettings.fullscreen);

  bool successfully_inited = init_engine(window);
  if (!successfully_inited)
  {
    dbgln("Failed to initialize engine, shutting down!");
    return;
  }
  defer { destroy_engine(); };

  register_flycam_input();

  PlayerController player_controller;
  MiniSub          mini_sub;

  if (g_EngineSettings.sponza)
  {
    init_sponza();
  }
  else
  {
    register_game_input();

    Camera* camera = get_scene_camera();
    camera->world_pos = Vec3(0.0f, 20.0f, -16.0f);
    camera->pitch     = -0.95f;
    camera->yaw       = 0.0f;

    DirectionalLight* directional_light = get_scene_directional_light();
    directional_light->temperature = 5000;
    directional_light->direction = Vec3(-1.0f, -1.0f, 0.0f);
    directional_light->illuminance = 75000.0f;
    directional_light->direction.x = -0.380f;
    directional_light->direction.y = -1.0f;
    directional_light->direction.z = -0.180f;
    directional_light->sky_diffuse     = Vec3(0.529, 0.807, 0.921);
    directional_light->sky_illuminance = 20000;

    player_controller.ws_pos.y = -2.0f;

    ModelHandle mini_sub_model = kick_model_load(ASSET_ID("Assets/Source/Divers/minisub.glb"));
    mini_sub.model_inst        = alloc_model_inst(mini_sub_model, 0);

    g_Renderer.settings.caustics_texture     = kick_texture_load(ASSET_ID("Assets/Source/Divers/caustics.png"));
    g_Renderer.settings.wave_normals_texture = kick_texture_load(ASSET_ID("Assets/Source/Divers/ocean_waves_normal.png"));

    ModelHandle terrain_model  = kick_model_load(ASSET_ID("Assets/Source/Divers/demo_terrain.glb"));
    alloc_model_inst(terrain_model, 0);

    g_Renderer.settings.extinction_tint       = Vec3(0.092f, 0.529f, 0.601f);
    g_Renderer.settings.extinction_scale      = 0.06f;
    g_Renderer.settings.scattering_tint       = Vec3(0.117f, 0.537f, 1.000f);
    g_Renderer.settings.scattering_scale      = 0.024f;
    g_Renderer.settings.scattering_anisotropy = 0.540f;
    g_Renderer.settings.fog_density           = 2.140f;
  }

  bool done = false;
  while (!done)
  {
    engine_update();

    InputState input;
    engine_query_input(&input, &done);

    Vec2 mouse_pixel_pos   = Vec2(input_read_analog(&input, kMouseX), input_read_analog(&input, kMouseY));
    Vec2 mouse_pos         = mouse_pixel_pos / Vec2((f32)window->swap_chain.width, (f32)window->swap_chain.height);
    g_Renderer.settings.mouse_pos = mouse_pos;

    if (done)
    {
      break;
    }

    bool is_free_cam = process_free_camera_input(&input);

    if (!g_EngineSettings.sponza && !is_free_cam && 0)
    {
      process_player_input(&player_controller, &input, 1.0f / 60.0f);

      // Move the camera
      if (Camera* camera = get_scene_camera())
      {
        camera->world_pos = player_controller.ws_pos + Vec3(0.0f, 20.0f, -16.0f);
        camera->pitch     = -0.95f;
        camera->yaw       = 0.0f;
      }

      // Move the mini sub
      if (ModelInst* model_inst = resolve_model_inst_mutable(mini_sub.model_inst))
      {
        model_inst->obj_to_world.cols[3] = Vec4(player_controller.ws_pos, 1.0f);
      }
    }

    engine_submit();
  }

  wait_for_gpu_device_idle(g_GpuDevice);
}

int APIENTRY
WinMain(HINSTANCE instance, HINSTANCE prev_instance, PSTR cmdline, int show_code)
{
  UNREFERENCED_PARAMETER(cmdline);
  UNREFERENCED_PARAMETER(prev_instance);

  init_thread_context();

  init_engine_settings(__argc, (const char**)__argv);
  set_current_thread_name(L"Athena Main");

  profiler::init();

  init_engine_memory();
  defer { destroy_engine_memory(); };

  Win32 win32;
  win32.hinstance = instance;
  win32.show_code = show_code;

  application_entry(win32);

  return 0;
}

