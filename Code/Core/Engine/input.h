#pragma once
#include "Core/Foundation/types.h"

struct Window;

bool init_input(const Window* window, u32 max_action_count);

namespace PhysicalDeviceFlag 
{
  enum Flag : u64
  {
    kMouse      = 0x1ULL << 60,
    kKeyboard   = 0x1ULL << 61,
    kController = 0x1ULL << 62,

    kAnalog     = 0x1ULL << 63,
  };
}

// These are taken directly from DirectX input and just pasted here. But we can obviously mutate these if needed
namespace PhysicalKeyboardId 
{
  enum PhysicalId : u64
  {
    kBack = 0x8 | PhysicalDeviceFlag::kKeyboard,
    kTab = 0x9 | PhysicalDeviceFlag::kKeyboard,

    kEnter = 0xd | PhysicalDeviceFlag::kKeyboard,

    kPause = 0x13 | PhysicalDeviceFlag::kKeyboard,
    kCapsLock = 0x14 | PhysicalDeviceFlag::kKeyboard,
    kKana = 0x15 | PhysicalDeviceFlag::kKeyboard,
    kImeOn = 0x16 | PhysicalDeviceFlag::kKeyboard,

    kKanji = 0x19 | PhysicalDeviceFlag::kKeyboard,

    kImeOff = 0x1a | PhysicalDeviceFlag::kKeyboard,
    kEscape = 0x1b | PhysicalDeviceFlag::kKeyboard,
    kImeConvert = 0x1c | PhysicalDeviceFlag::kKeyboard,
    kImeNoConvert = 0x1d | PhysicalDeviceFlag::kKeyboard,

    kSpace = 0x20 | PhysicalDeviceFlag::kKeyboard,
    kPageUp = 0x21 | PhysicalDeviceFlag::kKeyboard,
    kPageDown = 0x22 | PhysicalDeviceFlag::kKeyboard,
    kEnd = 0x23 | PhysicalDeviceFlag::kKeyboard,
    kHome = 0x24 | PhysicalDeviceFlag::kKeyboard,
    kLeft = 0x25 | PhysicalDeviceFlag::kKeyboard,
    kUp = 0x26 | PhysicalDeviceFlag::kKeyboard,
    kRight = 0x27 | PhysicalDeviceFlag::kKeyboard,
    kDown = 0x28 | PhysicalDeviceFlag::kKeyboard,
    kSelect = 0x29 | PhysicalDeviceFlag::kKeyboard,
    kPrint = 0x2a | PhysicalDeviceFlag::kKeyboard,
    kExecute = 0x2b | PhysicalDeviceFlag::kKeyboard,
    kPrintScreen = 0x2c | PhysicalDeviceFlag::kKeyboard,
    kInsert = 0x2d | PhysicalDeviceFlag::kKeyboard,
    kDelete = 0x2e | PhysicalDeviceFlag::kKeyboard,
    kHelp = 0x2f | PhysicalDeviceFlag::kKeyboard,
    kD0 = 0x30 | PhysicalDeviceFlag::kKeyboard,
    kD1 = 0x31 | PhysicalDeviceFlag::kKeyboard,
    kD2 = 0x32 | PhysicalDeviceFlag::kKeyboard,
    kD3 = 0x33 | PhysicalDeviceFlag::kKeyboard,
    kD4 = 0x34 | PhysicalDeviceFlag::kKeyboard,
    kD5 = 0x35 | PhysicalDeviceFlag::kKeyboard,
    kD6 = 0x36 | PhysicalDeviceFlag::kKeyboard,
    kD7 = 0x37 | PhysicalDeviceFlag::kKeyboard,
    kD8 = 0x38 | PhysicalDeviceFlag::kKeyboard,
    kD9 = 0x39 | PhysicalDeviceFlag::kKeyboard,

