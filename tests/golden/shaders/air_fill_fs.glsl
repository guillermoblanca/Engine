#version 450 core
in vec2 vUV;
out vec4 outCell;
layout(binding = 0) uniform sampler2DShadow uShadowMap;
layout(binding = 1) uniform sampler2D uBefore;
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
// The sun's light at a place out of the cascades: the first that has it, passing into the next over the last part of its box, and into full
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
float PHash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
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
