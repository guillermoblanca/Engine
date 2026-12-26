#pragma once

// The lit air (AirVolume.h). Assemble with Shaders::Assemble (Shaders.h).

namespace GB::Shaders
{
	// The light that comes to every cell: rgb what the air there sends to the eye (times how thick it is), a how thick it is (1/m).
	inline constexpr const char* AirFillFS = R"GLSL(#version 450 core
in vec2 vUV;
out vec4 outCell;
layout(binding = 0) uniform sampler2DShadow uShadowMap;
layout(binding = 1) uniform sampler2D uBefore;
#include "lib/air"
#include "lib/shadow_cascades"
#include "lib/lamp_shadow"
#include "lib/light_field"
#include "lib/noise_pbr"
uniform mat4 uBeforeVP;
uniform vec4 uStep;        // x a number of the frame (0..1), y how much of the frame before is kept, z samples a cell, w how fast the sun fades with the distance (1/m)
uniform vec4 uAirDense;    // density, the share high up, depth over the ground, patches
uniform vec4 uAirLights;   // sun, lamps, sky, how much of the light keeps its way
uniform vec4 uAirColor;    // w the lowest ground

float SunLit(vec3 p)
{
	if (uShadowsOn == 0) return 1.0;
	if (uCascadeCount > 0) return CascadeShadow(p, vec3(0.0), 0, 1.0);
	vec3 c = (uLightVP * vec4(p, 1.0)).xyz * 0.5 + 0.5;
	if (c.z > 1.0 || min(c.x, c.y) < 0.0 || max(c.x, c.y) > 1.0) return 1.0;
	return textureLod(uShadowMap, vec3(c.xy, c.z - 0.0004), 0.0);
}

void main()
{
	ivec2 texel = ivec2(gl_FragCoord.xy), size = ivec2(AIR_ACROSS, AIR_UP);
	ivec2 tile = texel / size, cell = texel - tile * size;
	float slice = float(tile.y * AIR_TILES + tile.x);
	vec2 uv = (vec2(cell) + 0.5) / vec2(size);
	vec4 far = uInvViewProj * vec4(uv * 2.0 - 1.0, 0.5, 1.0);
	vec3 ray = far.xyz / far.w - uCamPos;
	ray /= dot(ray, cross(uCamUp, uCamRight));   // (a metre deep)
	vec3 view = normalize(ray), toSun = -uSunDir;
	float turn = fract(52.9829189 * fract(dot(vec2(cell) + slice * 5.588238, vec2(0.06711056, 0.00583715))) + uStep.x);

	// the sun, in some places of the cell
	int taps = int(uStep.z);
	float lit = 0.0;
	for (int i = 0; i < taps; ++i)
		lit += SunLit(uCamPos + ray * AirDepth(slice + (float(i) + turn) / float(taps)));
	lit /= float(taps);
	vec3 p = uCamPos + ray * AirDepth(slice + 0.5);
	float g = uAirLights.w, c = dot(view, toSun);
	float phase = mix((1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * c, 1e-3), 1.5), 1.0, 0.35) / (4.0 * 3.14159265);
	vec3 light = uSunColor * (uAirLights.x * phase * lit * exp(-uStep.w * AirDepth(slice + 0.5)));

	// the sky, less of it where the field says that something covers it
	float ground = uAirColor.w, open = 1.0;
	FieldLight f = FieldAt(p);
	if (f.On > 0.0)
	{
		ground = mix(ground, max(ground, textureLod(uLightField, vec3((p.xz - uFieldRect.xy) * uFieldRect.zw, 1.0), 0.0).w), f.On);
		open = mix(1.0, clamp(f.Light.a, 0.0, 1.0), f.On * uFieldAmount.a);
	}
	light += uFogColor * (uEnvIntensity * uAirLights.z * open);

	uvec2 lamps = LampsAt(p);
	for (uint n = 0u; n < lamps.y; ++n)
	{
		uint i = uLampCells[lamps.x + n];
		vec4 at = uLamps[i].PosRadius, lamp = uLamps[i].Color;
		vec3 way = at.xyz - p;
		float d2 = dot(way, way), window = 1.0;
		if (at.w > 0.0)
		{
			float r = d2 / (at.w * at.w);
			window = clamp(1.0 - r * r, 0.0, 1.0);
			window *= window;
		}
		if (window == 0.0) continue;
		// (a cell is wider than the light's own size: nothing brighter than half a metre away)
		light += lamp.rgb * (uAirLights.y * window / (max(d2, 0.25) * 4.0 * 3.14159265) * LampLit(i, p, vec3(0.0)));
	}

	// how thick the air is: from the ground up, in wisps the wind carries
	float over = max(p.y - ground, 0.0);
	float thick = uAirDense.x * mix(uAirDense.y, 1.0, exp(-over * over / (uAirDense.z * uAirDense.z)));
	if (uAirDense.w > 0.0)
	{
		vec3 q = p - uWind * uTime * 0.25;
		float wisps = PNoise3(q * vec3(0.09, 0.16, 0.09)) * 0.65 + PNoise3(q * vec3(0.31, 0.5, 0.31) + 7.3) * 0.35;
		thick *= mix(1.0, 2.6 * smoothstep(0.25, 0.8, wisps), uAirDense.w);
	}
	outCell = vec4(min(light * uAirColor.rgb, vec3(512.0)), thick);

