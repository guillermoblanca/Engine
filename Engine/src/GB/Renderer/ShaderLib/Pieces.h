#pragma once

// Shared GLSL pieces, the `lib/*` of the shader assembler (ShaderAssembler.h; registry in Shaders.h).
// Each piece is verbatim GLSL: a program that includes it is byte for byte what it was when the text was pasted in (T68, test
// shader_assembly). Only text that was identical in every program shares a piece; copies that differ stay in their program until M8
// unifies them (DESACOPLE_MATERIALES.md, sections 1.4 and 2.7).

namespace GB::Shaders::Lib
{
	// lib/scene_targets: the two color targets of the scene pass (color and its ambient part, for the SSAO).
	// Sky, PBR, Particle, Water and Grass FS.
	inline constexpr const char* SceneTargets = R"GLSL(layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outAmbient;   // the ambient (indirect) part of outColor, for the SSAO (Renderer::m_SceneAmbient)
)GLSL";

	// lib/frame: the per-frame block (render M3, T69): camera, sun, sky, fog, environment, weather, time, wind, shadow and point lights,
	// written once per frame by Renderer::Render into its upload ring and bound at FrameConstants::Binding. Mirror of GB::FrameConstants
	// (FrameConstants.h): same members, same order, std140; a change here is a change there. The members keep the names the loose uniforms
	// had, so the code that reads them did not change; only the point lights are packed (a vec3 or float array has a 16 B stride in std140).
	// Every program of the scene pass and the shadow pass (Sky, PBR, Shadow, Grass, Water, Particle); not the post-processing.
	inline constexpr const char* Frame = R"GLSL(layout(std140, binding = 0) uniform FrameBlock
{
	mat4 uViewProj;
	mat4 uInvViewProj;
	mat4 uLightVP;
	vec3 uCamPos;      float uEnvIntensity;
	vec3 uSunDir;      float uTime;           // uSunDir: the direction the light travels; uTime: Environment::Time (s)
	vec3 uSunColor;    float uShadowTexel;    // uSunColor: color * intensity; uShadowTexel: world size of one shadow map texel
	vec3 uSkyTop;      float uFogDensity;
	vec3 uSkyHorizon;  float uFogHeight;
	vec3 uSkyGround;   float uWetness;
	vec3 uFogColor;    float uSnowCover;
	vec3 uWind;        float uEnvMaxLod;
	vec3 uCamRight;    float uEnvRotation;    // uCamRight, uCamUp: the camera's axes in world space (particle billboards)
	vec3 uCamUp;       float uEnvExposure;
	vec4 uTrailRect;                          // ground marks window: center x, z, size (m), texel size (m)
	vec2 uNearFar;     float uStars;  float uCloudCover;
	int uShadowsOn;    int uPointCount;  int uOrtho;  int uHasEnvMap;
	vec4 uPointPosRadius[32];                 // xyz position, w radius (32 = Renderer::MaxPointLights)
	vec4 uPointColor[32];                     // rgb color * intensity
	int uPushCount;    float uPushBend;  float uPushDown;  float uGrassPush;   // A45: the plants pushed by bodies (lib/tree_wind)
	vec4 uPushers[16];                        // x, z, radius, strength (16 = FrameConstants::MaxPushers)
};
// The colour of the haze along a view ray (`view`: from the camera toward the point, unit): the fog's colour, warmed toward the sun by the
// light it scatters there (the aerial perspective of a clear day: bluish away from the sun, a warm glow around it). Times uEnvIntensity.
vec3 FogTint(vec3 view)
{
	float s = max(dot(view, -uSunDir), 0.0);
	return uFogColor + uSunColor * (0.05 * pow(s, 6.0) + 0.012 * s * s);
}
)GLSL";

	// lib/material: the per-material block (render M4, T36): one MaterialData per distinct material in a storage buffer at
	// MaterialData::Binding, written by the renderer's MaterialBuffer; a draw reads its entry, MATERIAL, at uMaterialId. Mirror of
	// GB::MaterialData (MaterialData.h): same members, same order, std430; the constants are its Tex*, Flag*, Layer* and Slot* (the test
	// material_block checks the offsets against the driver and these lines against the C++). PBR and Shadow VS and FS.
	inline constexpr const char* Material = R"GLSL(struct MaterialData
{
	vec4 BaseColor;     // rgb albedo, a opacity
	vec4 Emissive;      // rgb emissive, a alpha cutoff
	vec4 Surface;       // x metallic, y roughness, z ao, w occlusion strength
	vec4 Uv;            // x uv scale, y normal strength, zw normal map sign per axis
	uvec4 Tex;          // x TEX_* bits: the maps bound
	uvec4 Flags;        // x LAYER_* bits, y shading model, z alpha mode (0 opaque, 1 mask, 2 blend), w FLAG_* bits
	vec4 Wind;          // x sway, y height of full sway, z flutter
	vec4 ModelParams;   // standard: x height (displacement) scale, y cavity strength, z index of refraction, w transmission (LAYER_TRANSMISSION)
	vec4 Layer[13];     // the layers' slots (SLOT_*)
};
layout(std430, binding = 3) readonly buffer MaterialBuffer { MaterialData uMaterials[]; };
uniform int uMaterialId;
#define MATERIAL uMaterials[uMaterialId]
const uint TEX_ALBEDO = 1u;
const uint TEX_NORMAL = 2u;
const uint TEX_HEIGHT_MAP = 4u;
const uint TEX_HEIGHT = 8u;
const uint TEX_MR = 16u;
const uint TEX_OCCLUSION = 32u;
const uint TEX_EMISSIVE = 64u;
const uint TEX_MACRO = 128u;
const uint TEX_TERRAIN_NORMALS = 256u;
const uint TEX_INTERIOR = 512u;
const uint FLAG_FOLIAGE_NORMALS = 1u;
const uint FLAG_ALPHA_TO_COVERAGE = 2u;
const uint FLAG_DOUBLE_SIDED = 4u;
const uint FLAG_PUSH = 8u;
const uint FLAG_SCATTER = 16u;
const uint FLAG_SCATTER_TURN = 32u;
const uint LAYER_GRAIN = 1u;
const uint LAYER_MOSS = 2u;
const uint LAYER_SAND = 4u;
const uint LAYER_WATER_LINE = 8u;
const uint LAYER_TRAIL = 16u;
const uint LAYER_MACRO = 32u;
const uint LAYER_TRANSMISSION = 64u;
const uint LAYER_FOLIAGE = 128u;
const uint SLOT_GRAIN = 0u;        // x amount, y scale
const uint SLOT_MOSS = 1u;         // rgb color, w amount
const uint SLOT_SAND = 2u;         // rgb color, w amount
const uint SLOT_WATER_LINE = 3u;   // x water line (-1e9: none), y the sand's base height
const uint SLOT_TRAIL = 4u;        // x depth (0: none), y normal boost
const uint SLOT_TRAIL_TINT = 5u;   // rgb tint
const uint SLOT_MACRO = 6u;        // the macro map's rect
const uint SLOT_TRANSMISSION = 7u; // rgb absorption (1/m), w thickness (m)
const uint SLOT_INTERIOR = 8u;     // rgb interior tint, w strength
const uint SLOT_TRANSMISSION_EXTRA = 9u;   // x interior depth (uv), y scatter, z shadow density, w thickness variation
const uint SLOT_FOLIAGE = 10u;     // rgb transmission tint, w translucency
const uint SLOT_FOLIAGE_EXTRA = 11u;   // x colour variation, y normal blend, z macro variation, w alpha mip scale
const uint SLOT_FOLIAGE_SHADE = 12u;   // x base occlusion, y occlusion height (m), z interior occlusion, w back-light spread
const uint LAYER_SLOTS = 13u;
bool HasTex(uint bit) { return (MATERIAL.Tex.x & bit) != 0u; }
bool HasFlag(uint bit) { return (MATERIAL.Flags.w & bit) != 0u; }
)GLSL";

	// lib/sky (the old SkyCommon): procedural sky and environment map, shared by the background and image based lighting.
	// Sky, PBR, Water and Grass FS. Its values (sky colors, fog, environment map) are in lib/frame. Starts with a blank line, as SkyCommon did.
	inline constexpr const char* Sky = R"GLSL(
