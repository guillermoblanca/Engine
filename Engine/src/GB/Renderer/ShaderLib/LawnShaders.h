#pragma once

// The dense lawn (GB/World/Lawn.h). Assemble with Shaders::Assemble (Shaders.h).

namespace GB::Shaders
{
	inline constexpr const char* LawnVS = R"GLSL(#version 450 core
#include "lib/frame"
#include "lib/gusts"
layout(std430, binding = 6) readonly buffer LawnTiles { vec2 uTiles[]; };
struct LawnCell { float Height; uint Rest; };        // Rest: cover, length, dryness, lushness, a byte each
layout(std430, binding = 7) readonly buffer LawnGround { LawnCell uCells[]; };
uniform vec4 uLawnRect;    // corner x, z, cells a metre, cells a side
uniform vec4 uLawnReach;   // where every blade is, where none is, side of a tile, seed
uniform vec4 uLawnBlade;   // length from, to, width, size of a tuft
uniform vec4 uLawnLook;    // translucency, gloss, wind, a pixel's size a metre away
uniform float uDryShare;
uniform int uFull;         // blades of a whole tile
uniform int uBlades;       // of this level
uniform int uSegments;
out vec3 vWorld;
out vec3 vNormal;
out vec3 vAcross;          // the blade's width, unit
out vec3 vAt;              // along it 0..1, across -1..1, how deep under the top of the grass 0..1
flat out vec4 vKind;       // two randoms of the blade, its tuft's, how dry
flat out vec3 vFar;        // how much of the fine detail is left, the grass's height here (m), how lush it is

uint Mix(uint h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16; return h; }
float Unit(uint h) { return float(h >> 8) * (1.0 / 16777216.0); }

void main()
{
	int blade = gl_InstanceID % uBlades;
	vec2 tile = uTiles[gl_InstanceID / uBlades];
	uint h = Mix(uint(blade) + 1u) ^ Mix(floatBitsToUint(tile.x) * 31u + floatBitsToUint(tile.y) * 7u + uint(uLawnReach.w));
	uint h1 = Mix(h), h2 = Mix(h1), h3 = Mix(h2), h4 = Mix(h3), h5 = Mix(h4);
	// (the first ones of the row are spread over the whole tile, however many there are: a level is the start of the one before)
	vec2 even = vec2(uvec2(uint(blade) * 3242174889u, uint(blade) * 2447445414u)) * (1.0 / 4294967296.0);
	vec2 root = tile + even * uLawnReach.z + (vec2(Unit(h1), Unit(h2)) - 0.5) * 0.05;

	vec2 g = (root - uLawnRect.xy) * uLawnRect.z;
	int across1 = int(uLawnRect.w);
	ivec2 corner = clamp(ivec2(floor(g)), ivec2(0), ivec2(across1 - 2));
	g = clamp(g - vec2(corner), 0.0, 1.0);
	int first = corner.y * across1 + corner.x;
	LawnCell c00 = uCells[first], c10 = uCells[first + 1], c01 = uCells[first + across1], c11 = uCells[first + across1 + 1];
	float high = mix(mix(c00.Height, c10.Height, g.x), mix(c01.Height, c11.Height, g.x), g.y);
	vec4 ground = mix(mix(unpackUnorm4x8(c00.Rest), unpackUnorm4x8(c10.Rest), g.x), mix(unpackUnorm4x8(c01.Rest), unpackUnorm4x8(c11.Rest), g.x), g.y);
	vec3 at = vec3(root.x, high, root.y);
	float dist = length(at - uCamPos);
	float keep = dist <= uLawnReach.x ? 1.0 : pow(uLawnReach.x / dist, 1.6);
	float rank = (float(blade) + 0.5) / float(uFull);
	float grown = clamp((keep - rank) / (0.25 * keep), 0.0, 1.0) * (1.0 - smoothstep(0.8, 1.0, dist / uLawnReach.y));
	grown *= smoothstep(0.0, 0.12, ground.x - Unit(h3) * 0.88);
	if (grown <= 0.02)
	{
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
		vWorld = at; vNormal = vec3(0.0, 1.0, 0.0); vAcross = vec3(1.0, 0.0, 0.0); vAt = vec3(0.0); vKind = vec4(0.0); vFar = vec3(0.0, 1.0, 0.0);
		return;
	}

	// The tuft it is of: the nearest of the middles, one a cell.
	vec2 cell = floor(root / uLawnBlade.w), middle = vec2(0.0);
	float best = 1e9;
	uint tuft = 0u;
	for (int z = -1; z <= 1; ++z)
		for (int x = -1; x <= 1; ++x)
		{
			vec2 c = cell + vec2(x, z);
			uint k = Mix(uint(int(c.x) + 32768) * 65537u + uint(int(c.y) + 32768) + uint(uLawnReach.w));
			vec2 m = (c + vec2(Unit(k), Unit(Mix(k)))) * uLawnBlade.w;
			float d = dot(m - root, m - root);
			if (d < best) { best = d; middle = m; tuft = Mix(k + 77u); }
		}
	vec2 out2 = (root - middle) / uLawnBlade.w;

	float size = mix(uLawnBlade.x, uLawnBlade.y, 0.35 * Unit(h4) + 0.65 * Unit(tuft)) * (2.0 * ground.y);
	float tall = mix(uLawnBlade.x, uLawnBlade.y, 0.62) * (2.0 * ground.y);   // the top of the grass here
	float dry = max(step(1.0 - uDryShare, Unit(h5)), step(1.0 - ground.z, Unit(Mix(h5))));
	size *= grown * (1.0 - 0.25 * dry);

	// Where it leans: its tuft opens out from its middle, each blade a little its own way.
	float yaw = Unit(h2) * 6.2831853;
	float common1 = Unit(Mix(tuft)) * 6.2831853;
	vec2 lean = vec2(cos(yaw), sin(yaw)) * (0.18 + 0.5 * Unit(h3) * Unit(h3)) + out2 * 0.55 + vec2(cos(common1), sin(common1)) * 0.22;
	lean *= 1.0 + 0.9 * dry;
	vec4 gust = GustAt(root);
	float shiver = sin(uTime * (7.0 + 4.0 * Unit(h1)) + Unit(h5) * 6.28);
	lean += (gust.xy * (0.10 + 0.95 * gust.z) + vec2(-gust.y, gust.x) * shiver * 0.05 * (0.3 + gust.z)) * gust.w * uLawnLook.z;
	float flat1 = 0.0;
	if (uGrassPush > 0.0)
		for (int i = 0; i < uPushCount; ++i)
		{
			vec2 d = root - uPushers[i].xy;
			float r = max(uPushers[i].z, 1e-3), l = length(d), w = (1.0 - smoothstep(0.35 * r, r, l)) * uPushers[i].w * uGrassPush;
			lean += d / max(l, 1e-3) * 2.2 * w;
			flat1 = max(flat1, w);
		}
	size *= 1.0 - 0.45 * flat1;

	float t = float(gl_VertexID >> 1) / float(uSegments);
	float side = gl_VertexID == 2 * uSegments ? 0.0 : float(gl_VertexID & 1) * 2.0 - 1.0;
	// A curve of three points: it leaves the ground nearly straight and bends over; its length stays.
	float much = length(lean);
	vec2 way = lean / max(much, 1e-4);
	float angle = atan(much);
	vec3 bend = vec3(way.x, 0.0, way.y);
	vec3 knee = (vec3(0.0, cos(angle * 0.25), 0.0) + bend * sin(angle * 0.25)) * size * 0.52;
	vec3 tip = knee + (vec3(0.0, cos(angle * 1.35), 0.0) + bend * sin(angle * 1.35)) * size * 0.52;
	vec3 curve = 2.0 * (1.0 - t) * t * knee + t * t * tip;
	vec3 along = normalize(2.0 * (1.0 - t) * knee + 2.0 * t * (tip - knee));

	// Its face looks anywhere, not only where it leans; a blade edge-on still shows a little of it.
	float turn = Unit(Mix(h4)) * 6.2831853;
	vec3 across = normalize(cross(along, vec3(cos(turn), 0.15, sin(turn))));
	vec3 eye = normalize(uCamPos - at - curve);
	vec3 seen = cross(along, eye);
	float l = length(seen);
	if (l > 1e-3)
	{
		seen /= l;
		if (dot(seen, across) < 0.0) seen = -seen;
		across = normalize(mix(across, seen, 0.25 + 0.6 * smoothstep(3.0, 14.0, dist)));
	}
	float wide = uLawnBlade.z * (0.7 + 0.6 * Unit(Mix(h3))) * (1.0 - 0.3 * dry);
	wide *= pow(keep, -0.6);
	float pixel = uLawnLook.w * dist;
	wide = max(wide, 0.9 * pixel);
	float profile = min(0.55 + 1.6 * t, 1.0) * (1.0 - pow(t, 2.6));
	vec3 pos = at + curve + across * (side * 0.5 * wide * profile);
	pos.y -= 0.004;

	vWorld = pos;
	vNormal = normalize(cross(across, along));
	vAcross = across;
	vAt = vec3(t, side, clamp(1.0 - (pos.y - at.y) / max(tall, 1e-3), 0.0, 1.0));
	vKind = vec4(Unit(h4), Unit(Mix(h2)), Unit(Mix(tuft + 5u)), dry);
	vFar = vec3(1.0 - smoothstep(0.12, 0.45, pixel / wide), tall, ground.w);
	gl_Position = uViewProj * vec4(pos, 1.0);
}
)GLSL";

	inline constexpr const char* LawnFS = R"GLSL(#version 450 core
