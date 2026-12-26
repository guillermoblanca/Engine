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