#include "lib/frame"

layout(binding = 9) uniform sampler2D uEnvMap;

vec2 EnvUV(vec3 d)
{
	return vec2(atan(d.z, d.x) / 6.2831853 + 0.5 + uEnvRotation, acos(clamp(d.y, -1.0, 1.0)) / 3.1415927);
}

vec3 SkyColor(vec3 d)
{
	if (uHasEnvMap != 0)
		return textureLod(uEnvMap, EnvUV(d), 0.0).rgb * uEnvExposure;
	float t = clamp(d.y, -1.0, 1.0);
	vec3 up = mix(uSkyHorizon, uSkyTop, pow(max(t, 0.0), 0.45));
	vec3 down = mix(uSkyHorizon, uSkyGround, pow(max(-t, 0.0), 0.35));
	return t >= 0.0 ? up : down;
}

// Cheap prefiltered reflection: rough surfaces see a blurred, averaged sky (a blurrier mip of the HDRI).
vec3 SkyPrefiltered(vec3 d, float roughness)
{
	if (uHasEnvMap != 0)
		return min(textureLod(uEnvMap, EnvUV(d), roughness * (0.35 + 0.65 * roughness) * uEnvMaxLod * 0.8).rgb, vec3(64.0)) * uEnvExposure;
	vec3 avg = (uSkyTop + uSkyHorizon * 2.0 + uSkyGround) * 0.25;
	return mix(SkyColor(d), avg, roughness * roughness);
}

vec3 SkyIrradiance(vec3 n)
{
	if (uHasEnvMap != 0)
		return min(textureLod(uEnvMap, EnvUV(n), max(uEnvMaxLod - 3.0, 0.0)).rgb, vec3(8.0)) * uEnvExposure;
	float h = smoothstep(-0.6, 0.6, n.y);
	vec3 skyHemisphere = mix(uSkyHorizon, uSkyTop, smoothstep(0.0, 1.0, n.y) * 0.8);
	return mix(uSkyGround, skyHemisphere, h);
}
)GLSL";

	// lib/trail_at: ground-mark lookup (footprints, tracks). Needs uTrailMap declared before it (uTrailRect is in lib/frame).
	// PBR VS and FS (through lib/object_trail) and Grass VS (with its own uniforms).
	inline constexpr const char* TrailAt = R"GLSL(#include "lib/frame"
float TrailAt(vec2 xz)
{
	float edge = max(abs(xz.x - uTrailRect.x), abs(xz.y - uTrailRect.y)) / uTrailRect.z;
	return textureLod(uTrailMap, xz / uTrailRect.z, 0.0).r * (1.0 - smoothstep(0.38, 0.5, edge));
}
)GLSL";

	// lib/object_trail: the ground-mark map of the objects, plus TrailAt (the window, uTrailRect, is in lib/frame; the material's depth, tint
	// and boost in lib/material, SLOT_TRAIL and SLOT_TRAIL_TINT). PBR VS and FS.
	inline constexpr const char* ObjectTrail = R"GLSL(layout(binding = 8) uniform sampler2D uTrailMap;
#include "lib/trail_at"
)GLSL";

	// lib/object_skin: skinning inputs and joint buffer, the instance buffer, and SkinMatrix(). Shadow and PBR VS.
	inline constexpr const char* ObjectSkin = R"GLSL(layout(location = 4) in uvec4 aJoints;