#include "lib/frame"
in vec3 vWorld;
in vec3 vNormal;
in vec3 vAcross;
in vec3 vAt;
flat in vec4 vKind;
flat in vec3 vFar;
#include "lib/scene_targets"
layout(binding = 0) uniform sampler2DShadow uShadowMap;
uniform vec3 uFresh;
uniform vec3 uDeep;
uniform vec3 uDry;
uniform vec3 uLush;
uniform vec4 uLawnLook;   // translucency, gloss
#include "lib/sky"
#include "lib/light_field"
#include "lib/lamp_shadow"
#include "lib/foliage"
#include "lib/brdf"
#include "lib/shadow"

void main()
{
	float t = clamp(vAt.x, 0.0, 1.0), u = clamp(vAt.y, -1.0, 1.0), deep = clamp(vAt.z, 0.0, 1.0), fine = vFar.x, dry = vKind.w;
	vec3 V = normalize(uCamPos - vWorld), L = -uSunDir;
	vec3 face = normalize(vNormal);
	if (dot(face, V) < 0.0) face = -face;
	// The two halves of a blade fold along its middle.
	vec3 N = normalize(face + normalize(vAcross) * (u * 0.55));

	// Its green: pale where it comes out of its sheath, deep in the middle, yellower to the tip; its tuft's and its own.
	float land = FNoise2(vWorld.xz * 0.35) * 0.6 + FNoise2(vWorld.xz * 1.3 + 9.0) * 0.4;
	vec3 col = mix(uDeep, uFresh, clamp(0.15 + 0.5 * vKind.z + 0.35 * vKind.x + 0.5 * (land - 0.5), 0.0, 1.0));
	col = mix(col, uFresh * vec3(1.45, 1.25, 1.5), (1.0 - smoothstep(0.0, 0.35, t)) * 0.55);
	col = mix(col, uFresh * vec3(1.35, 1.08, 0.8), smoothstep(0.6, 1.0, t) * 0.4 * vKind.y);
	col *= mix(vec3(1.0), uLush, vFar.z);
	vec3 straw = uDry * (0.65 + 0.6 * vKind.y);
	col = mix(col, straw, max(dry, smoothstep(0.86, 0.95, t) * step(0.72, vKind.x) * 0.8));
	// The rib and the veins, while they are wider than a pixel.
	float rib = 1.0 - smoothstep(0.05, 0.16, abs(u));
	float vein = 0.5 + 0.5 * cos(u * 31.0);
	float spots = FNoise2(vec2(t * 26.0 + vKind.x * 90.0, u * 3.0 + vKind.y * 50.0));
	col *= 1.0 + fine * (0.35 * rib + 0.16 * (vein - 0.5) + 0.3 * (spots - 0.5));

	// What of the sun gets down here through the grass: less the deeper and the lower the sun is, in spots the size of the gaps between blades,
	// that are those of the place where the ray came in at the top.
	float sunUp = max(L.y, 0.12);
	float path = deep * vFar.y / sunUp;
	vec2 entry = vWorld.xz + L.xz * path;
	float through = exp(-1.5 * deep / sqrt(sunUp));
	float gaps = FNoise2(entry * 170.0) * 0.6 + FNoise2(entry * 61.0 + 3.0) * 0.4;
	float spotted = smoothstep(0.62, 0.38, gaps + (1.0 - through) * 0.62 - 0.16);
	float sun = mix(through, spotted, clamp(deep * 3.0, 0.0, 1.0) * (0.35 + 0.65 * fine) * 0.85);
	float sky = exp(-1.6 * deep) * (0.88 + 0.12 * t);
	sun *= Shadow9(vWorld, vec3(0.0, 1.0, 0.0), L);

	float NoL = dot(N, L), NoV = max(dot(N, V), 0.05);
	vec3 light = uSunColor * sun;
	vec3 color = col * light * (clamp(NoL, 0.0, 1.0) * 0.95 / PI);
	// Through the blade: what falls on its other face, and more when the sun is right behind it.
	vec3 leaf = col * mix(vec3(1.75, 1.55, 0.55), vec3(1.1), dry) * uLawnLook.x;
	float behind = pow(clamp(dot(V, -L), 0.0, 1.0), 4.0);
	float opaque = 1.0 - fine * (0.45 * rib + 0.15 * vein);
	color += leaf * light * ((clamp(-NoL, 0.0, 1.0) * 0.85 + behind * 0.5) * opaque / PI);
	// Its wax.
	float rough = mix(0.36, 0.6, clamp(1.0 - fine, 0.0, 1.0)) + 0.2 * dry - 0.12 * uWetness;
	if (NoL > 0.0)
	{
		vec3 H = normalize(L + V);
		float a = rough * rough;
		float spec = D_GGX(max(dot(N, H), 0.0), a) * V_SmithGGXCorrelated(NoV, NoL, a) * F_Schlick(max(dot(V, H), 0.0), vec3(0.04)).x;
		color += light * (min(spec, 8.0) * NoL * uLawnLook.y);
	}

	if (uGrassLamps != 0)
	{
		uvec2 lamps = LampsAt(vWorld);
		for (uint n = 0u; n < lamps.y; ++n)
		{
			uint i = uLampCells[lamps.x + n];
			vec4 lampAt = uLamps[i].PosRadius;
			vec3 to = lampAt.xyz - vWorld;
			float d2 = dot(to, to), window = 1.0;
			if (lampAt.w > 0.0) { float r = d2 / (lampAt.w * lampAt.w); window = clamp(1.0 - r * r, 0.0, 1.0); window *= window; }
			if (window == 0.0) continue;
			vec3 toward = to * inversesqrt(d2);
			float turned = dot(N, toward);
			vec3 lamp = uLamps[i].Color.rgb * (window / (d2 + 0.01 + abs(uLamps[i].Color.w)) * exp(-1.5 * deep) * LampLit(i, vWorld, toward) / PI);
			color += lamp * (col * clamp(turned, 0.0, 1.0) + leaf * (0.6 * clamp(-turned, 0.0, 1.0)));
		}
	}

	FieldLight field = FieldAt(vWorld);
	vec3 up = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.35));
	vec3 around = (SkyIrradiance(up) * uEnvIntensity * FieldSky(field, up) + FieldBounce(field, up)) * sky;
	vec3 ambient = (col + leaf * 0.22) * around + col * col * 1.6 * around;   // (and the light the blades pass to one another)
	vec3 R = reflect(-V, N);
	R.y = abs(R.y);
	ambient += SkyPrefiltered(R, rough) * uEnvIntensity * EnvBRDFApprox(vec3(0.04), rough, NoV) * (sky * sky * uLawnLook.y);
	color += ambient;

	float fogKeep = 1.0;
	if (Foggy())
	{
		float dist = length(vWorld - uCamPos);
		fogKeep = FogKeep(dist, vWorld.y);
		color = mix(FogTint(-V) * uEnvIntensity, color, fogKeep);
	}
	outColor = vec4(clamp(color, vec3(0.0), vec3(4096.0)), 1.0);
	outAmbient = vec4(clamp(ambient * fogKeep, vec3(0.0), vec3(4096.0)), 1.0);
}
)GLSL";
}
