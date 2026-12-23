#pragma once

// lib/glass: what the GB_GLASS program of PBRFS adds (Renderer's fourth variant, for the materials GlassOn says: MaterialTable.h).
// - The inside of a crystal or a gem. The rays that enter the surface are followed through a field of cells: where the ray goes from one
//   cell to the next there is a broken plane with a normal of its own, which mirrors the lamps (flat glints that come and go as one moves)
//   and hides a little of what is under it; between them, veils. What comes out is dimmed by the colour of the stone over its depth
//   (Beer-Lambert), so the thick parts are deep and the edges pale. Works on opaque materials (a gem in a wall) and on transmissive ones
//   (a clear quartz that shows what is behind).
// - Reflections of the screen: a ray marched over the copy of the scene behind the translucent objects (a pool, a wet floor).
namespace GB::Shaders::Lib
{
	inline constexpr const char* Glass = R"GLSL(in vec3 vGlassPos;             // the point in the object's own axes, in metres (the cracks move with the stone)
flat in mat3 vGlassAxes;       // a world direction -> those axes

vec3 GlassHash(ivec3 c)
{
	uvec3 q = uvec3(c) * uvec3(1597334673u, 3812015801u, 2798796415u);
	uint n = q.x ^ q.y ^ q.z;
	uvec3 r = (uvec3(n) ^ (uvec3(n) >> 15u)) * uvec3(1597334673u, 3812015801u, 2798796415u);
	r ^= r >> 13u;
	return vec3(r & uvec3(0xFFFFFFu)) * (1.0 / 16777216.0);
}
vec3 GlassCell(vec3 p)   // the centre of the cell a point is in (of the eight round it)
{
	ivec3 base = ivec3(floor(p - 0.5));
	vec3 best = vec3(0.0);
	float near = 1e9;
	for (int k = 0; k < 8; ++k)
	{
		ivec3 c = base + ivec3(k & 1, (k >> 1) & 1, k >> 2);
		vec3 at = vec3(c) + 0.15 + 0.7 * GlassHash(c);
		vec3 d = (at - p) * vec3(1.0, 0.72, 1.0);
		float l = dot(d, d);
		if (l < near) { near = l; best = at; }
	}
	return best;
}
float GlassVeil(vec3 p)
{
	vec3 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float v = 0.0;
	for (int k = 0; k < 8; ++k)
	{
		ivec3 o = ivec3(k & 1, (k >> 1) & 1, k >> 2);
		vec3 w = mix(1.0 - f, f, vec3(o));
		v += w.x * w.y * w.z * GlassHash(ivec3(i) + o).x;
	}
	return v;
}

const int GLASS_STEPS = 7;
const int GLASS_PLANES = 3;
struct Inside
{
	vec3 Plane[GLASS_PLANES];    // the broken planes the ray meets: their normals (world)
	vec3 Mirror[GLASS_PLANES];   // how much of a lamp each gives back, by channel
	vec3 Body;                   // how much of the light that has got in comes out toward the eye, by channel
	vec3 Clear;                  // what is left of what is behind the whole depth
	vec3 Way;                    // the ray inside (world)
};
Inside LookInside(vec3 N, vec3 V)
{
	vec4 crystal = MATERIAL.Layer[SLOT_CRYSTAL], tint = MATERIAL.Layer[SLOT_CRYSTAL_TINT], extra = MATERIAL.Layer[SLOT_GLASS_EXTRA];
	Inside s;
	for (int k = 0; k < GLASS_PLANES; ++k) { s.Plane[k] = N; s.Mirror[k] = vec3(0.0); }
	s.Body = vec3(0.0);
	s.Way = refract(-V, N, 1.0 / 1.55);
	vec3 dir = vGlassAxes * s.Way;
	float ds = tint.w / float(GLASS_STEPS);
	vec3 clear = vec3(1.0);
	vec3 cell = GlassCell(vGlassPos * crystal.y);
	int found = 0;
	for (int i = 0; i < GLASS_STEPS; ++i)
	{
		float t = (float(i) + 1.0) * ds;
		vec3 p = (vGlassPos + dir * t) * crystal.y;
		vec3 next = GlassCell(p);
		vec3 step = exp(-tint.rgb * ds);
		float veil = smoothstep(0.52, 0.86, GlassVeil(p * 1.7 + 11.0)) * extra.w;
		float murk = 1.0 - exp(-ds * (2.0 + 30.0 * veil));   // what the stone itself gives back on this stretch
		s.Body += clear * murk;
		clear *= step * (1.0 - murk);
		if (next != cell)
		{
			vec3 pair = GlassHash(ivec3(floor((next + cell) * 37.0)));
			if (found < GLASS_PLANES && pair.x < 0.35 + 0.65 * crystal.z)
			{
				// (the plane between two centres, a little turned: no two alike)
				vec3 n = normalize(transpose(vGlassAxes) * normalize(next - cell + 0.5 * (pair.yzx - 0.5)));
				float strong = crystal.z * (0.25 + 0.75 * pair.y);
				vec3 film = mix(vec3(1.0), 0.5 + 0.5 * cos(6.2832 * (abs(dot(n, s.Way)) * 2.3 + pair.z + vec3(0.0, 0.33, 0.67))), extra.z);
				s.Plane[found] = n;
				s.Mirror[found] = clear * strong * film;
				clear *= 1.0 - 0.3 * strong;
				++found;
			}
			cell = next;
		}
	}
	s.Clear = clear;
	return s;
}
// What a lamp in direction L (its light, `radiance`, at the surface) makes of the inside: in at the surface, off the planes, and all through.
vec3 InsideLit(Inside s, vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 stone)
{
	float glow = MATERIAL.Layer[SLOT_CRYSTAL].w;
	vec3 into = -normalize(L + 0.35 * N);                 // the lamp's way inside, bent toward the normal
	vec3 half_ = normalize(-s.Way - into);
	vec3 lit = vec3(0.0);
	for (int k = 0; k < GLASS_PLANES; ++k)
	{
		float c = abs(dot(s.Plane[k], half_)), c2 = c * c, c8 = c2 * c2 * c2 * c2;
		float sharp = c8 * c8 * c8 * c8;                    // (^32)
		lit += s.Mirror[k] * (3.2 * sharp * sharp + 0.10 * c8);
	}
	// the light goes in by every face: also those the lamp is behind of, and then the stone glows against it
	float through = 0.30 + 0.45 * max(dot(N, L), 0.0) + 0.55 * pow(max(dot(-V, L), 0.0), 3.0);
	return radiance * (lit * 0.16 + s.Body * stone * (through * glow / PI));
}

// The copy of the scene where the ray from `p` along `r` meets it: rgb, and how sure (0: it left the screen or went behind something).
vec4 ScreenReflection(vec3 p, vec3 r, float reach, float roughness)
{
	float n = uNearFar.x, f = uNearFar.y;
	vec4 from = uViewProj * vec4(p, 1.0), along = uViewProj * vec4(r, 0.0);
	float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	float before = 0.0, t = 0.0;
	const int steps = 28;
	for (int i = 0; i < steps; ++i)
	{
		before = t;
		float k = (float(i) + 0.4 + 0.6 * jitter) / float(steps);
		t = reach * k * k;
		vec4 c = from + along * t;
		if (c.w < n) break;
		vec2 uv = c.xy / c.w * 0.5 + 0.5;
		if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) break;
		float z = n * f / (textureLod(uSceneDepth, uv, 0.0).r * (f - n) + n);   // (reversed Z -> metres)
		if (c.w > z)
		{
			float a = before, b = t;
			for (int j = 0; j < 5; ++j)
			{
				float m = 0.5 * (a + b);
				vec4 q = from + along * m;
				uv = q.xy / q.w * 0.5 + 0.5;
				z = n * f / (textureLod(uSceneDepth, uv, 0.0).r * (f - n) + n);
				if (q.w > z) b = m; else a = m;
			}
			vec4 q = from + along * b;
			if (q.w - z > 0.35 + 0.05 * q.w) return vec4(0.0);   // (behind it, not on it)
			vec2 edge = smoothstep(vec2(0.0), vec2(0.08), uv) * smoothstep(vec2(0.0), vec2(0.08), 1.0 - uv);
			float lod = clamp(log2(1.0 + roughness * 60.0 * b / max(q.w, 0.5)), 0.0, uSceneColorLods);
			return vec4(min(textureLod(uSceneColor, uv, lod).rgb, vec3(24.0)), edge.x * edge.y * (1.0 - k * k));
		}
	}
	return vec4(0.0);
}
)GLSL";
}
