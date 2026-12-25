#ifndef __LIGHTING_COMMON__
#define __LIGHTING_COMMON__


#include "../include/rt_common.hlsli"
#include "../include/math.hlsli"


// One thing to note, lights are "pre-exposed" on the CPU
// before any of these computations are ever reached. This can
// make things confusing but it makes the most sense so as to not completely
// destroy precision.

// Sterdian angle
struct SterdianAngle
{
  float m_Value;
};

// Meters squared
struct MeterArea
{
  float m_Value;
};

// Lux (illuminance, lm/m^2)
// "How many photons are arriving at a surface per unit area"
template <typename T>
struct Lux_T
{
  T m_Value;

  static Lux_T<T> zero()
  {
    return (Lux_T<T>) 0;
  }

  Lux_T<T> attenuated(T atten)
  {
    Lux_T<T> ret;
    ret.m_Value = m_Value * atten;
    return ret;
  }
};

// Luminance (lm/sr/m^2)
// "How many photons are bouncing off of a surface into my eye"
template <typename T>
struct Nits_T
{
  T m_Value;

  static Nits_T<T> zero()
  {
    return (Nits_T<T>) 0;
  }

  // Luminance -> Illuminance
  // Assumes that in a hemisphere, luminance is 0 everywhere except at ω = L
  // (not suitable for area lights, only point lights)
  Lux_T<T> operator*(float NdotL)
  {
    // Let Lᵢ(ωᵢ) be the luminance in a incoming direction of light ωᵢ
    // 
    // dωᵢ has units dsr (aka differential sterdian) so if you integrate
    // ∫dωᵢ that gives you units of sr
    // 
    // Since Lᵢ(ωᵢ) is 0 everywhere except ωᵢ = L, if you do an integral
    //
    // ∫ Lᵢ(ωᵢ)(ωᵢ⋅n̂)dωᵢ = Lᵢ(L)(n⋅L̂) ∫dωᵢ
    // 
    // This gives you units of 
    //    Lᵢ(L) = nits = lm/sr/m^2
    //    (n⋅L̂) = unitless
    //    ∫dωᵢ = sr
    // so Lᵢ(L)(n⋅L̂) ∫dωᵢ = nits * sr = lm/sr/m^2 * sr = lm/m^2

    Lux_T<T> ret;
    ret.m_Value = m_Value * NdotL;
    return ret;
  }
};

// Luminous Intensity (lm/sr)
template <typename T>
struct Candela_T
{
  T m_Value;

  Nits_T<T> operator/(MeterArea area)
  {
    Nits_T<T> ret;
    ret.m_Value = m_Value / area.m_Value;
    return ret;
  }
};

// Lumens (luminous power)
// Measure of how much visible light is emitted from some light source
// If we were to say "how many photons are coming out of that light source" this would
// be the closest thing.
template <typename T>
struct Lumens_T
{
  T m_Value;

  Candela_T<T> operator/(SterdianAngle angle)
  {
    Candela_T<T> ret;
    ret.m_Value = m_Value / angle.m_Value;
    return ret;
  }

  Lux_T<T> operator/(MeterArea area)
  {
    Lux_T<T> ret;
    ret.m_Value = m_Value / area.m_Value;
    return ret;
  }
};

// BRDF
struct BRDF
{
  float3 m_Fr;
  float3 m_Fd;

  float3 get_brdf()
  {
    return m_Fr + m_Fd;
  }
};

// BTDF
struct BTDF
{
  float3 m_Value;
};

using Lux3 = Lux_T<float3>;
using Nits3 = Nits_T<float3>;
using Candela3 = Candela_T<float3>;
using Lumens3 = Lumens_T<float3>;

using Lux3f16 = Lux_T<half3>;
using Nits3f16 = Nits_T<half3>;
using Candela3f16 = Candela_T<half3>;
using Lumens3f16 = Lumens_T<half3>;

// Bidirectional scattering distribution function
// Ratio of illuminance to luminance percievable at a viewpoint
// (1/sr)
struct BSDF
{
  BRDF  m_BRDF;
  BTDF  m_BTDF;
  float m_NdotL;
  float m_NdotH;
  float m_NdotV;
  float m_LdotH;

