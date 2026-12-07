#include "GB/World/Graph/Nodes/SeaNodes.h"
#include "GB/World/Graph/TerrainGraph.h"
#include "GB/World/Water/WaterField.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>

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

		bool CheckRevision(const TgNode& node, std::string& error)
		{
			const double revision = TgParam(node, "Revision", 1.0);
			if (revision == 1.0) return true;
			error = Who(node) + ": Revision " + std::to_string(revision) + " is unknown (this engine has 1)";
			return false;
		}

		TgField& FieldOut(std::map<std::string, TgValue>& outputs, const char* name, const TgField& like)
		{
			TgValue& v = outputs[name];
			v.Kind = TgPortKind::Field;
			v.Field.Resize(like.N, like.Size, like.Center);
			return v.Field;
		}

		float Param(const TgNode& node, const char* key, double fallback) { return static_cast<float>(TgParam(node, key, fallback)); }
		float Smoothstep(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		// Smooth value noise in 0..1 at a world position, in cells of `cell` metres: a fixed integer hash, the same on every machine.
		float ValueNoise(glm::vec2 p, float cell, uint32_t seed)
		{
			const glm::vec2 q = p / cell;
			const glm::vec2 f = q - glm::floor(q);
			const int32_t x = static_cast<int32_t>(std::floor(q.x)), z = static_cast<int32_t>(std::floor(q.y));
			auto hash = [seed](int32_t i, int32_t j)
			{
				uint32_t n = static_cast<uint32_t>(i) * 1597334673u ^ static_cast<uint32_t>(j) * 3812015801u ^ seed * 2654435761u;
				n = (n ^ (n >> 16)) * 2246822519u;
				n ^= n >> 13;
				return static_cast<float>(n & 0xFFFFFFu) / 16777215.0f;
			};
			const glm::vec2 u = f * f * (3.0f - 2.0f * f);
			const float a = hash(x, z), b = hash(x + 1, z), c = hash(x, z + 1), d = hash(x + 1, z + 1);
			return a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
		}
		// Three octaves, -1..1.
		float Fbm(glm::vec2 p, float cell, uint32_t seed)
		{
			return (ValueNoise(p, cell, seed) * 0.55f + ValueNoise(p, cell * 0.5f, seed + 11u) * 0.3f + ValueNoise(p, cell * 0.25f, seed + 23u) * 0.15f) * 2.0f - 1.0f;
		}
	}

	// ------------------------------------------------------------------ island_shape
	TgNodeSchema IslandShapeNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Water";
		s.Summary = "Makes the land an island: a ragged coast holds it above the sea's level; past it the ground goes down over a shelf to the sea floor at the map's edge.";
		s.Color = kWater;
		s.Inputs = { { "height", TgPortKind::Field, false, "the land (hills): its relief is kept, lifted above the level" } };
		s.Outputs = { { "height", TgPortKind::Field, false, "" } };
		s.Params = {
			{ "Level", 0, -100, 100, false, "metres: the sea's level (the sea node's)" },
			{ "Radius", 0.66, 0.1, 1, false, "the coast's mean distance from the centre, a share of half the map" },
			{ "Coast", 0.22, 0, 0.6, false, "how far the coast wanders in and out (bays and headlands), a share of the radius" },
			{ "Shelf", 0.16, 0.02, 0.6, false, "the width of the slope from the land down to the sea floor, a share of half the map" },
			{ "Rise", 1.2, 0, 20, false, "metres the land's lowest point stands above the level" },
			{ "SeaDepth", 40, 0.5, 200, false, "metres under the level of the sea floor at the map's edge" },
			{ "Apron", 0.1, 0, 0.5, false, "the width of the gentle strip inland of the coast (the beach), a share of half the map: the land is laid down to it" },
			{ "Reef", 0.1, 0, 0.5, false, "the width of the reef flat past the coast, a share of half the map: a bed a wader's depth under the level (seaweed, corals) before the drop" },
			{ "ReefDepth", 0.65, 0.2, 3, false, "metres of water over the reef flat, on average (sand channels go deeper, coral heads shallower)" },
			{ "Revision", 1, 1, 1, true, "behaviour version (1)" },
		};
		return s;
	}

	bool IslandShapeNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		if (!CheckRevision(node, error)) return false;
		const TgValue* height = Input(inputs, 0, TgPortKind::Field);
		if (!height || height->Field.N == 0) { error = Who(node) + ": input 'height' is not connected"; return false; }
		const TgField& h = height->Field;
		const float level = Param(node, "Level", 0.0), radius = Param(node, "Radius", 0.66), coast = Param(node, "Coast", 0.22);
		const float shelf = std::max(Param(node, "Shelf", 0.16), 0.01f), rise = Param(node, "Rise", 1.2), seaDepth = Param(node, "SeaDepth", 40.0);
		const float apron = std::max(Param(node, "Apron", 0.1), 0.0f);
		const float reef = std::max(Param(node, "Reef", 0.1), 0.0f), reefDepth = Param(node, "ReefDepth", 0.65);
		const float half = 0.5f * h.Size;
		const float lowest = *std::min_element(h.Values.begin(), h.Values.end());
		const uint32_t seed = ctx.Seed * 7919u + 101u;

		TgField& out = FieldOut(outputs, "height", h);
		for (uint32_t j = 0; j < h.N; ++j)
			for (uint32_t i = 0; i < h.N; ++i)
			{
				const glm::vec2 p = h.SamplePosition(i, j);
				// distance from the centre as a share of half the map (the square's corners are past 1: deeper still)
				const float d = glm::length(p - h.Center) / half;
				// the coast: bays and headlands of a few hundred metres on a big map, a share of the map on a small one
				const float coastAt = radius * (1.0f + coast * Fbm(p, h.Size * 0.22f, seed));
				const float sea = Smoothstep(coastAt - 0.5f * shelf, coastAt + 0.5f * shelf, d);   // 0 on land, 1 out at sea
				float land = level + rise + (h.At(i, j) - lowest);
				// the beach: inland of the coast the land is laid down to a gentle strip that rises from just over the level to a metre and a
				// half, and meets the hills further in
				if (apron > 0.0f)
				{
					const float inner = coastAt - 0.5f * shelf - apron;
					const float t = Smoothstep(inner, coastAt - 0.25f * shelf, d);   // 0 inland, 1 at the water
					const float strip = level + 0.35f + 1.4f * Smoothstep(0.0f, 1.0f, (coastAt - 0.25f * shelf - d) / std::max(apron + 0.25f * shelf, 1e-3f));
					land = land + (std::min(strip, land) - land) * t;
				}
				// the sea floor: a little under the level at the coast; then the reef flat, a wader's depth with shallower heads and deeper sand
				// channels (a noise of some 20 m); then down to SeaDepth at the map's edge
				const float reefOut = coastAt + 0.5f * shelf + reef;
				const float lumps = reef > 0.0f ? 0.35f * Fbm(p, 22.0f, seed + 17u) : 0.0f;
				const float flat = level - 0.4f - (reefDepth - 0.4f + lumps) * Smoothstep(coastAt, coastAt + 0.5f * shelf, d);
				const float seaFloor = std::min(flat, level - 0.25f) - seaDepth * Smoothstep(reefOut, std::max(1.0f, reefOut + shelf), d);
				out.At(i, j) = land + (seaFloor - land) * sea;
			}
		return true;
	}

	// ------------------------------------------------------------------ sea
	TgNodeSchema SeaNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Water";
		s.Summary = "The sea: floods from the map's edge everything under its level that the edge reaches, and adds it to the water as one more body.";
		s.Color = kWater;
		s.Inputs = { { "height", TgPortKind::Field, false, "the ground (an island_shape's)" },
			{ "water", TgPortKind::Water, true, "water carved before (kept; the sea is added to it)" } };
		s.Outputs = { { "water", TgPortKind::Water, false, "" }, { "sea", TgPortKind::Field, false, "1 in the sea" },
			{ "depth", TgPortKind::Field, false, "metres of water" }, { "beach", TgPortKind::Field, false, "0..1: the sea bed and the sand above the waterline" } };
		s.Params = {
			{ "Level", 0, -100, 100, false, "metres: the sea's surface" },
			{ "BeachReach", 7, 0, 60, false, "metres of sand inland from the waterline" },
			{ "BeachRise", 1.4, 0, 10, false, "metres above the level the sand reaches" },
			{ "Ragged", 0.6, 0, 1, false, "0..1: how much the width of the beach wanders along the coast" },
			{ "Revision", 1, 1, 1, true, "behaviour version (1)" },
		};
		return s;
	}

	bool SeaNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		if (!CheckRevision(node, error)) return false;
		const TgValue* height = Input(inputs, 0, TgPortKind::Field);
		const TgValue* water = Input(inputs, 1, TgPortKind::Water);
		if (!height || height->Field.N == 0) { error = Who(node) + ": input 'height' is not connected"; return false; }
		const TgField& hf = height->Field;
		const std::vector<float>& h = hf.Values;
		const uint32_t n = hf.N;
		const size_t count = h.size();
		const float level = Param(node, "Level", 0.0);
		const float reach = Param(node, "BeachReach", 7.0), riseTop = Param(node, "BeachRise", 1.4);
		const float ragged = std::clamp(Param(node, "Ragged", 0.6), 0.0f, 1.0f);
		const float spacing = hf.Spacing();
		auto index = [n](uint32_t i, uint32_t j) { return static_cast<size_t>(j) * n + i; };

		// the flood from the edge: every sample under the level the border reaches through samples under the level
		std::vector<uint8_t> sea(count, 0);
		std::deque<uint32_t> queue;
		for (uint32_t k = 0; k < n; ++k)
			for (const size_t c : { index(k, 0), index(k, n - 1), index(0, k), index(n - 1, k) })
				if (h[c] < level && !sea[c]) { sea[c] = 1; queue.push_back(static_cast<uint32_t>(c)); }
		while (!queue.empty())
		{
			const uint32_t c = queue.front();
			queue.pop_front();
			const int ci = static_cast<int>(c % n), cj = static_cast<int>(c / n);
			for (int dj = -1; dj <= 1; ++dj)
				for (int di = -1; di <= 1; ++di)
				{
					const int ni = ci + di, nj = cj + dj;
					if ((di == 0 && dj == 0) || ni < 0 || nj < 0 || ni >= static_cast<int>(n) || nj >= static_cast<int>(n)) continue;
					const size_t m = index(static_cast<uint32_t>(ni), static_cast<uint32_t>(nj));
					if (!sea[m] && h[m] < level) { sea[m] = 1; queue.push_back(static_cast<uint32_t>(m)); }
				}
		}

		// the distance from each dry sample to the nearest sea sample: a breadth-first sweep carrying the nearest sea sample along (close to
		// the true distance at the few metres a beach needs)
		std::vector<int32_t> nearest(count, -1);
		for (size_t c = 0; c < count; ++c)
			if (sea[c]) { nearest[c] = static_cast<int32_t>(c); queue.push_back(static_cast<uint32_t>(c)); }
		const float maxReach = reach * (1.0f + ragged) + 2.0f * spacing;
		auto metres = [&](size_t a, size_t b)
		{
			return glm::distance(hf.SamplePosition(static_cast<uint32_t>(a % n), static_cast<uint32_t>(a / n)), hf.SamplePosition(static_cast<uint32_t>(b % n), static_cast<uint32_t>(b / n)));
		};
		while (!queue.empty())
		{
			const uint32_t c = queue.front();
			queue.pop_front();
			const size_t src = static_cast<size_t>(nearest[c]);
			const int ci = static_cast<int>(c % n), cj = static_cast<int>(c / n);
			for (int dj = -1; dj <= 1; ++dj)
				for (int di = -1; di <= 1; ++di)
				{
					const int ni = ci + di, nj = cj + dj;
					if ((di == 0 && dj == 0) || ni < 0 || nj < 0 || ni >= static_cast<int>(n) || nj >= static_cast<int>(n)) continue;
					const size_t m = index(static_cast<uint32_t>(ni), static_cast<uint32_t>(nj));
					if (nearest[m] >= 0 && metres(m, static_cast<size_t>(nearest[m])) <= metres(m, src)) continue;
					if (metres(m, src) > maxReach) continue;
					nearest[m] = static_cast<int32_t>(src);
					queue.push_back(static_cast<uint32_t>(m));
				}
		}

		TgField& seaOut = FieldOut(outputs, "sea", hf);
		TgField& depth = FieldOut(outputs, "depth", hf);
		TgField& beach = FieldOut(outputs, "beach", hf);
		const uint32_t seed = ctx.Seed * 6007u + 13u;
		int i0 = static_cast<int>(n), j0 = static_cast<int>(n), i1 = -1, j1 = -1;
		size_t cells = 0;
		double volume = 0.0;
		float maxDepth = 0.0f;
		for (size_t c = 0; c < count; ++c)
		{
			const uint32_t i = static_cast<uint32_t>(c % n), j = static_cast<uint32_t>(c / n);
			if (sea[c])
			{
				seaOut.Values[c] = 1.0f;
				depth.Values[c] = level - h[c];
				beach.Values[c] = 1.0f;   // the sea bed is sand (what shows through the shallows)
				i0 = std::min(i0, static_cast<int>(i)); i1 = std::max(i1, static_cast<int>(i));
				j0 = std::min(j0, static_cast<int>(j)); j1 = std::max(j1, static_cast<int>(j));
				++cells;
				volume += static_cast<double>(level - h[c]) * spacing * spacing;
				maxDepth = std::max(maxDepth, level - h[c]);
				continue;
			}
			if (nearest[c] < 0) continue;
			// the beach: near the water and low; both limits wander along the coast so the sand comes in tongues and coves, not a band
			const glm::vec2 p = hf.SamplePosition(i, j);
			const float wander = 1.0f + ragged * (0.65f * ValueNoise(p, 18.0f, seed) + 0.35f * ValueNoise(p, 6.0f, seed + 5u) - 0.5f) * 2.4f;
			const float d = metres(c, static_cast<size_t>(nearest[c]));
			const float r = std::max(reach * wander, 0.0f), top = std::max(riseTop * wander, 0.0f);
			const float close = r <= 0.0f ? 0.0f : 1.0f - Smoothstep(0.5f * r, r, d);   // (not `near`: a macro on Windows)
			const float low = top <= 0.0f ? 0.0f : 1.0f - Smoothstep(0.5f * top, top, h[c] - level);
			// (a bar the waves wash, a hand over the level near the sea, is sand whatever the noise says: no lawn islets in the shallows)
			const float awash = d < 3.0f * reach ? 1.0f - Smoothstep(0.25f, 0.45f, h[c] - level) : 0.0f;
			beach.Values[c] = std::max(close * low, awash);
		}

		TgValue& out = outputs["water"];
		out.Kind = TgPortKind::Water;
		if (water) out.Water = water->Water;
		if (cells == 0) return true;   // no sea reaches the edge: the water is the incoming one
		LakeBody body;
		body.Present = true;
		body.Sea = true;
		body.Level = level;
		body.Mask.Origin = hf.SamplePosition(static_cast<uint32_t>(i0), static_cast<uint32_t>(j0));
		body.Mask.Spacing = spacing;
		body.Mask.W = i1 - i0 + 1;
		body.Mask.H = j1 - j0 + 1;
		body.Mask.Cells.assign(static_cast<size_t>(body.Mask.W) * static_cast<size_t>(body.Mask.H), 0);
		body.Center = 0.5f * (hf.SamplePosition(static_cast<uint32_t>(i0), static_cast<uint32_t>(j0)) + hf.SamplePosition(static_cast<uint32_t>(i1), static_cast<uint32_t>(j1)));
		float radius = 0.0f;
		for (size_t c = 0; c < count; ++c)
		{
			if (!sea[c]) continue;
			const int i = static_cast<int>(c % n), j = static_cast<int>(c / n);
			body.Mask.Cells[static_cast<size_t>(j - j0) * static_cast<size_t>(body.Mask.W) + static_cast<size_t>(i - i0)] = 1;
			radius = std::max(radius, glm::distance(body.Center, hf.SamplePosition(static_cast<uint32_t>(i), static_cast<uint32_t>(j))));
		}
		body.Radius = radius + spacing;
		body.Outlet = body.Center;   // (the sea spills nowhere)
		body.Area = static_cast<float>(cells) * spacing * spacing;
		body.Volume = static_cast<float>(volume);
		body.MaxDepth = maxDepth;
		out.Water.AddLake(std::move(body));
		return true;
	}
}
