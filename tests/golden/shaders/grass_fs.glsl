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
in vec3 vWorld;
in float vT;
in float vSeed;
in vec3 vNormal;
in float vSide;
in vec4 vTint;
flat in vec3 vRoot;
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outAmbient;   // the ambient (indirect) part of outColor, for the SSAO (Renderer::m_SceneAmbient)
layout(binding = 0) uniform sampler2DShadow uShadowMap;
uniform vec3 uBase;
uniform vec3 uTip;
uniform vec3 uDry;
uniform float uDryAmount;
// T46: the foliage terms of the PBR's LAYER_FOLIAGE, per field (GrassGpu::Look; all 0: the grass as before)
uniform float uTranslucency;
uniform vec3 uTransmissionTint;
uniform float uColorVariation;
uniform float uMacroVariation;
uniform vec4 uFoliageShade;   // T128: base occlusion, its height (m; 0: no occlusion), interior occlusion, backlight spread (GrassGpu::Look)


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
float FHash3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float FNoise2(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(FHash3(vec3(i, 0.0)), FHash3(vec3(i + vec2(1, 0), 0.0)), f.x), mix(FHash3(vec3(i + vec2(0, 1), 0.0)), FHash3(vec3(i + vec2(1, 1), 0.0)), f.x), f.y);
}
vec3 FoliageVary(vec3 c, vec3 origin, vec3 world, float amount, float macro)
{
	if (amount > 0.0)
	{
		float h1 = FHash3(origin * 1.37 + 0.11), h2 = FHash3(origin.zxy * 2.11 + 5.3), h3 = FHash3(origin.yzx * 3.07 + 9.1);
		float a = (0.3 - h1) * amount * 0.55;   // radians around the grey axis: negative turns green toward yellow, positive toward a deeper green
		const vec3 k = vec3(0.57735027);
		c = c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
		float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
		c = mix(vec3(lum), c, 1.0 - h2 * amount * 0.45);   // only toward grey (olive): more saturation pushed a green's blue below zero (lime)
		c *= 1.0 + (h3 - 0.5) * amount * 0.7;
	}
	if (macro > 0.0)
	{
		float m = FNoise2(world.xz * 0.07) * 0.65 + FNoise2(world.xz * 0.19 + 7.0) * 0.35;
		vec3 patchTint = mix(vec3(1.06, 1.02, 0.9), vec3(0.86, 0.87, 0.8), smoothstep(0.3, 0.7, m));
		c *= mix(vec3(1.0), patchTint, macro);
	}
	return max(c, vec3(0.0));
}
// T128: FoliageVary in two parts the PBR VS works out, so the FS only multiplies:
// max(FoliagePatchTint(world, macro) * (FoliageInstanceMatrix(origin, amount) * c), 0) == FoliageVary(c, origin, world, amount, macro).
// The hue turn, the saturation and the brightness are linear in the colour and depend only on the origin: one matrix per instance (flat).
// The macro patch depends only on the world position, at the scale of tens of metres: per vertex.
mat3 FoliageInstanceMatrix(vec3 origin, float amount)
{
	if (amount <= 0.0)
		return mat3(1.0);
	float h1 = FHash3(origin * 1.37 + 0.11), h2 = FHash3(origin.zxy * 2.11 + 5.3), h3 = FHash3(origin.yzx * 3.07 + 9.1);
	float a = (0.3 - h1) * amount * 0.55;
	const vec3 k = vec3(0.57735027);
	float ca = cos(a), sa = sin(a);
	mat3 R = ca * mat3(1.0) + sa * mat3(0.0, k.z, -k.y, -k.z, 0.0, k.x, k.y, -k.x, 0.0) + (1.0 - ca) * outerProduct(k, k);   // cross(k, c) as a matrix
	float s = 1.0 - h2 * amount * 0.45;   // only ever toward grey: more saturation pushed a green's blue below zero (lime)
	mat3 S = s * mat3(1.0) + (1.0 - s) * outerProduct(vec3(1.0), vec3(0.2126, 0.7152, 0.0722));   // mix(vec3(lum), c, s)
	return (1.0 + (h3 - 0.5) * amount * 0.7) * S * R;
}
vec3 FoliagePatchTint(vec3 world, float macro)
{
	if (macro <= 0.0)
		return vec3(1.0);
	float m = FNoise2(world.xz * 0.07) * 0.65 + FNoise2(world.xz * 0.19 + 7.0) * 0.35;
	return mix(vec3(1.0), mix(vec3(1.06, 1.02, 0.9), vec3(0.86, 0.87, 0.8), smoothstep(0.3, 0.7, m)), macro);
}
float FoliageThrough(vec3 N, vec3 V, vec3 L)
{
	return pow(clamp(dot(V, -L), 0.0, 1.0), 4.0) * 3.0 + clamp(dot(-N, L), 0.0, 1.0);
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
float GrassShadow(vec3 p)
{
	if (uShadowsOn == 0) return 1.0;
	if (uCascadeCount > 0) return CascadeShadow(p, vec3(0.0, 1.5, 0.0), 1, 1.0);
	vec4 lp = uLightVP * vec4(p + vec3(0.0, uShadowTexel, 0.0), 1.0);
	vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
	if (c.z > 1.0 || c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0) return 1.0;
	c.z -= 0.0006;
	vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
	float sum = 0.0;
	for (int x = -1; x <= 1; ++x)
		for (int y = -1; y <= 1; ++y)
			sum += texture(uShadowMap, vec3(c.xy + vec2(x, y) * texel, c.z));
	return sum / 9.0;
}

void main()
{
	vec3 N = normalize(vNormal);
	if (!gl_FrontFacing) N = -N;
	N = normalize(mix(vec3(0.0, 1.0, 0.0), N, 0.55));   // fields shade like a soft carpet

	float variation = 0.78 + 0.44 * fract(vSeed * 13.7);
	vec3 col = mix(uBase, uTip, pow(max(vT, 0.0), 0.8)) * variation * vTint.rgb;   // vT can interpolate to a hair below 0: pow(<0) is NaN, which bloom/DOF smear over the screen
	if (uColorVariation > 0.0 || uMacroVariation > 0.0)   // T46: by clumps of ~0.6 m (the root's cell), and the world's macro patches
		col = FoliageVary(col, floor(vRoot * 1.6), vWorld, uColorVariation, uMacroVariation);
	float dry = max(step(1.0 - uDryAmount, fract(vSeed * 7.31)), clamp(vTint.a, 0.0, 1.0));
	col = mix(col, uDry * (0.55 + 0.45 * vT), dry * 0.85);
	col = mix(col, vec3(0.9, 0.93, 0.96), uSnowCover * 0.85 * smoothstep(0.05, 0.8, vT));
	col *= 1.0 - 0.3 * uWetness;

	vec3 L = normalize(-uSunDir);
	vec3 V = normalize(uCamPos - vWorld);
	float wrap = clamp(dot(N, L) * 0.5 + 0.5, 0.0, 1.0);
	wrap *= wrap;
	float trans = pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * 0.55 * vT;   // sun shining through the blades
	float shadow = GrassShadow(vWorld);
	// T128: the PBR foliage's occlusion from the pivot (ObjectShaders.h, T107), the blade's root as the pivot: dark where it meets the
	// ground, fading out by `height` up, and near the root's vertical; it replaces the blade's own darker root, dims the ambient and the light
	// through the blade fully and the sun half. Without it (height 0) the grass is as before.
	float ambientOcc = 0.4 + 0.6 * vT;   // darker at the root
	float leafOcc = 1.0;
	if (uFoliageShade.y > 0.0)
	{
		vec3 rel = vWorld - vRoot;
		float up = clamp(rel.y / uFoliageShade.y, 0.0, 1.0);
		float baseOcc = 1.0 - up * up * (3.0 - 2.0 * up);
		float core = (1.0 - smoothstep(0.0, uFoliageShade.y, length(rel.xz))) * (1.0 - smoothstep(uFoliageShade.y, 3.0 * uFoliageShade.y, rel.y));
		leafOcc = (1.0 - uFoliageShade.x * baseOcc) * (1.0 - uFoliageShade.z * core);
		ambientOcc = leafOcc;
	}
	vec3 direct = uSunColor * (wrap * 0.9 + trans) * (shadow * (0.5 + 0.5 * leafOcc)) / 3.14159;
	FieldLight field = FieldAt(vWorld);
	vec3 ambient = (SkyIrradiance(N) * uEnvIntensity * FieldSky(field, N) + FieldBounce(field, N)) * ambientOcc;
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
			float turned = clamp(dot(N, toward) * 0.5 + 0.5, 0.0, 1.0);
			direct += uLamps[i].Color.rgb * (window / (d2 + 0.01 + abs(uLamps[i].Color.w)) * turned * turned * (0.5 + 0.5 * leafOcc) * LampLit(i, vWorld, toward) / 3.14159);
		}
	}
	vec3 color = col * (direct + ambient);
	if (uTranslucency > 0.0)   // T46: the PBR foliage's diffuse transmission, on top of the blades' own `trans`, stronger toward the tip
	{
		float through;
		if (uFoliageShade.w > 0.0)
		{
			// T128: the PBR foliage's spread (T107): the sun's direction bent by the normal and a wider lobe, and the grazing edges
			float spread = uFoliageShade.w;
			vec3 Lb = normalize(L + N * (0.6 * spread));
			float edge = pow(1.0 - abs(dot(N, V)), 3.0) * (0.5 + 0.5 * dot(V, -L));
			through = pow(clamp(dot(V, -Lb), 0.0, 1.0), 4.0 - 2.5 * spread) * 3.0 + clamp(dot(-N, L), 0.0, 1.0) + edge * 1.5 * spread;
		}
		else
			through = FoliageThrough(N, V, L);
		color += col * uTransmissionTint * (uTranslucency * vT * leafOcc) * uSunColor * (shadow / 3.14159) * through;
	}

	float fogKeep = 1.0;
	if (Foggy())
	{
		float dist = length(vWorld - uCamPos);
		fogKeep = FogKeep(dist, vWorld.y);
		color = mix(FogTint((vWorld - uCamPos) / max(dist, 1e-3)) * uEnvIntensity, color, fogKeep);
	}
	float alpha = 1.0 - smoothstep(0.7, 1.0, abs(vSide));   // soft edges, resolved by alpha-to-coverage
	outColor = vec4(clamp(color, vec3(0.0), vec3(4096.0)), alpha);
	outAmbient = vec4(clamp(col * ambient * fogKeep, vec3(0.0), vec3(4096.0)), alpha);
}