  // Illuminance -> Luminance
  Nits3 operator*(Lux3 illuminance)
  {
    float3 bsdf             = m_BRDF.get_brdf() * m_BTDF.m_Value;

    // Amount of illuminance that is perpendicular to surface
    float3 illuminance_perp = (illuminance.m_Value * m_NdotL);
    Nits3 ret;

    // cd   = lm/sr
    // lux  = lm/m^2
    // nits = cd/m^2
    //
    //   => lux/sr = lm/(sr*m^2) = cd/m^2 = nits
    //   => nits = cd/m^2 = lux * 1/sr
    ret.m_Value = bsdf * illuminance_perp;
    return ret;
  }
};


// Shader only stuff from here on out...
#ifndef __cplusplus

float distribution_ggx(float NdotH, float roughness)
{
  float a      = roughness * roughness;
  float a2     = a * a;

  float f      = (NdotH * a2 - NdotH) * NdotH + 1.0f;
  return a2 / (f * f);
}

float geometry_smith(float NdotV, float NdotL, float roughness)
{
  float a    = roughness * roughness;
  float a2   = a * a;
  float GGXV = NdotL * sqrt((-NdotV * a2 + NdotV) * NdotV + a2);
  float GGXL = NdotV * sqrt((-NdotL * a2 + NdotL) * NdotL + a2);
  return 0.5f / (GGXV + GGXL);
}

float3 fresnel_schlick(float LdotH, float3 f0, float3 f90)
{
  return f0 + (f90 - f0) * pow(max(1.0 - LdotH, 0.001f), 5.0);
}

float frostbite_diffuse(float NdotV, float NdotL, float LdotH, float roughness)
{
  float energy_bias   = lerp(0.0f, 0.5f,         roughness);
  float energy_factor = lerp(1.0f, 1.0f / 1.51f, roughness);
  float f90           = energy_bias + 2.0f * LdotH * LdotH * roughness;
  float f0            = 1.0f;
  float light_scatter = fresnel_schlick(NdotL, f0, f90).r;
  float view_scatter  = fresnel_schlick(NdotV, f0, f90).r;
  
  return light_scatter * view_scatter * energy_factor;
}

BSDF cook_torrance_bsdf(
  float3 light_direction,
  float3 view_direction,
  float3 normal,
  float roughness,
  float metallic,
  float3 diffuse
) {
  float3 N = normal;
  float3 V = view_direction;
  float3 L = -normalize(light_direction);

  float3 H = normalize(view_direction + light_direction);

  // Make sure we don't get NaNs
  roughness = max(roughness, 0.01f);

  BSDF ret;
  ret.m_NdotV = abs(dot(N, V)) + 1e-5f;
  ret.m_NdotL = saturate(dot(N, L));
  ret.m_NdotH = saturate(dot(N, H));
  ret.m_LdotH = saturate(dot(L, H));

  // The Fresnel-Schlick approximation expects a F0 parameter which is known as the surface reflection at zero incidence
  // or how much the surface reflects if looking directly at the surface.
  //
  // The F0 varies per material and is tinted on metals as we find in large material databases.
  // In the PBR metallic workflow we make the simplifying assumption that most dielectric surfaces look visually correct with a constant F0 of 0.04.
  float3 f0          = float3(0.04, 0.04, 0.04);
  f0                 = lerp(f0, diffuse, metallic);
  float3 f90         = 1.0f;

  // Cook torrance BRDF
  float  D           = distribution_ggx(ret.m_NdotH, roughness);
  float3 F           = fresnel_schlick(ret.m_LdotH, f0, f90);
  float  G           = geometry_smith(ret.m_NdotV, ret.m_NdotL, roughness);

  // Specular
  ret.m_BRDF.m_Fr    = diffuse * ((D * G) * F) / kPI ;
  // Diffuse
  ret.m_BRDF.m_Fd    = diffuse * frostbite_diffuse(ret.m_NdotV, ret.m_NdotL, ret.m_LdotH, roughness) / kPI;

  // No transmittance
  ret.m_BTDF.m_Value = 1.0f;

  return ret;
}

BSDF lambertian_diffuse_bsdf(float3 normal, float3 light_direction, float3 diffuse)
{
  float3 N = normalize(normal);
  float3 L = -normalize(light_direction);

  BSDF ret;
  ret.m_NdotV = 0.0f;
  ret.m_NdotL = clamp(dot(N, L), 0.0f, 1.0f);
  ret.m_NdotH = 0.0f;
  ret.m_LdotH = 0.0f;

  // Entirely diffuse, no specular
  ret.m_BRDF.m_Fr = 0.0;
  ret.m_BRDF.m_Fd = diffuse / kPI;

  ret.m_BTDF.m_Value = 1.0f;

  return ret;
}

