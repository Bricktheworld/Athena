#include "Core/Foundation/memory.h"

#include "Core/Engine/input.h"
#include "Core/Engine/memory.h"
#include "Core/Engine/Platform/window.h"

#include "Core/Engine/Vendor/DirectXTK/Mouse.h"
#include "Core/Engine/Vendor/DirectXTK/Keyboard.h"
#include "Core/Engine/Vendor/DirectXTK/Gamepad.h"

struct InputSystem
{
  u64*              action_map              = nullptr;
  u32               max_action_count        = 0;

  DirectX::Keyboard d3d12_keyboard;
  DirectX::Mouse    d3d12_mouse;
  DirectX::GamePad  d3d12_controller;
};

static InputSystem* g_InputSystem;

bool
init_input(const Window* window, u32 max_action_count)
{
  g_InputSystem = HEAP_ALLOC(InputSystem, g_InitHeap, 1);

  // Have to use constructor here because of DirectX bullshit
  new (g_InputSystem) InputSystem();

  g_InputSystem->max_action_count        = max_action_count;
  g_InputSystem->action_map              = HEAP_ALLOC(u64, g_InitHeap, max_action_count);

  zero_memory(g_InputSystem->action_map, sizeof(u64) * max_action_count);

  g_InputSystem->d3d12_mouse.SetWindow(window->win32_hwnd);
  input_set_mouse_visible(true);

  return true;
}

bool
input_map_digital(u32 action, u64 physical_id)
{
  if ((physical_id & PhysicalDeviceFlag::kAnalog) == 0)
  {
    if (action < g_InputSystem->max_action_count)
    {
      g_InputSystem->action_map[action] = physical_id;
      return true;
    }
  }

  return false;
}

bool
input_map_analog(u32 action, u64 physical_id)
{
  if ((physical_id & PhysicalDeviceFlag::kAnalog) != 0)
  {
    if (action < g_InputSystem->max_action_count)
    {
      g_InputSystem->action_map[action] = physical_id;
      return true;
    }
  }

  return false;
}

bool
input_unmap(u32 action)
{
  if (action < g_InputSystem->max_action_count)
  {
    if (g_InputSystem->action_map[action] != 0)
    {
      g_InputSystem->action_map[action] = 0;
      return true;
    }
  }

  return false;
}

bool
input_is_keyboard_connected()
{
  return g_InputSystem->d3d12_keyboard.IsConnected();
}

bool
input_is_mouse_connected()
{
  return g_InputSystem->d3d12_mouse.IsConnected();
}

bool input_get_mouse_visible()
{
  if (input_is_mouse_connected())
  {
    return g_InputSystem->d3d12_mouse.IsVisible();
  }

  return false;
}

bool
input_set_mouse_visible(bool visible)
{
  if (input_is_mouse_connected())
  {
    g_InputSystem->d3d12_mouse.SetVisible(visible);
    g_InputSystem->d3d12_mouse.SetMode(visible ? DirectX::Mouse::MODE_ABSOLUTE : DirectX::Mouse::MODE_RELATIVE);
    return true;
  }

  return false;
}

