#pragma once

struct DoFCocSrt
{
  Texture2DPtr<float4>   hdr_buffer;
  Texture2DPtr<float>    depth_buffer;
  RWTexture2DPtr<float4> color_coc_half;

  f32 z_near;
};

struct DoFGenerateTilesSrt
{
  Texture2DPtr<float4>   color_coc_half;
  RWTexture2DPtr<float2> coc_tiles;
};

struct DoFDilateTilesSrt
{
  Texture2DPtr<float2>   coc_tiles;
  RWTexture2DPtr<float2> coc_tiles_dilated;
};

struct DoFBokehBlurSrt
{
  Texture2DPtr<float4>   color_coc_half;
  Texture2DPtr<float2>   coc_tiles;

  RWTexture2DPtr<float4> dst;

  f32                    z_near;
  u32                    sample_count;

  u32                    is_background;
};

struct DoFCompositeSrt
{
  Texture2DPtr<float4>   full_buffer;

  Texture2DPtr<float4>   foreground_half;
  Texture2DPtr<float4>   background_half;

  RWTexture2DPtr<float4> render_target;
};