    kA = 0x41 | PhysicalDeviceFlag::kKeyboard,
    kB = 0x42 | PhysicalDeviceFlag::kKeyboard,
    kC = 0x43 | PhysicalDeviceFlag::kKeyboard,
    kD = 0x44 | PhysicalDeviceFlag::kKeyboard,
    kE = 0x45 | PhysicalDeviceFlag::kKeyboard,
    kF = 0x46 | PhysicalDeviceFlag::kKeyboard,
    kG = 0x47 | PhysicalDeviceFlag::kKeyboard,
    kH = 0x48 | PhysicalDeviceFlag::kKeyboard,
    kI = 0x49 | PhysicalDeviceFlag::kKeyboard,
    kJ = 0x4a | PhysicalDeviceFlag::kKeyboard,
    kK = 0x4b | PhysicalDeviceFlag::kKeyboard,
    kL = 0x4c | PhysicalDeviceFlag::kKeyboard,
    kM = 0x4d | PhysicalDeviceFlag::kKeyboard,
    kN = 0x4e | PhysicalDeviceFlag::kKeyboard,
    kO = 0x4f | PhysicalDeviceFlag::kKeyboard,
    kP = 0x50 | PhysicalDeviceFlag::kKeyboard,
    kQ = 0x51 | PhysicalDeviceFlag::kKeyboard,
    kR = 0x52 | PhysicalDeviceFlag::kKeyboard,
    kS = 0x53 | PhysicalDeviceFlag::kKeyboard,
    kT = 0x54 | PhysicalDeviceFlag::kKeyboard,
    kU = 0x55 | PhysicalDeviceFlag::kKeyboard,
    kV = 0x56 | PhysicalDeviceFlag::kKeyboard,
    kW = 0x57 | PhysicalDeviceFlag::kKeyboard,
    kX = 0x58 | PhysicalDeviceFlag::kKeyboard,
    kY = 0x59 | PhysicalDeviceFlag::kKeyboard,
    kZ = 0x5a | PhysicalDeviceFlag::kKeyboard,
    kLeftWindows = 0x5b | PhysicalDeviceFlag::kKeyboard,
    kRightWindows = 0x5c | PhysicalDeviceFlag::kKeyboard,
    kApps = 0x5d | PhysicalDeviceFlag::kKeyboard,

    kSleep = 0x5f | PhysicalDeviceFlag::kKeyboard,
    kNumPad0 = 0x60 | PhysicalDeviceFlag::kKeyboard,
    kNumPad1 = 0x61 | PhysicalDeviceFlag::kKeyboard,
    kNumPad2 = 0x62 | PhysicalDeviceFlag::kKeyboard,
    kNumPad3 = 0x63 | PhysicalDeviceFlag::kKeyboard,
    kNumPad4 = 0x64 | PhysicalDeviceFlag::kKeyboard,
    kNumPad5 = 0x65 | PhysicalDeviceFlag::kKeyboard,
    kNumPad6 = 0x66 | PhysicalDeviceFlag::kKeyboard,
    kNumPad7 = 0x67 | PhysicalDeviceFlag::kKeyboard,
    kNumPad8 = 0x68 | PhysicalDeviceFlag::kKeyboard,
    kNumPad9 = 0x69 | PhysicalDeviceFlag::kKeyboard,
    kMultiply = 0x6a | PhysicalDeviceFlag::kKeyboard,
    kAdd = 0x6b | PhysicalDeviceFlag::kKeyboard,
    kSeparator = 0x6c | PhysicalDeviceFlag::kKeyboard,
    kSubtract = 0x6d | PhysicalDeviceFlag::kKeyboard,

