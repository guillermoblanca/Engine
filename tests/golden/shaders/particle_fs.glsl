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
in vec2 vUV;
in vec4 vColor;
in vec3 vWorld;
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outAmbient;   // the ambient (indirect) part of outColor, for the SSAO (Renderer::m_SceneAmbient)
layout(binding = 0) uniform sampler2D uSprite;
layout(binding = 1) uniform sampler2D uSceneDepth;
uniform vec3 uLight;            // on what does not glow (Scene::ParticleLight)
uniform float uSoft;            // soft particle fade distance (world units), 0 = off

float LinearDepth(float d)
{
	if (uOrtho != 0) return uNearFar.y - d * (uNearFar.y - uNearFar.x);
	return uNearFar.x * uNearFar.y / (uNearFar.x + d * (uNearFar.y - uNearFar.x));
}
layout(binding = 2) uniform sampler2D uAirCells;
uniform vec2 uAirLit;           // the light in the air (AirVolume.h): x how much of uLight is left with it, y how much of it the particle takes (0: none)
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

void main()
{
	vec4 t = texture(uSprite, vUV);
	float a = vColor.a * t.a;
	if (uSoft > 0.0)
	{
		vec2 uv = gl_FragCoord.xy / vec2(textureSize(uSceneDepth, 0));
		float diff = LinearDepth(texture(uSceneDepth, uv).r) - LinearDepth(gl_FragCoord.z);
		a *= clamp(diff / uSoft, 0.0, 1.0);
	}
	if (Foggy())
	{
		a *= FogKeep(length(vWorld - uCamPos), vWorld.y);   // distant particles melt into the fog
	}
	vec3 light = uLight;
	if (uAirLit.y > 0.0)   // in a shaft of light it shines, in the shade beside it it does not
	{
		vec4 at = uViewProj * vec4(vWorld, 1.0);
		light = light * uAirLit.x + AirCell(uAirCells, at.xy / at.w * 0.5 + 0.5, at.w).rgb * uAirLit.y;
	}
	outColor = vec4(vColor.rgb * t.rgb * light, a);
	outAmbient = vec4(0.0, 0.0, 0.0, a);   // no ambient of its own: blended, it hides the one behind (additive: unchanged)
}
