#pragma once

enum struct KeyboardInput
{
  kKey_W,
  kKey_A,
  kKey_S,
  kKey_D,
  kKey_E,
  kKey_Q,
};

bool init_input();

bool is_key_pressed(KeyboardInput key);
