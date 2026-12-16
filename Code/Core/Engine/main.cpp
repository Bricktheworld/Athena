#include "Core/Foundation/math.h"
#include "Core/Foundation/threading.h"
#include "Core/Foundation/context.h"
#include "Core/Foundation/profiling.h"
#include "Core/Foundation/filesystem.h"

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
#include "Core/Engine/Vendor/imgui/imgui_impl_win32.h"
#include "Core/Engine/Vendor/imgui/imgui_impl_dx12.h"

#include "Core/Engine/Shaders/interlop.hlsli"

#include "Core/Vendor/LivePP/API/x64/LPP_API_x64_CPP.h"

static void
application_entry(Win32 win32)
{
  u32 gpu_flags = get_gpu_device_flags();

  Window* window = HEAP_ALLOC(Window, g_InitHeap, 1);
  init_window(window, win32, 1920, 1080, g_EngineSettings.fullscreen);

  init_gpu_device(window, gpu_flags);
  defer { destroy_gpu_device(); };

  window->swap_chain = init_swap_chain(window, g_GpuDevice);
  defer { destroy_swap_chain(&window->swap_chain); };

  Result<void, SocketErr> res = init_asset_server("127.0.0.1", 8000);
  if (!res)
  {
    return;
  }
  defer { destroy_asset_server(); };

  init_shader_manager(g_GpuDevice);
  defer { destroy_shader_manager(); };

  init_renderer(g_GpuDevice, &window->swap_chain, window);
  defer { destroy_renderer(); };

  init_asset_registry();
  init_asset_streamer();
  defer { destroy_asset_streamer(); };

  init_unified_geometry_buffer(g_GpuDevice);
  defer { destroy_unified_geometry_buffer(); };

  init_scene();



  DirectX::Keyboard d3d12_keyboard;
  DirectX::Mouse d3d12_mouse;
  d3d12_mouse.SetWindow(window->win32_hwnd);

  lpp::LppSynchronizedAgent lpp_agent = lpp::LppCreateSynchronizedAgent(nullptr, L"Code/Core/Vendor/LivePP");

  bool lpp_is_valid = lpp::LppIsValidSynchronizedAgent(&lpp_agent);
  if (!lpp_is_valid)
  {
    dbgln("Warning, LPP not initialized! You probably aren't running the engine in the correct working directory...");
  }
  else
  {
    lpp_agent.EnableModule(lpp::LppGetCurrentModulePath(), lpp::LPP_MODULES_OPTION_ALL_IMPORT_MODULES, nullptr, nullptr);
  }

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

  u64  sponza_load_start_timestamp = 0;
  ModelHandle sponza_model;
  bool        is_model_loaded      = false;
  bool done = false;
  while (!done)
  {
    if (lpp_is_valid)
    {
      if (lpp_agent.WantsReload(lpp::LPP_RELOAD_OPTION_SYNCHRONIZE_WITH_COMPILATION_AND_RELOAD))
      {
        dbgln("Live++ Hot Reloading...");
        wait_for_gpu_device_idle(g_GpuDevice);

        lpp_agent.Reload(lpp::LPP_RELOAD_BEHAVIOUR_WAIT_UNTIL_CHANGES_ARE_APPLIED);

        renderer_on_resize(&window->swap_chain);

        dbgln("Live++ Hot Reloaded Successfully!");

      }

      if (lpp_agent.WantsRestart())
      {
        dbgln("Live++ Requested Restart, Terminating...");
        lpp_agent.Restart(lpp::LPP_RESTART_BEHAVIOUR_INSTANT_TERMINATION, 0u, nullptr);
      }
    }

    // Wait for the engine to warm up because of random committed resource stuff from ImGui 
    if (g_FrameId == 32)
    {
      sponza_load_start_timestamp = begin_cpu_profiler_timestamp();
      sponza_model = kick_model_load(ASSET_ID("Assets/Source/sponza/Sponza.gltf"));
      // sponza_model = kick_model_load(ASSET_ID("Assets/Source/sponza_intel/sponza.gltf"));
      // sponza_model = kick_model_load(ASSET_ID("Assets/Source/Bistro/BistroExterior.fbx"));
    }


    if (!is_model_loaded && g_FrameId > 32 && sponza_model.is_loaded())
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

    asset_server_update();
    asset_streamer_update();

    reset_frame_heap();

    if (window->needs_resize)
    {
      swap_chain_resize(&window->swap_chain, window, g_GpuDevice);
      renderer_on_resize(&window->swap_chain);
      window->needs_resize = false;
    }

    swap_chain_wait_latency(&window->swap_chain);

    ImGui_ImplDX12_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();


    u64 effective_cpu_start_time = begin_cpu_profiler_timestamp();

    GpuTexture* back_buffer = swap_chain_acquire(&window->swap_chain);

    MSG message;
    while (PeekMessageW(&message, 0, 0, 0, PM_REMOVE))
    {
      if (message.message == WM_QUIT)
      {
        done = true;
        break;
      }
      TranslateMessage(&message);
      DispatchMessageW(&message);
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
      break;

    ViewCtx* main_view = submit_scene(&window->swap_chain, back_buffer);
    render_view_ctx(main_view);
    g_CpuEffectiveTime = end_cpu_profiler_timestamp(effective_cpu_start_time);

    swap_chain_submit(&window->swap_chain, g_GpuDevice, back_buffer);
    g_FrameId++;
  }

  lpp::LppDestroySynchronizedAgent(&lpp_agent);


  wait_for_gpu_device_idle(g_GpuDevice);
}

int APIENTRY
WinMain(HINSTANCE instance, HINSTANCE prev_instance, PSTR cmdline, int show_code)
{
  UNREFERENCED_PARAMETER(cmdline);
  UNREFERENCED_PARAMETER(prev_instance);

  init_engine_settings(__argc, (const char**)__argv);
  set_current_thread_name(L"Athena Main");

  profiler::init();

  init_engine_memory();
  defer { destroy_engine_memory(); };

  init_thread_context();

  Win32 win32;
  win32.hinstance = instance;
  win32.show_code = show_code;

  application_entry(win32);

  return 0;
}

