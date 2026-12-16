#include "Core/Foundation/math.h"
#include "Core/Foundation/threading.h"
#include "Core/Foundation/context.h"
#include "Core/Foundation/profiling.h"
#include "Core/Foundation/filesystem.h"

#include "Core/Engine/engine.h"
#include "Core/Engine/memory.h"
#include "Core/Engine/scene.h"
#include "Core/Engine/job_system.h"
#include "Core/Engine/engine_settings.h"
#include "Core/Engine/Platform/window.h"
#include "Core/Engine/Platform/Win32/Win32.h"
#include "Core/Engine/asset_streaming.h"
#include "Core/Engine/asset_server.h"

#include "Core/Engine/Render/graphics.h"
#include "Core/Engine/Render/renderer.h"
#include "Core/Engine/Render/misc.h"

#include "Core/Engine/Vendor/DirectXTK/Mouse.h"
#include "Core/Engine/Vendor/DirectXTK/Keyboard.h"

#include "Core/Engine/Vendor/imgui/imgui.h"

#include "Core/Engine/Shaders/interlop.hlsli"

static void
application_entry(Win32 win32)
{
  Window* window = HEAP_ALLOC(Window, g_InitHeap, 1);
  init_window(window, win32, 1920, 1080, g_EngineSettings.fullscreen);

  init_engine(window);
  defer { destroy_engine(); };

  DirectX::Keyboard d3d12_keyboard;
  DirectX::Mouse d3d12_mouse;
  d3d12_mouse.SetWindow(window->win32_hwnd);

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

  u64  sponza_load_start_timestamp = begin_cpu_profiler_timestamp();
  ModelHandle sponza_model         = kick_model_load(ASSET_ID("Assets/Source/sponza/Sponza.gltf"));
  bool        is_model_loaded      = false;
  bool done = false;
  while (!done)
  {
    engine_update(&done);
    if (!is_model_loaded && sponza_model.is_loaded())
    {
      is_model_loaded = true;
      f64 sponza_load_time_ms = end_cpu_profiler_timestamp(sponza_load_start_timestamp);
      dbgln("Loaded sponza in %f ms!", sponza_load_time_ms);


      for (u32 isubset = 0; isubset < sponza_model->subsets.size; isubset++)
      {
        SceneObjHandle handle = init_render_scene_obj(sponza_model, isubset);
        dbgln("Allocated subset %u at ID %u", isubset, handle.id);
        (void)handle;
      }
    }

    auto keyboard = d3d12_keyboard.GetState();
    if (keyboard.Escape)
    {
      done = true;
    }

    auto mouse = d3d12_mouse.GetState();

    if (mouse.positionMode == DirectX::Mouse::MODE_RELATIVE)
    {
      Vec2 delta = Vec2(f32(mouse.x), f32(mouse.y)) * 0.001f;
      camera->pitch -= delta.y;
      camera->yaw   += delta.x;
    }
    else if (mouse.positionMode == DirectX::Mouse::MODE_ABSOLUTE)
    {
      Vec2 pos = Vec2(f32(mouse.x), f32(mouse.y)) / Vec2((f32)window->swap_chain.width, (f32)window->swap_chain.height);
      g_Renderer.settings.mouse_pos = pos;
    }
    d3d12_mouse.SetMode(mouse.rightButton ? DirectX::Mouse::MODE_RELATIVE : DirectX::Mouse::MODE_ABSOLUTE);


    Vec3 move;
    if (keyboard.W)
    {
      move.z += 1.0f;
    }
    if (keyboard.S)
    {
      move.z -= 1.0f;
    }
    if (keyboard.D)
    {
      move.x += 1.0f;
    }
    if (keyboard.A)
    {
      move.x -= 1.0f;
    }
    if (keyboard.E)
    {
      move.y += 1.0f;
    }
    if (keyboard.Q)
    {
      move.y -= 1.0f;
    }
    // TODO(Brandon): Something is completely fucked with my quaternion math...
    Quat rot = quat_from_rotation_y(camera->yaw); // * quat_from_rotation_x(-scene.camera.pitch);  //quat_from_euler_yxz(scene.camera.yaw, 0, 0);
    move = rotate_vec3_by_quat(move, rot);
    move *= 2.0f / 60.0f;
    if (keyboard.LeftShift)
    {
      move *= 5.0f;
    }

    camera->world_pos += move;

    if (done)
    {
      break;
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

