#version 450 core
layout(std140, binding = 0) uniform FrameBlock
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
