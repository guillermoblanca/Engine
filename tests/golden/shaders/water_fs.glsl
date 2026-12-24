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
in vec3 vPos;
in vec4 vRiver;
in vec2 vFlowDir;
in vec4 vShore;
in vec3 vBody;
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outAmbient;   // the ambient (indirect) part of outColor, for the SSAO (Renderer::m_SceneAmbient)
layout(binding = 1) uniform sampler2D uSceneDepth;
layout(binding = 2) uniform sampler2D uRipples;
layout(binding = 3) uniform sampler2D uSceneColor;   // opaque scene so far (refraction)
uniform vec3 uShallow;
uniform vec3 uDeep;
uniform float uClarity;
uniform float uRoughness;
uniform float uFoam;
uniform float uFoamWidth;
uniform float uRippleStrength;
uniform vec4 uRippleRect;     // window center x, z, size, texel size (size 0 = off)
uniform float uSSR;           // 0 = sky only, 1 = screen-space reflections
uniform float uOriginY;
uniform vec3 uOriginXZ;     // water center
uniform float uMask;          // > 0: discard beyond this radius (a lake drawn as a disc)
uniform vec4 uHole;           // min x, min z, max x, max z: discard inside (the sea's horizon round the map); min > max: none
uniform int uLakeMesh;        // 1: a lake drawn from its mesh (vBody: the depth and the distance to the shore of the vertices)
uniform float uLakeSpacing;   // m between the samples of the grid the lake mesh lies on
uniform float uCaustics;      // strength of the sun's caustics on the bed (0 = off)
uniform float uWindSea;       // WaterParams::WindSea
uniform float uLace;          // WaterParams::Lace
uniform float uStrands;       // WaterParams::Strands
layout(binding = 0) uniform sampler2DShadow uShadowMap;   // the sun's shadow map (lib/shadow)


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

uniform vec2 uWaveDir;
uniform float uWaveHeight;
uniform float uWaveLength;
uniform float uSteep;
uniform float uChop;

const float kAngle[4] = float[4](0.0, 0.419999987, -0.579999983, 0.949999988);
const float kLen[4] = float[4](1.0, 0.620000005, 0.379999995, 0.239999995);
const float kAmp[4] = float[4](1.0, 0.550000012, 0.300000012, 0.159999996);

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

float LinearDepth(float d)
{
	if (uOrtho != 0) return uNearFar.y - d * (uNearFar.y - uNearFar.x);
	return uNearFar.x * uNearFar.y / (uNearFar.x + d * (uNearFar.y - uNearFar.x));
}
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

// Screen-space reflection: march the reflected ray through the depth buffer. Returns rgb + confidence.
vec4 TraceReflection(vec3 origin, vec3 dir, float jitter)
{
	float stepLen = 0.35 + 0.002 * length(origin - uCamPos);
	vec3 p = origin + dir * stepLen * jitter;
	for (int i = 0; i < 40; ++i)
	{
		p += dir * stepLen;
		stepLen *= 1.12;
		vec4 clip = uViewProj * vec4(p, 1.0);
		if (clip.w <= 0.0) break;
		vec3 ndc = clip.xyz / clip.w;
		vec2 uv = ndc.xy * 0.5 + 0.5;
		if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) break;
		float sceneZ = LinearDepth(texture(uSceneDepth, uv).r);
		float rayZ = LinearDepth(ndc.z);   // (reversed Z in [0, 1]: ndc z is the depth, T137)
		float diff = rayZ - sceneZ;
		if (diff > 0.0 && diff < stepLen * 2.5 + 0.3)
		{
			// refine between the last two samples
			vec3 a = p - dir * stepLen / 1.12, b = p;
			for (int k = 0; k < 5; ++k)
			{
				vec3 m = (a + b) * 0.5;
				vec4 cm = uViewProj * vec4(m, 1.0);
				vec2 uvm = cm.xy / cm.w * 0.5 + 0.5;
				float z = LinearDepth(texture(uSceneDepth, uvm).r);
				if (LinearDepth(cm.z / cm.w) > z) b = m; else a = m;
			}
			vec4 ch = uViewProj * vec4(b, 1.0);
			vec2 uvh = ch.xy / ch.w * 0.5 + 0.5;
			if (LinearDepth(texture(uSceneDepth, uvh).r) > uNearFar.y * 0.95) return vec4(0.0);   // that is the sky: use the environment instead
			// fade at the screen's edges and smoothly toward the end of the march (a step index would draw bands)
			float edge = smoothstep(0.0, 0.08, min(min(uvh.x, 1.0 - uvh.x), min(uvh.y, 1.0 - uvh.y)));
			float reach = 1.0 - smoothstep(0.55, 1.0, (float(i) + jitter) / 40.0);
			return vec4(texture(uSceneColor, uvh).rgb, edge * reach);
		}
	}
	return vec4(0.0);
}

// Integer lattice hash (stable at world coordinates of thousands of meters, where a fract-of-product hash goes regular).
float Hash(vec2 p)
{
	uvec2 q = uvec2(ivec2(floor(p))) * uvec2(1597334673u, 3812015801u);
	uint n = (q.x ^ q.y) * 1597334673u;
	return float(n) * (1.0 / 4294967295.0);
}
float Noise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(Hash(i), Hash(i + vec2(1, 0)), f.x), mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), f.x), f.y);
}
// Value noise and its gradient (x: value 0..1, yz: d/dp), quintic: the gradient is continuous, so normals made of it are.
vec3 NoiseD(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
	float a = Hash(i), b = Hash(i + vec2(1, 0)), c = Hash(i + vec2(0, 1)), d = Hash(i + vec2(1, 1));
	float k1 = b - a, k2 = c - a, k4 = a - b - c + d;
	return vec3(a + k1 * u.x + k2 * u.y + k4 * u.x * u.y, du * vec2(k1 + k4 * u.y, k2 + k4 * u.x));
}

