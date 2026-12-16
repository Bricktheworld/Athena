#pragma once

struct Window;

bool init_engine(Window* window);
void engine_update(bool* done);
void engine_submit();
void destroy_engine();
