#include "Core/Foundation/types.h"

#include "Core/Engine/Platform/Window.h"
#include "Core/Engine/Platform/Win32/Win32.h"

#include "Core/Engine/Vendor/imgui/imgui_impl_win32.h"
#include "Core/Engine/Vendor/imgui/imgui_impl_dx12.h"

#include "Core/Engine/Vendor/DirectXTK/Mouse.h"
#include "Core/Engine/Vendor/DirectXTK/Keyboard.h"

static constexpr const wchar_t* kClassName  = L"AthenaWindowClass";
static constexpr const wchar_t* kWindowName = L"Athena";

extern IMGUI_IMPL_API LRESULT
ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK
win32_window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) 
{
  if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam))
    return true;

  LRESULT res = 0;
  switch (msg)
  {
    case WM_CREATE:
    {
      CREATESTRUCT* create_struct = (CREATESTRUCT*)lparam;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)create_struct->lpCreateParams);
    } break;
    case WM_SIZE:
    {
      Window* window = (Window*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
      if (hwnd != nullptr)
      {
        window->needs_resize = true;
      }
    } break;
    case WM_DESTROY:
    {
      PostQuitMessage(0);
    } break;
    case WM_CLOSE:
    {
      PostQuitMessage(0);
    } break;
    case WM_ACTIVATEAPP:
    {
      DirectX::Keyboard::ProcessMessage(msg, wparam, lparam);
      DirectX::Mouse::ProcessMessage(msg, wparam, lparam);
    } break;
    case WM_ACTIVATE:
    case WM_INPUT:
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_MOUSEWHEEL:
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
    case WM_MOUSEHOVER:
    {
      DirectX::Mouse::ProcessMessage(msg, wparam, lparam);
    } break;
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP:
    {
      DirectX::Keyboard::ProcessMessage(msg, wparam, lparam);
    } break;
    case WM_SYSKEYDOWN:
    {
      DirectX::Keyboard::ProcessMessage(msg, wparam, lparam);
    } break;
    case WM_MOUSEACTIVATE:
    {
      // When you click activate the window, we want Mouse to ignore it.
      return MA_ACTIVATEANDEAT;
    }
    default:
    {
      res = DefWindowProcW(hwnd, msg, wparam, lparam);
    } break;
  }

  return res;
}

bool
init_window(Window* dst_window, const Win32& win32, u32 width, u32 height, bool fullscreen)
{
  zero_memory(dst_window, sizeof(Window));

  HICON icon = LoadIconA(win32.hinstance, MAKEINTRESOURCEA(1));

  WNDCLASSEXW wc   = {};
  wc.cbSize        = sizeof(wc);
  wc.style         = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
  wc.lpfnWndProc   = &win32_window_proc;
  wc.hInstance     = win32.hinstance;
  wc.lpszClassName = kClassName;
  wc.hIcon         = icon;

  RegisterClassExW(&wc);

  RECT window_rect = {0, 0, (LONG)width, (LONG)height};

  DWORD dw_style = fullscreen ? WS_POPUP : WS_OVERLAPPEDWINDOW;

  AdjustWindowRect(&window_rect, dw_style, 0);

  if (HWND window = CreateWindowExW(
    0,
    wc.lpszClassName,
    kWindowName,
    dw_style | WS_VISIBLE,
    CW_USEDEFAULT,
    CW_USEDEFAULT,
    window_rect.right  - window_rect.left,
    window_rect.bottom - window_rect.top,
    0,
    0,
    win32.hinstance,
    dst_window))
  {
    ShowWindow(window, win32.show_code);
    UpdateWindow(window);

    dst_window->win32_hwnd = window;

    return true;
  }

  return false;
}