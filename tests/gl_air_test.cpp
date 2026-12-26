// The lit air (AirVolume.h) drawn for real: under a roof with a hole the sun leaves a shaft that starts and ends where a ray says, from the front and
// against it; none without density; and a particle takes the light of the air it is in. Exits with 77 (CTest SKIP) without OpenGL.
#include "GB/Platform/Window.h"
#include "GB/Renderer/Framebuffer.h"
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/Scene.h"
#include <cstdio>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

int GBTest_gl_air(int, char**)
{
	GB::WindowProps props;
	props.Width = props.Height = 256;
	props.Visible = false;
	auto window = GB::Window::Create(props);
	if (!window) { std::fprintf(stderr, "skip: no OpenGL\n"); return 77; }
	int failures = 0;
	const auto check = [&](bool ok, const char* what) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; } };
	{
		constexpr uint32_t kSize = 256;
		GB::Renderer renderer(kSize, kSize, 1, 1024);
		if (!renderer.IsValid()) { std::fprintf(stderr, "FAIL: the renderer\n"); return 1; }
		GB::Framebuffer target(kSize, kSize);
		const GB::Mesh cube = GB::Mesh::CreateCube(1.0f);
		GB::Scene scene;
		scene.Sun.Direction = { 0.0f, -1.0f, 0.0f };
		scene.Sun.Color = glm::vec3(1.0f);
		scene.Env.Intensity = 0.0f;
		scene.Env.BloomIntensity = 0.0f;
		const auto box = [&](glm::vec3 at, glm::vec3 size) {
			GB::RenderObject o;
			o.MeshPtr = &cube;
			o.BoundingRadius = 0.87f;
			o.Transform = glm::scale(glm::translate(glm::mat4(1.0f), at), size);
			scene.Objects.push_back(o);
		};
		// a dark room, the eye in it: the roof at 6 m, with a hole of 2 x 2 m over (2, 0)
		box({ -9.0f, 6.0f, 6.0f }, { 20.0f, 0.3f, 28.0f });
		box({ 13.0f, 6.0f, 6.0f }, { 20.0f, 0.3f, 28.0f });
		box({ 2.0f, 6.0f, -4.5f }, { 2.4f, 0.3f, 7.0f });
		box({ 2.0f, 6.0f, 10.5f }, { 2.4f, 0.3f, 19.0f });
		box({ 0.0f, 3.0f, -8.0f }, { 26.0f, 7.0f, 0.3f });
		GB::Camera camera;
		camera.Position = { 0.0f, 3.0f, 12.0f };
		camera.Target = { 0.0f, 3.0f, 0.0f };
		camera.FovYDegrees = 45.0f;
		scene.Env.ShadowCenter = { 0.0f, 0.0f, 0.0f };
		const auto shot = [&] { renderer.Render(scene, camera, &target); return target.ReadPixels(); };
		// the mean of a small square round a place of the world
		const auto at = [&](const std::vector<uint8_t>& px, glm::vec3 p) {
			const glm::vec4 c = camera.GetProjection(1.0f) * camera.GetView() * glm::vec4(p, 1.0f);
			const int x = static_cast<int>((c.x / c.w * 0.5f + 0.5f) * static_cast<float>(kSize)), y = static_cast<int>((0.5f - c.y / c.w * 0.5f) * static_cast<float>(kSize));
			float sum = 0.0f;
			for (int j = -3; j <= 3; ++j)
				for (int i = -3; i <= 3; ++i) sum += static_cast<float>(px[(static_cast<size_t>(y + j) * kSize + static_cast<size_t>(x + i)) * 4 + 1]);
			return sum / 49.0f;
		};
		const std::vector<uint8_t> clear = shot();
		scene.Air.Reach = 40.0f;
		check(clear == shot(), "without density the picture is the same, whatever else the air has");
		scene.Air.Density = 0.02f;
		scene.Air.High = 1.0f;
		scene.Air.Patches = 0.0f;
		scene.Air.Forward = 0.0f;
		scene.Air.Sun = 6.0f;
		scene.Air.Sky = 0.0f;
		std::vector<uint8_t> misty;
		for (int i = 0; i < 12; ++i) misty = shot();   // (it settles over some frames)
		const glm::vec3 in{ 2.0f, 2.6f, 0.0f }, left{ -1.0f, 2.6f, 0.0f }, right{ 4.6f, 2.6f, 0.0f };
		std::fprintf(stderr, "air: %.1f in the shaft, %.1f and %.1f beside it; without air %.1f\n", at(misty, in), at(misty, left), at(misty, right), at(clear, in));
		check(at(misty, in) > at(clear, in) + 12.0f, "the shaft is seen");
		check(at(misty, left) < at(misty, in) * 0.5f && at(misty, right) < at(misty, in) * 0.5f, "and beside it the air is dark");
		int from = -1, to = -1;   // its sides, half way between what is in it and beside it
		const float half = (at(misty, in) + at(misty, left)) * 0.5f;
		for (int i = 0; i < 120; ++i)
			if (at(misty, { -1.0f + 0.05f * static_cast<float>(i), 2.6f, 0.0f }) > half) { if (from < 0) from = i; to = i; }
		const float a = -1.0f + 0.05f * static_cast<float>(from), b = -1.0f + 0.05f * static_cast<float>(to);
		std::fprintf(stderr, "air: the shaft goes from %.2f to %.2f m (the hole: 1.00 to 3.00)\n", a, b);
		check(std::abs(a - 1.0f) < 0.45f && std::abs(b - 3.0f) < 0.45f, "the shaft is where the hole is");

		// a grey puff in the shaft and the same one in the shade
		GB::ParticleEmitterDesc d;
		d.Blend = GB::ParticleBlend::Alpha;
		d.Lifetime = glm::vec2(100.0f);
		d.Speed = glm::vec2(0.0f);
		d.StartSize = glm::vec2(1.6f);
		d.StartColor = d.EndColor = glm::vec4(0.5f, 0.5f, 0.5f, 1.0f);
		scene.ParticleLight = glm::vec3(0.05f);
		float with[2];
		for (int k = 0; k < 2; ++k)
		{
			GB::ParticleSystem puff(d);
			puff.EmitAt(k ? left : in, 1);
			puff.Update(0.5f);
			scene.Particles = { &puff };
			std::vector<uint8_t> px;
			for (int i = 0; i < 3; ++i) px = shot();
			with[k] = at(px, k ? left : in);
			scene.Particles.clear();
		}
		std::fprintf(stderr, "air: a particle is %.1f in the shaft and %.1f in the shade\n", with[0], with[1]);
		check(with[0] > with[1] * 1.5f + 5.0f, "a particle shines in the shaft");
	}
	return failures;
}