// The pixel's footprint on the water (m) and how much of a band of wavelength `lambda` it can still show: all of it from
// eight pixels a wavelength, none under three (value noise and sharp crests hold detail finer than their period, and the
// sun's highlight turns any of it that aliases into glints).
float gFootprint;
float Band(float lambda) { return smoothstep(3.0, 8.0, lambda / gFootprint); }

// How coarse the depth buffer is at view depth z (one step, in meters). T137: reversed Z in 32-bit float stores about
// n / z, with a relative step of at most 2^-23, so a step is z * 2^-23 of view depth: 0.27 mm at 2.25 km. (The 24-bit
// buffer of before had z^2 (f - n) / (n f) / 2^24, meters far away, and SceneDepth averaged the pixels around in four or
// eight gathers to smooth the staircase it drew on a shallow bed; with steps this fine one sample is the bed.)
float DepthStep(float z)
{
	if (uOrtho != 0) return (uNearFar.y - uNearFar.x) * 5.9604645e-8;
	return z * 1.1920929e-7;
}

// Slope of the Gerstner set (the waves of lib/water_waves), band-limited; `lost` gathers the slope variance filtered out.
vec2 WaveSlope(vec2 p, inout float lost)
{
	vec2 slope = vec2(0.0);
	for (int i = 0; i < 4; ++i)
	{
		float c = cos(kAngle[i]), s = sin(kAngle[i]);
		vec2 d = vec2(uWaveDir.x * c - uWaveDir.y * s, uWaveDir.x * s + uWaveDir.y * c);
		float k = 6.2831853 / (uWaveLength * kLen[i]);
		float amp = uWaveHeight * kAmp[i] * (i == 0 ? 1.0 : uChop);
		float ph = k * dot(d, p) - k * sqrt(9.81 / k) * uTime;
		// T138: filtered as half its wavelength. The slow warp the shading reads the swell through squeezes a wave by up to
		// about twice in places, and the sun's highlight sharpens what is left into stripes: on a lake 1 km away the four straight
		// trains drew bands across the glitter patch (aerial_1000) at the plain footprint
		float w = Band(uWaveLength * kLen[i] * 0.5);
		slope += d * (amp * k * cos(ph) * w);
		lost += 0.5 * (amp * k) * (amp * k) * (1.0 - w * w);
	}
	return slope;
}

// One band of noise slope: `g` the gradient of NoiseD in its own coordinates, `scale` meters per unit of each coordinate,
// `gain` the slope it stands for. Returns the slope (in those axes) band-limited by its smallest scale.
vec2 NoiseBand(vec2 g, vec2 scale, float gain, inout float lost)
{
	float w = Band(min(scale.x, scale.y));
	lost += gain * gain * 0.3 * (1.0 - w * w);   // value noise: mean square gradient ~0.3 per unit
	return g / scale * gain * w;
}

// Caustics: the sun focused by the waves into a moving net of bright lines on the bed. One layer is the edges of a Voronoi
// diagram whose points wander in small circles (F2 - F1 is 0 on an edge), in cells of one unit; returns 0..1, 1 on a line.
float CausticNet(vec2 p, float t)
{
	vec2 i = floor(p), f = fract(p);
	float d1 = 8.0, d2 = 8.0;
	for (int y = -1; y <= 1; ++y)
		for (int x = -1; x <= 1; ++x)
		{
			vec2 g = vec2(x, y);
			vec2 h = vec2(Hash(i + g), Hash(i + g + vec2(37.0, 17.0)));
			vec2 o = 0.5 + 0.38 * sin(t * (0.7 + 0.5 * h.yx) + 6.2831853 * h);
			float d = length(g + o - f);
			if (d < d1) { d2 = d1; d1 = d; }
			else if (d < d2) d2 = d;
		}
	// (a line's width wanders along it with the distance to the nearest point: thicker near the junctions, as focused light is)
	return 1.0 - smoothstep(0.0, 0.06 + 0.16 * d1, d2 - d1);
}
// The same edges as threads of foam: `much` 0..1 widens them until the holes close.
float CausticThread(vec2 p, float t, float much)
{
	vec2 i = floor(p), f = fract(p);
	float d1 = 8.0, d2 = 8.0;
	for (int y = -1; y <= 1; ++y)
		for (int x = -1; x <= 1; ++x)
		{
			vec2 g = vec2(x, y), h = vec2(Hash(i + g + 5.0), Hash(i + g + vec2(61.0, 23.0)));
			float d = length(g + 0.5 + 0.45 * sin(t * (0.6 + 0.5 * h.yx) + 6.2831853 * h) - f);
			if (d < d1) { d2 = d1; d1 = d; }
			else if (d < d2) d2 = d;
		}
	float wide = 0.07 + 0.3 * much * much;
	return 1.0 - smoothstep(wide * 0.35, wide, d2 - d1);
}
// Two nets of different sizes, turned and drifting apart, through a slow warp so the lines wobble; filtered to their mean
// (about 0.12) as the pixel's footprint on the bed grows past the finer net's cells.
float Caustics(vec2 p, float t)
{
	float fine = Band(0.5);
	if (fine <= 0.0) return 0.12;
	vec2 w = p + NoiseD(p * 0.35 + vec2(t * 0.05, -t * 0.04)).yz * 0.9 + NoiseD(p * 1.1 - vec2(t * 0.11, t * 0.07) + 9.0).yz * 0.18;
	float a = CausticNet(mat2(0.8, -0.6, 0.6, 0.8) * w / 0.9, t * 0.9);
	float b = CausticNet(w / 0.55 + vec2(11.0, 3.0) + vec2(t * 0.06, t * 0.045), t * 1.2);
	// the bright lines are where both nets agree a little: brightest at their crossings, faint on their own
	float c = a * 0.45 + b * 0.3 + a * b * 0.6;
	return mix(0.12, c * c, fine);
}

float RippleAt(vec2 xz)
{
	float edge = max(abs(xz.x - uRippleRect.x), abs(xz.y - uRippleRect.y)) / uRippleRect.z;
	return textureLod(uRipples, xz / uRippleRect.z, 0.0).r * (1.0 - smoothstep(0.38, 0.5, edge));
}

