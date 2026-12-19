#pragma once

struct Window;
struct InputState;

bool init_engine(Window* window);
void engine_update();
// This function blocks and does frame pacing for you as well. Do this as late in the game loop as possible
// to reduce input latency
void engine_query_input(InputState* dst_state, bool* done);
void engine_submit();
void destroy_engine();