layout(location = 5) in vec4 aWeights;
layout(std430, binding = 0) readonly buffer JointBuffer { mat4 uJointMatrices[]; };
layout(std430, binding = 2) readonly buffer InstanceBuffer { mat4 uInstances[]; };
uniform int uInstanced;   // 1: one draw of many copies of the object, their matrices in uInstances (uModel unused)
uniform int uSkinned;
mat4 SkinMatrix()
{
	return aWeights.x * uJointMatrices[aJoints.x] + aWeights.y * uJointMatrices[aJoints.y]
		+ aWeights.z * uJointMatrices[aJoints.z] + aWeights.w * uJointMatrices[aJoints.w];
}
)GLSL";

	// lib/object_height: the height map of the displacement (whether it is on, TEX_HEIGHT, and its scale are in lib/material). Shadow and PBR VS.
	inline constexpr const char* ObjectHeight = R"GLSL(layout(binding = 3) uniform sampler2D uHeightMap;
)GLSL";

	// lib/tree_wind: tree and foliage sway, WindOffset(). Shadow and PBR VS. The grass wind is another formula (Grass VS).
	// The material's MATERIAL.Wind: x sway (0 = rigid; meters at the top of the object per unit of wind), y how far above w (object space)
	// the sway is full, z flutter (small fast leaf motion, meters), w the object-space height where the sway starts (0: the plants' ground).
	// A11: a negative y grows the sway downward from w (a kit piece's thatch, tied at the top, free at the eave: VisualCache). With w = 0 and
	// y > 0 the weight is the one before A11.
	inline constexpr const char* TreeWind = R"GLSL(// Tree / foliage sway: bend grows with height, a travelling gust wave, and high-frequency flutter.
#include "lib/material"
#include "lib/frame"
vec3 WindOffset(vec3 localPos, vec3 worldPos, vec3 origin)
{
	float span = MATERIAL.Wind.y < 0.0 ? min(MATERIAL.Wind.y, -1e-3) : max(MATERIAL.Wind.y, 1e-3);
	float hw = clamp((localPos.y - MATERIAL.Wind.w) / span, 0.0, 1.0);
	hw *= hw;
	float ws = length(uWind.xz);
	vec2 wd = ws > 0.01 ? uWind.xz / ws : vec2(1.0, 0.0);
	float phase = dot(origin.xz, wd) * 0.12 - uTime * (0.8 + 0.1 * ws);
	float sway = (0.05 + 0.03 * ws) * (0.75 + 0.3 * sin(phase) + 0.2 * sin(phase * 2.3 + 1.0));
	vec3 off = vec3(wd.x, 0.0, wd.y) * sway * MATERIAL.Wind.x * hw;
	float fl = MATERIAL.Wind.z * (0.35 + 0.08 * ws) * hw;
	off += vec3(sin(uTime * 4.1 + worldPos.z * 4.0), 0.4 * sin(uTime * 5.3 + worldPos.x * 3.0), sin(uTime * 3.7 + worldPos.y * 5.0)) * fl;
	// A45: a pushable plant (FLAG_PUSH) leans away from the bodies near it (uPushers), more the higher, and sinks a little with it. The lean
	// grows from nothing at the body to full at 0.4 of its radius and fades out at the radius: a smooth field, so the two sides of a blade
	// that straddles the body are not torn apart
	if (uPushCount > 0 && (MATERIAL.Flags.w & FLAG_PUSH) != 0u)
	{
		vec2 push = vec2(0.0);
		for (int i = 0; i < uPushCount; ++i)
		{
			vec2 d = worldPos.xz - uPushers[i].xy;
			float dist = length(d);
			float r = max(uPushers[i].z, 1e-3);
			push += d / max(0.4 * r, dist) * (1.0 - smoothstep(0.4 * r, r, dist)) * uPushers[i].w;
		}
		float amount = min(length(push), 1.0);
		push = amount > 1e-4 ? normalize(push) * amount : vec2(0.0);
		off += vec3(push.x * uPushBend, -amount * uPushDown, push.y * uPushBend) * hw;
	}
	return off;
}
)GLSL";

	// lib/depth: LinearDepth() from a depth-buffer value (perspective or ortho). Needs uNearFar and uOrtho (lib/frame in Particle and Water,
	// its own uniforms in Composite).
	// Composite, Particle and Water FS. AOBlur's Lin() has no ortho branch: it stays apart (M8).
	// T137: the scene depth is reversed Z in [0, 1] (Camera::GetReversedZProjection): d = 1 at the near plane, 0 at the far plane.
	inline constexpr const char* Depth = R"GLSL(float LinearDepth(float d)
{
	if (uOrtho != 0) return uNearFar.y - d * (uNearFar.y - uNearFar.x);
	return uNearFar.x * uNearFar.y / (uNearFar.x + d * (uNearFar.y - uNearFar.x));
}
)GLSL";

	// lib/brdf: PI, GGX distribution, correlated Smith visibility, Schlick Fresnel and Karis' environment BRDF. PBR FS.
	inline constexpr const char* Brdf = R"GLSL(const float PI = 3.14159265359;

float D_GGX(float NoH, float a)
{
	float a2 = a * a;
	float d = NoH * NoH * (a2 - 1.0) + 1.0;
	return a2 / (PI * d * d);
}

float V_SmithGGXCorrelated(float NoV, float NoL, float a)
{
	float a2 = a * a;
	float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
	float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
	return 0.5 / max(gv + gl, 1e-5);
}

vec3 F_Schlick(float VoH, vec3 F0) { return F0 + (1.0 - F0) * pow(clamp(1.0 - VoH, 0.0, 1.0), 5.0); }

