#include "Core/Foundation/types.h"
#include "Core/Foundation/profiling.h"

#include "Core/Engine/engine.h"
#include "Core/Engine/memory.h"
#include "Core/Engine/engine_settings.h"
#include "Core/Engine/asset_server.h"
#include "Core/Engine/Render/renderer.h"
#include "Core/Engine/Render/graphics.h"
#include "Core/Engine/Render/misc.h"

#include "Core/Engine/Platform/window.h"

#include "Core/Engine/Vendor/imgui/imgui_impl_win32.h"
#include "Core/Engine/Vendor/imgui/imgui_impl_dx12.h"

#include "Core/Vendor/LivePP/API/x64/LPP_API_x64_CPP.h"


struct Engine
{
  Window*                   window;
  u64                       frame_cpu_start_time;
  GpuTexture*               frame_back_buffer;
  lpp::LppSynchronizedAgent lpp_agent;
};

static Engine* g_Engine = nullptr;

bool
init_engine(Window* window)
{
  g_Engine = HEAP_ALLOC(Engine, g_InitHeap, 1);
  zero_memory(g_Engine, sizeof(Engine));

  u32 gpu_flags = get_gpu_device_flags();

  init_gpu_device(window, gpu_flags);
  window->swap_chain = init_swap_chain(window, g_GpuDevice);

  if (g_EngineSettings.http_asset_server)
  {
    Result<void, SocketErr> res = init_asset_server("127.0.0.1", 8000);
    if (!res)
    {
      return false;
    }
  }

  init_shader_manager(g_GpuDevice);

  init_renderer(g_GpuDevice, &window->swap_chain, window);

  init_asset_registry();
  init_asset_streamer();

  init_unified_geometry_buffer(g_GpuDevice);

  init_scene();

  if (g_EngineSettings.live_plus_plus)
  {
    g_Engine->lpp_agent = lpp::LppCreateSynchronizedAgent(nullptr, L"Code/Core/Vendor/LivePP");

    bool lpp_is_valid = lpp::LppIsValidSynchronizedAgent(&g_Engine->lpp_agent);
    if (!lpp_is_valid)
    {
      dbgln("Warning, LPP not initialized! You probably aren't running the engine in the correct working directory...");
    }
    else
    {
      g_Engine->lpp_agent.EnableModule(lpp::LppGetCurrentModulePath(), lpp::LPP_MODULES_OPTION_ALL_IMPORT_MODULES, nullptr, nullptr);
    }
  }

  g_Engine->window = window;

  return true;
}

static void
handle_hot_reload()
{
  bool lpp_is_valid = lpp::LppIsValidSynchronizedAgent(&g_Engine->lpp_agent);
  if (lpp_is_valid)
  {
    if (g_Engine->lpp_agent.WantsReload(lpp::LPP_RELOAD_OPTION_SYNCHRONIZE_WITH_COMPILATION_AND_RELOAD))
    {
      dbgln("Live++ Hot Reloading...");
      wait_for_gpu_device_idle(g_GpuDevice);

      g_Engine->lpp_agent.Reload(lpp::LPP_RELOAD_BEHAVIOUR_WAIT_UNTIL_CHANGES_ARE_APPLIED);

      renderer_on_resize(&g_Engine->window->swap_chain);

      dbgln("Live++ Hot Reloaded Successfully!");

    }

    if (g_Engine->lpp_agent.WantsRestart())
    {
      dbgln("Live++ Requested Restart, Terminating...");
      g_Engine->lpp_agent.Restart(lpp::LPP_RESTART_BEHAVIOUR_INSTANT_TERMINATION, 0u, nullptr);
    }
  }
}

void
engine_update(bool* done)
{
  handle_hot_reload();

  asset_server_update();
  asset_streamer_update();

  reset_frame_heap();

  if (g_Engine->window->needs_resize)
  {
    swap_chain_resize(&g_Engine->window->swap_chain, g_Engine->window, g_GpuDevice);
    renderer_on_resize(&g_Engine->window->swap_chain);
    g_Engine->window->needs_resize = false;
  }

  swap_chain_wait_latency(&g_Engine->window->swap_chain);

  ImGui_ImplDX12_NewFrame();
  ImGui_ImplWin32_NewFrame();
  ImGui::NewFrame();

  g_Engine->frame_cpu_start_time = begin_cpu_profiler_timestamp();
  g_Engine->frame_back_buffer    = swap_chain_acquire(&g_Engine->window->swap_chain);

  MSG message;
  while (PeekMessageW(&message, 0, 0, 0, PM_REMOVE))
  {
    if (message.message == WM_QUIT)
    {
      *done = true;
      break;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
}

void
engine_submit()
{
  ViewCtx* main_view = submit_scene(&g_Engine->window->swap_chain, g_Engine->frame_back_buffer);
  render_view_ctx(main_view);
  g_CpuEffectiveTime = end_cpu_profiler_timestamp(g_Engine->frame_cpu_start_time);

  swap_chain_submit(&g_Engine->window->swap_chain, g_GpuDevice, g_Engine->frame_back_buffer);

  g_FrameId++;
}

void
destroy_engine()
{
  destroy_shader_manager();
  destroy_renderer();
  destroy_asset_streamer();
  destroy_unified_geometry_buffer();

  if (g_EngineSettings.http_asset_server)
  {
    destroy_asset_server();
  }

  bool lpp_is_valid = lpp::LppIsValidSynchronizedAgent(&g_Engine->lpp_agent);
  if (lpp_is_valid)
  {
    lpp::LppDestroySynchronizedAgent(&g_Engine->lpp_agent);
  }

}
