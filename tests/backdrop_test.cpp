// The land past the map's edge (GB/World/Backdrop.h): no triangle under the map, the same mesh on every run, ranges that rise with the
// distance, mesas with flat tops, and a colour map and beds of the size asked. CPU only.
#include "GB/World/Backdrop.h"
#include <cmath>
#include <cstdio>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}

	GB::BackdropDesc Desc(GB::BackdropShape shape)
	{
		GB::BackdropDesc d;
		d.Seed = 7;
		d.Cells = 120;
		d.ColourSize = 64;
		d.EdgeHeight = [](float, float) { return 10.0f; };
		d.ShapeAt = [shape](float, float) { return shape; };
		return d;
	}
}

int GBTest_backdrop(int, char**)
{
	const GB::BackdropDesc peaks = Desc({ 1.0f, 0.0f, 0.0f });
	const GB::Backdrop a = GB::BuildBackdrop(peaks), b = GB::BuildBackdrop(peaks);
	Check(!a.Mesh.Empty(), "the backdrop has triangles");
	Check(a.Mesh.Hash() == b.Mesh.Hash(), "the same mesh on every run");
	Check(a.Colour.IsValid() && a.Colour.Width == 64, "the colour map is of the size asked");
	Check(a.Strata.IsValid(), "the beds are an image");

	// no triangle lies wholly under the map (the map draws its own ground there)
	int inside = 0;
	for (size_t i = 0; i + 2 < a.Mesh.Indices.size(); i += 3)
	{
		bool all = true;
		for (int k = 0; k < 3; ++k)
		{
			const glm::vec3& p = a.Mesh.Vertices[a.Mesh.Indices[i + k]].Position;
			all = all && std::abs(p.x) < 179.0f && std::abs(p.z) < 179.0f;
		}
		inside += all ? 1 : 0;
	}
	Check(inside == 0, "no triangle under the map");

	// it starts at the edge's height and the ranges rise far out
	Check(std::abs(GB::BackdropHeight(peaks, 181.0f, 0.0f) - 10.0f) < 3.0f, "the backdrop starts at the edge's height");
	float farMax = 0.0f, nearMax = 0.0f;
	for (int k = 0; k < 64; ++k)
	{
		const float z = -600.0f + 1200.0f * static_cast<float>(k) / 63.0f;
		nearMax = std::max(nearMax, GB::BackdropHeight(peaks, 200.0f, z));
		farMax = std::max(farMax, GB::BackdropHeight(peaks, 1000.0f, z));
	}
	Check(farMax > nearMax + 80.0f, "the ranges rise with the distance");

	// a mesa's top is flat: where the land is highest, its neighbours a few metres off are as high
	const GB::BackdropDesc mesas = Desc({ 0.0f, 0.0f, 1.0f });
	float best = -1e9f, bx = 0.0f, bz = 0.0f;
	for (int j = 0; j < 80; ++j)
		for (int i = 0; i < 80; ++i)
		{
			const float x = 300.0f + 10.0f * static_cast<float>(i), z = -400.0f + 10.0f * static_cast<float>(j);
			const float h = GB::BackdropHeight(mesas, x, z);
			if (h > best) { best = h; bx = x; bz = z; }
		}
	Check(best > 40.0f, "mesas stand above the edge");
	int flat = 0;
	for (int k = 0; k < 8; ++k)
	{
		const float a8 = 0.785f * static_cast<float>(k);
		flat += std::abs(GB::BackdropHeight(mesas, bx + 4.0f * std::cos(a8), bz + 4.0f * std::sin(a8)) - best) < 4.0f ? 1 : 0;
	}
	Check(flat >= 4, "a mesa's top is flat");

	// islets: most of the sea stays sea, a few islands stand out of it
	GB::BackdropDesc sea = Desc({});
	sea.ShapeAt = [](float, float) { GB::BackdropShape s; s.Islets = 1.0f; return s; };
	int land = 0, total = 0;
	for (int j = 0; j < 60; ++j)
		for (int i = 0; i < 60; ++i, ++total)
			land += GB::BackdropHeight(sea, 400.0f + 15.0f * static_cast<float>(i), -450.0f + 15.0f * static_cast<float>(j)) > 0.0f ? 1 : 0;
	Check(land > total / 50 && land < total / 2, "islets: a few islands in the sea");

	if (failures == 0) std::printf("backdrop: %zu triangles, peaks to %.0f m, mesas to %.0f m\n", a.Mesh.Triangles(), farMax, best);
	return failures == 0 ? 0 : 1;
}
