// What a scene may save (GB::ScenePerformance): nothing that can be seen is left out. On the CPU and the null device, without a window:
//  - what the ground is said to hide (OcclusionBuffer) is behind it for real, by rays through the full ground to every part of it;
//  - a caster left out of the shadow map throws no shadow on ground the camera sees;
//  - the lighter versions of a mesh are as near to it as they say, and a tile's edge does not move;
//  - the shadow cascades kept from one frame to the next hold what stands there now, whatever moves, comes to rest or goes;
//  - the static part of a scene, kept from one frame to the next, gives the list a fresh one gives, and a frame draws each visible object once.
#include "GB/Renderer/Mesh.h"
#include "GB/Renderer/MeshLod.h"
#include "GB/Renderer/Occlusion.h"
#include "GB/Renderer/RHI/NullDevice.h"
#include "GB/Renderer/RenderList.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/Scene.h"
#include "GB/Renderer/ShadowCascades.h"
#include <algorithm>
#include <array>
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

		// the same with the shadow in cascades: at rest, the still part is not sent again
		scene.Env.ShadowNear = 20.0f;
		scene.Env.ShadowRadius = 60.0f;
		scene.Env.ShadowFar = 200.0f;
		scene.Performance.KeepShadows = true;
		scene.Performance.StaticObjects = 300;
		scene.Performance.StaticStamp = 9;
		const GB::RenderStats first = draw(true);
		for (int i = 0; i < 40; ++i) draw(true);
		const GB::RenderStats rest = draw(true);
		Check(first.ShadowsRedrawn == 3 && first.ShadowTriangles > 0 && rest.ShadowsRedrawn == 0 && rest.ShadowTriangles == 0 && rest.ShadowCalls == 0, "frame: a scene at rest sends no shadows");
		scene.Objects.back().Transform[3].x += 0.5f;
		scene.Objects.back().Transform[3].z = 0.0f;
		const GB::RenderStats moved = draw(true);
		Check(moved.ShadowCalls > 0 && moved.ShadowTriangles < first.ShadowTriangles, "frame: one that moves, its own and a map without it");
	}

	// A walk through things that stand, sway, move for a while and go: what each cascade's map would hold, followed frame by frame.
	void Cascades()
	{
		const GB::Mesh cube(std::vector<GB::Vertex>(3), { 0, 1, 2 }), worker(std::vector<GB::Vertex>(3), { 0, 1, 2 });
		std::vector<GB::RenderObject> objects;
		std::mt19937 random(11);
		std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
		for (int i = 0; i < 600; ++i)
		{
			GB::RenderObject o;
			o.MeshPtr = &cube;
			o.BoundingRadius = 0.5f + 0.4f * unit(random);
			o.Transform = glm::translate(glm::mat4(1.0f), glm::vec3(150.0f * unit(random), 4.0f * unit(random), 150.0f * unit(random)));
			if (i % 5 == 0) o.Mat.WindSway = 0.3f;
			if (i >= 400 && i < 440) o.MeshPtr = &worker;
			objects.push_back(o);
		}
		GB::ShadowCascades::Input in;
		in.LightDirection = glm::normalize(glm::vec3(0.5f, -0.4f, 0.3f));
		in.Radius = { 20.0f, 60.0f, 240.0f };
		in.MapSize = 1024;
		in.Keep = true;
		in.StaticObjects = 400;
		in.StaticStamp = 1;
		GB::RenderList list;
		GB::ShadowCascades cascades;
		using Held = std::set<std::pair<uint32_t, float>>;   // (which object, and where it was)
		std::array<Held, GB::ShadowCascades::Count> kept;
		std::array<int, GB::ShadowCascades::Count> late{};
		bool all = true, none = true, spread = true, grid = true, swayed = true;
		int redrawn = 0, worst = 0;
		size_t drawn = 0, casters = 0;
		for (int frame = 0; frame < 700; ++frame)
		{
			in.Centre = { -80.0f + 0.1f * static_cast<float>(frame), 1.0f, 30.0f * std::sin(0.01f * static_cast<float>(frame)) };
			// (some never stop, some go in turns with rests, one falls and is taken away, others appear; the last with the still part changed)
			for (uint32_t i = 400; i < 410; ++i) objects[i].Transform[3].x += 0.05f;
			if (frame % 200 < 60) for (uint32_t i = 410; i < 430; ++i) objects[i].Transform[3].z += 0.07f;
			if (frame == 250) objects[450].Transform = glm::translate(glm::mat4(1.0f), in.Centre);
			if (frame == 350) objects.erase(objects.begin() + 440, objects.begin() + 460);
			if (frame == 600) { objects[7].Transform[3].x += 5.0f; in.StaticStamp = 2; }
			list.Build(objects, 0.0f, in.StaticObjects, in.StaticStamp);
			GB::CullView view;
			view.LightDirection = in.LightDirection;
			list.Cull(view);
			cascades.Update(in, objects, list, view);
			int now = 0;
			for (uint32_t c = 0; c < GB::ShadowCascades::Count; ++c)
			{
				const GB::ShadowCascades::Cascade& cascade = cascades.Cascades()[c];
				const auto held = [&](const GB::ShadowDraw& d) { const uint32_t o = list.Items()[d.Item].Object; const glm::vec4& p = objects[o].Transform[3]; return std::pair(o < 400 ? o : 400u, p.x + 1000.0f * p.z); };
				if (cascade.Redraw) { kept[c].clear(); ++now; }
				for (const GB::ShadowDraw& d : cascade.Still) { kept[c].insert(held(d)); swayed = swayed && (c > 0 || !list.Items()[d.Item].Has(GB::RenderItem::Sways)); }
				Held map = kept[c], want;
				for (const GB::ShadowDraw& d : cascade.Moving) map.insert(held(d));
				drawn += cascade.Still.size() + cascade.Moving.size();
				const GB::Frustum box = GB::MakeFrustum(cascade.ViewProj);
				for (uint32_t i = 0; i < list.Items().size(); ++i)
					if (GB::InFrustum(box, list.Items()[i].Center, list.Items()[i].Radius)) want.insert(held({ i, 0 }));
				casters += want.size();
				all = all && std::includes(map.begin(), map.end(), want.begin(), want.end());
				// what is not there any more goes, at most two frames late (one cascade is drawn again a frame)
				late[c] = map.size() == want.size() ? 0 : late[c] + 1;
				worst = std::max(worst, late[c]);
				none = none && late[c] <= 2;
				const glm::vec4 at = cascade.ViewProj * glm::vec4(in.Centre, 1.0f), origin = cascade.ViewProj * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f) * 512.0f;
				spread = spread && std::max(std::fabs(at.x), std::fabs(at.y)) <= 2.0f * GB::ShadowCascades::Slack + 1e-3f && std::fabs(at.z) < 0.5f;
				grid = grid && std::fabs(origin.x - std::round(origin.x)) < 0.01f && std::fabs(origin.y - std::round(origin.y)) < 0.01f;
			}
			if (frame > 0 && frame != 600) { redrawn += now; spread = spread && now <= 1; }
		}
		std::fprintf(stderr, "cascades: %d drawn again in 700 frames, %.1f%% of the casters drawn, the latest %d frames late\n", redrawn, 100.0 * static_cast<double>(drawn) / static_cast<double>(casters), worst);
		Check(all, "cascades: every caster of the box is in the map, where it is now");
		Check(none, "cascades: and nothing that has gone");
		Check(spread, "cascades: the centre stays inside, and one is drawn again a frame");
		Check(grid, "cascades: drawn again on the same grid of texels");
		Check(swayed, "cascades: what sways is not kept in the near one");
		Check(redrawn < 60 && drawn * 4 < casters, "cascades: most is kept");

		// one that rests a little longer than it takes to be kept and goes on, again and again: the maps are not drawn again for it for ever
		in.Centre = glm::vec3(0.0f);
		int early = 0, later = 0;
		for (int frame = 0; frame < 4000; ++frame)
		{
			if (frame % 45 < 5) objects[430].Transform = glm::translate(glm::mat4(1.0f), glm::vec3(0.01f * static_cast<float>(frame % 900), 0.0f, 3.0f));
			list.Build(objects, 0.0f, in.StaticObjects, in.StaticStamp);
			GB::CullView view;
			view.LightDirection = in.LightDirection;
			list.Cull(view);
			cascades.Update(in, objects, list, view);
			for (const GB::ShadowCascades::Cascade& cascade : cascades.Cascades()) (frame < 1000 ? early : later) += cascade.Redraw ? 1 : 0;
		}
		std::fprintf(stderr, "cascades: a worker that stops and goes: %d drawn again in its first 1000 frames, %d in the next 3000\n", early, later);
		Check(early < 40 && later == 0, "cascades: one that stops and goes is left out of the maps");

		// a sun that goes round: no map is drawn again for less than its step, one a frame, and none is left far behind; each is whole for its own light
		in.Turn = 0.0015f;
		const float rate = 0.00018f;   // (radians a frame: a day of 24 minutes at 60 frames a second, with room to spare)
		int turns = 0, most = 0;
		float behind = 0.0f, gone = 0.0f;
		bool whole = true;
		for (int frame = 0; frame < 2000; ++frame)
		{
			const glm::vec3 was = in.LightDirection;
			in.LightDirection = glm::vec3(glm::rotate(glm::mat4(1.0f), rate, glm::vec3(0.2f, 0.0f, 0.98f)) * glm::vec4(in.LightDirection, 0.0f));
			gone += glm::length(in.LightDirection - was);
			list.Build(objects, 0.0f, in.StaticObjects, in.StaticStamp);
			GB::CullView view;
			view.LightDirection = in.LightDirection;
			list.Cull(view);
			cascades.Update(in, objects, list, view);
			int now = 0;
			for (const GB::ShadowCascades::Cascade& cascade : cascades.Cascades())
			{
				now += cascade.Redraw ? 1 : 0;
				const glm::vec3 way = glm::normalize(glm::cross(glm::vec3(cascade.ViewProj[0][0], cascade.ViewProj[1][0], cascade.ViewProj[2][0]), glm::vec3(cascade.ViewProj[0][1], cascade.ViewProj[1][1], cascade.ViewProj[2][1])));
				behind = std::max(behind, std::acos(std::min(std::fabs(glm::dot(way, glm::normalize(in.LightDirection))), 1.0f)));
				if (!cascade.Redraw) continue;
				std::set<uint32_t> drawnNow;
				for (const GB::ShadowDraw& d : cascade.Still) drawnNow.insert(d.Item);
				for (const GB::ShadowDraw& d : cascade.Moving) drawnNow.insert(d.Item);
				const GB::Frustum box = GB::MakeFrustum(cascade.ViewProj);
				for (uint32_t i = 0; i < list.Items().size(); ++i) whole = whole && (!GB::InFrustum(box, list.Items()[i].Center, list.Items()[i].Radius) || drawnNow.count(i) > 0);
			}
			if (frame > 0) { turns += now; most = std::max(most, now); }
		}
		std::fprintf(stderr, "cascades: a sun that goes round: %d drawn again in 2000 frames, %d at once, %.4f rad behind at most\n", turns, most, behind);
		Check(most <= 1, "cascades: a turning sun draws one again a frame");
		const int steps = static_cast<int>(gone / in.Turn * (1.0f + 1.0f / 3.0f + 1.0f / 4.0f));   // (the far ones in steps three and four times as long)
		Check(turns > steps * 3 / 4 && turns <= steps + 6, "cascades: and only at each step of it");
		Check(behind < 4.0f * in.Turn + 0.001f, "cascades: none is left behind the sun");
		Check(whole, "cascades: drawn again whole for the new light");
	}
}

int GBTest_render_savings(int, char**)
{
	Hills();
	Versions();
	GB::RHI::NullDevice device;
	GB::RHI::SetDevice(&device);
	Frames(device);
	Cascades();
	GB::RHI::SetDevice(nullptr);
	std::fprintf(stderr, failures ? "FAILED\n" : "render savings: ok\n");
	return failures ? 1 : 0;
}
