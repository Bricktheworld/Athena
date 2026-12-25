#include "../interlop.hlsli"
#include "../root_signature.hlsli"
#include "../Include/rt_common.hlsli"
#include "../Include/standard_brdf_common.hlsli"
#include "../Include/math.hlsli"
#include "../Include/debug_draw.hlsli"

ConstantBuffer<StandardBrdfSrt> g_Srt : register(b0);

[RootSignature(BINDLESS_ROOT_SIGNATURE)]
[numthreads(8, 8, 1)]
void CS_StandardBrdf(uint2 dispatch_thread_id : SV_DispatchThreadID)
{
  Texture2D<uint>                     gbuffer_material_ids     = DEREF(g_Srt.gbuffer_material_ids);
  Texture2D<unorm float4>             gbuffer_diffuse_metallic = DEREF(g_Srt.gbuffer_diffuse_rgb_metallic_a);
  Texture2D<float4>                   gbuffer_normal_roughness = DEREF(g_Srt.gbuffer_normal_rgb_roughness_a);
  Texture2D<float>                    gbuffer_depth            = DEREF(g_Srt.gbuffer_depth);

  StructuredBuffer<DiffuseGiProbe>    diffuse_gi_probes        = DEREF(g_Srt.diffuse_gi_probes);
  Texture2DArray<u32>                 diffuse_gi_page_table    = DEREF(g_Srt.diffuse_gi_page_table);

  RWTexture2D<float4>                 render_target            = DEREF(g_Srt.render_target);

  DirectionalLight                    directional_light        = g_ViewportBuffer.directional_light;

  float2 screen_size;
  gbuffer_depth.GetDimensions(screen_size.x, screen_size.y);


  float3 view_pos  = g_ViewportBuffer.camera_world_pos.xyz;
  float  depth     = gbuffer_depth[dispatch_thread_id];
  float3 ws_pos    = screen_to_world(float3(float2(dispatch_thread_id) + 0.5f, max(depth, 0.001f)), screen_size).xyz;
  float3 cws_pos   = ws_pos - view_pos;
  float  view_dist = length(cws_pos);
  float3 view_dir  = normalize(-cws_pos);

  // Light direction coming _from_ the light
  float3 light_dir = refract(normalize(directional_light.direction.xyz), float3(0.0f, 1.0f, 0.0f), 0.75f);

  Lux3   directional_illuminance;
         directional_illuminance.m_Value = directional_light.illuminance * directional_light.diffuse.rgb;

  float3 extinction_coeffs        = g_RenderSettings.extinction_coeffs;
  float3 scattering_coeffs        = g_RenderSettings.scattering_coeffs;
  float  fog_density              = g_RenderSettings.fog_density;
  float  scattering_anisotropy    = g_RenderSettings.scattering_anisotropy;

  Nits3  direct_luminance         = Nits3::zero();
  Nits3  indirect_luminance       = Nits3::zero();
  uint   material_id              = gbuffer_material_ids[dispatch_thread_id];
  if (material_id != 0)
  {
    float3 diffuse      = gbuffer_diffuse_metallic[dispatch_thread_id].rgb;
    float  roughness    = gbuffer_normal_roughness[dispatch_thread_id].a;
    float  metallic     = gbuffer_diffuse_metallic[dispatch_thread_id].a;
    float3 normal       = normalize(gbuffer_normal_roughness[dispatch_thread_id].xyz);


    float shadow_atten = light_visibility(
      light_dir,
      ws_pos + normal * 0.1f,
      normal,
      1e27f,
      0.001f
    );

    float3 caustic_attenuation = 1.0f;
    float  caustic_intensity   = (float)get_underwater_light_attenuation(ws_pos, 0.3f);
    if (g_Srt.caustics && caustic_intensity > 0.02f)
    {
      Texture2D<float4> caustics = DEREF(g_Srt.caustics);
      float  t                   = g_ViewportBuffer.frame_id;
      float3 wave_distort        = 0.0f;
      if (g_Srt.wave_normals)
      {
        Texture2D<float4> wave_normals     = DEREF(g_Srt.wave_normals);
        float2            wave_uv          = ws_pos.xz / 2.8f;
                          wave_uv         += float2(0.1f, 0.5f) * t * 0.007f;
                          wave_distort     = wave_normals.Sample(g_BilinearSamplerWrap, wave_uv).xyz * 2.0f - 1.0f;
                          wave_distort.xz *= 0.0f;
      }
      float3 chroma_dispersion   = float3(0.0025f, 0.0f, -0.0025f);
      const uint kSampleCount    = 2;
      float2 uvs[] =
      { 
        ws_pos.xz / 7.6f + float2( 0.1f, 0.9f) * t * 0.005f, 
        ws_pos.xz / 9.0f + float2(-0.7f, 0.3f) * t * 0.003f
      };
      [unroll]
      for (uint isample = 0; isample < kSampleCount; isample++)
      {
        float3 sample            = caustics.Sample(g_BilinearSamplerWrap, uvs[isample] + chroma_dispersion.x + wave_distort.xz).x;
               sample           += ddx(sample.rgb) * float3(-5.0f, 0.0f, 5.0f);
        caustic_attenuation     += sample * caustic_intensity * wave_distort.y;
      }
    }

    float3 underwater_attenuation = get_underwater_light_attenuation(ws_pos, extinction_coeffs);

    BSDF   directional_bsdf   = cook_torrance_bsdf(light_dir, view_dir, normal, roughness, metallic, diffuse);
           direct_luminance   = directional_bsdf * directional_illuminance.attenuated(shadow_atten * underwater_attenuation * caustic_attenuation);

    bool   is_hovering_debug_mouse = all((uint2)(g_RenderSettings.mouse_pos * screen_size) == dispatch_thread_id);

    if (!g_RenderSettings.disable_diffuse_gi)
    {
      float2 screen_uvs       = (float2(dispatch_thread_id) + 0.5f) / 128.0f;
      float blue_noise        = g_BlueNoiseUnorm.Sample(g_PointSamplerWrap, float3(screen_uvs, g_ViewportBuffer.frame_id % 64));
      indirect_luminance      = sample_indirect_luminance(ws_pos, normal, diffuse, diffuse_gi_page_table, diffuse_gi_probes, blue_noise, is_hovering_debug_mouse && g_RenderSettings.debug_gi_sample_probes);
    }
  }

  // Apply underwater scattering
  direct_luminance          = apply_underwater_scattering(direct_luminance, directional_illuminance, light_dir, view_pos, view_dir, view_dist, scattering_anisotropy, scattering_coeffs, extinction_coeffs, fog_density, 0);

  Nits3 luminance;
  luminance.m_Value         = direct_luminance.m_Value + indirect_luminance.m_Value;

  float3 display_output     = luminance.m_Value;

  render_target[dispatch_thread_id] = float4(display_output, 1.0f);
}