// Karis' analytic split-sum environment BRDF.
vec3 EnvBRDFApprox(vec3 F0, float roughness, float NoV)
{
	const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
	const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
	vec4 r = roughness * c0 + c1;
	float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
	vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
	return F0 * AB.x + AB.y;
}
)GLSL";

	// lib/shadow: the 5x5 PCF sun shadow of objects, Shadow(). Needs uShadowMap and lib/frame (uShadowsOn, uLightVP, uShadowTexel).
	// PBR FS. Grass has its own 3x3 filter (GrassShadow).
	inline constexpr const char* Shadow = R"GLSL(float Shadow(vec3 worldPos, vec3 N, vec3 L)
{
	if (uShadowsOn == 0) return 1.0;
	float NoL = max(dot(N, L), 0.0);
	vec3 p = worldPos + N * uShadowTexel * (1.0 + 2.0 * (1.0 - NoL));
	vec4 lp = uLightVP * vec4(p, 1.0);
	vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
	if (c.z > 1.0 || c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0) return 1.0;
	c.z -= 0.0004;
	vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
	float sum = 0.0;
	for (int x = -2; x <= 2; ++x)
		for (int y = -2; y <= 2; ++y)
			sum += texture(uShadowMap, vec3(c.xy + vec2(x, y) * texel, c.z));
	return sum / 25.0;
}
// T128: Shadow with 9 taps two texels apart instead of 25 one apart. The comparison sampler filters 2x2 texels per tap, so the footprint
// is about the same 5x5. For the foliage program (the crowns' overdraw makes the taps most of their cost); the others keep Shadow.
float Shadow9(vec3 worldPos, vec3 N, vec3 L)
{
	if (uShadowsOn == 0) return 1.0;
	float NoL = max(dot(N, L), 0.0);
	vec3 p = worldPos + N * uShadowTexel * (1.0 + 2.0 * (1.0 - NoL));
	vec4 lp = uLightVP * vec4(p, 1.0);
	vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
	if (c.z > 1.0 || c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0) return 1.0;
	c.z -= 0.0004;
	vec2 texel = 2.0 / vec2(textureSize(uShadowMap, 0));
	float sum = 0.0;
	for (int x = -1; x <= 1; ++x)
		for (int y = -1; y <= 1; ++y)
			sum += texture(uShadowMap, vec3(c.xy + vec2(x, y) * texel, c.z));
	return sum / 9.0;
}
)GLSL";

	// lib/scatter: a tiling material without its repetition (Material::Scattered; after Mikkelsen, "Practical Real-Time Hex-Tiling", JCGT
	// 2022). The surface is a lattice of hexagons, each with a piece of the tile moved (and turned) at random; a place blends the three round it, the
	// weights sharpened so one leads and the brighter texel wins the edge (a plain mean would be a grey blur). PBR FS.
	inline constexpr const char* Scatter = R"GLSL(struct ScatterTaps { vec2 Uv[3]; vec2 Dx[3]; vec2 Dy[3]; vec2 Turn[3]; vec3 W; };
