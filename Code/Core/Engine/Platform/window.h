#pragma once
#include "Core/Engine/Render/graphics.h"

struct Win32;

struct Window
{
  SwapChain swap_chain;
  HWND      win32_hwnd;
  bool      needs_resize = false;
};

bool init_window(Window* dst_window, const Win32& win32, u32 width, u32 height, bool fullscreen);
