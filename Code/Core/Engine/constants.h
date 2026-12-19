#pragma once
#include "Core/Foundation/types.h"

// These are just some global constants that are used throughout the engine

static constexpr u32 kMaxAssets    = 0x2000;

static constexpr u32 kMaxInputActions = 256;

static constexpr u32 kMaxModelSubsets = 0x800;
static constexpr u32 kMaxModelInsts   = 0x100;
static constexpr u32 kMaxLightInsts   = 0x100;
static constexpr u32 kMaxModelDraws   = kMaxModelInsts * 16;
static constexpr u32 kMaxRtInsts      = kMaxModelInsts * 16;

static constexpr u64 kVertexBufferSize = MiB(300);
static constexpr u64 kIndexBufferSize  = MiB(100);
