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
	namespace
	{
		// 0..1 from the seed and a salt: the island's own draw of its shape and relief
		float Draw(uint32_t seed, uint32_t salt)
		{
			uint32_t n = seed * 747796405u + salt * 2891336453u + 1442695041u;
			n = ((n >> ((n >> 28u) + 4u)) ^ n) * 277803737u;
			n = (n >> 22u) ^ n;
			return static_cast<float>(n & 0xFFFFFFu) / 16777215.0f;
		}
		float Mix(float a, float b, float t) { return a + (b - a) * t; }
		// distance from p to the segment a-b
		float Segment(glm::vec2 p, glm::vec2 a, glm::vec2 b)
		{
			const glm::vec2 ab = b - a;
			const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
			return glm::length(p - (a + ab * t));
		}

		// The island a seed draws (IslandShapeNode): where it lies, how long and which way, and the high ground on it.
		struct IslandPlan
		{
			glm::vec2 Centre{ 0.0f };
			float Angle = 0.0f, Aspect = 1.0f, Radius = 0.66f;
			int Relief = 0;               // 0 rolling, 1 volcano, 2 ridge, 3 twin peaks
			float Peak = 0.0f;            // metres the high ground rises over the hills
			glm::vec2 A{ 0.0f }, B{ 0.0f };   // the peak (A) or the ridge's ends / the two peaks (A, B), in metres
			float Reach = 1.0f;           // metres from the peak (or the ridge) the high ground goes out to
			float Scale = 1.0f;           // the shelf, the beach and the reef of a small island of an archipelago are narrower
			uint32_t Seed = 0;
		};

		// An island centred at `centre` of `radius` (a share of half the map): its length, the way it lies and its high ground, drawn from `seed`.
		IslandPlan PlanIsland(uint32_t seed, glm::vec2 centre, float radius, float half, float elongation, float coast, int relief, float peakMax)
		{
			IslandPlan plan;
			plan.Seed = seed;
			plan.Centre = centre;
			plan.Radius = radius;
			// (no longer than keeps its bays, shelf and reef inside the map: the coast at most 0.8 of half the map out along the axis)
			plan.Aspect = std::min(Mix(1.0f, std::max(elongation, 1.0f), Draw(seed, 2)), std::max(1.0f, 0.8f / (radius * (1.0f + 0.5f * coast))));
			plan.Angle = 6.2831853f * Draw(seed, 3);
			plan.Relief = relief >= 0 && relief <= 3 ? relief : std::min(3, static_cast<int>(Draw(seed, 6) * 4.0f));
			plan.Peak = peakMax * Mix(0.55f, 1.0f, Draw(seed, 7)) * (plan.Relief == 0 ? 0.2f : 1.0f);
			const glm::vec2 along(std::cos(plan.Angle), std::sin(plan.Angle)), across(-along.y, along.x);
			const float inland = radius * half;            // metres from the centre to the coast, across the island
			// the high ground stands off the middle, on the long axis, a little to one side
			const float off = Mix(-0.3f, 0.3f, Draw(seed, 8)) * inland * plan.Aspect, side = Mix(-0.15f, 0.15f, Draw(seed, 9)) * inland;
			const glm::vec2 c = centre + along * off + across * side;
			switch (plan.Relief)
			{
			case 2:   // a ridge along the island's length
				plan.A = c - along * (0.55f * inland * plan.Aspect);
				plan.B = c + along * (0.55f * inland * plan.Aspect);
				plan.Reach = 0.45f * inland;
				break;
			case 3:   // twin peaks, apart along it
				plan.A = c - along * (0.35f * inland * plan.Aspect);
				plan.B = c + along * (0.35f * inland * plan.Aspect) + across * (0.15f * inland);
				plan.Reach = 0.42f * inland;
				break;
			default:   // a volcano, or the hump of rolling hills
				plan.A = plan.B = c;
				plan.Reach = (plan.Relief == 1 ? 0.62f : 0.9f) * inland;   // (the mountains leave a coastal plain to farm round them)
				break;
			}
			// no higher than its reach allows: flanks a climb (some 30 degrees on average), not a wall, on a small map or a small island too
			plan.Peak = std::min(plan.Peak, 0.65f * plan.Reach);
			return plan;
		}
	}

	TgNodeSchema IslandShapeNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Water";
		s.Summary = "Makes the land an island the seed shapes: round or long, its bays, and its high ground (rolling hills, a volcano, a ridge or twin peaks); "
			"the hills fade down to the beach (cliffs on a few headlands only); past the coast a reef flat of varying width, with passes, then the drop to the sea floor.";
		s.Color = kWater;
		s.Inputs = { { "height", TgPortKind::Field, false, "the land (hills): its relief is kept, lifted above the level" } };
		s.Outputs = { { "height", TgPortKind::Field, false, "" } };
		s.Params = {
			{ "Level", 0, -100, 100, false, "metres: the sea's level (the sea node's)" },
			{ "Radius", 0.66, 0.1, 1, false, "the coast's mean distance from the centre, a share of half the map (the seed takes it down by up to a sixth)" },
			{ "Coast", 0.22, 0, 0.6, false, "how far the coast wanders in and out (bays and headlands), a share of the radius" },
			{ "Elongation", 1.5, 1, 3, false, "the longest the island gets: its length over its width at most (the seed picks between round and this, and the way it lies)" },
			{ "Shelf", 0.16, 0.02, 0.6, false, "the width of the slope from the land down to the sea floor, a share of half the map" },
			{ "Rise", 1.2, 0, 20, false, "metres the land's lowest point stands above the level" },
			{ "SeaDepth", 40, 0.5, 200, false, "metres under the level of the sea floor at the map's edge" },
			{ "Apron", 0.1, 0, 0.5, false, "the width of the beach and of the gentle rise behind it, a share of half the map: the hills fade down over it" },
			{ "Cliffs", 0.2, 0, 1, false, "the share of the coast where the hills come down steep to the beach (headlands)" },
			{ "CliffHeight", 0, 0, 60, false, "metres: 0, the headlands' cliffs come down to a beach; more, they are sheer sea cliffs straight into the water, the land behind them "
				"lifted into a plateau this much over the hills (no beach under them)" },
			{ "Relief", -1, -1, 3, false, "the high ground: -1 the seed picks, 0 rolling hills only, 1 a volcano (a crater on top), 2 a ridge, 3 twin peaks" },
			{ "Peak", 55, 0, 150, false, "metres the high ground rises over the hills, at most (the seed takes 55-100% of it; rolling hills a fifth)" },
			{ "Reef", 0.1, 0, 0.5, false, "the mean width of the reef flat past the coast, a share of half the map: a bed a wader's depth under the level (seaweed, corals) before the drop" },
			{ "ReefDepth", 0.65, 0.2, 3, false, "metres of water over the reef flat, on average (sand channels go deeper, coral heads shallower)" },
			{ "Passes", 0.25, 0, 1, false, "how much of the reef is cut by passes: deeper channels from the beach out to the drop" },
			{ "Islands", 1, 1, 8, true, "1 one island; more, an archipelago: a main island (its high ground as Relief says) and smaller ones round it, the channels between "
				"them some a wade over the reef, some deep water" },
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
		const float level = Param(node, "Level", 0.0), coast = Param(node, "Coast", 0.22);
		const float shelf = std::max(Param(node, "Shelf", 0.16), 0.01f), rise = Param(node, "Rise", 1.2), seaDepth = Param(node, "SeaDepth", 40.0);
		const float apron = std::max(Param(node, "Apron", 0.1), 0.0f), cliffs = std::clamp(Param(node, "Cliffs", 0.2), 0.0f, 1.0f);
		const float cliffHeight = std::max(Param(node, "CliffHeight", 0.0), 0.0f);
		const float reef = std::max(Param(node, "Reef", 0.1), 0.0f), reefDepth = Param(node, "ReefDepth", 0.65);
		const float passes = std::clamp(Param(node, "Passes", 0.25), 0.0f, 1.0f);
		const float half = 0.5f * h.Size;
		const float lowest = *std::min_element(h.Values.begin(), h.Values.end());
		const uint32_t seed = ctx.Seed * 7919u + 101u;

		// the island the seed draws, or the islands of an archipelago
		const float radius = Param(node, "Radius", 0.66), elongation = Param(node, "Elongation", 1.5);
		const float peakMax = std::max(Param(node, "Peak", 55.0), 0.0f);
		const int relief = static_cast<int>(std::lround(Param(node, "Relief", -1.0)));
		const int islands = std::clamp(static_cast<int>(std::lround(Param(node, "Islands", 1.0))), 1, 8);
		std::vector<IslandPlan> plans;
		if (islands == 1)
		{
			const float a = 6.2831853f * Draw(seed, 4), r = 0.06f * Draw(seed, 5) * half;
			plans.push_back(PlanIsland(seed, h.Center + glm::vec2(std::cos(a), std::sin(a)) * r, radius * (1.0f - 0.16f * Draw(seed, 1)), half, elongation, coast, relief, peakMax));
		}
		else
		{
			// the main island off the middle, then the others where they fit: inside the map with their shelf, apart from the ones placed by a
			// channel the seed draws (narrow ones the reefs close into a wade, wide ones deep water)
			const float main = radius * Mix(0.46f, 0.58f, Draw(seed, 1));
			{
				const float a = 6.2831853f * Draw(seed, 4), r = Mix(0.1f, 0.3f, Draw(seed, 5)) * half;
				IslandPlan first = PlanIsland(seed, h.Center + glm::vec2(std::cos(a), std::sin(a)) * r, main, half, std::min(elongation, 1.35f), coast, relief,
					peakMax * std::min(1.0f, main / 0.5f));   // (a smaller island, a lower peak: not a spike)
				first.Scale = 0.75f;
				plans.push_back(first);
			}
			for (uint32_t k = 1, tries = 0; static_cast<int>(plans.size()) < islands && tries < 400; ++tries)
			{
				const uint32_t is = seed + 1009u * (tries + 1u);
				const float r = main * Mix(0.28f, 0.6f, Draw(is, 10));
				const glm::vec2 at = h.Center + glm::vec2(Mix(-1.0f, 1.0f, Draw(is, 11)), Mix(-1.0f, 1.0f, Draw(is, 12))) * half;
				const float scale = std::clamp(r / 0.45f, 0.35f, 0.75f);
				if (glm::length(at - h.Center) / half + 1.15f * r + 0.5f * shelf * scale > 0.97f) continue;   // its shelf inside the map
				const float channel = Mix(0.02f, 0.16f, Draw(is, 13));
				bool clear = true;
				for (const IslandPlan& o : plans)
					clear = clear && glm::length(at - o.Centre) / half > 1.12f * (r + o.Radius * o.Aspect) + channel;
				if (!clear) continue;
				IslandPlan next = PlanIsland(is, at, r, half, elongation, coast, Draw(is, 14) < 0.5f ? 0 : -1, peakMax * std::min(1.0f, r / main) * 0.8f);
				next.Scale = scale;
				plans.push_back(next);
				++k;
			}
		}

		// one island's height at p (land, beach, reef and sea floor); the map is the highest of them
		auto islandAt = [&](const IslandPlan& plan, glm::vec2 p, float hills) -> float
		{
			const uint32_t ps = plan.Seed;
			const float sh = shelf * plan.Scale, ap = apron * plan.Scale, rf = reef * plan.Scale;
			const glm::vec2 along(std::cos(plan.Angle), std::sin(plan.Angle)), across(-along.y, along.x);
			// distance from the centre as a share of half the map, the island stretched along its axis (the square's corners are past 1: deeper still)
			const glm::vec2 q = p - plan.Centre;
			const glm::vec2 local(glm::dot(q, along) / plan.Aspect, glm::dot(q, across));
			const float d = glm::length(local) / half;
			// the coast: big bays and headlands (a share of the island), and coves on them
			const float size = std::max(plan.Radius, 0.2f) * h.Size;
			const float wander = 0.75f * Fbm(p, size * 0.33f, ps) + 0.35f * Fbm(p, size * 0.1f, ps + 5u);
			const float coastAt = plan.Radius * (1.0f + coast * wander);
			const float sea = Smoothstep(coastAt - 0.5f * sh, coastAt + 0.5f * sh, d);   // 0 on land, 1 out at sea
			// inland of the waterline, as a share of half the map
			const float in = (coastAt - 0.25f * sh) - d;
			// the high ground: a cone (with a crater on a volcano), a ridge or two peaks; its flanks gullied by a noise of the angle
			float high = 0.0f;
			if (plan.Peak > 0.0f)
			{
				// warped, so the peaks are not round nor the ridge straight; the crest rounded (no crease along a ridge or on a summit)
				const glm::vec2 w = p + 0.22f * plan.Reach * glm::vec2(Fbm(p, 0.7f * plan.Reach, ps + 61u), Fbm(p, 0.7f * plan.Reach, ps + 67u));
				const float r = std::min(glm::length(w - plan.A), glm::length(w - plan.B));
				const float raw = plan.Relief == 2 ? Segment(w, plan.A, plan.B) : r;
				const float round = 0.12f * plan.Reach;
				const float dist = std::sqrt(raw * raw + round * round) - round;
				const float s = std::clamp(dist / plan.Reach, 0.0f, 1.0f);
				float cone = plan.Relief == 0 ? Smoothstep(1.0f, 0.0f, s) : std::pow(1.0f - s, plan.Relief == 1 ? 1.6f : 1.35f);
				if (plan.Relief == 1) cone -= 0.22f * Smoothstep(0.12f, 0.0f, s);   // the crater
				const float gullies = 1.0f + 0.12f * Fbm(p, 0.4f * plan.Reach, ps + 31u) * Smoothstep(0.0f, 0.4f, s);   // (wide: narrow ones are cliffs everywhere)
				const float ridge = plan.Relief == 2 ? 1.0f + 0.25f * Fbm(p, 0.8f * plan.Reach, ps + 37u) : 1.0f;
				high = plan.Peak * std::max(cone, 0.0f) * gullies * ridge;
			}
			float land = level + rise + hills * std::min(1.0f, plan.Radius * half / 90.0f) + high;   // (the hills as tall as the island is wide: a small one is gentler)
			// the beach and the rise behind it: the hills (and the high ground) fade down to a gentle strip just over the level; on the headlands
			// the seed picks, they come down steeply (cliffs) over a fraction of it
			if (ap > 0.0f)
			{
				// (how much of a cliff, 0..1, blended along the coast: a switch would leave a step where it turns on)
				const float cliff = cliffs > 0.0f ? Smoothstep(1.0f - 0.5f * cliffs, 1.0f - 0.5f * cliffs + 0.08f, ValueNoise(p, h.Size * 0.12f, ps + 43u)) : 0.0f;
				const float sheer = cliffHeight > 0.0f ? cliff : 0.0f;   // a sea cliff: no beach, the plateau's edge straight into the water
				const float fade = Mix(Mix(2.2f, 0.6f, cliff) * ap, 0.03f, sheer);
				const float strip = Mix(level + 0.35f + 1.4f * Smoothstep(0.0f, ap, in), level - 1.5f, sheer);
				land += sheer * cliffHeight * Smoothstep(0.0f, 1.5f * ap, in) * (0.75f + 0.5f * ValueNoise(p, h.Size * 0.05f, ps + 47u));
				const float t = Smoothstep(0.0f, fade, in - Mix(Mix(0.3f, 0.15f, cliff) * ap, 0.0f, sheer));   // 0 on the beach (or the cliff's foot), 1 inland
				land = std::max(strip, strip + (land - strip) * t);
			}
			// the sea floor: a little under the level at the coast; then the reef flat (its width wandering along the coast, cut by passes), a
			// wader's depth with shallower heads and deeper sand channels; then down to SeaDepth (out to the map's edge)
			const float width = rf * Mix(0.45f, 1.55f, ValueNoise(p, h.Size * 0.15f, ps + 53u));
			const float pass = passes > 0.0f ? Smoothstep(1.0f - 0.18f * passes, 1.0f - 0.06f * passes, ValueNoise(p, h.Size * 0.05f, ps + 59u)) : 0.0f;
			const float reefOut = coastAt + 0.5f * sh + width * (1.0f - pass);
			const float lumps = rf > 0.0f ? 0.35f * Fbm(p, 22.0f, ps + 17u) : 0.0f;
			const float flat = level - 0.4f - (reefDepth - 0.4f + lumps + 2.0f * pass) * Smoothstep(coastAt, coastAt + 0.5f * sh, d);
			const float drop = plans.size() > 1 ? reefOut + 2.0f * shelf : std::max(1.0f, reefOut + shelf);   // (an archipelago's deep water is between its islands too)
			const float seaFloor = std::min(flat, level - 0.25f) - seaDepth * Smoothstep(reefOut, drop, d);
			return land + (seaFloor - land) * sea;
		};

		TgField& out = FieldOut(outputs, "height", h);
		for (uint32_t j = 0; j < h.N; ++j)
			for (uint32_t i = 0; i < h.N; ++i)
			{
				const glm::vec2 p = h.SamplePosition(i, j);
				const float hills = h.At(i, j) - lowest;
				float best = -1e30f;
				for (const IslandPlan& plan : plans) best = std::max(best, islandAt(plan, p, hills));
				out.At(i, j) = best;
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
