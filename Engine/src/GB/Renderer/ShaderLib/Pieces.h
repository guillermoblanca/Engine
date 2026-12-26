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

	// lib/frame: the per-frame block (render M3, T69): camera, sun, sky, fog, environment, weather, time, wind and shadow,
	// written once per frame by Renderer::Render into its upload ring and bound at FrameConstants::Binding. Mirror of GB::FrameConstants
	// (FrameConstants.h): same members, same order, std140; a change here is a change there. The members keep the names the loose uniforms
	// had, so the code that reads them did not change.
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
	int uPushCount;    float uPushBend;  float uPushDown;  float uGrassPush;   // A45: the plants pushed by bodies (lib/tree_wind)
	vec4 uPushers[16];                        // x, z, radius, strength (16 = FrameConstants::MaxPushers)
	mat4 uCascadeVP[3];                       // the sun's shadow in cascades (ShadowCascades.h), near to far, side by side in one map
	vec4 uCascade[3];                         // x texel (m), y depth bias, z where it starts across the map, w its share of it
	int uCascadeCount;                        // 0: one map, uLightVP
	int uGrassLamps;                          // 1: the point lights light the grass
	vec4 uFieldRect;                          // the light field (LightField.h): corner x, z, 1 / size; z 0: none
	vec4 uFieldAmount;                        // rgb what its bounced light is worth, a how much it hides the sky
	vec4 uEnvTint;                            // the environment map's colour
	vec4 uEnvNext;                            // the one that comes in over it: rotation, exposure, levels more than the first, share (0: none)
	vec4 uEnvNextTint;
	vec4 uSkySun;  vec4 uSkySunLight;         // the sun as it is seen: toward it (w 1: draw the bodies where they stand), its light
	vec4 uSkyMoon; vec4 uSkyMoonLight;
	vec4 uHaze;                               // more fog round the eye: x density, y how far it goes (m)
};
// The colour of the haze along a view ray (`view`: from the camera toward the point, unit): the fog's colour, warmed toward the sun by the
// light it scatters there (the aerial perspective of a clear day: bluish away from the sun, a warm glow around it). Times uEnvIntensity.
vec3 FogTint(vec3 view)
{
	float s = max(dot(view, -uSunDir), 0.0);
	return uFogColor + uSunColor * (0.05 * pow(s, 6.0) + 0.012 * s * s);
}
bool Foggy() { return uFogDensity + uHaze.x > 0.0; }
// The part of a point's light that gets through the fog: `dist` metres from the camera, `y` its height.
float FogKeep(float dist, float y)
{
	float thick = (uFogDensity * dist + uHaze.x * min(dist, uHaze.y)) * exp(-uFogHeight * max(y, 0.0));
	return exp(-thick * thick);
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
	                    // with TEX_PARALLAX: x its depth (uv), y how far off it is seen (m)
	vec4 Layer[16];     // the layers' slots (SLOT_*)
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
const uint TEX_PARALLAX = 1024u;
const uint FLAG_FOLIAGE_NORMALS = 1u;
const uint FLAG_ALPHA_TO_COVERAGE = 2u;
const uint FLAG_DOUBLE_SIDED = 4u;
const uint FLAG_PUSH = 8u;
const uint FLAG_BAKED_LIGHT = 16u;
const uint LAYER_GRAIN = 1u;
const uint LAYER_MOSS = 2u;
const uint LAYER_SAND = 4u;
const uint LAYER_WATER_LINE = 8u;
const uint LAYER_TRAIL = 16u;
const uint LAYER_MACRO = 32u;
const uint LAYER_TRANSMISSION = 64u;
const uint LAYER_FOLIAGE = 128u;
const uint LAYER_CRYSTAL = 256u;
const uint LAYER_SCREEN = 512u;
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
const uint SLOT_CRYSTAL = 13u;     // x amount, y planes per metre, z fractures, w glow
const uint SLOT_CRYSTAL_TINT = 14u;   // rgb absorption (1/m), w depth (m)
const uint SLOT_GLASS_EXTRA = 15u;    // x screen reflection, y its reach (m), z iris, w veil
const uint LAYER_SLOTS = 16u;
bool HasTex(uint bit) { return (MATERIAL.Tex.x & bit) != 0u; }
bool HasFlag(uint bit) { return (MATERIAL.Flags.w & bit) != 0u; }
)GLSL";

	// lib/sky (the old SkyCommon): procedural sky and environment map, shared by the background and image based lighting.
	// Sky, PBR, Water and Grass FS. Its values (sky colors, fog, environment map) are in lib/frame. Starts with a blank line, as SkyCommon did.
	inline constexpr const char* Sky = R"GLSL(
