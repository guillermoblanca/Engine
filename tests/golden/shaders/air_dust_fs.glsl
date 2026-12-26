#version 450 core
layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outAmbient;   // the ambient (indirect) part of outColor, for the SSAO (Renderer::m_SceneAmbient)
in vec2 vCorner;
in vec3 vLight;
in float vFade;
void main()
{
	float r = dot(vCorner, vCorner);
	outColor = vec4(vLight * 4.5, vFade * exp(-3.2 * r) * step(r, 1.0));
	outAmbient = vec4(0.0);
}
