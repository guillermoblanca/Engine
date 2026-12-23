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
	vec4 uPointPosRadius[32];                 // xyz position, w radius (32 = Renderer::MaxPointLights)
	vec4 uPointColor[32];                     // rgb color * intensity; |w| the lamp's size squared, w < 0: not in the baked shares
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

void main()
{
	vec3 world = aPos + uOrigin;
	float fade = 1.0 - smoothstep(30.0, 120.0, length(world.xz - uCamPos.xz));
	vec2 slope;
	vec3 w = Waves(world.xz, fade, slope);
	world += vec3(w.x, w.y, w.z);
	vPos = world;
	vRiver = uRiver != 0 ? vec4(aUV.y * 4.0, aUV.x, aTangent.z, aNormal.x) : vec4(0.0, 0.0, 0.0, 1.0);
	vFlowDir = uRiver != 0 ? aTangent.xy : vec2(1.0, 0.0);
	vBody = uLakeMesh != 0 ? vec3(aDepth, aShore, 0.0) : uRiver != 0 ? vec3(0.0, aNormal.y - 1.0, aNormal.z) : vec3(0.0);
	gl_Position = uViewProj * vec4(world, 1.0);
	// (T137: no depth bias. The 24-bit buffer of before had steps meters deep far away, and a shallow bed that rounded to
	// the water's own depth hid it; reversed float depth resolves under a millimetre at 2 km.)
}