void main()
{
	if (uMask > 0.0 && length(vPos.xz - uOriginXZ.xz) > uMask)
		discard;
	if (uHole.x <= uHole.z && all(greaterThan(vPos.xz, uHole.xy)) && all(lessThan(vPos.xz, uHole.zw)))
		discard;
	// T138: a lake mesh ends a little past where its depth (linear between the ground's samples) crosses zero: near the shore
	// of the heightmap, not at the edge of a triangle of its skirt. The skirt lies under the ground the grid describes, but the
	// terrain is drawn simplified (mesh detail) and can sag under the level between samples, where the skirt would show as a
	// straight edge. The margin (30 cm of negative depth) leaves the water to the drawn ground wherever it is close to the grid,
	// so the waterline and its foam stay where the eye sees the bank.
	float wet = 1.0;
	if (uLakeMesh != 0)
	{
		wet = clamp((vBody.x + 0.12) / max(fwidth(vBody.x), 1e-4) + 0.5, 0.0, 1.0);
		if (wet <= 0.0) discard;
	}
	vec3 V = normalize(uCamPos - vPos);
	float camDist = length(uCamPos - vPos);
	// the footprint: the longer side of the pixel on the surface (grazing views stretch it along the view)
	vec2 dpx = dFdx(vPos.xz), dpy = dFdy(vPos.xz);
	gFootprint = max(max(length(dpx), length(dpy)), 1e-4);
	vec2 q = vPos.xz;
	float t = uTime;
	float lost = 0.0;   // slope variance the filtering removed (goes into the roughness)

	float speed = vRiver.z;
	// A current and still water are cross-faded by the speed (no seam where a river slows down into a lake).
	float flowing = smoothstep(0.0, 0.35, speed);

	// Wind: its direction steers the ripples; slow patches of gusts (tens of meters, drifting downwind) make some water
	// rougher than the rest, so no pattern repeats over a lake.
	float windSpeed = length(uWind.xz);
	vec2 wd = windSpeed > 0.01 ? uWind.xz / windSpeed : normalize(uWaveDir + vec2(1e-4));
	vec2 ws = vec2(-wd.y, wd.x);
	float wind = clamp(windSpeed / 2.0, 0.35, 1.6);
	vec2 drift = wd * t * 0.9;
	float gust = Noise((q - drift) / 47.0) * 0.65 + Noise((q - drift * 1.3) / 17.0 + 13.0) * 0.35;
	gust = mix(0.35, 1.35, smoothstep(0.2, 0.8, gust));

	// Swell: the Gerstner set, gentler on a current. Its shading reads it through a slow warp of a few meters, so the four
	// straight wave trains do not draw a regular lattice of highlights from a hundred meters (the geometry keeps them
	// straight: its heights are the CPU's, WaterSurface::HeightAt).
	vec2 warp = NoiseD(q / 23.0 + 3.0).yz * uWaveLength * 0.3;
	vec2 slope = WaveSlope(q + warp, lost) * mix(0.75 + 0.35 * gust, 0.3, flowing) * (1.0 - 0.85 * min(uWindSea, 1.0));   // (a choppy sea hides its swell)
	lost *= mix(1.0, 0.1, flowing);

	// the waves coming in to the shore: their slope lies along the way out to sea
	vec2 surf = vec2(0.0);
	if (uSurf > 0.0 && vShore.x < 60.0)
	{
		surf = Surf(vShore.xy, q);
		float dh = Surf(vShore.xy + vec2(0.15, 0.0), q).x - Surf(vShore.xy - vec2(0.15, 0.0), q).x;
		slope += vShore.zw * (dh / 0.3) * Band(3.0);
	}

	float chop = 0.0;   // the wind sea's height, about -0.5..0.8: its crests let the light through
	float foamRapids = 0.0, foamBank = 0.0;   // rivers: the white water carried by the current (in the rapids, along the banks)
	if (flowing < 1.0)
	{
		// wind ripples: crests across the wind, travelling downwind at about the speed of waves that long
		vec2 c = vec2(dot(q, wd), dot(q, ws));
		// (a band the pixel cannot show is not sampled: only its variance is kept)
		float l = 0.0;
		vec2 rs = NoiseBand(NoiseD(vec2(c.x - t * 1.25, c.y * 0.55) / 1.6).yz, vec2(1.6, 1.6 / 0.55), 0.10, l);
		if (Band(0.55) > 0.0) rs += NoiseBand(NoiseD(vec2(c.x - t * 0.85, c.y * 0.6 + 7.0) / 0.55 + 31.0).yz, vec2(0.55, 0.55 / 0.6), 0.07, l);
		else l += 0.07 * 0.07 * 0.3;
		if (Band(0.21) > 0.0) rs += NoiseBand(NoiseD(vec2(c.x * 0.9 + c.y * 0.45 - t * 0.6, c.y * 0.9 - c.x * 0.45) / 0.21 + 57.0).yz, vec2(0.21), 0.05, l);
		else l += 0.05 * 0.05 * 0.3;
		float amount = uChop * wind * gust * (1.0 - flowing);
		slope += (wd * rs.x + ws * rs.y) * amount;
		// the wind sea: short choppy waves from 4 m down to a hand, each band turned from the last so they cross, their crests sharp and
		// their troughs round (ridged noise: the slope turns over at the crest)
		if (uWindSea > 0.0)
		{
			const float len[4] = float[4](2.6, 1.15, 0.5, 0.21), gain[4] = float[4](0.06, 0.12, 0.14, 0.10), turn[4] = float[4](0.35, -0.55, 0.8, -0.25), pace[4] = float[4](2.2, 1.6, 1.05, 0.7);
			float m = 0.0;
			vec2 s = vec2(0.0);
			// (seen low the pixel is long and thin: filtered by its mean size here, or the far sea would keep only its longest waves and look like silk)
			float whole = gFootprint;
			gFootprint = sqrt(max(length(dpx), length(dpy)) * max(min(length(dpx), length(dpy)), 1e-4));
			for (int i = 0; i < 4; ++i)
			{
				float shown = Band(len[i]);
				m += gain[i] * gain[i] * 1.2 * (1.0 - shown * shown);
				if (shown <= 0.0) continue;
				float cs = cos(turn[i]), sn = sin(turn[i]);
				vec2 a = vec2(cs * c.x + sn * c.y, cs * c.y - sn * c.x);
				vec3 n = NoiseD(vec2(a.x - t * pace[i], a.y * 0.55) / len[i] + float(i) * 23.7 + 0.35 * s * 4.0);
				float e = 2.0 * n.x - 1.0;
				vec2 g = -2.0 * e / sqrt(e * e + 0.03) * n.yz * vec2(1.0, 0.55) * gain[i] * shown;
				s += vec2(cs * g.x - sn * g.y, sn * g.x + cs * g.y);
				chop += (0.6 - abs(e)) * shown * (i < 2 ? 0.5 : 0.25);
			}
			gFootprint = whole;
			float k = uWindSea * mix(0.6, 1.15, gust) * (1.0 - flowing);
			slope += (wd * s.x + ws * s.y) * k;
			lost += m * k * k;
		}
		lost += l * amount * amount;
	}
	if (flowing > 0.0)
	{
		// The current: a pattern stretched along the river, drawn in the ribbon's own coordinates (arc length, across) so it
		// follows the bends, and advected by the speed of each point (faster in the middle). Two copies half a cycle apart
		// take turns (each fades out as it jumps back), with the cycle's phase shifted by a slow noise so the river does
		// not pulse all at once.
		// T138: in metres both ways: `across` (-1..1) times the ribbon's half-width at this row (widened at the mouth), so the
		// pattern keeps its size on a brook and on a wide river (clamped, not capped at a fixed range: rivers can be wider)
		float halfWidth = clamp(vBody.z, 0.5, 60.0);
		vec2 rc = vec2(vRiver.x, vRiver.y * halfWidth);
		const float cycle = 4.0;   // long enough that a patch is seen to travel before it fades
		float offset = Noise(rc * vec2(0.07, 0.25) + 3.0);
		float p0 = fract(t / cycle + offset), p1 = fract(p0 + 0.5);
		float w0 = 1.0 - abs(2.0 * p0 - 1.0), w1 = 1.0 - w0;
		float norm = inversesqrt(w0 * w0 + w1 * w1);   // keeps the contrast of the normals steady through the blend
		float fine = Band(0.4);
		vec2 fs = vec2(0.0);
		float l = 0.0;
		for (int k = 0; k < 2; ++k)
		{
			float ph = k == 0 ? p0 : p1;
			float wk = k == 0 ? w0 : w1;
			vec2 pc = rc - vec2(speed * cycle * (ph - 0.5), 0.0) + float(k) * vec2(17.3, 5.1);
			vec3 a = NoiseD(pc / vec2(3.2, 1.1));
			vec3 b = NoiseD(pc / vec2(1.1, 0.42) + 41.0);
			float lk = 0.0;
			vec2 fk = NoiseBand(a.yz, vec2(3.2, 1.1), 0.09, lk) + NoiseBand(b.yz, vec2(1.1, 0.42), 0.06, lk);
			if (Band(0.28) > 0.0) fk += NoiseBand(NoiseD(pc / vec2(0.36, 0.28) + 77.0).yz, vec2(0.36, 0.28), 0.03, lk);
			else lk += 0.03 * 0.03 * 0.3;
			fs += wk * norm * fk;
			l += wk * wk * norm * norm * lk;
			// the white water of this copy: thresholded here, so each copy's patches drift with it and fade, and the blend
			// never grows or shrinks a patch in place
			float s = a.x * 0.55 + b.x * 0.45;
			// ridged, turned off the axes (value noise lines up with its lattice): a net of bubbles
			float net = 0.6;
			if (fine > 0.0)
			{
				vec2 pn = mat2(0.8, -0.6, 0.6, 0.8) * (pc / vec2(0.3, 0.22));
				float r = 1.0 - abs(Noise(pn + 13.0) + Noise(pn * 1.9 + 29.0) * 0.6 - 0.8) * 1.25;
				net = mix(0.6, mix(0.3, 1.0, smoothstep(0.35, 0.85, r)), fine);
			}
			foamRapids += wk * smoothstep(0.55, 0.8, s) * net;
			foamBank += wk * smoothstep(0.45, 0.72, s) * net;
		}
		float rough = clamp(0.45 + speed * 0.35, 0.45, 1.6) * uChop * flowing;
		vec2 side = vec2(-vFlowDir.y, vFlowDir.x);
		slope += (vFlowDir * fs.x + side * fs.y) * rough;
		lost += l * rough * rough;
	}
	vec3 N = normalize(vec3(-slope.x, 1.0, -slope.y));

	// Ripples from rain, feet and swimmers.
	float ripple = 0.0, ringLight = 0.0;
	if (uRippleRect.z > 0.0)
	{
		float e = uRippleRect.w;
		float hL = RippleAt(vPos.xz - vec2(e, 0.0)), hR = RippleAt(vPos.xz + vec2(e, 0.0));
		float hD = RippleAt(vPos.xz - vec2(0.0, e)), hU = RippleAt(vPos.xz + vec2(0.0, e));
		vec2 g = vec2(hR - hL, hU - hD) / (2.0 * e);
		float wr = Band(e * 8.0);   // the rings are a few texels wide
		N = normalize(N + vec3(-g.x, 0.0, -g.y) * (uRippleStrength * 4.0 * wr));
		lost += dot(g, g) * (uRippleStrength * 4.0) * (uRippleStrength * 4.0) * (1.0 - wr * wr);
		ripple = RippleAt(vPos.xz) * wr;
		ringLight = clamp(length(g) * uRippleStrength * 5.0, 0.0, 1.0) * wr;
	}
	if (dot(N, V) < 0.0) N = reflect(N, vec3(0, 1, 0)); // keeps the horizon from flipping

	// Toksvig: the slope the pixel could not show widens the highlight instead of glittering.
	float a2 = uRoughness * uRoughness + lost;
	float alpha = sqrt(a2);

	// Thickness of the water: the scene's depth behind the surface along the view ray, turned into the vertical depth.
	vec2 uv = gl_FragCoord.xy / vec2(textureSize(uSceneDepth, 0));
	// the surface's own view depth from its position (exact: no depth buffer rounding)
	float surfZ = dot(vPos - uCamPos, normalize(cross(uCamUp, uCamRight)));
	float dz = DepthStep(surfZ);
	float sceneZ = LinearDepth(texture(uSceneDepth, uv).r);
	if (uLace > 0.0 && sceneZ < surfZ - 0.15)
	{
		// The edge of something that stands in front of the water: this sample of the pixel is water, but the resolved depth is that of the
		// thing in front, and the bare bed would show through in a row of bright dots. The bed's depth is the one of a neighbour.
		vec2 px = 1.0 / vec2(textureSize(uSceneDepth, 0));
		for (int y = -2; y <= 2; y++)
			for (int x = -2; x <= 2; x++)
				sceneZ = max(sceneZ, LinearDepth(texture(uSceneDepth, uv + vec2(x, y) * px).r));
	}
	float thickSigned = sceneZ - surfZ;
	float thick = max(thickSigned, 0.0);
	float rayLen = thick * camDist / max(surfZ, 1e-3);   // view z to distance along the ray
	float vdepth = rayLen * clamp(V.y, 0.0, 1.0);
	// How far the shore is, across the surface: the depth over how fast it changes (a flat shallow shelf is not all shore).
	float shelf = max(length(vec2(dFdx(vdepth), dFdy(vdepth))) / gFootprint, 0.03);
	float shoreDist = vdepth / shelf;
	if (uLakeMesh != 0)
	{
		// T138: a lake drawn from its mesh knows its depth and how far its shore is at every vertex (the ground's samples, exact,
		// whatever the distance). Up close the scene's depth is finer (it is the bed as drawn, per pixel, a vertex's is linear over a
		// whole cell of the grid), so it stays; as a pixel grows toward a cell the vertices take over, and the depth's derivative
		// (noise once a pixel spans meters of a shelf) stops deciding where the shore is. The distance crosses half a spacing at the
		// waterline (a cell's neighbour is one spacing away), so that is its zero.
		float meshDepth = max(vBody.x, 0.0);
		float meshShore = max(vBody.y - 0.5 * uLakeSpacing, 0.0);
		float far = smoothstep(0.08, 0.4, gFootprint / max(uLakeSpacing, 0.1));
		vdepth = mix(vdepth, meshDepth, far);
		shoreDist = mix(shoreDist, meshShore, far);
	}
	// Where the depth buffer cannot tell the bed from the surface (meters of view depth per step), nothing that hangs on
	// the exact depth (the foam line, a hard edge) is drawn: the water there is only its colour. T137: with float depth
	// that is never the case in perspective, but the shore's foam band (at most ~1.5 m across) still falls under a pixel
	// far away and would draw a dotted line: it fades out as the pixel's footprint grows past a meter.
	float certain = (1.0 - smoothstep(0.1, 0.6, dz)) * (1.0 - smoothstep(0.8, 1.6, gFootprint));

	// Light reaching the bed and coming back: down through the depth, then up along the view ray, refracted (n = 1.33).
	float cosT = sqrt(1.0 - (1.0 - V.y * V.y) / 1.7689);
	float path = vdepth * (1.0 + 1.0 / max(cosT, 0.25));
	vec3 L = normalize(-uSunDir);
	// The sun's shadow on the water: trees and huts on the bank darken the glitter, the light inside the water and the
	// caustics on the bed (the surface's shadow stands for the bed's: they are a few metres apart at most).
	float sunVis = Shadow9(vPos, vec3(0.0, 1.0, 0.0), L);
	vec3 amb = SkyIrradiance(vec3(0, 1, 0)) * uEnvIntensity * 0.55;
	// What the water scatters back: its shallow colour where it is thin, the deep colour where it is deep (fine silt
	// and plankton keep it from being a black hole).
	float absorb = 1.0 - exp(-vdepth / max(uClarity, 0.05));
	vec3 body = mix(uShallow, uDeep, pow(absorb, 0.8)) * (amb + uSunColor * max(L.y, 0.0) * 0.06 * mix(0.35, 1.0, sunVis));

	// (a crest is thin water with the sun behind it: it lights up in the shallow colour)
	body += uShallow * uSunColor * (0.028 * uWindSea * sunVis * max(chop, 0.0) * smoothstep(0.2, 1.2, vdepth));

	// (and the face of a wave about to break, green with the light through it)
	body += uShallow * uSunColor * (0.16 * sunVis * max(surf.x, 0.0) * smoothstep(0.1, 0.6, vdepth));

	// Refraction: look through the surface along a bent ray. Only take samples that lie behind the water
	// (objects in front of the surface must not smear into it); the bend grows with the water depth.
	vec2 bend = N.xz * clamp(vdepth, 0.0, 1.5) * 0.12 / max(surfZ, 1.0) * mix(6.0, 1.6, min(uWindSea, 1.0));   // (short waves are too shallow to pull the bed about)
	vec2 uvR = uv + bend;
	float zR = LinearDepth(texture(uSceneDepth, uvR).r);
	if (zR < surfZ) uvR = uv;
	vec3 seen = texture(uSceneColor, uvR).rgb;
	// Caustics on the bed seen through the water: strongest a little under the surface, gone in the deep (the light that
	// would draw them is absorbed on the way down and back) and where the bank's shadow falls. They move the light around,
	// so the bed between the lines is a little darker than before.
	if (uCaustics > 0.0 && L.y > 0.0)
	{
		float cw = uCaustics * sunVis * smoothstep(0.0, 0.25, L.y) * smoothstep(0.03, 0.3, vdepth) * exp(-vdepth / max(uClarity * 0.3, 0.05));
		if (cw > 0.004)
		{
			vec3 bed = vPos - V * rayLen;
			float c = Caustics(bed.xz, t);
			if (uLace > 0.0) c = mix(c, 0.12 + 0.5 * (Caustics(bed.xz * 1.9 + 7.0, t * 1.3) - 0.12) + 0.35 * (c - 0.12), min(uLace, 1.0));   // (a choppy sea breaks the net up: small and faint)
			seen *= max(1.0 + cw * (c * 2.2 - 0.2), 0.0);
		}
	}
	// Beer-Lambert along that path: red goes first, then green, blue survives longest; what is lost is replaced by the
	// light the water itself scatters toward the eye.
	vec3 T = exp(-vec3(0.9, 0.25, 0.12) * path / max(uClarity, 0.05));
	vec3 transmitted = seen * T + body * (1.0 - T);

	// Fresnel (F0 = 0.02, water), a little less at grazing angles on rough water; the sky prefiltered by the roughness.
	float cosV = clamp(dot(N, V), 0.0, 1.0);
	float F = 0.02 + (max(1.0 - alpha, 0.02) - 0.02) * pow(1.0 - cosV, 5.0);
	F *= 1.0 - 0.45 * min(uWindSea, 1.0) * smoothstep(0.1, 0.6, F);   // (toward the horizon one sees the near sides of the waves, which mirror less)
	vec3 R = reflect(-V, N);
	R.y = abs(R.y);
	vec3 refl = SkyPrefiltered(R, min(alpha * 3.0, 1.0)) * uEnvIntensity;
	if (uSSR > 0.0)
	{
		vec4 hit = TraceReflection(vPos + N * 0.02, R, Hash(gl_FragCoord.xy));
		refl = mix(refl, hit.rgb, hit.a * uSSR * (1.0 - smoothstep(0.2, 0.5, alpha)));
	}
	// The sun: GGX at the filtered roughness, so a far lake shows a broad glitter patch rather than single glints.
	vec3 H = normalize(L + V);
	float nl = max(dot(N, L), 0.0), nv = max(cosV, 1e-3);
	float nh = max(dot(N, H), 0.0);
	float dd = nh * nh * (a2 - 1.0) + 1.0;
	float D = a2 / (3.14159265 * dd * dd);
	float vis = 0.5 / (nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2) + 1e-5);
	float Fh = 0.02 + 0.98 * pow(1.0 - max(dot(V, H), 0.0), 5.0);
	vec3 glint = uSunColor * min(D * vis * nl * Fh, 40.0) * step(0.0, L.y) * sunVis;
	// Lamps and torches glitter on the surface too.
	uvec2 lamps = LampsAt(vPos);
	for (uint n = 0u; n < lamps.y; ++n)
	{
		uint i = uLampCells[lamps.x + n];
		vec4 lampAt = uLamps[i].PosRadius;
		vec3 toLight = lampAt.xyz - vPos;
		float d2 = dot(toLight, toLight);
		vec3 Lp = toLight * inversesqrt(d2);
		float w = 1.0;
		if (lampAt.w > 0.0) { float r = d2 / (lampAt.w * lampAt.w); w = clamp(1.0 - r * r, 0.0, 1.0); w *= w; }
		float nhp = max(dot(N, normalize(Lp + V)), 0.0);
		float dp = nhp * nhp * (a2 - 1.0) + 1.0;
		float sp = min(a2 / (3.14159265 * dp * dp) * 0.25 * max(dot(N, Lp), 0.0), 40.0);
		glint += uLamps[i].Color.rgb * (sp * w / (d2 + 0.01)) * F * step(0.0, Lp.y);
	}

	// Foam. At the shore: a broken, bubbly line where the water is shallow, with bands lapping in toward the land, and
	// whole stretches without it. On a river: white water in the rapids, and along the banks where the current is fast.
	float foam = 0.0, froth = 0.0;   // froth: the shade between the lumps of a roller
	// (the noise is only worth sampling near a shore, on a crest or a ripple; the rest of a lake skips it)
	float foamy = (1.0 - smoothstep(0.0, uFoamWidth * 1.4, vdepth)) * (1.0 - smoothstep(0.4, 1.5, shoreDist)) * certain
		+ step(0.8, (vPos.y - uOriginY) / max(uWaveHeight * 2.2, 1e-3)) * (1.0 - flowing) + step(0.015, abs(ripple));
	if (uFoam > 0.0 && foamy > 0.0)
	{
		float fine = Band(0.4);
		float bubbles = Noise(q * 2.3 + vec2(t * 0.21, -t * 0.17)) * mix(1.0, 0.6, fine) + (Noise(q * 6.1 - t * 0.33) - 0.5) * 0.4 * fine + 0.2 * (1.0 - fine);
		bubbles = clamp(bubbles, 0.0, 1.0);
		// inside the foam, a net of bubbles with the water showing between them
		vec2 pn = mat2(0.8, -0.6, 0.6, 0.8) * (q * 4.0) + vec2(-t * 0.5, t * 0.35);
		float net = 1.0 - abs(Noise(pn + 21.0) + Noise(pn * 1.9 + 37.0) * 0.6 - 0.8) * 1.25;
		float gaps = smoothstep(0.38, 0.6, Noise(q / 9.0 + t * 0.015 + 5.0));
		float width = uFoamWidth * (0.5 + 0.9 * gaps);
		// bands lapping in toward the land (their phase falls with the depth as time runs)
		float lap = 0.5 + 0.5 * sin(6.2831853 * (vdepth / max(uFoamWidth * 1.4, 0.05) + t * 0.22) + bubbles * 2.5);
		lap = mix(0.5, lap, Band(uFoamWidth * 1.4));
		// the shore: shallow, and near the waterline across the surface too (at most ~1.5 m of a flat shelf)
		float shore = (1.0 - smoothstep(0.0, width, vdepth)) * (1.0 - smoothstep(0.4, 1.5, shoreDist));
		// (on a current the still-water bubbles would not move with it: the banks' white water below stands in for them)
		float cover = shore * mix(0.55, 1.0, lap) * mix(0.1, 1.0, gaps) * certain * (1.0 - 0.7 * flowing);
		// crests of still water only: a river's ribbon lies in world space (its origin is 0), its height is not a wave's
		float crest = smoothstep(0.8, 1.0, (vPos.y - uOriginY) / max(uWaveHeight * 2.2, 1e-3)) * smoothstep(0.45, 0.9, bubbles) * Band(uWaveLength * 0.6) * (1.0 - flowing);
		float rip = smoothstep(0.015, 0.06, abs(ripple)) * 0.5;
		cover = clamp((cover + crest * 0.6 + rip) * uFoam, 0.0, 1.0);
		// the foam shows where the bubbles rise over what the cover leaves: a ragged edge, softer as the pixel grows
		float soft = 0.25 + 0.3 * (1.0 - fine);
		foam = smoothstep(1.0 - cover, 1.0 - cover + soft, bubbles + 0.2 * cover) * smoothstep(0.0, 0.1, cover);
		// foam is a lace of bubbles, not a sheet: the water shows through it, less where it is thick
		foam *= mix(0.6, 0.95, smoothstep(0.4, 0.9, cover)) * mix(1.0, mix(0.25, 1.0, smoothstep(0.35, 0.85, net)), fine);
		foam *= clamp(uFoamWidth * 3.0 / gFootprint, 0.0, 1.0);   // a line thinner than a pixel covers part of it
	}
	if (uLace > 0.0 && flowing < 1.0 && vdepth < 2.4 && certain > 0.0)
	{
		// the lace: what a broken wave leaves behind. Threads round holes of every size (three nets on a strong warp, so no cell keeps its
		// shape), thick where much foam lies and thin where little does; it lies in streaks along the shore, one for each wave that came in.
		vec2 w = q + NoiseD(q * 0.7 + vec2(t * 0.05, -t * 0.04)).yz * 0.5 + NoiseD(q * 2.6 - t * 0.06 + 5.0).yz * 0.13 + NoiseD(q * 7.9 + 9.0).yz * 0.035;
		float n1 = Noise(q / 2.9 + vec2(t * 0.02, 11.0)), n2 = Noise(q / 0.95 - t * 0.03 + 3.0);
		// (streaks: noise that runs fast across the depth and slowly along the shore)
		float in1 = vdepth / 0.20 + t * 0.16 + n1 * 3.0, in2 = vdepth / 0.075 + t * 0.21 + n1 * 4.0 + n2 * 1.5;
		float streak = Noise(vec2(in1, n1 * 2.0 + 4.0)) * 0.6 + Noise(vec2(in2, n2 * 2.0 + 17.0)) * 0.4;
		float much = smoothstep(0.38, 0.74, streak + 0.35 * (n2 - 0.5)) * smoothstep(0.25, 0.6, n1 * 0.6 + n2 * 0.4 + 0.12);
		much *= exp(-vdepth / 0.62) * (1.0 - smoothstep(1.2, 2.2, vdepth));
		much = max(much, 0.8 * smoothstep(0.07, 0.0, vdepth) * smoothstep(0.3, 0.62, n2 * 0.6 + n1 * 0.4));   // (the edge itself: a broken line of froth)
		float lace = 0.0;
		if (much > 0.01)
		{
			float threads = max(0.8 * CausticThread(w / 0.42 + 5.0, t * 0.25, much), max(CausticThread(w.yx / 0.19 + 19.0, t * 0.35, much) * smoothstep(0.15, 0.5, much), CausticThread(w / 0.085 + 31.0, t * 0.4, much) * smoothstep(0.35, 0.7, much)));
			lace = mix(much * 0.45, threads * mix(0.45, 1.0, Noise(q * 31.0) * 0.6 + Noise(q * 13.0 - t * 0.1) * 0.4), Band(0.12));
			lace = clamp(lace * smoothstep(0.02, 0.22, much), 0.0, 0.95);
		}
		foam = max(foam, lace * uLace * certain * (1.0 - flowing));
	}
	if (surf.y > 0.01)
	{
		// the white water of a broken wave: lumps tumbling down its front, torn into rags and threads as it is left behind
		vec2 w = q + NoiseD(q * 0.9 + vec2(t * 0.12, -t * 0.1)).yz * 0.35;
		float lumps = Noise(w * 2.7 + vShore.zw * t * 1.3) * 0.55 + Noise(w * 7.0 + vShore.zw * t * 1.9) * 0.3 + Noise(w * 17.0 - t * 0.4) * 0.15;
		float torn = Noise(q * 0.55 - t * 0.1);   // (the crest does not break everywhere at once)
		float much = surf.y * mix(0.45, 1.12, smoothstep(0.3, 0.62, torn));
		float cover = smoothstep(0.95 - 0.85 * much, 1.25 - 0.85 * much, lumps + 0.2);
		float threads = mix(0.6, max(CausticThread(w / 0.34, t * 0.5, much), CausticThread(w.yx / 0.13 + 7.0, t * 0.6, much)), Band(0.12));
		foam = max(foam, cover * mix(0.3 + 0.7 * threads, 1.0, smoothstep(0.6, 1.0, much)) * smoothstep(0.0, 0.02, thick));
		froth = cover * smoothstep(0.35, 0.8, much) * (lumps - 0.5);
	}
	if (uFoam > 0.0 && flowing > 0.0)
	{
		// on a river: white water carried by the current where it is fast, and along its banks (less tied to the foam
		// amount, which is the shore's)
		// T138: the banks' white water in metres from the waterline. The ribbon is 1.5 times as wide as the river (MakeRiverGeometry),
		// so the water meets the ground about a third of the way in from its edge; the band is half a metre on a brook and grows
		// slowly with the river's width (about a metre on one 9 m wide), not with the ribbon's share of it
		float halfWidth = clamp(vBody.z, 0.5, 60.0);
		float fromWater = (1.0 - abs(vRiver.y)) * halfWidth - halfWidth / 3.0;
		float bankBand = clamp(0.5 + 0.06 * (halfWidth / 0.75), 0.5, 1.6);
		float bank = (1.0 - smoothstep(bankBand * 0.4, bankBand, fromWater)) * smoothstep(0.8, 2.6, speed) * foamBank;
		float rapids = smoothstep(1.4, 3.4, speed) * foamRapids;
		foam = max(foam, max(bank, rapids) * flowing * (0.5 + 0.4 * min(uFoam, 1.0)));
	}
	// A waterfall: its sheet is white water falling in streaks (stretched down the drop, running fast), the pool under it churns with
	// foam that thins out downstream, and the lip just above it whitens as the water speeds over it.
	float fall = uLakeMesh == 0 ? clamp(vBody.y, 0.0, 1.0) : 0.0;
	float fallSheet = 0.0;
	if (fall > 0.0)
	{
		float halfWidth = clamp(vBody.z, 0.3, 60.0);
		vec2 fc = vec2(vRiver.y * halfWidth * 2.4, vRiver.x * 0.8 - t * 4.5);
		float streak = Noise(fc * vec2(1.0, 0.3)) * 0.6 + Noise(fc * vec2(2.6, 0.7) + 7.0) * 0.4;
		float churn = Noise(vec2(vRiver.x * 1.7 - t * 1.3, vRiver.y * halfWidth * 1.7) + 23.0) * 0.5 + Noise(vec2(vRiver.x * 4.1 - t * 2.2, vRiver.y * halfWidth * 4.1) + 51.0) * 0.5;
		// (1 only on the drop itself; where it starts and where its foam ends wander across the river, so the lip and the foot are no ruled lines)
		float across = Noise(vec2(vRiver.y * halfWidth * 1.3, 3.0)) * 0.65 + Noise(vec2(vRiver.y * halfWidth * 3.1, 11.0)) * 0.35;
		float sheet = smoothstep(0.62 + 0.3 * across, 1.0, fall);
		// the sheet is as wide as the water (two thirds of the ribbon), its edges frayed by the streaks; between the streaks the water shows,
		// glassy and darker
		float ragged = 0.5 + 0.18 * (streak - 0.5) * 2.0;
		float edge = 1.0 - smoothstep(ragged, ragged + 0.18, abs(vRiver.y));
		float streaks = smoothstep(0.2, 0.75, streak);
		float white = mix(smoothstep(0.35, 0.75, churn + fall * 0.35), mix(0.35, 1.0, streaks), sheet);
		float frayed = smoothstep(0.15, 0.55, fall + 0.45 * (across - 0.5) + 0.25 * (churn - 0.5));
		foam = max(foam, fall * frayed * white * mix(1.0, edge, sheet));
		fallSheet = sheet * edge * mix(0.75, 1.0, streaks);
		if (uStrands > 0.0)
		{
			// threads: the water comes down in ropes of a hand's width, each of finer and faster strings, that wander, part and join again;
			// through the thin places between them the wet rock shows
			float m = vRiver.y * halfWidth, down = vRiver.x;
			m += 0.16 * (Noise(vec2(m * 1.7, down * 0.9 - t * 0.5) + 31.0) - 0.5);
			float rope = Noise(vec2(m * 4.6, down * 0.32 - t * 2.2) + 5.0);
			float strings = Noise(vec2(m * 15.0, down * 0.55 - t * 3.6) + 17.0);
			float hairs = Noise(vec2(m * 39.0, down * 1.3 - t * 5.2) + 43.0);
			float spatter = Noise(vec2(m * 9.0, down * 4.5 - t * 6.0) + 67.0);
			float veil = smoothstep(0.24, 0.62, rope * 0.55 + strings * 0.3 + hairs * 0.15);
			float thread = smoothstep(0.38, 0.72, strings * 0.45 + hairs * 0.3 + spatter * 0.25);
			float k = min(uStrands, 1.0) * sheet;
			foam = mix(foam, edge * veil * mix(0.3, 0.9, thread), k);
			fallSheet *= mix(1.0, veil * mix(0.45, 1.0, thread), k);
		}
	}
	foam = clamp(foam, 0.0, 1.0);
	vec3 foamColor = (amb + uSunColor * max(L.y, 0.0) * mix(0.1, 0.3 * mix(0.3, 1.0, sunVis), min(uLace, 1.0))) * vec3(1.6);
	foamColor *= mix(vec3(1.0), vec3(1.25, 1.03, 0.76), min(uStrands, 1.0) * fall);   // (it carries the warm of the rock behind)

	// (the falling water is broken and aerated, no mirror: on a steep sheet the Fresnel term turned it into a pane of glass reflecting the sky)
	F *= 1.0 - 0.8 * fall;
	glint *= 1.0 - fall;
	vec3 color = mix(transmitted, refl, F) + glint;
	color += (uSkyHorizon * uEnvIntensity * 0.8 + 0.06) * ringLight * 0.8;   // rings catch the light of the sky
	foamColor *= 1.0 + clamp(froth * 2.2, -0.45, 0.35);
	color = mix(color, foamColor, foam);
	// no hard edge where the water meets the shore; far away the edge is as soft as the depth buffer is coarse
	float opacity = smoothstep(0.3 * dz, 0.05 + 1.5 * dz, thickSigned);
	opacity = max(opacity, foam * smoothstep(0.0, 0.01, thick));
	opacity = max(opacity, fallSheet * 0.92);   // (the sheet of a fall hangs in front of its rock: no depth under it to measure)
	opacity *= vRiver.w;   // a river dissolves into the lake it flows into
	opacity *= wet;

	if (Foggy())
	{
		vec3 away = normalize(vPos - uCamPos), haze = FogTint(away);
		// the sea's edge melts into the sky that stands behind it (a photographed sky has not the haze's one colour all round: it drew a line there)
		if (uHasEnvMap != 0) haze = mix(haze, SkyColor(normalize(vec3(away.x, 0.0, away.z))), smoothstep(120.0, 700.0, camDist));
		color = mix(haze * uEnvIntensity, color, FogKeep(camDist, vPos.y));
	}
	outColor = vec4(min(color, vec3(64.0)), opacity);
	outAmbient = vec4(0.0, 0.0, 0.0, opacity);   // no SSAO on the water: it hides the ambient of the bed behind it
}
