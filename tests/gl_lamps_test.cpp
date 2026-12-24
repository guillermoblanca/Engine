// The lamps' shadows drawn for real (lib/lamp_shadow): a post by a lantern leaves its shadow on the floor, on every side of the lamp, and only where a ray says.
// Exits with 77 (CTest SKIP) without OpenGL.
#include "GB/Platform/Window.h"
#include "GB/Renderer/Framebuffer.h"
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/Scene.h"
#include <cstdio>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

int GBTest_gl_lamps(int, char**)
{
	GB::WindowProps props;
	props.Width = props.Height = 256;
	props.Visible = false;
	auto window = GB::Window::Create(props);
	if (!window) { std::fprintf(stderr, "skip: no OpenGL\n"); return 77; }
	int failures = 0;
	{
		constexpr uint32_t kSize = 256;
		GB::Renderer renderer(kSize, kSize, 1, 512);
		if (!renderer.IsValid()) { std::fprintf(stderr, "FAIL: the renderer\n"); return 1; }
		GB::Framebuffer target(kSize, kSize);
		const GB::Mesh floor = GB::Mesh::CreatePlane(20.0f), cube = GB::Mesh::CreateCube(1.0f);
		GB::Scene scene;
		scene.Sun.Intensity = 0.0f;
		scene.Sun.CastShadows = false;
		scene.Env.Intensity = 0.0f;
		scene.Env.BloomIntensity = 0.0f;
		GB::RenderObject o;
		o.MeshPtr = &floor;
		scene.Objects.push_back(o);
		// a post on each side of the lamp, and one by a corner, between two faces
		const std::vector<glm::vec2> posts{ { 2, 0.3f }, { -2, 0.2f }, { 0.4f, 2 }, { 0.2f, -2 }, { 1.7f, 1.7f }, { -1.6f, -1.6f } };
		o.MeshPtr = &cube;
		o.BoundingRadius = 0.87f;
		for (const glm::vec2& p : posts)
		{
			o.Transform = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.5f, p.y)), glm::vec3(0.4f, 1.0f, 0.4f));
			scene.Objects.push_back(o);
		}
		GB::PointLight lamp;
		lamp.Position = { 0.0f, 1.6f, 0.0f };
		lamp.Radius = 14.0f;
		lamp.Intensity = 30.0f;
		lamp.CastsShadow = true;
		scene.PointLights.push_back(lamp);
		GB::Camera camera;
		camera.Position = { 0.0f, 12.0f, 0.01f };
		camera.Target = { 0.0f, 0.0f, 0.0f };
		camera.FovYDegrees = 45.0f;
		const auto shot = [&] { renderer.Render(scene, camera, &target); return target.ReadPixels(); };
		const std::vector<uint8_t> dark = shot(), again = shot();
		scene.PointLights[0].CastsShadow = false;
		const std::vector<uint8_t> lit = shot();
		const glm::mat4 vp = camera.GetProjection(1.0f) * camera.GetView();
		int wrong = 0, shaded = 0, open = 0;
		for (float x = -4.5f; x <= 4.5f; x += 0.15f)
			for (float z = -4.5f; z <= 4.5f; z += 0.15f)
			{
				// (a wider post and a thinner one: what they disagree on is the soft edge, or the post itself)
				bool thin = false, wide = false;
				for (const glm::vec2& p : posts)
					for (const float half : { 0.1f, 0.36f })
						for (int s = 0; s <= 300; ++s)
						{
							const glm::vec3 at = glm::mix(glm::vec3(x, 0.0f, z), lamp.Position, static_cast<float>(s) / 300.0f);
							const bool in = std::abs(at.x - p.x) < half && std::abs(at.z - p.y) < half && at.y < (half < 0.2f ? 0.85f : 1.2f) && at.y > (half < 0.2f ? 0.05f : -1.0f);
							(half < 0.2f ? thin : wide) |= in;
						}
				bool covered = false;   // (the camera sees a post there, not the floor)
				for (const glm::vec2& p : posts)
					for (int s = 0; s <= 24; ++s)
					{
						const glm::vec3 at = glm::mix(glm::vec3(x, 0.0f, z), camera.Position, static_cast<float>(s) / 200.0f);
						covered = covered || (std::abs(at.x - p.x) < 0.3f && std::abs(at.z - p.y) < 0.3f && at.y < 1.1f);
					}
				if (covered || thin != wide) continue;
				const glm::vec4 c = vp * glm::vec4(x, 0.0f, z, 1.0f);
				const int px = static_cast<int>((c.x / c.w * 0.5f + 0.5f) * static_cast<float>(kSize)), py = static_cast<int>((0.5f - c.y / c.w * 0.5f) * static_cast<float>(kSize));
				if (px < 0 || py < 0 || px >= static_cast<int>(kSize) || py >= static_cast<int>(kSize)) continue;
				const size_t i = (static_cast<size_t>(py) * kSize + static_cast<size_t>(px)) * 4;
				const float kept = static_cast<float>(dark[i] + 1) / static_cast<float>(lit[i] + 1);
				(thin ? shaded : open) += 1;
				if (thin ? kept > 0.35f : kept < 0.85f) { if (++wrong < 8) std::fprintf(stderr, "  (%.2f, %.2f) %s: %d of %d\n", x, z, thin ? "in shadow" : "lit", dark[i], lit[i]); }
			}
		std::fprintf(stderr, "lamp shadows: %d places in shadow, %d lit, %d wrong\n", shaded, open, wrong);
		if (shaded < 60 || open < 400 || wrong > 0) { std::fprintf(stderr, "FAIL: the shadow is where a ray says\n"); ++failures; }
		if (dark != again) { std::fprintf(stderr, "FAIL: the kept map gives the same picture\n"); ++failures; }
	}
	return failures;
}
