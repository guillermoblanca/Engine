// What a scene may save (GB::ScenePerformance): nothing that can be seen is left out. On the CPU and the null device, without a window:
//  - what the ground is said to hide (OcclusionBuffer) is behind it for real, by rays through the full ground to every part of it;
//  - a caster left out of the shadow map throws no shadow on ground the camera sees;
//  - the lighter versions of a mesh are as near to it as they say, and a tile's edge does not move;
//  - the static part of a scene, kept from one frame to the next, gives the list a fresh one gives, and a frame draws each visible object once.
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/MeshLod.h"
#include "GB/Renderer/Occlusion.h"
#include "GB/Renderer/RHI/NullDevice.h"
#include "GB/Renderer/RenderList.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/Scene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		std::fprintf(stderr, "%s: %s\n", ok ? "ok" : "FAIL", what);
		if (!ok) ++failures;
	}

	// Hills with a ridge and a terrace's sheer step.
	float Ground(float x, float z)
	{
		const float hills = 4.0f * std::sin(0.11f * x) * std::cos(0.09f * z) + 1.2f * std::sin(0.43f * x + 0.31f * z);
		const float ridge = 9.0f * std::exp(-0.02f * (z + 12.0f + 3.0f * std::sin(0.1f * x)) * (z + 12.0f + 3.0f * std::sin(0.1f * x)));
		return hills + ridge + (x > 14.0f && z > 5.0f ? 5.0f : 0.0f);
	}

	// Whether the straight line between two points stays over the ground.
	bool Clear(const glm::vec3& a, const glm::vec3& b)
	{
		const int steps = static_cast<int>(glm::length(b - a) / 0.1f) + 1;
		for (int s = 1; s < steps; ++s)
		{
			const glm::vec3 p = glm::mix(a, b, static_cast<float>(s) / static_cast<float>(steps));
			if (p.y < Ground(p.x, p.z) - 1e-3f) return false;
		}
		return true;
	}

	constexpr float kAspect = 16.0f / 9.0f;
	GB::Frustum ViewOf(const GB::Camera& camera) { return GB::MakeFrustum(camera.GetProjection(kAspect) * camera.GetView()); }

	void Hills()
	{
		const GB::GroundOccluder ground = GB::GroundOccluder::Under(Ground, glm::vec2(-60.0f), glm::vec2(60.0f), 1.5f, 0.25f);
		std::mt19937 random(7);
		std::uniform_real_distribution<float> unit(0.0f, 1.0f);
		const auto anywhere = [&](float over) { const float x = -55.0f + 110.0f * unit(random), z = -55.0f + 110.0f * unit(random); return glm::vec3(x, Ground(x, z) + over, z); };

		bool under = true;
		for (int i = 0; i < 20000; ++i)
		{
			const glm::vec3 p = anywhere(0.0f);
			const float gx = (p.x + 60.0f) / 1.5f, gz = (p.z + 60.0f) / 1.5f;
			const size_t i0 = static_cast<size_t>(gx), j0 = static_cast<size_t>(gz), n = static_cast<size_t>(ground.Points);
			for (const size_t at : { j0 * n + i0, j0 * n + i0 + 1, (j0 + 1) * n + i0, (j0 + 1) * n + i0 + 1 }) under = under && ground.Heights[at] <= p.y + 0.05f;
			under = under && ground.Lowest <= p.y + 0.05f && ground.LowestIn(p.x, p.z, 1.0f) <= p.y + 0.05f;
		}
		Check(under, "ground: the occluder lies under it everywhere");

		int hidden = 0, inView = 0, wrong = 0, boxes = 0, wrongBoxes = 0, dropped = 0, casters = 0, wrongShadows = 0;
		const glm::vec3 sun = glm::normalize(glm::vec3(0.75f, -0.42f, 0.35f));
		for (int c = 0; c < 24; ++c)
		{
			GB::Camera camera;
			camera.Position = anywhere(1.7f + (c % 6 == 5 ? 14.0f : 0.0f));
			const glm::vec3 away = anywhere(1.0f);
			camera.Target = camera.Position + glm::normalize(glm::vec3(away.x, camera.Position.y - (c % 6 == 5 ? 12.0f : 2.0f), away.z) - camera.Position) * 10.0f;
			GB::OcclusionBuffer seen;
			seen.Draw(ground, camera, kAspect);
			const GB::Frustum view = ViewOf(camera);

			for (int i = 0; i < 1200; ++i)
			{
				const float r = 0.2f + 1.6f * unit(random) * unit(random);
				const glm::vec3 at = anywhere(r * (unit(random) * 1.5f));
				if (!GB::InFrustum(view, at, r)) continue;
				++inView;
				const bool box = i % 4 == 0;
				if (box ? !seen.HiddenBox(at - r, at + r) : !seen.Hidden(at, r)) continue;
				++(box ? boxes : hidden);
				bool clear = false;
				for (int k = 0; k < 24 && !clear; ++k)
				{
					glm::vec3 d(2.0f * unit(random) - 1.0f, 2.0f * unit(random) - 1.0f, 2.0f * unit(random) - 1.0f);
					if (k == 0) d = { 0.0f, 1.0f, 0.0f };
					const glm::vec3 p = at + (box ? d * r : glm::normalize(d) * r);
					clear = GB::InFrustum(view, p, 0.0f) && Clear(camera.Position, p);
				}
				if (clear) ++(box ? wrongBoxes : wrong);
			}

			// the shadows: each caster alone, whether the pass keeps it, against the ground its shadow falls on
			const float radius = 40.0f;
			const glm::mat4 light = glm::ortho(-radius, radius, -radius, radius, -2.0f * radius, 2.0f * radius) * glm::lookAt(camera.Position, camera.Position + sun, glm::vec3(0, 1, 0));
			const GB::Frustum lightBox = GB::MakeFrustum(light);
			GB::CullView cull;
			cull.Camera = view;
			cull.Eye = camera.Position;
			cull.Light = &lightBox;
			cull.Tight = true;
			cull.LightDirection = sun;
			cull.LightReach = 4.0f * radius;
			cull.Lowest = ground.Lowest;
			cull.Margin = 0.1f;
			cull.Hidden = &seen;
			cull.Ground = &ground;
			for (int i = 0; i < 900; ++i)
			{
				GB::RenderItem item;
				item.Radius = 0.3f + 1.7f * unit(random);
				item.Center = anywhere(item.Radius * (0.5f + 3.0f * unit(random)));
				if (!GB::InFrustum(lightBox, item.Center, item.Radius)) continue;
				++casters;
				if (GB::RenderList::ShadowInView(cull, item)) continue;
				++dropped;
				bool falls = false;
				for (int k = 0; k < 10 && !falls; ++k)
				{
					const glm::vec3 d(2.0f * unit(random) - 1.0f, 2.0f * unit(random) - 1.0f, 2.0f * unit(random) - 1.0f);
					glm::vec3 p = item.Center + glm::normalize(d) * item.Radius * unit(random);
					if (p.y < Ground(p.x, p.z)) continue;
					for (int s = 0; s < 1200 && p.y > Ground(p.x, p.z); ++s) p += sun * 0.1f;
					p -= sun * 0.1f;   // just over the ground
					falls = std::fabs(p.x) < 60.0f && std::fabs(p.z) < 60.0f && GB::InFrustum(view, p, 0.0f) && Clear(camera.Position, p);
				}
				if (falls) ++wrongShadows;
			}
		}
		std::fprintf(stderr, "hidden %d spheres and %d boxes of %d in view; %d of %d casters left out\n", hidden, boxes, inView, dropped, casters);
		Check(wrong == 0, "occlusion: nothing hidden can be seen (spheres)");
		Check(wrongBoxes == 0, "occlusion: nothing hidden can be seen (boxes)");
		Check(hidden + boxes > inView / 5, "occlusion: it hides a good part of what is in the view");
		Check(wrongShadows == 0, "shadows: a caster left out throws no shadow that can be seen");
		Check(dropped > casters / 3, "shadows: a good part of the casters is left out");

		GB::Camera flat;
		flat.Orthographic = true;
		GB::OcclusionBuffer none;
		none.Draw(ground, flat, kAspect);
		Check(!none.On() && !none.Hidden({ 0, -50, 0 }, 1.0f), "occlusion: an orthographic camera hides nothing");
	}

	float ToTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)
	{
		const auto segment = [&](const glm::vec3& u, const glm::vec3& v) { const glm::vec3 d = v - u; const float l = glm::dot(d, d); return glm::distance(p, u + d * (l > 0.0f ? glm::clamp(glm::dot(p - u, d) / l, 0.0f, 1.0f) : 0.0f)); };
		const glm::vec3 n = glm::cross(b - a, c - a);
		const float l = glm::length(n);
		if (l > 1e-12f && glm::dot(glm::cross(b - a, p - a), n) >= 0.0f && glm::dot(glm::cross(c - b, p - b), n) >= 0.0f && glm::dot(glm::cross(a - c, p - c), n) >= 0.0f)
			return std::fabs(glm::dot(p - a, n)) / l;
		return std::min({ segment(a, b), segment(b, c), segment(c, a) });
	}

	// The farthest a vertex of the full mesh is from a version of it.
	float Farthest(const std::vector<GB::Vertex>& vertices, const std::vector<uint32_t>& indices, const GB::MeshLod& level, size_t every)
	{
		float most = 0.0f;
		for (size_t v = 0; v < vertices.size(); v += every)
		{
			float nearest = 1e30f;
			for (uint32_t i = level.First; i < level.First + level.Count; i += 3)
				nearest = std::min(nearest, ToTriangle(vertices[v].Position, vertices[indices[i]].Position, vertices[indices[i + 1]].Position, vertices[indices[i + 2]].Position));
			most = std::max(most, nearest);
		}
		return most;
	}

	void Versions()
	{
		// a bumpy sheet, each triangle with vertices of its own, as many files come
		const int n = 64;
		std::vector<GB::Vertex> shared, soup;
		std::vector<uint32_t> grid, order;
		for (int j = 0; j <= n; ++j)
			for (int i = 0; i <= n; ++i)
			{
				GB::Vertex v{};
				const float x = 0.1f * static_cast<float>(i), z = 0.1f * static_cast<float>(j), h = 0.25f * std::sin(1.3f * x) * std::cos(1.7f * z);
				v.Position = { x, h, z };
				v.Normal = glm::normalize(glm::vec3(-0.325f * std::cos(1.3f * x) * std::cos(1.7f * z), 1.0f, 0.425f * std::sin(1.3f * x) * std::sin(1.7f * z)));
				v.UV = { x, z };
				shared.push_back(v);
			}
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const uint32_t a = static_cast<uint32_t>(j * (n + 1) + i), b = a + 1, c = a + n + 1, d = c + 1;
				for (const uint32_t v : { a, c, d, a, d, b }) grid.push_back(v);
			}
		for (const uint32_t v : grid) { order.push_back(static_cast<uint32_t>(soup.size())); soup.push_back(shared[v]); }

		const GB::RefinedMesh made = GB::RefineMesh(soup, order);
		Check(made.FullCount == order.size() && made.Vertices.size() == shared.size(), "mesh: the same triangles, its equal vertices joined");
		const auto corners = [](const std::vector<GB::Vertex>& vs, const std::vector<uint32_t>& is, size_t count)
		{
			std::multiset<std::vector<float>> all;
			for (size_t i = 0; i < count; i += 3)
			{
				std::vector<std::vector<float>> t;
				for (size_t k = 0; k < 3; ++k) { const glm::vec3 p = vs[is[i + k]].Position; t.push_back({ p.x, p.y, p.z }); }
				std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end());   // (the winding stays)
				all.insert({ t[0][0], t[0][1], t[0][2], t[1][0], t[1][1], t[1][2], t[2][0], t[2][1], t[2][2] });
			}
			return all;
		};
		Check(corners(made.Vertices, made.Indices, made.FullCount) == corners(soup, order, order.size()), "mesh: the full one is the one it was made of");
		for (const std::vector<GB::MeshLod>* levels : { &made.Lods.View, &made.Lods.Shadow })
		{
			bool lighter = levels->size() >= 4, near = true;
			for (size_t l = 1; l < levels->size(); ++l)
			{
				lighter = lighter && (*levels)[l].Count < (*levels)[l - 1].Count && (*levels)[l].Error >= (*levels)[l - 1].Error && (*levels)[l].First + (*levels)[l].Count <= made.Indices.size();
				near = near && Farthest(made.Vertices, made.Indices, (*levels)[l], 1) <= (*levels)[l].Error + 1e-4f;
			}
			Check(lighter, "versions: each lighter than the one before, with a larger error");
			Check(near, "versions: as near to the full one as they say");
		}
		Check(GB::MeshLods::Pick(made.Lods.View, 0.0f) == 0 && GB::MeshLods::Pick(made.Lods.View, 1e9f) == made.Lods.View.size() - 1, "versions: no error asks for the full one, any for the lightest");

		// a wall as many models have it: a flat sheet with its two faces back to back, which has no edge for the simplifier
		std::vector<GB::Vertex> wall;
		std::vector<uint32_t> faces;
		for (int side = 0; side < 2; ++side)
			for (int j = 0; j <= 12; ++j)
				for (int i = 0; i <= 12; ++i)
				{
					GB::Vertex v{};
					v.Position = { 0.4f * static_cast<float>(i), 0.25f * static_cast<float>(j), 0.0f };
					v.Normal = { 0.0f, 0.0f, side ? -1.0f : 1.0f };
					wall.push_back(v);
				}
		for (uint32_t side = 0; side < 2; ++side)
			for (uint32_t j = 0; j < 12; ++j)
				for (uint32_t i = 0; i < 12; ++i)
				{
					const uint32_t a = side * 169 + j * 13 + i, b = a + 1, c = a + 13, d = c + 1;
					for (const uint32_t v : side ? std::vector<uint32_t>{ a, d, b, a, c, d } : std::vector<uint32_t>{ a, b, d, a, d, c }) faces.push_back(v);
				}
		const GB::RefinedMesh sheet = GB::RefineMesh(wall, faces);
		bool whole = true;
		for (const std::vector<GB::MeshLod>* levels : { &sheet.Lods.View, &sheet.Lods.Shadow })
			for (const GB::MeshLod& level : *levels) whole = whole && Farthest(sheet.Vertices, sheet.Indices, level, 1) <= level.Error + 1e-4f;
		Check(whole, "versions: a wall of two faces is not eaten from its edge");

		std::vector<uint32_t> added;
		const uint32_t half = static_cast<uint32_t>(grid.size() / 2);
		const GB::MeshLods tile = GB::TileLods(shared, grid, 0, half, static_cast<uint32_t>(grid.size()), added);
		std::vector<uint32_t> all = grid;
		all.insert(all.end(), added.begin(), added.end());
		bool edge = tile.View.size() >= 3 && tile.View[0].First == 0 && tile.View[0].Count == half;
		for (const GB::MeshLod& level : tile.View)
		{
			std::set<uint32_t> used(all.begin() + level.First, all.begin() + level.First + level.Count);
			for (uint32_t i = 0; i <= static_cast<uint32_t>(n); ++i) edge = edge && used.count(i) == 1 && used.count(static_cast<uint32_t>(n / 2 * (n + 1)) + i) == 1;
		}
		Check(edge, "tiles: every version keeps the edge");
	}

	void Frames(GB::RHI::NullDevice& device)
	{
		std::vector<GB::Vertex> vertices;
		std::vector<uint32_t> indices;
		const int n = 24;
		for (int j = 0; j <= n; ++j)
			for (int i = 0; i <= n; ++i)
			{
				GB::Vertex v{};
				const float a = 6.2831853f * static_cast<float>(i) / n, b = 3.1415926f * static_cast<float>(j) / n;
				v.Position = v.Normal = { std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a) };
				vertices.push_back(v);
			}
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const uint32_t a = static_cast<uint32_t>(j * (n + 1) + i), b = a + 1, c = a + n + 1, d = c + 1;
				for (const uint32_t v : { a, d, c, a, b, d }) indices.push_back(v);
			}
		const GB::Mesh ball(GB::RefineMesh(vertices, indices)), plain(vertices, indices);
		Check(ball.GetIndexCount() == indices.size() && ball.Lods() && !plain.Lods(), "mesh: only a refined one has versions");

		GB::Scene scene;
		scene.Sun.Direction = glm::normalize(glm::vec3(0.5f, -0.6f, 0.2f));
		scene.Env.ShadowRadius = 80.0f;
		std::mt19937 random(3);
		std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
		for (int i = 0; i < 400; ++i)
		{
			GB::RenderObject o;
			o.MeshPtr = i % 3 ? &ball : &plain;
			o.Transform = glm::translate(glm::mat4(1.0f), glm::vec3(60.0f * unit(random), 2.0f * unit(random), 60.0f * unit(random)));
			o.BoundingRadius = 1.0f;
			o.Instanced = i % 2 == 0;
			scene.Objects.push_back(o);
		}
		GB::Camera camera;
		camera.Position = { 0.0f, 4.0f, 50.0f };
		camera.Target = { 0.0f, 0.0f, 0.0f };

		GB::RenderList kept, fresh;
		GB::CullView view;
		view.Camera = ViewOf(camera);
		view.Eye = camera.Position;
		view.MetresPerPixel = 0.001f;
		bool same = true;
		for (int frame = 0; frame < 4; ++frame)
		{
			for (size_t i = 300; i < scene.Objects.size(); ++i) scene.Objects[i].Transform = glm::translate(scene.Objects[i].Transform, glm::vec3(3.0f, 0.0f, 0.0f));
			if (frame == 2) scene.Objects.resize(350);
			if (frame == 3) scene.Objects[10].Transform = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 20.0f));   // (a static one moved: the stamp says so)
			kept.Build(scene.Objects, 0.0f, 300, frame == 3 ? 2 : 1);
			fresh.Build(scene.Objects, 0.0f);
			kept.Cull(view);
			fresh.Cull(view);
			same = same && kept.Items().size() == fresh.Items().size() && kept.Visible() == fresh.Visible();
			for (size_t i = 0; same && i < kept.Items().size(); ++i)
				same = kept.Items()[i].Object == fresh.Items()[i].Object && kept.Items()[i].Center == fresh.Items()[i].Center && kept.Items()[i].ViewLod == fresh.Items()[i].ViewLod;
		}
		Check(same, "static objects: the list kept is the one made anew");

		// a whole frame each way: the same objects drawn, with fewer triangles
		GB::Renderer renderer(320, 180);
		const auto draw = [&](bool save) { scene.Performance.Tight = save; scene.Performance.LodPixels = save ? 0.6f : 0.0f; scene.Performance.LodTexels = save ? 0.4f : 0.0f; device.List.Log.clear(); renderer.Render(scene, camera); return renderer.GetStats(); };
		const GB::RenderStats all = draw(false), saved = draw(true);
		Check(all.ObjectsDrawn == saved.ObjectsDrawn && all.ObjectsDrawn > 40, "frame: as many objects drawn");
		std::fprintf(stderr, "triangles: scene %u -> %u, shadow %u -> %u\n", static_cast<unsigned>(all.SceneTriangles), static_cast<unsigned>(saved.SceneTriangles), static_cast<unsigned>(all.ShadowTriangles), static_cast<unsigned>(saved.ShadowTriangles));
		Check(saved.SceneTriangles < all.SceneTriangles && saved.ShadowTriangles < all.ShadowTriangles, "frame: with fewer triangles");
	}
}

int GBTest_render_savings(int, char**)
{
	Hills();
	Versions();
	GB::RHI::NullDevice device;
	GB::RHI::SetDevice(&device);
	Frames(device);
	GB::RHI::SetDevice(nullptr);
	std::fprintf(stderr, failures ? "FAILED\n" : "render savings: ok\n");
	return failures ? 1 : 0;
}