    kDecimal = 0x6e | PhysicalDeviceFlag::kKeyboard,
    kDivide = 0x6f | PhysicalDeviceFlag::kKeyboard,
    kF1 = 0x70 | PhysicalDeviceFlag::kKeyboard,
    kF2 = 0x71 | PhysicalDeviceFlag::kKeyboard,
    kF3 = 0x72 | PhysicalDeviceFlag::kKeyboard,
    kF4 = 0x73 | PhysicalDeviceFlag::kKeyboard,
    kF5 = 0x74 | PhysicalDeviceFlag::kKeyboard,
    kF6 = 0x75 | PhysicalDeviceFlag::kKeyboard,
    kF7 = 0x76 | PhysicalDeviceFlag::kKeyboard,
    kF8 = 0x77 | PhysicalDeviceFlag::kKeyboard,
    kF9 = 0x78 | PhysicalDeviceFlag::kKeyboard,
    kF10 = 0x79 | PhysicalDeviceFlag::kKeyboard,
    kF11 = 0x7a | PhysicalDeviceFlag::kKeyboard,
    kF12 = 0x7b | PhysicalDeviceFlag::kKeyboard,
    kF13 = 0x7c | PhysicalDeviceFlag::kKeyboard,
    kF14 = 0x7d | PhysicalDeviceFlag::kKeyboard,
    kF15 = 0x7e | PhysicalDeviceFlag::kKeyboard,
    kF16 = 0x7f | PhysicalDeviceFlag::kKeyboard,
    kF17 = 0x80 | PhysicalDeviceFlag::kKeyboard,
    kF18 = 0x81 | PhysicalDeviceFlag::kKeyboard,
    kF19 = 0x82 | PhysicalDeviceFlag::kKeyboard,
    kF20 = 0x83 | PhysicalDeviceFlag::kKeyboard,
    kF21 = 0x84 | PhysicalDeviceFlag::kKeyboard,
    kF22 = 0x85 | PhysicalDeviceFlag::kKeyboard,
    kF23 = 0x86 | PhysicalDeviceFlag::kKeyboard,
    kF24 = 0x87 | PhysicalDeviceFlag::kKeyboard,

    kNumLock = 0x90 | PhysicalDeviceFlag::kKeyboard,
    kScroll = 0x91 | PhysicalDeviceFlag::kKeyboard,

    kLeftShift = 0xa0 | PhysicalDeviceFlag::kKeyboard,
    kRightShift = 0xa1 | PhysicalDeviceFlag::kKeyboard,
    kLeftControl = 0xa2 | PhysicalDeviceFlag::kKeyboard,
    kRightControl = 0xa3 | PhysicalDeviceFlag::kKeyboard,
    kLeftAlt = 0xa4 | PhysicalDeviceFlag::kKeyboard,
    kRightAlt = 0xa5 | PhysicalDeviceFlag::kKeyboard,
    kBrowserBack = 0xa6 | PhysicalDeviceFlag::kKeyboard,
    kBrowserForward = 0xa7 | PhysicalDeviceFlag::kKeyboard,
    kBrowserRefresh = 0xa8 | PhysicalDeviceFlag::kKeyboard,
    kBrowserStop = 0xa9 | PhysicalDeviceFlag::kKeyboard,
    kBrowserSearch = 0xaa | PhysicalDeviceFlag::kKeyboard,
    kBrowserFavorites = 0xab | PhysicalDeviceFlag::kKeyboard,
    kBrowserHome = 0xac | PhysicalDeviceFlag::kKeyboard,
    kVolumeMute = 0xad | PhysicalDeviceFlag::kKeyboard,
    kVolumeDown = 0xae | PhysicalDeviceFlag::kKeyboard,
    kVolumeUp = 0xaf | PhysicalDeviceFlag::kKeyboard,
    kMediaNextTrack = 0xb0 | PhysicalDeviceFlag::kKeyboard,
    kMediaPreviousTrack = 0xb1 | PhysicalDeviceFlag::kKeyboard,
    kMediaStop = 0xb2 | PhysicalDeviceFlag::kKeyboard,
    kMediaPlayPause = 0xb3 | PhysicalDeviceFlag::kKeyboard,
    kLaunchMail = 0xb4 | PhysicalDeviceFlag::kKeyboard,
    kSelectMedia = 0xb5 | PhysicalDeviceFlag::kKeyboard,
    kLaunchApplication1 = 0xb6 | PhysicalDeviceFlag::kKeyboard,
    kLaunchApplication2 = 0xb7 | PhysicalDeviceFlag::kKeyboard,

    kOemSemicolon = 0xba | PhysicalDeviceFlag::kKeyboard,
    kOemPlus = 0xbb | PhysicalDeviceFlag::kKeyboard,
    kOemComma = 0xbc | PhysicalDeviceFlag::kKeyboard,
    kOemMinus = 0xbd | PhysicalDeviceFlag::kKeyboard,
    kOemPeriod = 0xbe | PhysicalDeviceFlag::kKeyboard,
    kOemQuestion = 0xbf | PhysicalDeviceFlag::kKeyboard,
    kOemTilde = 0xc0 | PhysicalDeviceFlag::kKeyboard,