#include "lib/frame"

layout(binding = 9) uniform sampler2D uEnvMap;
layout(binding = 19) uniform sampler2D uEnvMapNext;

vec2 EnvUV(vec3 d)
{
	return vec2(atan(d.z, d.x) / 6.2831853 + 0.5 + uEnvRotation, acos(clamp(d.y, -1.0, 1.0)) / 3.1415927);
}
// The environment along d at a level of its blur, no brighter than `most` before its exposure: the map, or the two of a sky that changes.
vec3 EnvAt(vec3 d, float lod, float most)
{
	vec2 uv = EnvUV(d);
	vec3 c = min(textureLod(uEnvMap, uv, lod).rgb, vec3(most)) * uEnvExposure * uEnvTint.rgb;
	if (uEnvNext.w > 0.0)
	{
		uv.x += uEnvNext.x - uEnvRotation;
		c = mix(c, min(textureLod(uEnvMapNext, uv, max(lod + (lod > 0.0 ? uEnvNext.z : 0.0), 0.0)).rgb, vec3(most)) * uEnvNext.y * uEnvNextTint.rgb, uEnvNext.w);
	}
	return c;
}

vec3 SkyColor(vec3 d)
{
	if (uHasEnvMap != 0)
		return EnvAt(d, 0.0, 65000.0);
	float t = clamp(d.y, -1.0, 1.0);
	vec3 up = mix(uSkyHorizon, uSkyTop, pow(max(t, 0.0), 0.45));
	vec3 down = mix(uSkyHorizon, uSkyGround, pow(max(-t, 0.0), 0.35));
	return t >= 0.0 ? up : down;
}

// Cheap prefiltered reflection: rough surfaces see a blurred, averaged sky (a blurrier mip of the HDRI).
vec3 SkyPrefiltered(vec3 d, float roughness)
{
	if (uHasEnvMap != 0)
		return EnvAt(d, roughness * (0.35 + 0.65 * roughness) * uEnvMaxLod * 0.8, 64.0);
	vec3 avg = (uSkyTop + uSkyHorizon * 2.0 + uSkyGround) * 0.25;
	return mix(SkyColor(d), avg, roughness * roughness);
}

vec3 SkyIrradiance(vec3 n)
{
	if (uHasEnvMap != 0)
		return EnvAt(n, max(uEnvMaxLod - 3.0, 0.0), 8.0);
	float h = smoothstep(-0.6, 0.6, n.y);
	vec3 skyHemisphere = mix(uSkyHorizon, uSkyTop, smoothstep(0.0, 1.0, n.y) * 0.8);
	return mix(uSkyGround, skyHemisphere, h);
}
)GLSL";

	// lib/lamps: the point lights (Scene::PointLights), those of the part of the view a place is in (LampCells.h). LampsAt gives where their indices
	// start in uLampCells and how many. Mirror of Renderer::UploadLamps. PBR, Grass and Water FS.
	inline constexpr const char* Lamps = R"GLSL(#include "lib/frame"
