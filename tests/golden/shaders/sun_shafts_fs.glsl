#version 450 core
in vec2 vUV;
out vec4 outColor;
layout(binding = 0) uniform sampler2D uDepth;   // reversed Z: 0 is the sky
uniform vec2 uSun;        // where the sun stands on the screen (uv; it may be off it)
uniform vec3 uColor;      // the light, times the strength
uniform float uAspect;
uniform vec2 uNearFar;
void main()
{
	const int STEPS = 40;
	float here = textureLod(uDepth, vUV, 0.0).r;
	vec2 way = uSun - vUV;
	float far = length(way * vec2(uAspect, 1.0));
	vec2 stride = way * min(0.7 / max(far, 1e-3), 0.96) / float(STEPS);   // at most 0.7 screen heights of it: the rest is as open as the last
	float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	float open = 0.0, all = 0.0, weight = 1.0;
	for (int i = 0; i < STEPS; ++i)
	{
		vec2 at = clamp(vUV + stride * (float(i) + jitter), vec2(0.001), vec2(0.999));
		open += weight * (textureLod(uDepth, at, 0.0).r < 1e-5 ? 1.0 : 0.0);
		all += weight;
		weight *= 0.985;
	}
	open /= all;
	float metres = uNearFar.x * uNearFar.y / (uNearFar.x + here * (uNearFar.y - uNearFar.x));
	float air = here < 1e-5 ? 0.35 : 1.0 - exp(-metres / 22.0);   // (the sky has its own glow)
	outColor = vec4(uColor * (open * open * air * exp(-2.1 * far)), 0.0);
}
