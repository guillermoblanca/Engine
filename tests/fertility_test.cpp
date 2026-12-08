// The soil's fertility (the "fertility" node of a world's graph, GeneratedWorld::FertilityAt): every world of generator 4 publishes it, it is
// richer by the water than far from it, poorer on steep slopes than on the flat, poor on a desert and on an island's beaches, and the grass
// follows it (GrassDensityAt: thicker on rich ground). With GB_FERTILITY_DUMP=<dir> it writes each world's map as a PGM image there.
#include "GB/World/WorldGen.h"
#include "GB/World/Terrain.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}

	struct Mean
	{
		double Sum = 0.0;
		int Count = 0;
		void Add(float v) { Sum += v; ++Count; }
		float Get() const { return Count ? static_cast<float>(Sum / Count) : 0.0f; }
	};
}

using namespace GB;

int GBTest_fertility(int, char**)
{
	const char* dump = std::getenv("GB_FERTILITY_DUMP");
	for (const WorldType type : { WorldType::Temperate, WorldType::Alpine, WorldType::Desert, WorldType::Island })
	{
		WorldDesc desc;
		desc.Type = type;
		desc.Seed = 5;
		desc.Size = 192.0f;
		desc.Resolution = 161;
		const GeneratedWorld w = WorldGenerator::GenerateData(desc);
		const std::string name = WorldTypeName(type);
		Check(w.FertilityField.N > 1, name + ": the graph publishes a fertility");
		const Heightmap& hm = w.TerrainRef->GetHeightmap();
		Mean all, nearWater, farWater, flat, steep, shore, meadow, grassRich, grassPoor;
		const int n = 96;
		std::vector<unsigned char> image(static_cast<size_t>(n) * n);
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const float x = hm.GetMin().x + (static_cast<float>(i) + 0.5f) / n * hm.GetSize();
				const float z = hm.GetMin().y + (static_cast<float>(j) + 0.5f) / n * hm.GetSize();
				const float f = w.FertilityAt(x, z);
				Check(f >= 0.0f && f <= 1.0f, name + ": fertility within 0..1");
				image[static_cast<size_t>(j) * n + i] = static_cast<unsigned char>(std::lround(f * 255.0f));
				const Biome b = w.BiomeAt(x, z);
				if (b == Biome::Water) continue;
				all.Add(f);
				const float d = w.WaterDistanceAt(x, z);
				if (d < 12.0f) nearWater.Add(f); else if (d > 50.0f) farWater.Add(f);
				const float slope = std::acos(std::clamp(hm.GetNormal(x, z).y, -1.0f, 1.0f)) * 57.29578f;
				if (slope < 6.0f) flat.Add(f); else if (slope > 28.0f) steep.Add(f);
				if (b == Biome::Shore && (type != WorldType::Island || hm.GetHeight(x, z) < 2.5f)) shore.Add(f);   // (an island's beaches: the shore of its lake and river is silt)
				if (b == Biome::Meadow) meadow.Add(f);
				if (b == Biome::Meadow) (f > 0.55f ? grassRich : f < 0.3f ? grassPoor : all).Add(f > 0.55f || f < 0.3f ? w.GrassDensityAt(x, z) : f);
			}
		std::printf("%s: mean %.2f, by the water %.2f (%d), far %.2f (%d), flat %.2f (%d), steep %.2f (%d), shore %.2f (%d), meadow %.2f, grass rich %.2f poor %.2f\n",
			name.c_str(), all.Get(), nearWater.Get(), nearWater.Count, farWater.Get(), farWater.Count, flat.Get(), flat.Count, steep.Get(), steep.Count,
			shore.Get(), shore.Count, meadow.Get(), grassRich.Get(), grassPoor.Get());
		if (dump)
		{
			if (FILE* out = std::fopen((std::string(dump) + "/fertility_" + name + ".pgm").c_str(), "wb"))
			{
				std::fprintf(out, "P5\n%d %d\n255\n", n, n);
				std::fwrite(image.data(), 1, image.size(), out);
				std::fclose(out);
			}
		}
		if (type == WorldType::Desert) { Check(all.Get() < 0.25f, name + ": a desert's sand is poor"); continue; }
		if (type != WorldType::Island && nearWater.Count > 20 && farWater.Count > 20)   // (an island's water is the sea: its beaches are poor) Check(nearWater.Get() > farWater.Get() + 0.08f, name + ": richer by the water than far from it");
		if (flat.Count > 20 && steep.Count > 20) Check(flat.Get() > steep.Get() + 0.08f, name + ": richer on the flat than on steep slopes");
		if (type == WorldType::Island && shore.Count > 10) Check(shore.Get() < meadow.Get(), name + ": the beaches are poorer than the meadows");
		if (grassRich.Count > 10 && grassPoor.Count > 10) Check(grassRich.Get() > grassPoor.Get() + 0.2f, name + ": the grass is thicker on rich ground");
		Check(all.Get() > (type == WorldType::Temperate ? 0.35f : 0.15f) && all.Get() < 0.75f, name + ": a world of rich and poor ground, not all one");
	}
	return failures == 0 ? 0 : 1;
}