struct Lamp
{
	vec4 PosRadius;   // xyz position, w radius (0: no end)
	vec4 Color;       // rgb color * intensity; |w| the lamp's size squared, w < 0: not in the baked shares
	vec4 Shadow;      // x its row in uLampShadows, y how much of its shadow counts (0: none)
};
struct LampMap { vec4 At; mat4 Face[6]; };   // where the lamp was when its faces were drawn: +x -x +y -y +z -z
layout(std430, binding = 4) readonly buffer LampBuffer
{
	uvec4 uLampGrid;      // tiles across, up, slices; w 1: one cell with all of them
	vec4 uLampSlices;     // x where the second slice starts, y slices by unit of log depth from there
	LampMap uLampMaps[8]; // LampShadows::Count
	Lamp uLamps[];
};
layout(std430, binding = 5) readonly buffer LampCells { uint uLampCells[]; };
uvec2 LampsAt(vec3 p)
{
	if (uPointCount == 0) return uvec2(0u);
	uint cell = 0u;
	if (uLampGrid.w == 0u)
	{
		vec4 c = uViewProj * vec4(p, 1.0);
		uvec2 tile = min(uvec2(clamp(c.xy / c.w * 0.5 + 0.5, 0.0, 1.0) * vec2(uLampGrid.xy)), uLampGrid.xy - 1u);
		uint slice = c.w <= uLampSlices.x ? 0u : min(1u + uint(log(c.w / uLampSlices.x) * uLampSlices.y), uLampGrid.z - 1u);
		cell = tile.x + uLampGrid.x * (tile.y + uLampGrid.y * slice);
	}
	return uvec2(uLampCells[2u * cell], uLampCells[2u * cell + 1u]);
}
)GLSL";

	// lib/lamp_shadow: the shadow of a lamp of lib/lamps that has one (LampShadows.h). PBR and Grass FS.
	inline constexpr const char* LampShadow = R"GLSL(#include "lib/lamps"
layout(binding = 18) uniform sampler2DShadow uLampShadows;   // a row a lamp, its six faces across
// The share of the lamp's light that gets to p (N: the side it is lit on).
float LampLit(uint i, vec3 p, vec3 N)
{
	float counts = uLamps[i].Shadow.y;
	if (counts <= 0.0) return 1.0;
	int row = int(uLamps[i].Shadow.x);
	vec3 d = p - uLampMaps[row].At.xyz;
	vec3 a = abs(d);
	float far = max(a.x, max(a.y, a.z));
	vec2 size = vec2(textureSize(uLampShadows, 0));
	float tile = size.x / 6.0;
	p += N * (0.004 + 2.5 * far * 2.0 / tile);   // (off its own surface by some texels)
	d = p - uLampMaps[row].At.xyz;
	a = abs(d);
	int face = a.x >= a.y && a.x >= a.z ? (d.x > 0.0 ? 0 : 1) : a.y >= a.z ? (d.y > 0.0 ? 2 : 3) : (d.z > 0.0 ? 4 : 5);
	vec4 c = uLampMaps[row].Face[face] * vec4(p, 1.0);
	vec3 at = c.xyz / c.w * 0.5 + 0.5;
	if (at.z >= 1.0) return 1.0;
	vec2 uv = (vec2(float(face), float(row)) + at.xy) * tile / size, texel = 1.2 / size;
	float sum = 0.0;
	for (int x = -1; x <= 1; ++x)
		for (int y = -1; y <= 1; ++y)
			sum += textureLod(uLampShadows, vec3(uv + vec2(x, y) * texel, at.z), 0.0);
	return mix(1.0, sum / 9.0, counts);
}
)GLSL";

	// lib/light_field: the light that has bounced and the sky a place sees (LightField.h), between the points of the field. PBR and Grass FS.
	inline constexpr const char* LightField = R"GLSL(#include "lib/frame"