bool
input_query_state(InputState* dst_state)
{
  MSG message;
  while (PeekMessageW(&message, 0, 0, 0, PM_REMOVE))
  {
    if (message.message == WM_QUIT)
    {
      return false;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }

  zero_memory(dst_state, sizeof(InputState));
  dst_state->action_state = HEAP_ALLOC(u32, g_FrameHeap, g_InputSystem->max_action_count);

  DirectX::Mouse::State    mouse_state    = g_InputSystem->d3d12_mouse.GetState();
  DirectX::Keyboard::State keyboard_state = g_InputSystem->d3d12_keyboard.GetState();

  for (u32 iaction = 0; iaction < g_InputSystem->max_action_count; iaction++)
  {
    u32* dst_action_state = dst_state->action_state + iaction;
    u64  physical_id      = g_InputSystem->action_map[iaction];
    // 0 is reserved for unmapped
    if (physical_id != 0)
    {
      // Digital inputs keep a bitflag history of all of their inputs
      if ((physical_id & PhysicalDeviceFlag::kAnalog) == 0)
      {
        *dst_action_state <<= 1;
      }

      if (physical_id & PhysicalDeviceFlag::kMouse)
      {
        if (input_is_mouse_connected())
        {
          bool is_rel     = mouse_state.positionMode == DirectX::Mouse::MODE_RELATIVE;
          bool is_abs     = mouse_state.positionMode == DirectX::Mouse::MODE_ABSOLUTE;
          Vec2 mouse_rel  = is_rel ? Vec2((f32)mouse_state.x, (f32)mouse_state.y) :  Vec2(0.0f, 0.0f);
          Vec2 mouse_abs  = is_abs ? Vec2((f32)mouse_state.x, (f32)mouse_state.y) :  Vec2(0.0f, 0.0f);
          f32  scroll_val = (f32)mouse_state.scrollWheelValue;

               if (physical_id == PhysicalMouseId::kRelPositionX ) { *dst_action_state  = *(u32*)&mouse_rel.x;           }
          else if (physical_id == PhysicalMouseId::kRelPositionY ) { *dst_action_state  = *(u32*)&mouse_rel.y;           }
          else if (physical_id == PhysicalMouseId::kAbsPositionX ) { *dst_action_state  = *(u32*)&mouse_abs.x;           }
          else if (physical_id == PhysicalMouseId::kAbsPositionY ) { *dst_action_state  = *(u32*)&mouse_abs.y;           }
          else if (physical_id == PhysicalMouseId::kScrollWheel  ) { *dst_action_state  = *(u32*)&scroll_val;            }
          else if (physical_id == PhysicalMouseId::kLeftButton   ) { *dst_action_state |= (u32)mouse_state.leftButton;   }
          else if (physical_id == PhysicalMouseId::kRightButton  ) { *dst_action_state |= (u32)mouse_state.rightButton;  }
          else if (physical_id == PhysicalMouseId::kMiddleButton ) { *dst_action_state |= (u32)mouse_state.middleButton; }
          else if (physical_id == PhysicalMouseId::kBackButton   ) { *dst_action_state |= (u32)mouse_state.xButton1;     }
          else if (physical_id == PhysicalMouseId::kForwardButton) { *dst_action_state |= (u32)mouse_state.xButton2;     }
        }
      }
      else if (physical_id & PhysicalDeviceFlag::kKeyboard)
      {
        if (input_is_keyboard_connected())
        {
          // Lower 8 bits are the key
          *dst_action_state |= (u32)keyboard_state.IsKeyDown(DirectX::Keyboard::Keys(physical_id & 0xFF));
        }
      }
      else if (physical_id & PhysicalDeviceFlag::kController)
      {
        dbgln("Controller not implemented yet!");
      }
      else
      {
        ASSERT_MSG_FATAL(false, "Unknown physical input ID 0x%llx! Failed to process input.", physical_id);
      }
    }
    else
    {
      // Reset the state to 0 if unmapped
      *dst_action_state = 0;
    }
  }

  dst_state->action_count = g_InputSystem->max_action_count;

  return true;
}

f32
input_read_analog(const InputState* state, u32 action)
{
  if (action < state->action_count)
  {
    u32 action_state = state->action_state[action];
    return *(f32*)&action_state;
  }

  return 0.0f;
}

bool
input_pressed_continuous(const InputState* state, u32 action)
{
  if (action < state->action_count)
  {
    return (state->action_state[action] & 0x1) == 1;
  }

  return false;
}

bool
input_released_continuous(const InputState* state, u32 action)
{
  if (action < state->action_count)
  {
    return (state->action_state[action] & 0x1) == 0;
  }

  return false;
}

bool
input_pressed_instantaneous (const InputState* state, u32 action)
{
  if (action < state->action_count)
  {
    // If rising edge return true
    return (state->action_state[action] & 0b11) == 0b01;
  }

  return false;
}

bool
input_released_instantaneous(const InputState* state, u32 action)
{
  if (action < state->action_count)
  {
    // If falling edge return true
    return (state->action_state[action] & 0b11) == 0b10;
  }

  return false;
}
