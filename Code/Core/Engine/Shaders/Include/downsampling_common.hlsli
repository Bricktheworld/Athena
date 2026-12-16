#pragma once

struct DownsampleQtrFloat4SRT
{
  Texture2DPtr<Vec4>   src;
  RWTexture2DPtr<Vec4> dst;
};
