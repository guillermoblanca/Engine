#include "GB/World/Graph/Nodes/WaterCarveNodes.h"
#include "GB/World/Water/WaterCarver.h"
#include "GB/World/Water/WaterPlanner.h"
#include "GB/World/Graph/TerrainGraph.h"
#include "GB/World/Heightmap.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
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

		// Swings a course from side to side where the ground is flat, so no two reaches are alike: the bends' length (about 11 river widths)
		// and their reach (`amount` widths) wander along the course with noise of the seed, some reaches run almost straight, the bends lean
		// (a second harmonic) and the whole course drifts a little on a longer scale. None where the river falls faster than 2 %; still at
		// both ends (the source and the mouth stay where the trace put them).
		void Meander(std::vector<glm::vec2>& path, const Heightmap& ground, float width, float amount, uint32_t seed)
		{
			if (amount <= 0.0f || path.size() < 5) return;
			std::vector<float> along(path.size(), 0.0f);
			for (size_t i = 1; i < path.size(); ++i) along[i] = along[i - 1] + glm::distance(path[i - 1], path[i]);
			const float total = along.back();
			const float wavelength = width * 11.0f;
			if (total < width * 12.0f) return;
			const float u0 = static_cast<float>(seed % 997u) * 0.37f;   // (where along the noise this course starts)
			auto noise = [&](float s, float scale, uint32_t k) { return TerrainNoise::Fbm(u0 + s / scale, 5.3f + static_cast<float>(k), 2, seed * 13u + k); };
			std::vector<glm::vec2> out = path;
			float phase = static_cast<float>(seed % 628u) * 0.01f;
			const float lean = (noise(0.0f, 1.0f, 9) - 0.5f) * 3.0f;
			for (size_t i = 1; i + 1 < path.size(); ++i)
			{
				const float ds = along[i] - along[i - 1];
				// the bend's length: from 0.55 to 1.7 of the mean, changing over a few bends
				phase += ds / (wavelength * glm::mix(0.55f, 1.7f, noise(along[i], wavelength * 3.0f, 1))) * 6.2831853f;
				const glm::vec2 dir = path[i + 1] - path[i - 1];
				if (glm::length(dir) < 1e-4f) continue;
				const glm::vec2 across = glm::normalize(glm::vec2(-dir.y, dir.x));
				const float drop = std::abs(ground.GetHeight(path[i - 1].x, path[i - 1].y) - ground.GetHeight(path[i + 1].x, path[i + 1].y)) / glm::length(dir);
				const float flat = 1.0f - 0.6f * glm::smoothstep(0.006f, 0.1f, drop);   // (tighter bends down a slope: a stream winds down a hillside too)
				const float ends = glm::smoothstep(0.0f, wavelength, along[i]) * glm::smoothstep(0.0f, wavelength * 0.35f, total - along[i]);
				// the bends' reach: from a straight run to wide loops
				const float reach = glm::smoothstep(0.22f, 0.5f, noise(along[i], wavelength * 2.2f, 2)) * glm::mix(0.5f, 1.45f, noise(along[i], wavelength * 0.9f, 3));
				const float swing = std::sin(phase) + 0.3f * std::sin(2.0f * phase + lean) + 1.2f * (noise(along[i], wavelength * 4.0f, 4) - 0.5f);
				out[i] = path[i] + across * (swing * reach * amount * width * flat * ends);
			}
			path = out;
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
		s.Summary = "Carves the world's river along a course, wider and deeper downstream, ending at the lake of the incoming water; its tributaries "
			"(dry beds in dry country), its meanders on flat ground and its delta.";
		s.Color = kWater;
		s.Inputs = { { "height", TgPortKind::Field }, { "river", TgPortKind::Paths, false, "river_trace: the course and the drainage at each point (and its tributaries)" },
			{ "water", TgPortKind::Water, true, "water carved before: its lake is the river's mouth" },
			{ "dry", TgPortKind::Field, true, "0..1, dry country: a tributary mostly in it is a dry bed (a wadi), carved with no water" } };
		s.Outputs = { { "height", TgPortKind::Field }, { "water", TgPortKind::Water }, { "beds", TgPortKind::Field } };
		s.Params = {
			{ "Width", 5, 0.5, 40, false, "metres of water at the mouth" },
			{ "Depth", 1.3, 0.1, 10, false, "metres below the water level at the mouth" },
			{ "MouthLength", 16, 0, 80, false, "metres over which the river blends into the lake" },
			{ "EndLevel", -1e9, -1e9, 1000, false, "metres: the level of the still water it ends in when that is not the lake (the sea); -1e9 = none" },
			{ "Meander", 0, 0, 3, false, "how far the river swings from side to side where the ground is flat (times its width; 0 = as traced)" },
			{ "Delta", 0, 0, 4, true, "branches the river splits into before its lake (0 = one mouth)" },
			{ "WidthVariation", 0, 0, 0.8, false, "how much the width swings along the course: pools and narrows (0 = even)" },
			{ "Seed", 0, 0, 100, true, "" },
			{ "DryAbove", 0.55, 0, 1, false, "a tributary whose course averages more of the 'dry' input than this is a dry bed" },
		};
		return s;
	}

	bool RiverCarveNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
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
		TgValue& bedsOut = outputs["beds"];
		bedsOut.Kind = TgPortKind::Field;
		bedsOut.Field.Resize(height->Field.N, height->Field.Size, height->Field.Center);
		if (course->Paths.Items.empty()) return true;   // no river was traced: nothing to carve
		const TgValue* dry = Input(inputs, 3, TgPortKind::Field);
		const float meander = static_cast<float>(TgParam(node, "Meander", 0.0));
		const float widthVariation = static_cast<float>(TgParam(node, "WidthVariation", 0.0));
		const uint32_t seed = ctx.Seed * 2654435761u + static_cast<uint32_t>(TgParam(node, "Seed", 0.0)) * 97u;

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
		Meander(river.Path, heightmap, river.Width, meander, seed + 11u);
		river.WidthVariation = widthVariation;
		river.VariationSeed = seed + 23u;
		const LakeShape mouthLake = lake ? ShapeOf(*lake) : LakeShape{};

		// a delta: only where the river comes slowly over flat ground into its lake. It splits just before the shore: one to `Delta` branches,
		// each leaving the main channel at its own point along it, heading on with it before it bends off to its own mouth some way round the
		// shore, of its own width and with a bend or two of its own; a fan of channels of different lengths, not a fork of straight tines
		const int delta = lake ? std::clamp(static_cast<int>(TgParam(node, "Delta", 0.0)), 0, 4) : 0;
		std::vector<RiverShape> branches;
		if (delta > 0 && river.Path.size() >= 6)
		{
			auto rnd = [&](int k, float salt) { return TerrainNoise::ValueNoise(static_cast<float>(k) + 0.5f, salt, seed + 41u); };
			// where the course reaches the shore, and how steeply it comes down to it over the last 60 m
			size_t shore = river.Path.size() - 1;
			for (size_t i = 0; i < river.Path.size(); ++i)
				if (lake->Outline.EffectiveDistance(river.Path[i], lake->Center) <= lake->Radius) { shore = i; break; }
			float back = 0.0f;
			size_t up = shore;
			while (up > 0 && back < 60.0f) { back += glm::distance(river.Path[up], river.Path[up - 1]); --up; }
			const float drop = back > 1.0f ? std::abs(heightmap.GetHeight(river.Path[up].x, river.Path[up].y) - heightmap.GetHeight(river.Path[shore].x, river.Path[shore].y)) / back : 1.0f;
			const int count = drop < 0.03f ? 1 + static_cast<int>(rnd(0, 1.5f) * static_cast<float>(delta) * 0.999f) : 0;
			const glm::vec2 mouth = river.Path[shore];
			for (int b = 0; b < count; ++b)
			{
				// its own split: 0.8 to 2.4 river widths (and at least 10 m) up from the shore
				const float upstream = std::max(10.0f, river.Width * glm::mix(0.8f, 2.4f, rnd(b, 3.5f)));
				float along = 0.0f;
				size_t split = shore;
				while (split > 1 && along < upstream) { along += glm::distance(river.Path[split], river.Path[split - 1]); --split; }
				const glm::vec2 from = river.Path[split];
				const glm::vec2 heading = glm::normalize(river.Path[split + 1] - river.Path[split - 1] + glm::vec2(1e-5f, 0.0f));
				// its mouth: to one side and the other in turn, 12 to 40 m round the shore from the main one (more for the later ones)
				const float side = (b % 2 == 0 ? 1.0f : -1.0f) * (1.0f + 0.6f * static_cast<float>(b / 2));
				const glm::vec2 out0 = mouth - lake->Center;
				const float a0 = std::atan2(out0.y, out0.x) + side * glm::mix(12.0f, 28.0f, rnd(b, 5.5f)) / std::max(lake->Radius, 10.0f);
				const glm::vec2 dir(std::cos(a0), std::sin(a0));
				const glm::vec2 end = lake->Center + dir * lake->Radius * lake->Outline.RadiusFactor(a0) * 0.9f;
				// a curve that leaves along the main channel and bends to its mouth, with a wiggle of its own
				const float span = glm::distance(from, end);
				const glm::vec2 c1 = from + heading * span * glm::mix(0.25f, 0.5f, rnd(b, 7.5f));
				const float wiggle = glm::mix(-1.0f, 1.0f, rnd(b, 9.5f)) * river.Width * 0.6f, bends = glm::mix(1.0f, 2.0f, rnd(b, 11.5f));
				RiverShape branch;
				const int steps = std::max(4, static_cast<int>(span / 5.0f));
				for (int k = 0; k <= steps; ++k)
				{
					const float t = static_cast<float>(k) / static_cast<float>(steps);
					glm::vec2 p = (1.0f - t) * (1.0f - t) * from + 2.0f * (1.0f - t) * t * c1 + t * t * end;
					const glm::vec2 tangent = glm::normalize(2.0f * (1.0f - t) * (c1 - from) + 2.0f * t * (end - c1) + glm::vec2(1e-5f, 0.0f));
					p += glm::vec2(-tangent.y, tangent.x) * wiggle * std::sin(t * 3.14159265f * bends) * std::sin(t * 3.14159265f);
					branch.Path.push_back(p);
				}
				branch.Discharge.assign(branch.Path.size(), 0.35f);
				branch.Width = river.Width * glm::mix(0.35f, 0.6f, rnd(b, 13.5f));
				branch.Depth = river.Depth * 0.65f;
				branch.MouthLength = river.MouthLength * 0.5f;
				branch.SpringLength = 0.0f;
				branch.FallSlope = 0.0f;
				branches.push_back(branch);
			}
		}

		out.Water.SetRiver(CarveRiver(heightmap, river, mouthLake));
		for (RiverShape& branch : branches)
		{
			// (it leaves the main channel at the main river's level there)
			const RiverSample at = out.Water.NearestRiver(branch.Path.front().x, branch.Path.front().y);
			if (at.Found) branch.FromLake = { branch.Path.front(), 0.01f, at.Level, LakeOutline{} };
			RiverData data = CarveRiver(heightmap, branch, mouthLake);
			if (data.Points.size() >= 2) out.Water.AddRiver(std::move(data));
		}

		// the tributaries: each comes down to the level of the river it joins, where it joins it; in dry country a bed with no water
		const float dryAbove = static_cast<float>(TgParam(node, "DryAbove", 0.55));
		const float mainFlow = traced.Values.empty() ? 1.0f : std::max(*std::max_element(traced.Values.begin(), traced.Values.end()), 1.0f);
		for (size_t t = 1; t < course->Paths.Items.size(); ++t)
		{
			const TgPath& trib = course->Paths.Items[t];
			if (trib.Points.size() < 3) continue;
			RiverShape shape;
			shape.Path = trib.Points;
			ShapeRiverCourse(shape.Path, trib.Values, nullptr, shape.Discharge);
			const float flowHere = trib.Values.empty() ? 1.0f : std::max(*std::max_element(trib.Values.begin(), trib.Values.end()), 1.0f);
			shape.Width = river.Width * std::clamp(std::sqrt(flowHere / mainFlow), 0.3f, 0.75f);
			shape.Depth = river.Depth * std::clamp(std::sqrt(flowHere / mainFlow), 0.4f, 0.8f);
			shape.MouthLength = 6.0f;
			Meander(shape.Path, heightmap, shape.Width, meander * 0.7f, seed + static_cast<uint32_t>(t) * 977u);
			shape.WidthVariation = widthVariation;
			shape.VariationSeed = seed + static_cast<uint32_t>(t) * 31u + 5u;
			const RiverSample join = out.Water.NearestRiver(shape.Path.back().x, shape.Path.back().y);
			if (!join.Found) continue;
			// (the river it joins was swung by its meanders after the trace: the tributary runs on to where that river now is)
			if (const RiverData* into = out.Water.RiverOf(join); into && join.Segment + 1 < into->Points.size() && join.Distance > join.HalfWidth * 0.5f)
			{
				const glm::vec3 q = glm::mix(into->Points[join.Segment], into->Points[join.Segment + 1], join.T);
				const glm::vec2 last = shape.Path.back(), to(q.x, q.z);
				const int steps = std::max(1, static_cast<int>(glm::distance(last, to) / 6.0f));
				for (int k = 1; k <= steps; ++k)
				{
					shape.Path.push_back(glm::mix(last, to, static_cast<float>(k) / static_cast<float>(steps)));
					if (!shape.Discharge.empty()) shape.Discharge.push_back(shape.Discharge.back());
				}
			}
			shape.EndLevel = join.Level;
			float dryness = 0.0f;
			if (dry && dry->Field.N > 1)
			{
				for (const glm::vec2& p : trib.Points) dryness += dry->Field.Sample(p.x, p.y);
				dryness /= static_cast<float>(trib.Points.size());
			}
			RiverData data = CarveRiver(heightmap, shape, LakeShape{});
			if (data.Points.size() < 2) continue;
			if (dryness > dryAbove)
			{
				// a wadi: the channel stays, the water does not; its bed is marked for the gravel and sand of a dry stream
				const TgField& fb = bedsOut.Field;
				for (uint32_t j = 0; j < fb.N; ++j)
					for (uint32_t i = 0; i < fb.N; ++i)
					{
						const glm::vec2 p = fb.SamplePosition(i, j);
						const RiverSample r = NearestRiverPoint(data, p.x, p.y);
						if (r.Found && r.Distance < r.HalfWidth * 2.2f)
							bedsOut.Field.At(i, j) = std::max(bedsOut.Field.At(i, j), 1.0f - glm::smoothstep(r.HalfWidth * 1.1f, r.HalfWidth * 2.2f, r.Distance));
					}
				continue;
			}
			out.Water.AddRiver(std::move(data));
		}
		for (uint32_t j = 0; j < f.N; ++j)
			for (uint32_t i = 0; i < f.N; ++i) ground.Field.At(i, j) = heightmap.At(i, j);
		return true;
	}
}
