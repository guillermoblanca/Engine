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
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;    // rivers: x = opacity (fades out where the river runs into a lake), z = half-width (m)
layout(location = 2) in vec2 aUV;        // rivers: x = across (-1..1), y = arc length / 4 (m)
layout(location = 3) in vec4 aTangent;   // rivers: xy = flow direction, z = speed (m/s, slower at the banks), w = |across|
// T138, the lake mesh (LakeVertex, GB/World/Water/LakeMesh.h; location 4 is its lake index, drawn one lake per call so unread here):
layout(location = 5) in float aDepth;    // m, the lake's level minus the ground at this sample (signed: <= 0 on the skirt)
layout(location = 6) in float aShore;    // m from this sample to the nearest one that is not the lake's (0 on the skirt)
uniform vec3 uOrigin;
uniform int uRiver;
uniform int uLakeMesh;   // 1: a lake drawn from its mesh (aDepth, aShore are set)
out vec3 vPos;
out vec4 vRiver;     // rivers: x = along (m), y = across (-1..1), z = speed (m/s), w = opacity; lakes: 0, 0, 0, 1
out vec2 vFlowDir;   // rivers: the direction of the current (xz)
out vec4 vShore;     // a grid with a shore (uSurf > 0): the distance to the waterline, how much of a beach, the way out to sea (xz)
out vec3 vBody;      // lake mesh: x = depth (m), y = distance to the shore (m); rivers: y = waterfall (0..1), z = half-width (m); otherwise 0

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

void main()
{
	vec3 world = aPos + uOrigin;
	float fade = 1.0 - smoothstep(30.0, 120.0, length(world.xz - uCamPos.xz));
	vec2 slope;
	vec3 w = Waves(world.xz, fade, slope);
	vShore = uSurf > 0.0 ? aTangent : vec4(1000.0, 0.0, 0.0, 0.0);
	world += vec3(w.x, w.y + Surf(vShore.xy, world.xz).x, w.z);
	vPos = world;
	vRiver = uRiver != 0 ? vec4(aUV.y * 4.0, aUV.x, aTangent.z, aNormal.x) : vec4(0.0, 0.0, 0.0, 1.0);
	vFlowDir = uRiver != 0 ? aTangent.xy : vec2(1.0, 0.0);
	vBody = uLakeMesh != 0 ? vec3(aDepth, aShore, 0.0) : uRiver != 0 ? vec3(0.0, aNormal.y - 1.0, aNormal.z) : vec3(0.0);
	gl_Position = uViewProj * vec4(world, 1.0);
	// (T137: no depth bias. The 24-bit buffer of before had steps meters deep far away, and a shallow bed that rounded to
	// the water's own depth hid it; reversed float depth resolves under a millimetre at 2 km.)
}
