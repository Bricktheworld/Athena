#pragma once

struct EngineSettings
{
  bool fullscreen;

  bool gpu_d3ddebug;
  bool gpu_validation;
  bool gpu_rt_validation;
  bool gpu_stable_power;

  bool http_asset_server;
  bool live_plus_plus;
  bool sponza;
};

extern EngineSettings g_EngineSettings;

bool init_engine_settings(u32 argc, const char** argv);
u32  get_gpu_device_flags();
