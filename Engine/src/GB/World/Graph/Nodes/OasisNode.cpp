#include "GB/World/Graph/Nodes/OasisNode.h"
#include "GB/World/Graph/TerrainGraph.h"
#include "GB/World/Water/LakeOutline.h"
#include "GB/World/Water/WaterCarver.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	TgNodeSchema OasisNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Water";
		s.Summary = "Oases: small ponds dug in the deepest hollows of the masked ground (a desert), apart from each other and from other water.";
		s.Color = 0x3C8CC8;
		s.Inputs = { { "height", TgPortKind::Field, false, "the ground" }, { "mask", TgPortKind::Field, true, "where oases may be (0..1)" },
			{ "water", TgPortKind::Water, true, "water carved before (kept; the ponds are added)" } };
		s.Outputs = { { "height", TgPortKind::Field }, { "water", TgPortKind::Water }, { "oasis", TgPortKind::Field } };
		s.Params = {
			{ "Count", 3, 0, 20, true, "most ponds" },
			{ "Radius", 8, 2, 40, false, "metres of a pond's water (each varies about it)" },
			{ "Depth", 1.4, 0.2, 6, false, "metres of water at the middle" },
			{ "MinDistance", 90, 10, 1000, false, "metres between two ponds" },
			{ "MinHollow", 0.3, 0, 10, false, "metres a place must lie below the ground around it" },
			{ "Reach", 22, 2, 100, false, "metres of green round a pond (the oasis output)" },
			{ "Seed", 0, 0, 100, true, "" },
		};
		return s;
	}

	bool OasisNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		auto in = [&](size_t k, TgPortKind kind) -> const TgValue* { return inputs.size() > k && inputs[k] && inputs[k]->Kind == kind ? inputs[k] : nullptr; };
		const TgValue* height = in(0, TgPortKind::Field);
		const TgValue* mask = in(1, TgPortKind::Field);
		const TgValue* water = in(2, TgPortKind::Water);
		if (!height || height->Field.N == 0) { error = "oasis node '" + node.Id + "': input 'height' is not connected"; return false; }
		const TgField& h = height->Field;
		const int count = static_cast<int>(TgParam(node, "Count", 3.0));
		const float radius = static_cast<float>(TgParam(node, "Radius", 8.0));
		const float depth = static_cast<float>(TgParam(node, "Depth", 1.4));
		const float minDistance = static_cast<float>(TgParam(node, "MinDistance", 90.0));
		const float minHollow = static_cast<float>(TgParam(node, "MinHollow", 0.3));
		const float reach = static_cast<float>(TgParam(node, "Reach", 22.0));
		const uint32_t seed = ctx.Seed + static_cast<uint32_t>(TgParam(node, "Seed", 0.0)) * 97u;
		const float half = h.Size * 0.5f;
		const glm::vec2 centre(h.Center.x, h.Center.y);

		TgValue& ground = outputs["height"];
		ground.Kind = TgPortKind::Field;
		ground.Field = h;
		TgValue& out = outputs["water"];
		out.Kind = TgPortKind::Water;
		if (water) out.Water = water->Water;
		TgValue& oasis = outputs["oasis"];
		oasis.Kind = TgPortKind::Field;
		oasis.Field.Resize(h.N, h.Size, h.Center);

		// the candidates: a coarse grid of the map (away from its edge), each scored by how far it lies below the ring of ground around it
		struct Spot { glm::vec2 P; float Score; float Low; };
		std::vector<Spot> spots;
		const float step = std::max(h.Size / 64.0f, 3.0f), ring = std::max(radius * 3.0f, 18.0f);
		for (float z = -half + ring + 4.0f; z <= half - ring - 4.0f; z += step)
			for (float x = -half + ring + 4.0f; x <= half - ring - 4.0f; x += step)
			{
				const glm::vec2 p = centre + glm::vec2(x, z) + (glm::vec2(TerrainNoise::Fbm(x, z, 1, seed + 3u), TerrainNoise::Fbm(z, x, 1, seed + 5u)) - 0.5f) * step;
				const float m = mask ? mask->Field.Sample(p.x, p.y) : 1.0f;
				if (m < 0.6f) continue;
				if (water && (water->Water.LakeLevelAt(p.x, p.y) > kNoWaterLevel * 0.5f || water->Water.DistanceToRiver(p.x, p.y) < ring * 2.0f)) continue;
				const float here = h.Sample(p.x, p.y);
				float around = 0.0f;
				for (int k = 0; k < 12; ++k)
				{
					const float a = static_cast<float>(k) * 0.5235988f;
					around += h.Sample(p.x + ring * std::cos(a), p.y + ring * std::sin(a));
				}
				const float hollow = around / 12.0f - here;
				if (hollow < minHollow) continue;
				spots.push_back({ p, hollow * m, here });
			}
		std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.Score > b.Score; });
		std::vector<LakeShape> ponds;
		for (const Spot& s : spots)
		{
			if (static_cast<int>(ponds.size()) >= count) break;
			if (std::any_of(ponds.begin(), ponds.end(), [&](const LakeShape& l) { return glm::distance(l.Center, s.P) < minDistance; })) continue;
			LakeShape pond;
			pond.Center = s.P;
			pond.Radius = radius * (0.75f + 0.5f * TerrainNoise::Fbm(s.P.x * 0.1f, s.P.y * 0.1f, 1, seed + 7u));
			pond.Depth = depth;
			pond.Level = s.Low + 0.25f;
			pond.BankSlope = 0.0f;
			pond.BankLift = 0.15f;
			pond.Outline = MakeLakeOutline(seed + static_cast<uint32_t>(ponds.size()) * 13u + 1u, 0.22f);
			ponds.push_back(pond);
		}
		for (const LakeShape& pond : ponds)
		{
			for (uint32_t j = 0; j < h.N; ++j)
				for (uint32_t i = 0; i < h.N; ++i)
				{
					const glm::vec2 p = h.SamplePosition(i, j);
					const float d = pond.Outline.EffectiveDistance(p, pond.Center);
					if (d > pond.Radius * 3.0f + reach) continue;
					ground.Field.At(i, j) = ApplyLakeBasin(ground.Field.At(i, j), p, pond);
					const float green = 1.0f - std::clamp((d - pond.Radius) / std::max(reach, 1.0f), 0.0f, 1.0f);
					oasis.Field.At(i, j) = std::max(oasis.Field.At(i, j), green * green * (3.0f - 2.0f * green));
				}
			LakeBody body;
			body.Present = true;
			body.Center = pond.Center;
			body.Radius = pond.Radius;
			body.Level = pond.Level;
			body.Outline = pond.Outline;
			body.Area = 3.14159265f * pond.Radius * pond.Radius;
			body.MaxDepth = pond.Depth;
			body.Outlet = pond.Center + glm::vec2(pond.Radius, 0.0f);
			out.Water.AddLake(body);
		}
		return true;
	}
}
