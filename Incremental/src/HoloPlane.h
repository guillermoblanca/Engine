#pragma once
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

// Where the HUD's holograms stand (the director 2026-12-23: "en 3D como en Horizon Zero Dawn"): every panel is laid out flat, in pixels, and
// then hung in the space before the eye as a pane turned about a point of it, each of its layers a little nearer than the one behind. The eye is
// the game's own: a pixel at the pane's pivot is a pixel on the screen, what turns away shrinks. CPU only.
namespace GB::Incremental
{
	struct HoloEye
	{
		glm::vec2 Centre{ 640.0f, 360.0f };   // of the screen, pixels
		float Distance = 600.0f;              // pixels to the screen's plane: half its height over the tangent of half the field of view
		static HoloEye Of(float w, float h, float fovDegrees) { return { { 0.5f * w, 0.5f * h }, 0.5f * h / std::tan(glm::radians(0.5f * fovDegrees)) }; }
	};

	struct HoloPlane
	{
		glm::vec2 Pivot{ 0.0f };              // the point it turns about, pixels
		float Yaw = 0.0f, Pitch = 0.0f;       // radians. Yaw > 0: its right side goes away; Pitch > 0: its foot comes nearer
		float Near = 0.0f;                    // pixels the whole pane stands before the screen's plane
		float Curve = 0.0f, Half = 1.0f;      // a pane bent round the eye: pixels nearer at Half pixels to either side of the pivot
		glm::vec2 Shift{ 0.0f };              // pixels: it lags behind the head
		bool InWorld = false;                 // it belongs to a place of the island (HoloUi::Look::Mixed turns only these)

		// A point of the pane, `lift` pixels before its glass, on the screen.
		glm::vec2 Project(glm::vec2 p, float lift, const HoloEye& eye) const
		{
			const glm::vec2 d = p - Pivot;
			const float bend = d.x / std::max(Half, 1.0f);
			const float z = Near + lift + Curve * bend * bend;
			const float y = d.y * std::cos(Pitch) - z * std::sin(Pitch), z1 = d.y * std::sin(Pitch) + z * std::cos(Pitch);
			const float x = d.x * std::cos(Yaw) + z1 * std::sin(Yaw), z2 = -d.x * std::sin(Yaw) + z1 * std::cos(Yaw);
			return eye.Centre + (Pivot + Shift - eye.Centre + glm::vec2(x, y)) * (eye.Distance / std::max(eye.Distance - z2, 0.25f * eye.Distance));
		}
		// The point of the pane under a point of the screen (the mouse): Project's inverse, by Newton's steps.
		glm::vec2 Unproject(glm::vec2 screen, float lift, const HoloEye& eye) const
		{
			glm::vec2 p = screen - Shift;
			for (int i = 0; i < 12; ++i)
			{
				const glm::vec2 at = Project(p, lift, eye), off = screen - at;
				if (glm::dot(off, off) < 1e-4f) break;
				const glm::vec2 dx = Project(p + glm::vec2(1.0f, 0.0f), lift, eye) - at, dy = Project(p + glm::vec2(0.0f, 1.0f), lift, eye) - at;
				const float det = dx.x * dy.y - dx.y * dy.x;
				if (std::fabs(det) < 1e-5f) break;
				p += glm::vec2(off.x * dy.y - off.y * dy.x, off.y * dx.x - off.x * dx.y) / det;
			}
			return p;
		}
	};
}
