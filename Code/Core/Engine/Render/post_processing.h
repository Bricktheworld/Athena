#pragma once
#include "Core/Engine/Render/renderer.h"

void render_handler_downsample_aa(const RenderEntry* entries, u32 entry_count);
void render_handler_tonemapping  (const RenderEntry* entries, u32 entry_count);
