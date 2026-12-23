#include "Elements.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kTwoPi = 6.2831853f;

		float Cycle(const Motion& m, float t)
		{
			const float period = m.Period > 1e-3f ? m.Period : 1.0f;
			const float u = t / period + m.Phase;
			return u - std::floor(u);
		}

		// slow lift over 80 % of the cycle, fast fall in the rest: 0 at rest, 1 at the top
		float LiftAndDrop(float u)
		{
			return u < 0.8f ? u / 0.8f : 1.0f - (u - 0.8f) / 0.2f;
		}

		glm::vec3 UnitAxis(const glm::vec3& a)
		{
			const float len = glm::length(a);
			return len > 1e-5f ? a / len : glm::vec3(0.0f, 1.0f, 0.0f);
		}
	}

	bool Element::Moves() const
	{
		for (const ElementPart& p : Parts)
			if (!p.Move.Type.empty()) return true;
		return false;
	}

	bool IsKnownMotion(const std::string& type)
	{
		return type.empty() || type == "spin" || type == "swing" || type == "hammer" || type == "press" || type == "slide" || type == "shuttle" || type == "breathe" || type == "flicker" || type == "bob";
	}

	glm::mat4 MotionMatrix(const Motion& m, float t, bool running)
	{
		const glm::mat4 id(1.0f);
		if (!running || m.Type.empty()) return id;
		const glm::vec3 axis = UnitAxis(m.Axis);
		if (m.Type == "spin")
			return glm::rotate(id, kTwoPi * (m.Rate / 60.0f * t + m.Phase), axis);
		if (m.Type == "swing")
			return glm::rotate(id, glm::radians(m.Amplitude) * std::sin(kTwoPi * Cycle(m, t)), axis);
		if (m.Type == "hammer")
			return glm::rotate(id, glm::radians(m.Amplitude) * LiftAndDrop(Cycle(m, t)), axis);
		if (m.Type == "press")
			return glm::translate(id, axis * (m.Amplitude * LiftAndDrop(Cycle(m, t))));
		if (m.Type == "shuttle")
			return glm::translate(id, axis * (m.Amplitude * std::sin(kTwoPi * Cycle(m, t))));
		if (m.Type == "slide")
			return glm::translate(id, axis * (m.Amplitude * Cycle(m, t)));
		if (m.Type == "bob")
		{
			// (three beats that never meet: a float does not repeat itself)
			const float w = kTwoPi / (m.Period > 1e-3f ? m.Period : 1.0f), a = w * t + kTwoPi * m.Phase, lean = glm::radians(m.Rate);
			const glm::mat4 up = glm::translate(id, glm::vec3(0.0f, m.Amplitude * (0.75f * std::sin(a) + 0.25f * std::sin(1.73f * a + 1.0f)), 0.0f));
			return glm::rotate(glm::rotate(up, lean * std::sin(0.83f * a + 0.6f), glm::vec3(0, 0, 1)), 0.6f * lean * std::sin(1.21f * a + 2.1f), glm::vec3(1, 0, 0));
		}
		if (m.Type == "breathe" || m.Type == "flicker")
		{
			float k = std::sin(kTwoPi * Cycle(m, t));
			if (m.Type == "flicker") k = 0.6f * k + 0.4f * std::sin(kTwoPi * (Cycle(m, t) * 3.7f + 0.3f));
			const glm::vec3 s = m.Type == "flicker" ? glm::vec3(1.0f + 0.4f * m.Amplitude * k, 1.0f + m.Amplitude * k, 1.0f + 0.4f * m.Amplitude * k)
				: glm::vec3(1.0f) + axis * (m.Amplitude * k);
			return glm::scale(id, s);
		}
		return id;
	}
}