layout(binding = 17) uniform sampler2DArray uLightField;   // by level over the ground: rgb bounce, a sky; xyz its way, w the ground; xyz the sky's way
struct FieldLight { vec4 Light; vec3 Way; vec3 SkyWay; float On; };
FieldLight FieldAt(vec3 p)
{
	FieldLight f = FieldLight(vec4(0.0, 0.0, 0.0, 1.0), vec3(0.0), vec3(0.0), 0.0);
	if (uFieldRect.z == 0.0) return f;
	vec2 uv = (p.xz - uFieldRect.xy) * uFieldRect.zw;
	vec2 edge = min(uv, 1.0 - uv);
	f.On = smoothstep(0.0, 0.05, min(edge.x, edge.y));
	if (f.On == 0.0) return f;
	const float heights[4] = float[4](0.4, 1.7, 4.5, 10.0);   // LightFieldData::kHeights
	float h = clamp(p.y - textureLod(uLightField, vec3(uv, 1.0), 0.0).w, heights[0], heights[3]);
	int l = h > heights[2] ? 2 : h > heights[1] ? 1 : 0;
	float t = (h - heights[l]) / (heights[l + 1] - heights[l]);
	float a = float(l * 3), b = a + 3.0;
	f.Light = mix(textureLod(uLightField, vec3(uv, a), 0.0), textureLod(uLightField, vec3(uv, b), 0.0), t);
	f.Way = mix(textureLod(uLightField, vec3(uv, a + 1.0), 0.0).xyz, textureLod(uLightField, vec3(uv, b + 1.0), 0.0).xyz, t);
	f.SkyWay = mix(textureLod(uLightField, vec3(uv, a + 2.0), 0.0).xyz, textureLod(uLightField, vec3(uv, b + 2.0), 0.0).xyz, t);
	return f;
}
// The share of the sky's light that comes to a surface that faces n, and the bounced light that does (not times uEnvIntensity).
float FieldSky(FieldLight f, vec3 n) { return mix(1.0, clamp(f.Light.a + 2.0 * dot(f.SkyWay, n), 0.0, 1.0), f.On * uFieldAmount.a); }
vec3 FieldBounce(FieldLight f, vec3 n) { return f.Light.rgb * uFieldAmount.rgb * (max(1.0 + 2.0 * dot(f.Way, n), 0.0) * f.On); }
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

	// lib/gusts: the wind as it goes over the land, the same for all that stands in it: xy the way it blows, z the gust that is at p now (0..1), w how
	// strong the wind is (0: none, about 1 for a fresh breeze). The gusts are long across the wind and travel with it. The lawn's VS.
	inline constexpr const char* Gusts = R"GLSL(#include "lib/frame"
float GustHash(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }
float GustNoise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(GustHash(i), GustHash(i + vec2(1.0, 0.0)), f.x), mix(GustHash(i + vec2(0.0, 1.0)), GustHash(i + vec2(1.0, 1.0)), f.x), f.y);
}
vec4 GustAt(vec2 p)
{
	float speed = length(uWind.xz);
	if (speed < 0.01) return vec4(1.0, 0.0, 0.0, 0.0);
	vec2 way = uWind.xz / speed;
	vec2 q = vec2(dot(p, way) - uTime * (0.8 + speed), dot(p, vec2(-way.y, way.x)));
	float front = GustNoise(q * vec2(0.16, 0.06)), ripple = GustNoise(q * vec2(0.75, 0.32) + 17.0);
	return vec4(way, smoothstep(0.25, 0.85, front * 0.68 + ripple * 0.32), speed / (speed + 4.0));
}
)GLSL";

	// lib/air: the cells of the lit air (AirVolume.h): kAcross x kUp of them in each slice, the slices side by side in one picture, each deeper than
	// the one before it. The programs of AirShaders.h, and the particles.
	inline constexpr const char* Air = R"GLSL(#include "lib/frame"
const int AIR_ACROSS = 160, AIR_UP = 90, AIR_TILES = 8;   // AirVolume::kAcross, kUp, kTiles
uniform float uAirReach;                                  // metres deep
float AirDepth(float slice) { float s = slice / float(AIR_TILES * AIR_TILES); return uAirReach * s * s; }
float AirSlice(float deep) { return sqrt(max(deep, 0.0) / uAirReach) * float(AIR_TILES * AIR_TILES); }
// Between the slices round `s` (0: the first), each with its own neighbours only.
vec4 AirSliceAt(sampler2D cells, vec2 uv, float s)
{
	vec2 size = vec2(AIR_ACROSS, AIR_UP);
	vec2 at = clamp(uv * size, vec2(0.5), size - 0.5);
	s = clamp(s, 0.0, float(AIR_TILES * AIR_TILES) - 1.0);
	int a = int(s), b = min(a + 1, AIR_TILES * AIR_TILES - 1);
	vec2 all = size * float(AIR_TILES);
	return mix(textureLod(cells, (at + vec2(a % AIR_TILES, a / AIR_TILES) * size) / all, 0.0), textureLod(cells, (at + vec2(b % AIR_TILES, b / AIR_TILES) * size) / all, 0.0), s - float(a));
}
vec4 AirCell(sampler2D cells, vec2 uv, float deep) { return AirSliceAt(cells, uv, AirSlice(deep) - 0.5); }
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
	// lib/shadow_cascades: the same out of the cascades (uCascadeCount > 0). Grass, and lib/shadow.
	inline constexpr const char* ShadowCascades = R"GLSL(// The sun's light at a place out of the cascades: the first that has it, passing into the next over the last part of its box, and into full
