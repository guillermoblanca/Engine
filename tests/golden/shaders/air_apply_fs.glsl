#version 450 core
in vec2 vUV;
out vec4 outColor;   // blended: the scene times a, plus rgb
layout(binding = 0) uniform sampler2D uTotal;
layout(binding = 1) uniform sampler2D uSceneDepth;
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
float LinearDepth(float d)
{
	if (uOrtho != 0) return uNearFar.y - d * (uNearFar.y - uNearFar.x);
	return uNearFar.x * uNearFar.y / (uNearFar.x + d * (uNearFar.y - uNearFar.x));
}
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