float henyey_greenstein(float VdotL, float g) 
{
  float g2 = g * g;
  return (1.0f - g2) / pow(k4PI * (1.0f + g2 - 2 * g * VdotL), 1.5f);
}

float3 get_underwater_light_direction(DirectionalLight light, float3 wave_normal)
{
  return refract(normalize(light.direction.xyz), wave_normal, 0.75f /*1.0 / 1.3333*/);
}

float3 get_underwater_light_attenuation(float3 ws_pos, float3 extinction_coeffs)
{
  float  underwater_depth      = max(0.0f, g_RenderSettings.water_level - ws_pos.y);
  float3 water_transmittance   = exp(-underwater_depth * extinction_coeffs);
  return water_transmittance;
}

Nits3 apply_underwater_scattering(
          Nits3  luminance,
          Lux3   direct_illuminance,
          float3 light_dir,
          float3 view_pos,
          float3 view_dir,
          float  view_dist,
          float  scattering_anisotropy,
          float3 scattering_coeffs,
          float3 extinction_coeffs,
          float  fog_density,
  uniform uint   caustics_bindless_index
) {
  float3 L                     = -normalize(light_dir);
  float3 ray_dir               = -view_dir;

  uint   step_count            = g_RenderSettings.scattering_step_count;
  float  dt                    = view_dist / (float)step_count;

  float  VdotL                 = dot(ray_dir, L);
  float  in_scattering_phase   = henyey_greenstein(VdotL, scattering_anisotropy);

  float  t                     = 0.5f * dt;
  float3 in_scattering         = float3(0.0f, 0.0f, 0.0f);
  float3 transmittance         = float3(1.0f, 1.0f, 1.0f);
  [loop]
  for (uint istep = 0; istep < step_count; istep++, t += dt)
  {
    if (t >= view_dist) break;

    float3 ws_pos              = view_pos + ray_dir * t;
    float  caustic_attenuation = 1.0f;
    if (caustics_bindless_index && t < 5.0f && istep < 64)
    {
      Texture2D<float4> caustics = DEREF(caustics_bindless_index);
      caustic_attenuation       += caustics.Sample(g_BilinearSamplerWrap, float2(ws_pos.xz / 4.0f) + g_ViewportBuffer.frame_id * 0.005f).x +
                                   caustics.Sample(g_BilinearSamplerWrap, float2(ws_pos.xz / 4.0f) - float2(g_ViewportBuffer.frame_id * 0.004f, g_ViewportBuffer.frame_id * 0.006f)).x;
    }

    // TODO(bshihabi): Add volumetric noise/variation in the fog
    float3 step_transmittance  = exp(-dt * extinction_coeffs * fog_density);

    float3 underwater_attenuation = get_underwater_light_attenuation(ws_pos, extinction_coeffs);

    in_scattering             += direct_illuminance.attenuated(underwater_attenuation * caustic_attenuation).m_Value * in_scattering_phase * scattering_coeffs * fog_density * transmittance * dt;
    transmittance             *= step_transmittance;
    // if (all(transmittance < 0.1f)) break;
  }

  Nits3 ret;
  ret.m_Value = luminance.m_Value * transmittance + in_scattering;
  return ret;
}

float light_visibility(
  float3 light_direction,
  float3 ws_pos,
  float3 normal,
  float t_max,
  float normal_bias
) {
  RayDesc ray;
  ray.Origin    = ws_pos + normal * normal_bias;
  ray.Direction = normalize(-light_direction);
  ray.TMin      = 0.01f;
  ray.TMax      = t_max;

#ifdef SHADER_RAYTRACE
  Payload payload = (Payload)0;
  TraceRay(
    g_AccelerationStructure,
    RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_SKIP_CLOSEST_HIT_SHADER,
    0xFF,
    0,
    0,
    0,
    ray,
    payload
  );

  return payload.t < 0.0f;
#else
  RayQuery<RAY_FLAG_CULL_NON_OPAQUE | 
           RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
           RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> query;

  query.TraceRayInline(g_AccelerationStructure, RAY_FLAG_NONE, 0xFF, ray);
  query.Proceed();

  return query.CommittedStatus() != COMMITTED_TRIANGLE_HIT;
#endif
}

#endif

#endif