vec3 ScatterHash(ivec2 v)
{
	uvec3 h = uvec3(uint(v.x) * 1597334673u ^ uint(v.y) * 3812015801u) * uvec3(1u, 2654435769u, 2246822519u);
	h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
	return vec3(h & 0xffffffu) / 16777216.0;
}
ScatterTaps ScatterAt(vec2 uv, vec2 dx, vec2 dy, bool turned)
{
	const float size = 1.7;   // hexagons of about 0.6 of the tile: large enough for a crack or a stone to stay whole in one
	const mat2 skew = mat2(1.0, 0.0, -0.57735027, 1.15470054), back = mat2(1.0, 0.0, 0.5, 0.8660254);
	vec2 s = skew * (uv * size), base = floor(s), f = s - base;
	float z = 1.0 - f.x - f.y;
	vec2 corner[3];
	ScatterTaps t;
	if (z > 0.0) { t.W = vec3(z, f.y, f.x); corner = vec2[3](base, base + vec2(0.0, 1.0), base + vec2(1.0, 0.0)); }
	else { t.W = vec3(-z, 1.0 - f.y, 1.0 - f.x); corner = vec2[3](base + 1.0, base + vec2(1.0, 0.0), base + vec2(0.0, 1.0)); }
	for (int i = 0; i < 3; ++i)
	{
		vec3 h = ScatterHash(ivec2(corner[i]));
		vec2 middle = back * corner[i] / size;
		float a = turned ? h.z * 6.2831853 : 0.0;
		t.Turn[i] = vec2(cos(a), sin(a));
		mat2 r = mat2(t.Turn[i].x, t.Turn[i].y, -t.Turn[i].y, t.Turn[i].x);
		t.Uv[i] = r * (uv - middle) + middle + h.xy;
		t.Dx[i] = r * dx;
		t.Dy[i] = r * dy;
	}
	return t;
}
vec4 ScatterAlbedo(sampler2D map, inout ScatterTaps t)
{
	vec4 c[3];
	for (int i = 0; i < 3; ++i) c[i] = textureGrad(map, t.Uv[i], t.Dx[i], t.Dy[i]);
	const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
	vec3 lum = vec3(dot(c[0].rgb, luma), dot(c[1].rgb, luma), dot(c[2].rgb, luma));
	t.W = pow(t.W, vec3(7.0)) * mix(vec3(1.0), lum / max(max(lum.x, max(lum.y, lum.z)), 1e-3), 0.6);   // (every other map uses these weights: they stay one surface)
	t.W /= t.W.x + t.W.y + t.W.z;
	return c[0] * t.W.x + c[1] * t.W.y + c[2] * t.W.z;
}
vec4 ScatterMap(sampler2D map, ScatterTaps t)
{
	return textureGrad(map, t.Uv[0], t.Dx[0], t.Dy[0]) * t.W.x + textureGrad(map, t.Uv[1], t.Dx[1], t.Dy[1]) * t.W.y + textureGrad(map, t.Uv[2], t.Dx[2], t.Dy[2]) * t.W.z;
}
vec3 ScatterNormal(sampler2D map, ScatterTaps t)   // its slopes, turned back with their piece
{
	vec2 slope = vec2(0.0);
	for (int i = 0; i < 3; ++i)
	{
		vec3 n = textureGrad(map, t.Uv[i], t.Dx[i], t.Dy[i]).xyz * 2.0 - 1.0;
		vec2 d = n.xy / max(n.z, 0.05), r = t.Turn[i];
		slope += t.W[i] * vec2(dot(d, r), dot(d, vec2(-r.y, r.x)));
	}
	return normalize(vec3(slope, 1.0));
}
)GLSL";
	// lib/noise_pbr: value noise 2D/3D and FBM3 with PBR's names (PHash, PNoise, PHash3, PNoise3). PBR FS.
	// Sky (SHash, SNoise) and Water (Hash, Noise) have the same formulas under other names: unified in M8.
	inline constexpr const char* NoisePbr = R"GLSL(float PHash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float PNoise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(PHash(i), PHash(i + vec2(1, 0)), f.x), mix(PHash(i + vec2(0, 1)), PHash(i + vec2(1, 1)), f.x), f.y);
}
float PHash3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float PNoise3(vec3 p)
{
	vec3 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(PHash3(i), PHash3(i + vec3(1, 0, 0)), f.x), mix(PHash3(i + vec3(0, 1, 0)), PHash3(i + vec3(1, 1, 0)), f.x), f.y),
	           mix(mix(PHash3(i + vec3(0, 0, 1)), PHash3(i + vec3(1, 0, 1)), f.x), mix(PHash3(i + vec3(0, 1, 1)), PHash3(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
float FBM3(vec3 p) { return PNoise3(p) * 0.55 + PNoise3(p * 2.07 + 3.1) * 0.3 + PNoise3(p * 4.3 + 7.7) * 0.15; }
)GLSL";

	// lib/foliage (T46): what leaves and grass share (MATERIALES.md, "Follaje"). PBR FS (LAYER_FOLIAGE) and Grass FS (its uniforms).
	// - FoliageVary: the colour of one instance of a plant, from a hash of its origin in the world: hue turned around the grey axis (mostly
	//   toward yellow, some toward a deeper green), saturation down toward olive, and brightness up or down, by `amount`;
	//   and, by `macro`, a low-frequency world patch between a
	//   yellowish and an olive green. Self-contained (its own hash, not lib/noise_pbr's, which the grass does not have).
	// - FoliageThrough: how much of the sun gets through a leaf toward the eye, before its tint and shadow: a lobe around the sun seen
	//   through the leaf (V . -L) and a diffuse part on the face away from the sun (-N . L), as a wrap.
	inline constexpr const char* Foliage = R"GLSL(float FHash3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float FNoise2(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(FHash3(vec3(i, 0.0)), FHash3(vec3(i + vec2(1, 0), 0.0)), f.x), mix(FHash3(vec3(i + vec2(0, 1), 0.0)), FHash3(vec3(i + vec2(1, 1), 0.0)), f.x), f.y);
}
vec3 FoliageVary(vec3 c, vec3 origin, vec3 world, float amount, float macro)
{
	if (amount > 0.0)
	{
		float h1 = FHash3(origin * 1.37 + 0.11), h2 = FHash3(origin.zxy * 2.11 + 5.3), h3 = FHash3(origin.yzx * 3.07 + 9.1);
		float a = (0.3 - h1) * amount * 0.55;   // radians around the grey axis: negative turns green toward yellow, positive toward a deeper green
		const vec3 k = vec3(0.57735027);
		c = c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
		float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
		c = mix(vec3(lum), c, 1.0 - h2 * amount * 0.45);   // only toward grey (olive): more saturation pushed a green's blue below zero (lime)
		c *= 1.0 + (h3 - 0.5) * amount * 0.7;
	}
	if (macro > 0.0)
	{
		float m = FNoise2(world.xz * 0.07) * 0.65 + FNoise2(world.xz * 0.19 + 7.0) * 0.35;
		vec3 patchTint = mix(vec3(1.06, 1.02, 0.9), vec3(0.86, 0.87, 0.8), smoothstep(0.3, 0.7, m));
		c *= mix(vec3(1.0), patchTint, macro);
	}
	return max(c, vec3(0.0));
}
// T128: FoliageVary in two parts the PBR VS works out, so the FS only multiplies:
// max(FoliagePatchTint(world, macro) * (FoliageInstanceMatrix(origin, amount) * c), 0) == FoliageVary(c, origin, world, amount, macro).
// The hue turn, the saturation and the brightness are linear in the colour and depend only on the origin: one matrix per instance (flat).
// The macro patch depends only on the world position, at the scale of tens of metres: per vertex.
mat3 FoliageInstanceMatrix(vec3 origin, float amount)
{
	if (amount <= 0.0)
		return mat3(1.0);
	float h1 = FHash3(origin * 1.37 + 0.11), h2 = FHash3(origin.zxy * 2.11 + 5.3), h3 = FHash3(origin.yzx * 3.07 + 9.1);
	float a = (0.3 - h1) * amount * 0.55;
	const vec3 k = vec3(0.57735027);
	float ca = cos(a), sa = sin(a);
	mat3 R = ca * mat3(1.0) + sa * mat3(0.0, k.z, -k.y, -k.z, 0.0, k.x, k.y, -k.x, 0.0) + (1.0 - ca) * outerProduct(k, k);   // cross(k, c) as a matrix
	float s = 1.0 - h2 * amount * 0.45;   // only ever toward grey: more saturation pushed a green's blue below zero (lime)
	mat3 S = s * mat3(1.0) + (1.0 - s) * outerProduct(vec3(1.0), vec3(0.2126, 0.7152, 0.0722));   // mix(vec3(lum), c, s)
	return (1.0 + (h3 - 0.5) * amount * 0.7) * S * R;
}
vec3 FoliagePatchTint(vec3 world, float macro)
{
	if (macro <= 0.0)
		return vec3(1.0);
	float m = FNoise2(world.xz * 0.07) * 0.65 + FNoise2(world.xz * 0.19 + 7.0) * 0.35;
	return mix(vec3(1.0), mix(vec3(1.06, 1.02, 0.9), vec3(0.86, 0.87, 0.8), smoothstep(0.3, 0.7, m)), macro);
}
float FoliageThrough(vec3 N, vec3 V, vec3 L)
{
	return pow(clamp(dot(V, -L), 0.0, 1.0), 4.0) * 3.0 + clamp(dot(-N, L), 0.0, 1.0);
}
)GLSL";

	// lib/water_waves: the four Gerstner waves of WaterSurface::HeightAt. Water VS and FS. The @WAVESET@ line is replaced
	// after assembly by InjectWaveSet (World/Water/WaterWaves.h) with the wave constants.
	inline constexpr const char* WaterWaves = R"GLSL(
