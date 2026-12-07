#include "GB/World/Graph/Nodes/WaterCarveNodes.h"
#include "GB/World/Water/WaterCarver.h"
#include "GB/World/Water/WaterPlanner.h"
#include "GB/World/Graph/TerrainGraph.h"
#include "GB/World/Heightmap.h"
#include <cmath>

namespace GB
{
	namespace
	{
		constexpr uint32_t kWater = 0x288282;

		std::string Who(const TgNode& node) { return node.Type + " node '" + node.Id + "'"; }

		const TgValue* Input(const std::vector<const TgValue*>& inputs, size_t slot, TgPortKind kind)
		{
			return inputs.size() > slot && inputs[slot] && inputs[slot]->Kind == kind ? inputs[slot] : nullptr;
		}

		LakeShape ShapeOf(const LakeBody& lake)
		{
			LakeShape shape;
			if (!lake.Present) { shape.Radius = 0.0f; return shape; }
			shape.Center = lake.Center; shape.Radius = lake.Radius; shape.Level = lake.Level; shape.Outline = lake.Outline;
			return shape;
		}
	}

	// ------------------------------------------------------------------ lake_carve
	TgNodeSchema LakeCarveNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Water";
		s.Summary = "Digs the world's lake at a site and adds it to the water (connect an output named \"water\" to flood it).";
		s.Color = kWater;
		s.Inputs = { { "height", TgPortKind::Field }, { "site", TgPortKind::Paths, false, "lake_site: the centre and the basin's height" },
			{ "water", TgPortKind::Water, true, "water carved before (kept)" } };
		s.Outputs = { { "height", TgPortKind::Field }, { "water", TgPortKind::Water } };
		s.Params = {
			{ "Radius", 22, 2, 150, false, "metres of the water's edge" },
			{ "Depth", 3, 0, 20, false, "metres below the surface at the centre" },
			{ "LevelAbove", 1, 0, 10, false, "metres the surface stands above the basin" },
			{ "BankSlope", 0.3, 0, 2, false, "steepest rise of the ground away from the shore (m/m); 0 = unlimited" },
			{ "Irregularity", 0.12, 0, 0.3, false, "0 = a round shore" },
		};
		return s;
	}

	bool LakeCarveNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		const TgValue* height = Input(inputs, 0, TgPortKind::Field);
		const TgValue* site = Input(inputs, 1, TgPortKind::Paths);
		const TgValue* water = Input(inputs, 2, TgPortKind::Water);
		if (!height || height->Field.N == 0) { error = Who(node) + ": input 'height' is not connected"; return false; }
		if (!site) { error = Who(node) + ": input 'site' is not connected"; return false; }
		if (site->Paths.Items.empty() || site->Paths.Items[0].Points.empty())   // (lake_site found no place: no lake, the ground and the water as they came)
		{
			outputs["height"] = *height;
			TgValue& out = outputs["water"];
			out.Kind = TgPortKind::Water;
			if (water) out.Water = water->Water;
			return true;
		}

		const TgPath& at = site->Paths.Items[0];
		LakeShape lake;
		lake.Center = at.Points[0];
		lake.Radius = static_cast<float>(TgParam(node, "Radius", 22.0));
		lake.Depth = static_cast<float>(TgParam(node, "Depth", 3.0));
		lake.Level = (at.Values.empty() ? height->Field.Sample(lake.Center.x, lake.Center.y) : at.Values[0]) + static_cast<float>(TgParam(node, "LevelAbove", 1.0));
		lake.BankSlope = static_cast<float>(TgParam(node, "BankSlope", 0.3));
		lake.Outline = MakeLakeOutline(ctx.Seed, static_cast<float>(TgParam(node, "Irregularity", 0.12)));

		TgValue& ground = outputs["height"];
		ground.Kind = TgPortKind::Field;
		ground.Field = height->Field;
		for (uint32_t j = 0; j < ground.Field.N; ++j)
			for (uint32_t i = 0; i < ground.Field.N; ++i)
				ground.Field.At(i, j) = ApplyLakeBasin(ground.Field.At(i, j), ground.Field.SamplePosition(i, j), lake);

		TgValue& out = outputs["water"];
		out.Kind = TgPortKind::Water;
		if (water) out.Water = water->Water;
		out.Water.SetLake({ true, lake.Center, lake.Radius, lake.Level, lake.Outline });
		return true;
	}

	// ------------------------------------------------------------------ river_carve
	TgNodeSchema RiverCarveNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Water";
		s.Summary = "Carves the world's river along a course, wider and deeper downstream, ending at the lake of the incoming water.";
		s.Color = kWater;
		s.Inputs = { { "height", TgPortKind::Field }, { "river", TgPortKind::Paths, false, "river_trace: the course and the drainage at each point" },
			{ "water", TgPortKind::Water, true, "water carved before: its lake is the river's mouth" } };
		s.Outputs = { { "height", TgPortKind::Field }, { "water", TgPortKind::Water } };
		s.Params = {
			{ "Width", 5, 0.5, 40, false, "metres of water at the mouth" },
			{ "Depth", 1.3, 0.1, 10, false, "metres below the water level at the mouth" },
			{ "MouthLength", 16, 0, 80, false, "metres over which the river blends into the lake" },
			{ "EndLevel", -1e9, -1e9, 1000, false, "metres: the level of the still water it ends in when that is not the lake (the sea); -1e9 = none" },
		};
		return s;
	}

	bool RiverCarveNode::Run(const TgNode& node, const TgContext&, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		const TgValue* height = Input(inputs, 0, TgPortKind::Field);
		const TgValue* course = Input(inputs, 1, TgPortKind::Paths);
		const TgValue* water = Input(inputs, 2, TgPortKind::Water);
		if (!height || height->Field.N == 0) { error = Who(node) + ": input 'height' is not connected"; return false; }
		if (!course) { error = Who(node) + ": input 'river' is not connected"; return false; }

		TgValue& ground = outputs["height"];
		ground.Kind = TgPortKind::Field;
		ground.Field = height->Field;
		TgValue& out = outputs["water"];
		out.Kind = TgPortKind::Water;
		if (water) out.Water = water->Water;
		if (course->Paths.Items.empty()) return true;   // no river was traced: nothing to carve

		const TgPath& traced = course->Paths.Items[0];
		RiverShape river;
		river.Path = traced.Points;
		// the lake is the river's mouth only when the river ends at it (an island's river may run to the sea, past a lake of its own)
		const LakeBody* lake = out.Water.HasLake() && !traced.Points.empty()
			&& out.Water.Lake().Outline.EffectiveDistance(traced.Points.back(), out.Water.Lake().Center) < out.Water.Lake().Radius * 1.6f ? &out.Water.Lake() : nullptr;
		ShapeRiverCourse(river.Path, traced.Values, lake, river.Discharge);
		if (!lake) river.EndLevel = static_cast<float>(TgParam(node, "EndLevel", -1e9));
		// a river that rises by a lake it does not end in flows out of it: from its shore, at its level (its outlet)
		if (!lake && out.Water.HasLake() && river.Path.size() >= 2)
		{
			const LakeBody& from = out.Water.Lake();
			const glm::vec2 away = river.Path.front() - from.Center;
			if (from.Outline.EffectiveDistance(river.Path.front(), from.Center) < from.Radius * 2.2f && glm::length(away) > 1e-3f)
			{
				const glm::vec2 dir = glm::normalize(away);
				river.Path.insert(river.Path.begin(), from.Center + dir * from.Radius * from.Outline.RadiusFactor(std::atan2(dir.y, dir.x)) * 0.8f);
				river.Discharge.insert(river.Discharge.begin(), river.Discharge.front());
				for (float& q : river.Discharge) q = std::max(q, 0.45f);   // (a lake's outlet is a stream already)
				river.SpringLength = 0.0f;
				river.FromLake = { from.Center, from.Radius, from.Level, from.Outline };
			}
		}
		if (river.Path.size() < 3) return true;
		river.Width = static_cast<float>(TgParam(node, "Width", 5.0));
		river.Depth = static_cast<float>(TgParam(node, "Depth", 1.3));
		river.MouthLength = static_cast<float>(TgParam(node, "MouthLength", 16.0));

		const TgField& f = ground.Field;
		Heightmap heightmap(f.N, f.Size, f.Center);
		for (uint32_t j = 0; j < f.N; ++j)
			for (uint32_t i = 0; i < f.N; ++i) heightmap.At(i, j) = f.At(i, j);
		// A river to the sea runs on across the beach into it: its course ends at the first coarse cell under the sea, which may lie in a hollow
		// behind the dunes, and a mouth there leaves a pond walled off from the sea. Go on downhill (keeping the heading) until the ground is
		// well under the water.
		if (river.EndLevel > -1e8f && river.Path.size() >= 2)
		{
			glm::vec2 heading = river.Path.back() - river.Path[river.Path.size() - 2];
			if (glm::length(heading) > 1e-3f)
			{
				heading = glm::normalize(heading);
				const float step = 3.0f, half = f.Size * 0.5f - 2.0f;
				for (int k = 0; k < 24; ++k)
				{
					const glm::vec2 p = river.Path.back();
					if (heightmap.GetHeight(p.x, p.y) < river.EndLevel - 0.5f) break;
					const float e = 1.5f;
					const glm::vec2 down(heightmap.GetHeight(p.x - e, p.y) - heightmap.GetHeight(p.x + e, p.y), heightmap.GetHeight(p.x, p.y - e) - heightmap.GetHeight(p.x, p.y + e));
					if (glm::length(down) > 1e-4f) heading = glm::normalize(heading * 0.75f + glm::normalize(down) * 0.25f);
					const glm::vec2 next = p + heading * step;
					if (std::abs(next.x - f.Center.x) > half || std::abs(next.y - f.Center.y) > half) break;
					river.Path.push_back(next);
					if (!river.Discharge.empty()) river.Discharge.push_back(river.Discharge.back());
				}
			}
		}
		out.Water.SetRiver(CarveRiver(heightmap, river, lake ? ShapeOf(*lake) : LakeShape{}));
		for (uint32_t j = 0; j < f.N; ++j)
			for (uint32_t i = 0; i < f.N; ++i) ground.Field.At(i, j) = heightmap.At(i, j);
		return true;
	}
}