// light at the end of the last. `lift`: how far the place is moved, in texels of the cascade; `reach`, `step`: the taps each way and the texels between.
float CascadeShadow(vec3 worldPos, vec3 lift, int reach, float stepTexels)
{
	float lit = 0.0, left = 1.0;
	vec2 texel = stepTexels / vec2(textureSize(uShadowMap, 0));
	for (int i = 0; i < uCascadeCount && left > 0.004; ++i)
	{
		vec3 c = (uCascadeVP[i] * vec4(worldPos + lift * uCascade[i].x, 1.0)).xyz * 0.5 + 0.5;
		float inside = min(min(c.x, 1.0 - c.x), min(c.y, 1.0 - c.y));
		if (inside <= 0.01 || c.z > 1.0) continue;
		vec3 at = vec3(uCascade[i].z + c.x * uCascade[i].w, c.y, c.z - uCascade[i].y);
		float sum = 0.0;
		for (int x = -reach; x <= reach; ++x)
			for (int y = -reach; y <= reach; ++y)
				sum += textureLod(uShadowMap, vec3(at.xy + vec2(x, y) * texel, at.z), 0.0);
		float share = left * smoothstep(0.01, 0.08, inside);
		lit += share * sum / float((2 * reach + 1) * (2 * reach + 1));
		left -= share;
	}
	return lit + left;
}
)GLSL";

	inline constexpr const char* Shadow = R"GLSL(#include "lib/shadow_cascades"