#include "lib/frame"
uniform vec2 uWaveDir;
uniform float uWaveHeight;
uniform float uWaveLength;
uniform float uSteep;
uniform float uChop;

@WAVESET@

// xz offset in .xz, height in .y; the surface slope (dh/dx, dh/dz) in `slope`. `fade` removes the small waves with distance.
vec3 Waves(vec2 p, float fade, out vec2 slope)
{
	vec3 o = vec3(0.0);
	slope = vec2(0.0);
	for (int i = 0; i < 4; ++i)
	{
		float c = cos(kAngle[i]), s = sin(kAngle[i]);
		vec2 d = vec2(uWaveDir.x * c - uWaveDir.y * s, uWaveDir.x * s + uWaveDir.y * c);
		float k = 6.2831853 / (uWaveLength * kLen[i]);
		float amp = uWaveHeight * kAmp[i] * (i == 0 ? 1.0 : uChop * mix(1.0, fade, float(i) / 3.0));
		float ph = k * dot(d, p) - k * sqrt(9.81 / k) * uTime;
		float sn = sin(ph), cs = cos(ph);
		float q = uSteep / max(k * uWaveHeight * 4.0, 1e-3);   // keeps loops from forming
		q = min(q, 1.0) * 0.5;
		o.xz += d * (q * amp * cs);
		o.y += amp * sn;
		slope += d * (amp * k * cs);
	}
	return o;
}
)GLSL";

	// lib/terrain_layers (T115, render.md "Terreno por capas de material"): the material layers of a partition terrain, for the PBR FS of the
	// Renderer's terrain program (GB_TERRAIN_LAYERS; TerrainGpu makes the maps, Material::TerrainLayers). TerrainLayersAt reads the 13 weights
	// at the point (through a gentle warp, so the grid of the samples draws no straight edges), keeps the three largest, looks each kind's
	// material up (from above, or along the three axes for the walls: cliff, rock), and blends them by weight and height: the higher parts of
	// a material win the edge (the pebbles over the mud, the rock through the snow), harder the higher the layers' contrast. What the macro map
	// adds beyond the layers' flat colours (the CPU's patches, a trail the editor tinted in) modulates the result inside a layer, never across
	// an edge. Cost by distance: up to 50 m three layers; to 340 m two; beyond 340 m the macro map alone.
	// T132: the kinds seen from above whose tiles show a lattice (scree, gravel: flag 2 of uLayerParams.y) are broken at every distance: a
	// smooth noise of ~2.5 tiles cut into 8 levels gives each level its own offset and turn, and a pixel reads two variants only in the band
	// where the level changes (the higher one wins the middle, as the blocks lie on each other). Every other kind reads one lookup (the
	// triplanar ones too: the variants there, three projections of them, slowed the whole program by half; measured). The kinds of little
	// relief (flag 4: grass, dry grass, forest floor, wet grass) read no surface map: flat, at their mean roughness (uLayerParams.w).
	// Units 14-16: the base PBR program binds 0-13; this program compiles the transmission out (three samplers fewer).
	inline constexpr const char* TerrainLayers = R"GLSL(#include "lib/frame"
#include "lib/noise_pbr"
layout(binding = 14) uniform sampler2DArray uSplat;          // the weights by heightmap sample: kind k in channel k % 4 of layer k / 4
layout(binding = 15) uniform sampler2DArray uLayerAlbedo;    // by kind: rgb albedo, a height
layout(binding = 16) uniform sampler2DArray uLayerSurface;   // by kind: rg normal xy, b roughness, a occlusion
uniform vec4 uSplatRect;          // xy the first sample's position, z the spacing, w the resolution
uniform vec4 uLayerParams[13];    // by kind: x 1 / metres per tile, y flags (1 triplanar, 2 broken tiles, 4 no surface map), z edge contrast, w roughness without a surface map
uniform vec4 uLayerMacro[13];     // by kind: rgb the flat colour the macro map paints for it (linear)

struct TerrainSurface { vec3 Albedo; vec3 N; float Roughness; float AO; };

bool TlFlag(int kind, int flag) { return (int(uLayerParams[kind].y + 0.5) & flag) != 0; }

// A surface texel's normal as the height's slopes along its u and v (-dh/du, -dh/dv)
vec2 TlSlope(vec4 s)
{
	vec2 n = s.rg * 2.0 - 1.0;
	return n / max(sqrt(max(1.0 - dot(n, n), 0.0)), 0.2);
}

