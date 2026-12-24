#pragma once

// The sky background. Assemble with Shaders::Assemble (Shaders.h).

namespace GB::Shaders
{
	// Sky background: the lib/sky colour plus stars, moon, clouds and the sun disc (with FullscreenVS).
	inline constexpr const char* SkyFS = R"GLSL(#version 450 core
#include "lib/frame"
in vec2 vUV;
#include "lib/scene_targets"
#include "lib/sky"


float SHash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float SHash3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float SNoise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(SHash(i), SHash(i + vec2(1, 0)), f.x), mix(SHash(i + vec2(0, 1)), SHash(i + vec2(1, 1)), f.x), f.y);
}
float Fbm(vec2 p)
{
	float v = 0.0, a = 0.5;
	for (int i = 0; i < 5; ++i) { v += a * SNoise(p); p = p * 2.03 + 11.7; a *= 0.5; }
	return v;
}
// Cloud density along a direction (plane projection, drifting with the wind).
float Clouds(vec3 d, out float lit)
{
	lit = 1.0;
	if (d.y < 0.02) return 0.0;
	vec2 p = d.xz / (d.y + 0.15) * 1.6 + uWind.xz * uTime * 0.004;
	float n = Fbm(p);
	float cover = clamp(uCloudCover, 0.0, 1.0);
	float dens = smoothstep(1.0 - cover * 0.9 - 0.12, 1.0 - cover * 0.9 + 0.22, n * 1.25);
	// brighter on the sun side: shift the sample toward the sun and compare
	vec2 toSun = normalize(-uSunDir.xz + 1e-4);
	float n2 = Fbm(p + toSun * 0.12);
	lit = clamp(0.55 + (n - n2) * 5.0, 0.15, 1.0);
	return dens * smoothstep(0.02, 0.2, d.y);
}
// The stars over a photographed sky: small, steady in the sky's own turn, gone behind the clouds (what is bright in the map).
vec3 NightStars(vec3 d, float clear)
{
	float a = uTime * 0.0006, c = cos(a), s = sin(a);
	vec3 q = vec3(c * d.x + s * d.z, d.y, c * d.z - s * d.x), sum = vec3(0.0);
	for (int k = 0; k < 2; ++k)
	{
		float size = k == 0 ? 230.0 : 120.0;
		vec3 cell = floor(q * size);
		float h = SHash3(cell + float(k) * 17.0);
		vec3 at = (cell + 0.25 + 0.5 * vec3(SHash3(cell + 3.1), SHash3(cell + 5.7), SHash3(cell + 9.3))) / size;
		float far = length(q - normalize(at)) * size;   // (each as a point on the sphere: round whatever the cell cuts)
		float star = step(k == 0 ? 0.97 : 0.988, h) * exp(-far * far * (k == 0 ? 60.0 : 48.0));
		float tw = 0.8 + 0.2 * sin(uTime * (1.5 + h * 4.0) + h * 40.0);
		vec3 tint = mix(vec3(1.0, 0.82, 0.62), vec3(0.72, 0.84, 1.0), SHash3(cell + 1.7));
		sum += tint * star * tw * (k == 0 ? 0.5 : 1.0) * (0.16 + 2.4 * pow(SHash3(cell + 7.0), 6.0));
	}
	float band = dot(q, normalize(vec3(0.62, 0.32, -0.55)));
	float milk = exp(-band * band * 22.0) * (0.35 + 0.65 * Fbm(vec2(atan(q.z, q.x) * 3.0, q.y * 7.0)));
	return (sum + vec3(0.034, 0.038, 0.055) * milk) * clear * smoothstep(0.0, 0.22, d.y);
}
// The moon's face: a sphere a little short of full, its seas and its rays; .a: how much of the pixel it covers.
vec4 MoonFace(vec3 d)
{
	const float kSize = 0.0165;   // (its radius, radians: twice and a bit the real one, as one remembers it)
	vec3 m = uSkyMoon.xyz, side = normalize(cross(vec3(0.0, 1.0, 0.0), m)), up = cross(m, side);
	vec2 p = vec2(dot(d, side), dot(d, up)) / kSize;
	float r = length(p);
	if (r > 1.1 || dot(d, m) < 0.0) return vec4(0.0);
	vec3 n = vec3(p, sqrt(max(1.0 - r * r, 0.0)));
	float lit = smoothstep(-0.08, 0.5, dot(n, normalize(vec3(0.62, 0.25, 0.75))));
	vec2 q = p * 2.1 + n.z;
	float seas = smoothstep(0.42, 0.62, Fbm(q + 3.7)), pits = Fbm(q * 5.0);
	vec3 face = mix(vec3(1.0, 0.97, 0.9), vec3(0.55, 0.57, 0.62), seas * 0.75) * (0.82 + 0.36 * pits);
	return vec4(face * (0.03 + 0.97 * lit), 1.0 - smoothstep(0.96, 1.04, r));
}
void main()
{
	vec4 w = uInvViewProj * vec4(vUV * 2.0 - 1.0, 0.0, 1.0);   // a point on the far plane (reversed Z: depth 0, T137)
	vec3 d = normalize(w.xyz / w.w - uCamPos);
	// (below the horizon the background is what lies past the map's edge: the far land or sea lost in the haze, the horizon's colour; the
	// sky's grey ground there drew a band under the horizon. SkyColor keeps its lower half for the reflections and the light.)
	vec3 col = SkyColor(vec3(d.x, max(d.y, 0.0), d.z)) * uEnvIntensity;
	// Stars (and a moon) where it is dark.
	bool bodies = uSkySun.w > 0.0;
	float over = smoothstep(-0.004, 0.004, d.y);   // (they set behind the sea's line)
	vec3 plain = bodies ? col / max(uEnvIntensity * mix(uEnvExposure, uEnvNext.y, uEnvNext.w), 1e-5) : vec3(0.0);
	float clear = bodies ? 1.0 - smoothstep(0.16, 0.5, dot(plain, vec3(0.21, 0.72, 0.07))) : 0.0;   // (of the map as it is: under its exposure)
	if (bodies)
	{
		if (uStars > 0.0) col += NightStars(d, clear) * uStars;
		if (max(uSkyMoonLight.r, uSkyMoonLight.b) > 0.0)
		{
			float md = max(dot(d, uSkyMoon.xyz), 0.0);
			vec4 face = MoonFace(d);
			float seen = over * (0.25 + 0.75 * clear);
			col = mix(col, col * 0.4 + face.rgb * uSkyMoonLight.rgb, face.a * seen);
			col += uSkyMoonLight.rgb * (0.055 * pow(md, 900.0) + 0.016 * pow(md, 60.0)) * over;
		}
	}
	if (!bodies && uStars > 0.0 && d.y > -0.05)
	{
		vec3 cell = floor(d * 190.0);
		float h = SHash3(cell);
		vec3 local = fract(d * 190.0) - (0.25 + 0.5 * vec3(SHash3(cell + 3.1), SHash3(cell + 5.7), SHash3(cell + 9.3)));
		float star = step(0.985, h) * smoothstep(0.22, 0.0, length(local)) * smoothstep(0.0, 0.25, d.y + 0.05);
		float tw = 0.7 + 0.3 * sin(uTime * (2.0 + h * 5.0) + h * 40.0);
		col += vec3(0.85, 0.9, 1.0) * star * tw * (0.5 + 3.0 * SHash3(cell + 7.0)) * uStars;
		float band = exp(-pow(dot(d, normalize(vec3(0.3, 0.9, 0.35))) * 3.0, 2.0)) * (0.5 + 0.5 * SNoise(d.xz * 9.0 / (d.y + 0.4)));
		col += vec3(0.05, 0.06, 0.09) * band * uStars;
	}
	float sd = max(dot(d, bodies ? uSkySun.xyz : -uSunDir), 0.0);
	if (!bodies && uStars > 0.0)
	{
		float moon = smoothstep(0.99955, 0.99975, sd);
		vec3 moonCol = vec3(0.85, 0.9, 1.0) * (0.6 + 0.4 * SNoise(d.xz * 400.0 / (abs(d.y) + 0.2)));
		col += moonCol * moon * 3.0 * uStars + vec3(0.25, 0.3, 0.45) * pow(sd, 90.0) * 0.25 * uStars;
	}
	float cl = 0.0, lit = 1.0;
	if (uCloudCover > 0.0)
	{
		cl = Clouds(d, lit);
		vec3 cloudCol = (SkyIrradiance(vec3(0, 1, 0)) * 0.9 + uSunColor * 0.045 * lit + uSkyHorizon * 0.3) * uEnvIntensity;
		cloudCol = mix(cloudCol, cloudCol * 0.45, clamp(uCloudCover - 0.6, 0.0, 0.4) * 2.0);
		col = mix(col, cloudCol, cl * 0.92);
	}
	float fogAmount = clamp((uFogDensity + uHaze.x) * 30.0, 0.0, 1.0);
	col = mix(col, FogTint(d), fogAmount * (1.0 - smoothstep(0.0, 0.6, d.y)));
	float s = sd;
	col += (bodies ? uSkySunLight.rgb * over : uSunColor) * (pow(s, 1500.0) * 40.0 + pow(s, 24.0) * 0.06) * (1.0 - fogAmount * 0.85) * (1.0 - cl * 0.85);
	outColor = vec4(col, 1.0);
	outAmbient = vec4(0.0);
}
)GLSL";
}
