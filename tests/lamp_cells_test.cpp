// The point lights without a window: every light that reaches a place is in the list of the cell the shader looks that place up in (LampCells), in the
// scene's order, and the lists save work; and the lamps' shadow faces (LampShadows) are drawn again when something in them changes, and only then.
#include "GB/Renderer/LampCells.h"
#include "GB/Renderer/LampShadows.h"
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/RHI/NullDevice.h"
#include "GB/Renderer/Scene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <glm/gtc/matrix_transform.hpp>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		std::fprintf(stderr, "%s: %s\n", ok ? "ok" : "FAIL", what);
		if (!ok) ++failures;
	}

	void Cells()
	{
		std::mt19937 random(11);
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		size_t missed = 0, unordered = 0, asked = 0, listed = 0, reaching = 0;
		for (int round = 0; round < 24; ++round)
		{
			std::vector<GB::PointLight> lights;
			for (int i = 0; i < 200; ++i)
			{
				GB::PointLight l;
				l.Position = glm::vec3(unit(random) - 0.5f, 0.3f * unit(random) - 0.15f, unit(random) - 0.5f) * (round % 3 == 0 ? 20.0f : 160.0f);
				l.Radius = i == 7 ? 0.0f : 0.5f + 14.0f * unit(random) * unit(random);
				lights.push_back(l);
			}
			const glm::vec3 eye = glm::vec3(unit(random) - 0.5f, 0.1f * unit(random), unit(random) - 0.5f) * 30.0f;
			const glm::vec3 look = glm::normalize(glm::vec3(unit(random) - 0.5f, 0.8f * (unit(random) - 0.5f), unit(random) - 0.5f));
			const glm::mat4 view = glm::lookAt(eye, eye + look, glm::vec3(0, 1, 0));
			const glm::mat4 projection = glm::perspective(glm::radians(35.0f + 60.0f * unit(random)), 16.0f / 9.0f, 0.05f, 800.0f);
			GB::LampCells cells;
			cells.Build(lights, lights.size(), view, projection);
			const glm::mat4 back = glm::inverse(projection * view);
			for (int k = 0; k < 4000; ++k)
			{
				// (a place in the view, half of them close by)
				const float depth = (k & 1 ? 12.0f : 150.0f) * unit(random) + 0.06f;
				glm::vec4 far = back * glm::vec4(2.0f * unit(random) - 1.0f, 2.0f * unit(random) - 1.0f, 1.0f, 1.0f);
				const glm::vec3 way = glm::vec3(far) / far.w - eye;
				const glm::vec3 p = eye + way * (depth / glm::dot(way, look));
				const std::vector<uint32_t> of = cells.At(p, projection * view);
				if (!std::is_sorted(of.begin(), of.end()) || std::adjacent_find(of.begin(), of.end()) != of.end()) ++unordered;
				for (uint32_t i = 0; i < lights.size(); ++i)
					if (lights[i].Radius <= 0.0f || glm::distance(lights[i].Position, p) < lights[i].Radius)
					{
						++reaching;
						if (std::find(of.begin(), of.end(), i) == of.end()) ++missed;
					}
				++asked;
				listed += of.size();
			}
		}
		std::fprintf(stderr, "cells: %.2f lights reach a place, %.2f are looked at, of 200\n", static_cast<double>(reaching) / static_cast<double>(asked), static_cast<double>(listed) / static_cast<double>(asked));
		Check(missed == 0, "cells: no light that reaches a place is left out");
		Check(unordered == 0, "cells: each light once and in order");
		Check(listed < asked * 20, "cells: a place looks at a tenth of the lights or less");
		GB::LampCells whole;
		whole.BuildWhole(5);
		Check(whole.At({ 3.0f, 0.0f, 0.0f }, glm::mat4(1.0f)).size() == 5, "cells: one with them all");
	}

	void Kept()
	{
		GB::RHI::NullDevice device;
		GB::RHI::SetDevice(&device);
		{
			const GB::Mesh cube = GB::Mesh::CreateCube(1.0f);
			GB::Scene scene;
			const auto add = [&](const glm::vec3& at, float size)
			{
				GB::RenderObject o;
				o.MeshPtr = &cube;
				o.Transform = glm::scale(glm::translate(glm::mat4(1.0f), at), glm::vec3(size));
				o.BoundingRadius = 0.87f;
				scene.Objects.push_back(o);
			};
			add({ 0, 0, 0 }, 0.2f);      // the lantern itself
			add({ 3, 0, 0 }, 1.0f);      // on its +x
			add({ 0, -2, 0 }, 1.0f);     // below
			add({ 40, 0, 0 }, 1.0f);     // out of its reach
			GB::PointLight lamp;
			lamp.Radius = 8.0f;
			lamp.CastsShadow = true;
			scene.PointLights.push_back(lamp);
			GB::RenderList list;
			GB::LampShadows shadows;
			const auto frame = [&](const glm::vec3& eye) { list.Build(scene.Objects, 0.0f); shadows.Update(&scene, scene.PointLights, 256, eye, scene.Objects, list, 0.0f); };
			frame({ 0, 0, 5 });
			const GB::LampShadows::Slot& slot = shadows.Slots()[static_cast<size_t>(std::max(shadows.Of(0).Slot, 0))];
			Check(shadows.Of(0).Slot >= 0 && shadows.Of(0).Weight == 1.0f && shadows.Redrawn() == 6, "shadows: a new lamp has its six faces drawn");
			Check(slot.Sides[0].Still.size() == 1 && slot.Sides[0].Still[0].Item == 1 && slot.Sides[0].RedrawStill && slot.Sides[1].Still.empty() && slot.Sides[3].Still.size() == 1, "shadows: each face with what is in it, not the lantern nor what is too far");
			frame({ 1, 0, 5 });
			Check(shadows.Redrawn() == 0, "shadows: nothing moved, nothing drawn");
			scene.Objects[1].Transform[3].y += 0.1f;
			frame({ 1, 0, 5 });
			Check(shadows.Redrawn() == 1 && slot.Sides[0].Redraw, "shadows: what moved, its face");
			scene.Objects[1].Transform[3].y += 0.1f;
			frame({ 1, 0, 5 });
			Check(shadows.Redrawn() == 1 && !slot.Sides[0].RedrawStill && slot.Sides[0].Still.empty() && slot.Sides[0].Moving.size() == 1, "shadows: what goes on moving, without what stands still");
			scene.Objects.erase(scene.Objects.begin() + 2);
			frame({ 1, 0, 5 });
			Check(shadows.Redrawn() == 1 && slot.Sides[3].Redraw && slot.Sides[3].Still.empty() && slot.Sides[3].Moving.empty(), "shadows: what went, its face too");
			scene.PointLights[0].Position.x += 0.05f;
			frame({ 1, 0, 5 });
			Check(shadows.Redrawn() == 6 && slot.Sides[0].Direct, "shadows: a lamp that moves, all of them, at once");
			scene.PointLights[0].Intensity *= 1.1f;
			frame({ 1, 0, 5 });
			Check(shadows.Redrawn() == 0, "shadows: a flame that flickers, none");

			// a camera by the lamp that looks to +x: what only shades what is behind it waits until it turns
			const auto looking = [&](float x)
			{
				list.Build(scene.Objects, 0.0f);
				const glm::vec3 eye(12.0f * x, 0.0f, 0.0f);
				const GB::Frustum view = GB::MakeFrustum(glm::perspective(1.0f, 1.0f, 0.1f, 100.0f) * glm::lookAt(eye, eye + glm::vec3(x, 0.0f, 0.0f), glm::vec3(0, 1, 0)));
				shadows.Update(&scene, scene.PointLights, 256, eye, scene.Objects, list, 0.0f, &view);
			};
			scene.PointLights[0].Position.x += 0.05f;
			looking(1.0f);
			Check(shadows.Redrawn() == 0, "shadows: a lamp behind the camera, none");
			looking(-1.0f);
			Check(shadows.Redrawn() == 0, "shadows: ... on either side");
			frame({ 1, 0, 5 });
			Check(shadows.Redrawn() == 6, "shadows: ... and all of them when they are seen");

			// twelve lamps along a way: eight places, and nobody's shadow jumps as one walks by
			scene.PointLights.clear();
			for (int i = 0; i < 12; ++i) { lamp.Position = { 5.0f * static_cast<float>(i), 1.0f, 0.0f }; scene.PointLights.push_back(lamp); }
			std::vector<float> before;
			float jump = 0.0f;
			size_t most = 0;
			bool alone = true;
			for (int step = 0; step <= 1100; ++step)
			{
				frame({ 0.05f * static_cast<float>(step), 1.0f, 1.0f });
				std::vector<float> now;
				size_t used = 0;
				std::vector<int> slots;
				for (size_t i = 0; i < scene.PointLights.size(); ++i)
				{
					const GB::LampShadows::Given g = shadows.Of(i);
					now.push_back(g.Slot >= 0 ? g.Weight : 0.0f);
					if (g.Slot >= 0) { ++used; slots.push_back(g.Slot); }
				}
				std::sort(slots.begin(), slots.end());
				alone = alone && std::adjacent_find(slots.begin(), slots.end()) == slots.end();
				most = std::max(most, used);
				for (size_t i = 0; i < before.size(); ++i) jump = std::max(jump, std::abs(now[i] - before[i]));
				before = now;
			}
			std::fprintf(stderr, "shadows: walking by twelve lamps a weight changes %.3f at most in 5 cm\n", jump);
			Check(most == GB::LampShadows::Count && alone, "shadows: a place each, for eight at most");
			Check(jump < 0.08f, "shadows: they come and go little by little");
		}
		GB::RHI::SetDevice(nullptr);
	}
}

int GBTest_lamp_cells(int, char**)
{
	Cells();
	Kept();
	return failures;
}