	if (uStep.y > 0.0)   // where this place was a frame ago
	{
		vec4 was = uBeforeVP * vec4(p, 1.0);
		vec2 at = was.xy / max(was.w, 1e-3) * 0.5 + 0.5;
		if (was.w > 0.0 && was.w < uAirReach && all(greaterThan(at, vec2(0.0))) && all(lessThan(at, vec2(1.0))))
			outCell = mix(outCell, AirCell(uBefore, at, was.w), uStep.y);
	}
}
)GLSL";

	// From the eye to the end of each cell: rgb the light that comes from the air, a the share of what is behind that gets through.
	inline constexpr const char* AirSumFS = R"GLSL(#version 450 core
in vec2 vUV;
out vec4 outSum;
layout(binding = 0) uniform sampler2D uCells;
#include "lib/air"
void main()
{
	ivec2 texel = ivec2(gl_FragCoord.xy), size = ivec2(AIR_ACROSS, AIR_UP);
	ivec2 tile = texel / size, cell = texel - tile * size;
	int slice = tile.y * AIR_TILES + tile.x;
	vec4 far = uInvViewProj * vec4((vec2(cell) + 0.5) / vec2(size) * 2.0 - 1.0, 0.5, 1.0);
	vec3 ray = far.xyz / far.w - uCamPos;
	float slant = length(ray) / dot(ray, cross(uCamUp, uCamRight));
	vec3 sum = vec3(0.0);
	float through = 1.0;
	for (int k = 0; k <= slice; ++k)
	{
		vec4 air = texelFetch(uCells, cell + ivec2(k % AIR_TILES, k / AIR_TILES) * size, 0);
		float kept = exp(-air.a * (AirDepth(float(k) + 1.0) - AirDepth(float(k))) * slant);
		sum += air.rgb * (through * (1.0 - kept));
		through *= kept;
	}
	outSum = vec4(sum, through);
}
)GLSL";

	inline constexpr const char* AirApplyFS = R"GLSL(#version 450 core
in vec2 vUV;
out vec4 outColor;   // blended: the scene times a, plus rgb
layout(binding = 0) uniform sampler2D uTotal;
layout(binding = 1) uniform sampler2D uSceneDepth;
#include "lib/air"
#include "lib/depth"
void main()
{
	float depth = textureLod(uSceneDepth, vUV, 0.0).r;
	float deep = depth < 1e-6 ? uAirReach : LinearDepth(depth);
	// (what is added up reaches the end of each slice: half of one nearer; and some noise, that the slices do not show)
	float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
	float s = AirSlice(min(deep, uAirReach)) - 0.5 + noise * 0.2;
	float first = clamp(s + 0.5, 0.0, 1.0);
	vec4 air = AirSliceAt(uTotal, clamp(vUV + noise * vec2(0.3, -0.3) / vec2(AIR_ACROSS, AIR_UP), 0.0, 1.0), s);
	outColor = mix(vec4(0.0, 0.0, 0.0, 1.0), air, first);
}
)GLSL";

	// The motes: each has its place in a box that repeats, and the box goes with the eye.
	inline constexpr const char* AirDustVS = R"GLSL(#version 450 core
#include "lib/air"
layout(binding = 0) uniform sampler2D uAirCells;
uniform vec4 uDust;        // x side of the box (m), y the size of a pixel a metre away, z times their size
out vec2 vCorner;
out vec3 vLight;
out float vFade;
uint Mix(uint h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16; return h; }
float Rand(inout uint h) { h = Mix(h + 0x9e3779b9u); return float(h >> 8) / 16777216.0; }
void main()
{
	uint h = Mix(uint(gl_InstanceID) + 1u);
	vec3 home = vec3(Rand(h), Rand(h), Rand(h));
	float a = Rand(h), b = Rand(h), size = mix(0.0008, 0.0026, a * a * a) * uDust.z;
	// they sink or rise a little, turn in the air and go with the wind
	vec3 at = home * uDust.x + uWind * (0.07 * uTime) + vec3(0.0, (b - 0.6) * 0.03 * uTime, 0.0)
		+ 0.22 * vec3(sin(uTime * (0.21 + 0.3 * b) + a * 40.0), 0.6 * sin(uTime * (0.17 + 0.2 * a) + b * 40.0), cos(uTime * (0.19 + 0.25 * a) + b * 70.0));
	vec3 rel = mod(at - uCamPos + 0.5 * uDust.x, uDust.x) - 0.5 * uDust.x, world = uCamPos + rel;
	vec4 clip = uViewProj * vec4(world, 1.0);
	float deep = clip.w, pixel = uDust.y * max(deep, 0.01), wide = max(size, 0.75 * pixel);
	vCorner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
	vFade = smoothstep(0.25, 0.9, deep) * (1.0 - smoothstep(0.32, 0.5, length(rel) / uDust.x)) * (size * size) / (wide * wide);
	vec2 screen = clip.xy / max(deep, 1e-3) * 0.5 + 0.5;
	// a flake flashes as it turns to the light
	float flash = 0.35 + 1.9 * pow(0.5 + 0.5 * sin(uTime * (0.7 + 1.6 * b) + a * 90.0), 6.0);
	vLight = deep > 0.1 ? AirCell(uAirCells, clamp(screen, 0.0, 1.0), deep).rgb * flash : vec3(0.0);
	gl_Position = uViewProj * vec4(world + (uCamRight * vCorner.x + uCamUp * vCorner.y) * wide * 1.6, 1.0);
}
)GLSL";

	inline constexpr const char* AirDustFS = R"GLSL(#version 450 core
#include "lib/scene_targets"
in vec2 vCorner;
in vec3 vLight;
in float vFade;
void main()
{
	float r = dot(vCorner, vCorner);
	outColor = vec4(vLight * 4.5, vFade * exp(-3.2 * r) * step(r, 1.0));
	outAmbient = vec4(0.0);
}
)GLSL";
}