    kOemOpenBrackets = 0xdb | PhysicalDeviceFlag::kKeyboard,
    kOemPipe = 0xdc | PhysicalDeviceFlag::kKeyboard,
    kOemCloseBrackets = 0xdd | PhysicalDeviceFlag::kKeyboard,
    kOemQuotes = 0xde | PhysicalDeviceFlag::kKeyboard,
    kOem8 = 0xdf | PhysicalDeviceFlag::kKeyboard,

    kOemBackslash = 0xe2 | PhysicalDeviceFlag::kKeyboard,

    kProcessKey = 0xe5 | PhysicalDeviceFlag::kKeyboard,

    kOemCopy = 0xf2 | PhysicalDeviceFlag::kKeyboard,
    kOemAuto = 0xf3 | PhysicalDeviceFlag::kKeyboard,
    kOemEnlW = 0xf4 | PhysicalDeviceFlag::kKeyboard,

    kAttn = 0xf6 | PhysicalDeviceFlag::kKeyboard,
    kCrsel = 0xf7 | PhysicalDeviceFlag::kKeyboard,
    kExsel = 0xf8 | PhysicalDeviceFlag::kKeyboard,
    kEraseEof = 0xf9 | PhysicalDeviceFlag::kKeyboard,
    kPlay = 0xfa | PhysicalDeviceFlag::kKeyboard,
    kZoom = 0xfb | PhysicalDeviceFlag::kKeyboard,

    kPa1 = 0xfd | PhysicalDeviceFlag::kKeyboard,
    kOemClear = 0xfe | PhysicalDeviceFlag::kKeyboard,
  };
}

namespace PhysicalMouseId
{
  enum PhysicalId : u64
  {
    kRelPositionX  = 0x1   | PhysicalDeviceFlag::kMouse | PhysicalDeviceFlag::kAnalog,
    kRelPositionY  = 0x2   | PhysicalDeviceFlag::kMouse | PhysicalDeviceFlag::kAnalog,
    kAbsPositionX  = 0x4   | PhysicalDeviceFlag::kMouse | PhysicalDeviceFlag::kAnalog,
    kAbsPositionY  = 0x8   | PhysicalDeviceFlag::kMouse | PhysicalDeviceFlag::kAnalog,
    kScrollWheel   = 0x10  | PhysicalDeviceFlag::kMouse | PhysicalDeviceFlag::kAnalog,
    kLeftButton    = 0x20  | PhysicalDeviceFlag::kMouse,
    kRightButton   = 0x40  | PhysicalDeviceFlag::kMouse,
    kMiddleButton  = 0x80  | PhysicalDeviceFlag::kMouse,
    kForwardButton = 0x100 | PhysicalDeviceFlag::kMouse,
    kBackButton    = 0x200 | PhysicalDeviceFlag::kMouse,
  };
}

DONT_IGNORE_RETURN bool input_map_digital(u32 action, u64 physical_id);
DONT_IGNORE_RETURN bool input_map_analog (u32 action, u64 physical_id);
bool input_unmap(u32 action);

bool input_is_keyboard_connected();
bool input_is_mouse_connected();

bool input_get_mouse_visible();
bool input_set_mouse_visible(bool visible);

struct InputState
{
  u32* action_state = nullptr;
  u32  action_count = 0;
};

// Returns false if game wants to exit
DONT_IGNORE_RETURN bool input_query_state(InputState* dst_state);
f32  input_read_analog(const InputState* state, u32 action);

// Will continually return true for every frame that a digital input is either pressed/released
bool input_pressed_continuous    (const InputState* state, u32 action);
bool input_released_continuous   (const InputState* state, u32 action);

// Only returns true on the rising/falling edge of an input
bool input_pressed_instantaneous (const InputState* state, u32 action);
bool input_released_instantaneous(const InputState* state, u32 action);