// One lookup of a kind's maps at uv (tiles; dx, dy its screen derivatives), the uv moved and turned by variant `level` (level < 0: as it
// is). slope: along the uv given.
void TlRead(float layer, vec2 uv, vec2 dx, vec2 dy, float level, bool bare, float rough, out vec4 albedo, out vec4 surface, out vec2 slope)
{
	mat2 R = mat2(1.0);
	if (level >= 0.0)
	{
		uv += fract(sin(vec2(12.9898, 78.233) * (level + 1.0) + layer) * 43758.5453);
		float a = level * 2.39996323;   // (the golden angle: no two of the 8 alike)
		float c = cos(a), s = sin(a);
		R = mat2(c, s, -s, c);
		uv = R * uv; dx = R * dx; dy = R * dy;
	}
	albedo = textureGrad(uLayerAlbedo, vec3(uv, layer), dx, dy);
	if (bare) { surface = vec4(0.5, 0.5, rough, 1.0); slope = vec2(0.0); return; }
	surface = textureGrad(uLayerSurface, vec3(uv, layer), dx, dy);
	slope = transpose(R) * TlSlope(surface);
}

// A kind's maps at uv, its tiles broken when `vary` (see above): the variant of the noise's level, two of them in the band between levels
void TlLookup(int kind, vec2 uv, vec2 dx, vec2 dy, bool vary, out vec4 albedo, out vec4 surface, out vec2 slope)
{
	float layer = float(kind);
	bool bare = TlFlag(kind, 4);   // (no surface map)
	float rough = uLayerParams[kind].w;
	// (two call sites of TlRead only: every one more is inlined and the registers it takes slow the whole program, not just the pixels
	// that read it; measured, T132)
	float level = -1.0, t = 0.0;
	if (vary)
	{
		float k = PNoise(uv * 0.4 + layer * 7.13) * 8.0;
		level = floor(k);
		t = smoothstep(0.35, 0.65, k - level);
	}
	TlRead(layer, uv, dx, dy, t >= 1.0 ? level + 1.0 : level, bare, rough, albedo, surface, slope);
	if (t <= 0.0 || t >= 1.0) return;
	vec4 a1, s1;
	vec2 l1;
	TlRead(layer, uv, dx, dy, level + 1.0, bare, rough, a1, s1, l1);
	// the higher of the two takes the middle of the band (0 and 1 at its ends: no seam where one lookup takes over)
	float b = clamp(t + (a1.a - albedo.a) * 4.0 * t * (1.0 - t), 0.0, 1.0);
	albedo = mix(albedo, a1, b);
	surface = mix(surface, s1, b);
	slope = mix(slope, l1, b);
}

// One kind from above at world xz (gx, gy: the screen derivatives of xz): albedo and height, surface, and slopes along world x and z
void TlPlanar(int kind, vec2 xz, vec2 gx, vec2 gy, out vec4 albedo, out vec4 surface, out vec3 pert)
{
	float scale = uLayerParams[kind].x;
	vec2 slope;
	TlLookup(kind, xz * scale, gx * scale, gy * scale, TlFlag(kind, 2), albedo, surface, slope);
	pert = vec3(slope.x, 0.0, slope.y);
}

// One kind along the three axes (walls): each projection weighted by how much the surface faces it; v runs up the walls
void TlTriplanar(int kind, vec3 p, vec3 n, vec3 gx, vec3 gy, out vec4 albedo, out vec4 surface, out vec3 pert)
{
	float scale = uLayerParams[kind].x;
	// (T132: a sharper blend than pow(|n|, 4): most pixels read one or two projections)
	vec3 w = max(abs(n) - 0.3, 0.0);
	w *= w;
	w /= dot(w, vec3(1.0));
	albedo = vec4(0.0); surface = vec4(0.0); pert = vec3(0.0);
	float sx = n.x < 0.0 ? -1.0 : 1.0, sz = n.z < 0.0 ? -1.0 : 1.0;
	float used = 0.0;
	vec4 a, s;
	vec2 sl;
	if (w.x > 0.03)
	{
		TlLookup(kind, vec2(p.z * sx, p.y) * scale, vec2(gx.z * sx, gx.y) * scale, vec2(gy.z * sx, gy.y) * scale, false, a, s, sl);
		albedo += a * w.x;
		surface += s * w.x;
		pert += (vec3(0.0, 0.0, sx) * sl.x + vec3(0.0, 1.0, 0.0) * sl.y) * w.x;
		used += w.x;
	}
	if (w.z > 0.03)
	{
		TlLookup(kind, vec2(-p.x * sz, p.y) * scale, vec2(-gx.x * sz, gx.y) * scale, vec2(-gy.x * sz, gy.y) * scale, false, a, s, sl);
		albedo += a * w.z;
		surface += s * w.z;
		pert += (vec3(-sz, 0.0, 0.0) * sl.x + vec3(0.0, 1.0, 0.0) * sl.y) * w.z;
		used += w.z;
	}
	if (w.y > 0.03)
	{
		TlLookup(kind, p.xz * scale, gx.xz * scale, gy.xz * scale, false, a, s, sl);
		albedo += a * w.y;
		surface += s * w.y;
		pert += vec3(sl.x, 0.0, sl.y) * w.y;
		used += w.y;
	}
	float inv = 1.0 / max(used, 1e-4);
	albedo *= inv; surface *= inv; pert *= inv;
}