float Shadow(vec3 worldPos, vec3 N, vec3 L)
{
	if (uShadowsOn == 0) return 1.0;
	float NoL = max(dot(N, L), 0.0);
	if (uCascadeCount > 0) return CascadeShadow(worldPos, N * (1.0 + 2.0 * (1.0 - NoL)), 2, 1.0);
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
	if (uCascadeCount > 0) return CascadeShadow(worldPos, N * (1.0 + 2.0 * (1.0 - NoL)), 1, 2.0);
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

// The waves that come in to a shore (World/Water/Surf.cpp SurfAt, line by line): x the height in metres, y the foam. `shore`: the distance from
// the waterline (> 0 in the water) and how much of a beach it is.
uniform float uSurf;
vec2 Surf(vec2 shore, vec2 q)
{
	const float kLength = 5.0, kPeriod = 6.5;
	float d = shore.x, sea = max(d, 0.0), beach = shore.y, t = uTime;
	if (uSurf <= 0.0 || d > 60.0 || d < -10.0) return vec2(0.0);
	float along = 0.34 * sin(q.x * 0.11 + 1.3) + 0.28 * sin(q.y * 0.13 + q.x * 0.05) + 0.07 * sin(q.x * 0.47 - q.y * 0.39);
	float s = 6.0 * log(1.0 + sea / 6.0) / kLength + t / kPeriod + along;
	float k = floor(s + 0.5), m = (s - k) * kLength * (1.0 + sea / 6.0);
	float big = (0.68 + 0.32 * sin(k * 2.4)) * (0.82 + 0.18 * sin(q.x * 0.21 + q.y * 0.17 + k * 1.7));
	float rise = (1.0 - smoothstep(11.0, 42.0, d)) * mix(0.35, 1.0, beach), spent = mix(1.0, 0.28, beach * (1.0 - smoothstep(0.5, 6.0, d)));
	float steep = (1.0 - smoothstep(5.0, 18.0, d)) * beach;
	float w = m < 0.0 ? mix(2.6, 0.75, steep) : mix(3.0, 2.1, steep);
	float height = uSurf * big * rise * spent * (exp(-(m / w) * (m / w)) - 0.18) * smoothstep(-0.5, 1.5, d);
	float breaks = (1.0 - smoothstep(5.0, 9.5, d)) * beach * smoothstep(0.35, 0.75, big);
	float roller = (m + 0.25) / 0.75;
	float foam = breaks * max(exp(-roller * roller), m > 0.0 ? 0.62 * exp(-m / 2.2) : 0.0) * smoothstep(-1.0, 1.0, d);
	float s0 = t / kPeriod + along, n = floor(s0), since = s0 - n;
	float last = 0.68 + 0.32 * sin(n * 2.4);
	float up = last * smoothstep(0.0, 0.2, since) * (1.0 - smoothstep(0.2, 0.95, since));
	float near = (1.0 - smoothstep(0.0, 4.0, d)) * smoothstep(-9.0, -6.0, d);
	height += uSurf * near * beach * (0.85 * up - 0.10);
	foam = max(foam, near * beach * 0.75 * last * smoothstep(0.0, 0.08, since) * (1.0 - smoothstep(0.18, 0.6, since)));
	foam = max(foam, (1.0 - beach) * 0.8 * (1.0 - smoothstep(0.3, 2.6, d)) * smoothstep(0.0, 0.06, since) * (1.0 - smoothstep(0.1, 0.5, since)));
	return vec2(height, foam);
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
uniform vec4 uLayerParams[13];    // by kind: x 1 / metres per tile, y flags (1 triplanar, 2 broken tiles, 4 no surface map, 8 finer again close up), z edge contrast, w roughness without a surface map
uniform vec4 uLayerMacro[13];     // by kind: rgb the flat colour the macro map paints for it (linear)

const float TL_FINE_REACH = 24.0;   // m: where the finer relief of a photo ends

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

	// A photo of several metres has no grain under the feet of who walks on it: close up, the leading layer's own relief again, some four times
	// finer (flag 8). One look-up, from the side the ground faces; nothing where two sides are alike, so there is no seam between them.
	int lead = b[1] > b[0] ? (b[2] > b[1] ? 2 : 1) : (b[2] > b[0] ? 2 : 0);
	if (dist < TL_FINE_REACH && TlFlag(ids[lead], 8))
	{
		int kind = ids[lead];
		float scale = uLayerParams[kind].x * 4.3;
		vec3 side = TlFlag(kind, 1) ? abs(N) : vec3(0.0, 1.0, 0.0);
		float most = max(side.x, max(side.y, side.z)), next = side.x + side.y + side.z - most - min(side.x, min(side.y, side.z));
		float share = (1.0 - smoothstep(0.35 * TL_FINE_REACH, TL_FINE_REACH, dist)) * smoothstep(0.02, 0.22, most - next) * smoothstep(0.4, 0.8, b[lead] / max(bsum, 1e-5));
		vec3 u = vec3(1.0, 0.0, 0.0), v = vec3(0.0, 0.0, 1.0);
		if (side.x == most) { u = vec3(0.0, 0.0, N.x < 0.0 ? -1.0 : 1.0); v = vec3(0.0, 1.0, 0.0); }
		else if (side.z == most) { u = vec3(N.z < 0.0 ? 1.0 : -1.0, 0.0, 0.0); v = vec3(0.0, 1.0, 0.0); }
		vec4 a, s;
		vec2 slope;
		TlRead(float(kind), vec2(dot(pos, u), dot(pos, v)) * scale, vec2(dot(gx, u), dot(gx, v)) * scale, vec2(dot(gy, u), dot(gy, v)) * scale, 3.0, false, 1.0, a, s, slope);
		vec3 fine = u * slope.x + v * slope.y;
		layered.N = normalize(layered.N + (fine - N * dot(fine, N)) * (0.8 * share));
		layered.Albedo *= mix(1.0, 0.6 + 0.8 * a.a, share);
		layered.AO *= mix(1.0, s.a, share);
	}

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
