#include "Core/Foundation/types.h"
#include "Core/Foundation/memory.h"

#include "Core/Engine/engine_settings.h"
#include "Core/Engine/Render/graphics.h"

EngineSettings g_EngineSettings;

static bool
handle_cmdline_arg(const char* arg)
{
#define DEFINE_ENGINE_SETTING_BOOL(name) if (_stricmp(arg, "-" #name) == 0) { g_EngineSettings.name = true; return true; }

  DEFINE_ENGINE_SETTING_BOOL(fullscreen);
  DEFINE_ENGINE_SETTING_BOOL(gpu_d3ddebug);
  DEFINE_ENGINE_SETTING_BOOL(gpu_rt_validation);
  DEFINE_ENGINE_SETTING_BOOL(gpu_stable_power);
  DEFINE_ENGINE_SETTING_BOOL(http_asset_server);
  DEFINE_ENGINE_SETTING_BOOL(live_plus_plus);
  DEFINE_ENGINE_SETTING_BOOL(sponza);

  return false;
}

bool
init_engine_settings(u32 argc, const char** argv)
{
  zero_memory(&g_EngineSettings, sizeof(g_EngineSettings));

  // Skip the first argument (executable name)
  for (u32 iarg = 1; iarg < argc; iarg++)
  {
    if (!handle_cmdline_arg(argv[iarg]))
    {
      dbgln("Unknown commandline arg %s", argv[iarg]);
    }
  }

  return true;
}

u32
get_gpu_device_flags()
{
  u32 gpu_flags = 0;
  if (g_EngineSettings.gpu_d3ddebug)
  {
    gpu_flags |= kGpuFlagsEnableValidationLayers;
  }

  if (g_EngineSettings.gpu_validation)
  {
    gpu_flags |= kGpuFlagsEnableGpuValidation;
  }

  if (g_EngineSettings.gpu_rt_validation)
  {
    gpu_flags |= kGpuFlagsEnableRtValidation;
  }

  if (g_EngineSettings.gpu_stable_power)
  {
    gpu_flags |= kGpuFlagsEnableDevelopmentStablePower;
  }

  return gpu_flags;
}