// pos: the world position; N: the smooth ground normal; macro: the macro map's colour there (linear)
TerrainSurface TerrainLayersAt(vec3 pos, vec3 N, vec3 macro)
{
	// (the derivatives in uniform control flow: the lookups below are in branches)
	vec3 gx = dFdx(pos), gy = dFdy(pos);
	float dist = length(pos - uCamPos);
	bool closeUp = dist < 90.0;
	// Far away (300 m and beyond) the ground is the macro map, as the terrain was before the layers (it paints every layer's flat colour,
	// the snow's edge and the trails): no lookup at all; over 280-340 m the layers fade into it.
	float toMacro = smoothstep(280.0, 340.0, dist);
	TerrainSurface o;
	o.Albedo = macro; o.N = N; o.Roughness = 0.9; o.AO = 1.0;
	if (toMacro >= 1.0) return o;

	// The weights, through a warp of about a sample (its fine octave only close up)
	vec2 cell = (pos.xz - uSplatRect.xy) / uSplatRect.z;
	vec2 warp = vec2(PNoise(pos.xz * 0.09), PNoise(pos.xz * 0.09 + 31.7)) - 0.5;
	if (closeUp) warp += (vec2(PNoise(pos.xz * 0.31 + 3.3), PNoise(pos.xz * 0.31 + 11.9)) - 0.5) * 0.5;
	vec2 uv = (cell + warp * 1.4 + 0.5) / uSplatRect.w;
	// (level 0: after the far return this is not uniform control flow; within 340 m a sample of a few metres is bigger than a pixel anyway)
	vec4 s0 = textureLod(uSplat, vec3(uv, 0.0), 0.0), s1 = textureLod(uSplat, vec3(uv, 1.0), 0.0), s2 = textureLod(uSplat, vec3(uv, 2.0), 0.0), s3 = textureLod(uSplat, vec3(uv, 3.0), 0.0);
	float w[13] = float[13](s0.x, s0.y, s0.z, s0.w, s1.x, s1.y, s1.z, s1.w, s2.x, s2.y, s2.z, s2.w, s3.x);

	// The three largest, and the flat colour the macro map has there
	int ids[3] = int[3](2, 2, 2);
	float ws[3] = float[3](0.0, 0.0, 0.0);
	vec3 flatColor = vec3(0.0);
	float total = 0.0, total2 = 0.0;
	for (int k = 0; k < 13; ++k)
	{
		float v = w[k];
		flatColor += uLayerMacro[k].rgb * (v * v);   // (squared, as Terrain::PaintPartition weighs the layers: the same blend as the macro map's)
		total += v;
		total2 += v * v;
		if (v > ws[2])
		{
			if (v > ws[1])
			{
				ws[2] = ws[1]; ids[2] = ids[1];
				if (v > ws[0]) { ws[1] = ws[0]; ids[1] = ids[0]; ws[0] = v; ids[0] = k; }
				else { ws[1] = v; ids[1] = k; }
			}
			else { ws[2] = v; ids[2] = k; }
		}
	}
	flatColor /= max(total2, 1e-6);
	float top = max(ws[0] + ws[1] + ws[2], 1e-4);
	float wmax = ws[0] / max(total, 1e-4);
	float contrast = 0.0;
	for (int i = 0; i < 3; ++i) { ws[i] /= top; contrast += ws[i] * uLayerParams[ids[i]].z; }
	if (ws[0] <= 0.0) { ws[0] = 1.0; }   // (no weight at all, outside the samples: grass)

	// Each one's material, and the height blend
	vec4 A[3], S[3];
	vec3 P[3];
	float score[3];
	float best = -1e9;
	for (int i = 0; i < 3; ++i)
	{
		A[i] = vec4(0.0); S[i] = vec4(0.0); P[i] = vec3(0.0); score[i] = -1e9;
		if (ws[i] <= 0.003 || (i == 2 && (dist > 50.0 || ws[2] < 0.1))) continue;   // (the third only within 50 m and where it shows)
		int kind = ids[i];
		if (TlFlag(kind, 1)) TlTriplanar(kind, pos, N, gx, gy, A[i], S[i], P[i]);
		else TlPlanar(kind, pos.xz, gx.xz, gy.xz, A[i], S[i], P[i]);
		score[i] = ws[i] + (A[i].a - 0.5) * 0.6 * min(ws[i] * 4.0, 1.0);
		best = max(best, score[i]);
	}
	float depth = mix(0.30, 0.05, contrast);
	float b[3];
	float bsum = 0.0;
	for (int i = 0; i < 3; ++i) { b[i] = max(score[i] - (best - depth), 0.0); bsum += b[i]; }
	TerrainSurface layered;
	layered.Albedo = vec3(0.0); layered.Roughness = 0.0; layered.AO = 0.0;
	vec3 pert = vec3(0.0);
	for (int i = 0; i < 3; ++i)
	{
		float k = b[i] / max(bsum, 1e-5);
		layered.Albedo += A[i].rgb * k;
		layered.Roughness += S[i].b * k;
		layered.AO += S[i].a * k;
		pert += P[i] * k;
	}
	pert -= N * dot(pert, N);
	layered.N = normalize(N + pert);

	// The macro map's own detail (its colour over the layers' flat colours there), where one layer leads
	vec3 ratio = clamp(macro / max(flatColor, vec3(1e-3)), vec3(0.45), vec3(3.0));   // (wide enough for a zone's tint: the steppe's straw, the reg's rust)
	layered.Albedo *= mix(vec3(1.0), ratio, 0.85 * smoothstep(0.05, 0.35, wmax));   // (between layers too: a zone's tint where its ground is mixed)
	// The forest seen from afar is its canopy (the macro map paints it where the trees are no longer drawn), not the floor under them
	float canopy = smoothstep(60.0, 220.0, dist);
	layered.Albedo = mix(layered.Albedo, macro, canopy * clamp(w[5] / max(total, 1e-4), 0.0, 1.0));

	o.Albedo = mix(layered.Albedo, o.Albedo, toMacro);
	o.N = normalize(mix(layered.N, o.N, toMacro));
	o.Roughness = mix(layered.Roughness, o.Roughness, toMacro);
	o.AO = mix(layered.AO, o.AO, toMacro);
	return o;
}
)GLSL";
}
