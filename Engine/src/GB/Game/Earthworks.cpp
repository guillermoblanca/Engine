// Earthworks: the ground the player reshapes and the clan works (see Earthworks.h).
#include "GB/Game/Earthworks.h"
#include "GB/Game/ColonyState.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/GroundFootprint.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkReach.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/WorldResources.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr float kNoWater = -1e8f;
		constexpr int kClearPriority = 2;   // the marks a work asks for: behind the player's own (1)

		void Factor(UtilityOption& o, const char* name, float value) { o.Factors.push_back({ name, value }); }

		float Smooth(float a, float b, float x)
		{
			if (b <= a) return x >= b ? 1.0f : 0.0f;
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		uint32_t Hash(uint32_t a, uint32_t b)
		{
			uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
			h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
			return h;
		}
		float Unit(uint32_t h) { return static_cast<float>(h & 0xFFFFFF) / 16777216.0f; }

		float PolygonArea(const std::vector<glm::vec2>& p)
		{
			float twice = 0.0f;
			for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) twice += p[j].x * p[i].y - p[i].x * p[j].y;
			return std::abs(twice) * 0.5f;
		}

		std::string Num(float v, int decimals = 1)
		{
			char b[32];
			std::snprintf(b, sizeof b, "%.*f", decimals, static_cast<double>(v));
			return b;
		}

		// "works 3|4 7 9" -> the work and the patches (or spots) of a trip
		bool ParseDetail(const std::string& detail, std::string& work, std::vector<int>& items)
		{
			const size_t bar = detail.find('|');
			if (bar == std::string::npos) return false;
			work = detail.substr(0, bar);
			std::istringstream in(detail.substr(bar + 1));
			for (int v; in >> v;) items.push_back(v);
			return true;
		}

		// the grid of a work: samples kCell apart over the perimeter's box (and a sample more on every side)
		void GridOf(const std::vector<glm::vec2>& outline, glm::vec2& origin, int& columns, int& rows)
		{
			glm::vec2 lo = outline[0], hi = outline[0];
			for (const glm::vec2& p : outline) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
			const float c = Earthworks::kCell;
			origin = glm::floor(lo / c) * c - glm::vec2(c);
			columns = static_cast<int>(std::ceil((hi.x - origin.x) / c)) + 2;
			rows = static_cast<int>(std::ceil((hi.y - origin.y) / c)) + 2;
		}

		int PatchColumns(const Earthworks::Zone& z) { return std::max(1, static_cast<int>(std::ceil(static_cast<float>(z.Columns) * Earthworks::kCell / Earthworks::kPatch))); }
		int PatchRows(const Earthworks::Zone& z) { return std::max(1, static_cast<int>(std::ceil(static_cast<float>(z.Rows) * Earthworks::kCell / Earthworks::kPatch))); }
		glm::vec2 PatchCentre(const Earthworks::Zone& z, int p)
		{
			const int pc = PatchColumns(z);
			return z.Origin + (glm::vec2(static_cast<float>(p % pc), static_cast<float>(p / pc)) + 0.5f) * Earthworks::kPatch;
		}
		glm::vec2 SampleAt(const Earthworks::Zone& z, int i, int j) { return z.Origin + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * Earthworks::kCell; }

		// the samples of a patch (indices into Base / Weight) that count (weight > 0)
		template <typename F> void ForSamples(const Earthworks::Zone& z, int patch, F&& f)
		{
			const int pc = PatchColumns(z);
			const int per = static_cast<int>(std::lround(Earthworks::kPatch / Earthworks::kCell));
			const int i0 = (patch % pc) * per, j0 = (patch / pc) * per;
			for (int j = j0; j < std::min(j0 + per, z.Rows); ++j)
				for (int i = i0; i < std::min(i0 + per, z.Columns); ++i)
				{
					const int k = j * z.Columns + i;
					if (z.Weight[static_cast<size_t>(k)] > 0.0f) f(k, SampleAt(z, i, j));
				}
		}
	}

	bool Earthworks::ParseKind(const std::string& name, Kind& out)
	{
		if (name == "level") { out = Kind::Level; return true; }
		if (name == "clear") { out = Kind::Clear; return true; }
		if (name == "forest" || name == "plant") { out = Kind::Forest; return true; }
		return false;
	}

	void Earthworks::Logged(TribeContext& ctx, const std::string& text)
	{
		char t[48];
		std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
		ctx.Journal.Lines().push_back(std::string(t) + text);
	}

	bool Earthworks::Inside(const std::vector<glm::vec2>& poly, glm::vec2 p)
	{
		bool in = false;
		for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
		{
			const glm::vec2 a = poly[j], b = poly[i];
			if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y)) in = !in;
		}
		return in;
	}

	float Earthworks::EdgeDistance(const std::vector<glm::vec2>& poly, glm::vec2 p)
	{
		float best = 1e30f;
		for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
		{
			const glm::vec2 a = poly[j], ab = poly[i] - a;
			const float len2 = glm::dot(ab, ab);
			const float t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
			best = std::min(best, glm::distance(p, a + t * ab));
		}
		return best;
	}

	float Earthworks::Target(const Zone& z, float x, float zz)
	{
		if (z.Columns < 2 || z.Rows < 2) return 0.0f;
		const float fx = (x - z.Origin.x) / kCell, fz = (zz - z.Origin.y) / kCell;
		const int i = std::clamp(static_cast<int>(std::floor(fx)), 0, z.Columns - 2), j = std::clamp(static_cast<int>(std::floor(fz)), 0, z.Rows - 2);
		const float u = std::clamp(fx - static_cast<float>(i), 0.0f, 1.0f), v = std::clamp(fz - static_cast<float>(j), 0.0f, 1.0f);
		auto at = [&](const std::vector<float>& f, int a, int b) { return f[static_cast<size_t>(b * z.Columns + a)]; };
		auto lerp2 = [&](const std::vector<float>& f)
		{
			return (at(f, i, j) * (1.0f - u) + at(f, i + 1, j) * u) * (1.0f - v) + (at(f, i, j + 1) * (1.0f - u) + at(f, i + 1, j + 1) * u) * v;
		};
		const float base = lerp2(z.Base), w = lerp2(z.Weight);
		return base + w * (z.Height - base);
	}

	std::vector<glm::vec2> Earthworks::PatchCentres(const Zone& z)
	{
		std::vector<glm::vec2> out;
		const int n = PatchColumns(z) * PatchRows(z);
		for (int p = 0; p < n; ++p) out.push_back(PatchCentre(z, p));
		return out;
	}

	const std::set<int>* Earthworks::Open(const std::string& name) const
	{
		const auto it = m_Open.find(name);
		return it == m_Open.end() ? nullptr : &it->second;
	}

	// ------------------------------------------------------------------ what stands in a work
	std::vector<std::pair<std::string, glm::vec2>> Earthworks::Standing(const TribeContext& ctx, const std::vector<glm::vec2>& outline, bool scenery)
	{
		std::vector<std::pair<std::string, glm::vec2>> out;
		if (outline.size() < 3) return out;
		glm::vec2 lo = outline[0], hi = outline[0];
		for (const glm::vec2& p : outline) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
		constexpr float kMargin = 0.6f;   // (a trunk on the perimeter is in the way of its edge)
		auto in = [&](glm::vec2 p) { return Inside(outline, p) || EdgeDistance(outline, p) <= kMargin; };
		if (ctx.World.Gameplay && ctx.World.Entities)
			for (const GameplayWorld::Tagged& t : ctx.World.Gameplay->WithTag("Resource.Node"))
			{
				const EntityId id = ctx.World.Entities->FindByName(*t.Name);
				if (id == NullEntity) continue;
				const glm::vec4 p = ctx.World.Entities->WorldMatrix(id)[3];
				if (p.x < lo.x - kMargin || p.x > hi.x + kMargin || p.z < lo.y - kMargin || p.z > hi.y + kMargin) continue;
				if (in({ p.x, p.z })) out.push_back({ *t.Name, { p.x, p.z } });
			}
		if (scenery && ctx.ColonyDo->Scenery())
		{
			std::vector<SceneryProp> found;
			ctx.ColonyDo->Scenery().Around(lo - glm::vec2(kMargin), hi + glm::vec2(kMargin), found);
			for (const SceneryProp& s : found)
				if (in({ s.Position.x, s.Position.z })) out.push_back({ s.Name, { s.Position.x, s.Position.z } });
		}
		std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		return out;
	}

	// ------------------------------------------------------------------ marking
	Earthworks::Reply Earthworks::Check(const TribeContext& ctx, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, float spacing, Survey* survey)
	{
		Survey s;
		if (survey) *survey = s;
		if (outline.size() < 3) return { false, "a work needs 3 points or more" };
		s.Area = PolygonArea(outline);
		if (survey) survey->Area = s.Area;
		if (s.Area < 2.0f) return { false, "the work is too small" };
		if (s.Area > kMostArea) return { false, "the work is too big: " + Num(s.Area, 0) + " m2, at most " + Num(kMostArea, 0) };
		if (ctx.Reach)   // O5 (UNI-2): the clan's people work within its reach (GB/Game/WorkReach.h)
		{
			const WorkReach::Area& reach = ctx.Reach->Now(ctx);
			for (const glm::vec2& p : outline)
				if (const std::string why = WorkReach::Why(reach, p); !why.empty()) return { false, "cannot mark the work there: " + why };
		}
		if (kind == Kind::Level && !ctx.Colony.Ground) return { false, "the ground here cannot be changed (no terrain)" };
		if (kind != Kind::Forest)
		{
			if (const std::string why = ctx.ColonyDo->TechWhyNot("farm", "till"); !why.empty()) return { false, "cannot mark the work: the clan " + why };
		}
		else if (const std::string why = ctx.ColonyDo->TechWhyNot(kForestVerb, ""); !why.empty()) return { false, "cannot plant a wood: the clan " + why };
		if (!ctx.Defs.count(kSapling) && kind == Kind::Forest) return { false, "the data has no sapling (" + std::string(kSapling) + ")" };

		glm::vec2 origin;
		int columns = 0, rows = 0;
		GridOf(outline, origin, columns, rows);
		const std::vector<GroundRect> taken = ctx.ColonyDo->TakenGround();
		const std::function<float(float, float)>& ground = ctx.Do.GroundHeight();
		const std::function<float(float, float)>& water = ctx.Colony.Ground.Water;
		double sum = 0.0;
		int count = 0;
		s.Low = 1e30f;
		s.High = -1e30f;
		// the ground under it first (the mean of a level at "mean" is read even when the height asked for is refused)
		for (int j = 0; j < rows; ++j)
			for (int i = 0; i < columns; ++i)
			{
				const glm::vec2 p = origin + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * kCell;
				if (!Inside(outline, p)) continue;
				const float h = ground ? ground(p.x, p.y) : 0.0f;
				++count;
				sum += h;
				s.Low = std::min(s.Low, h);
				s.High = std::max(s.High, h);
			}
		if (count == 0) return { false, "the work is too small" };
		s.Mean = static_cast<float>(sum / count);
		if (survey) { survey->Low = s.Low; survey->High = s.High; survey->Mean = s.Mean; }
		const float blend = std::clamp(edge, 0.0f, kMostEdge);
		for (int j = 0; j < rows; ++j)
			for (int i = 0; i < columns; ++i)
			{
				const glm::vec2 p = origin + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * kCell;
				if (!Inside(outline, p)) continue;
				const float h = ground ? ground(p.x, p.y) : 0.0f;
				GroundRect cell;
				cell.Centre = p;
				cell.Half = glm::vec2(0.45f * kCell);
				if (const std::string why = GroundFree(cell, taken); !why.empty())
				{
					char at[64];
					std::snprintf(at, sizeof at, " (at %.0f, %.0f)", static_cast<double>(p.x), static_cast<double>(p.y));
					return { false, why + at };
				}
				for (const auto& [name, other] : ctx.Colony.Works.m_Zones)
					if (!other.Done && other.Outline.size() >= 3 && Inside(other.Outline, p)) return { false, "it overlaps " + name + ", not done yet" };
				if (kind == Kind::Level)
				{
					const float w = blend > 0.0f ? Smooth(0.0f, blend, EdgeDistance(outline, p)) : 1.0f;
					const float t = h + w * (height - h);
					s.Cut += std::max(0.0f, h - t) * kCell * kCell;
					s.Fill += std::max(0.0f, t - h) * kCell * kCell;
					if (water && w > 0.5f)
						if (const float level = water(p.x, p.y); level > kNoWater && t < level + kWaterMargin)
						{
							if (survey) { survey->Cut = s.Cut; survey->Fill = s.Fill; }
							return { false, "the ground would be under the water: at least " + Num(level + kWaterMargin, 1) + " m here" };
						}
				}
			}
		s.Clear = kind == Kind::Forest ? 0 : static_cast<int>(Standing(ctx, outline, true).size());
		if (kind == Kind::Forest)
		{
			// the saplings: a shaken grid `spacing` apart, away from what stands there
			const float sp = std::clamp(spacing, kMinSpacing, kMaxSpacing);
			const auto standing = Standing(ctx, outline, true);
			glm::vec2 lo = outline[0], hi = outline[0];
			for (const glm::vec2& p : outline) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
			for (float z = lo.y + 0.5f * sp; z <= hi.y; z += sp)
				for (float x = lo.x + 0.5f * sp; x <= hi.x; x += sp)
				{
					const uint32_t h = Hash(static_cast<uint32_t>(std::lround(x * 7.0f)), static_cast<uint32_t>(std::lround(z * 13.0f)));
					const glm::vec2 p(x + (Unit(h) - 0.5f) * 0.5f * sp, z + (Unit(Hash(h, 1)) - 0.5f) * 0.5f * sp);
					if (!Inside(outline, p) || EdgeDistance(outline, p) < 0.5f) continue;
					bool clear = true;
					for (const auto& [name, at] : standing) clear = clear && glm::distance(at, p) >= 0.7f * sp;
					if (water) if (const float level = water(p.x, p.y); level > kNoWater && ground && ground(p.x, p.y) < level + 0.1f) clear = false;
					if (clear) ++s.Saplings;
				}
			if (survey) *survey = s;
			if (s.Saplings == 0) return { false, "no sapling fits in it: something stands everywhere" };
		}
		if (survey) *survey = s;
		return { true, std::string() };
	}

	Earthworks::Reply Earthworks::Mark(TribeContext& ctx, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, bool grass, float spacing)
	{
		Survey survey;
		if (const Reply r = Check(ctx, kind, outline, height, edge, spacing, &survey); !r.Ok) return r;
		const std::string name = kPrefix + std::to_string(m_Next++);
		Zone& z = m_Zones[name];
		z.What = kind;
		z.Outline = outline;
		z.Height = height;
		z.Edge = std::clamp(edge, 0.0f, kMostEdge);
		z.Grass = kind == Kind::Level && grass;
		z.Spacing = std::clamp(spacing, kMinSpacing, kMaxSpacing);
		z.Since = ctx.Time;
		GridOf(outline, z.Origin, z.Columns, z.Rows);
		z.Base.assign(static_cast<size_t>(z.Columns) * static_cast<size_t>(z.Rows), 0.0f);
		z.Weight.assign(z.Base.size(), 0.0f);
		for (int j = 0; j < z.Rows; ++j)
			for (int i = 0; i < z.Columns; ++i)
			{
				const glm::vec2 p = SampleAt(z, i, j);
				const size_t k = static_cast<size_t>(j * z.Columns + i);
				z.Base[k] = ctx.Do.GroundHeight() ? ctx.Do.GroundHeight()(p.x, p.y) : 0.0f;
				if (!Inside(outline, p)) continue;
				z.Weight[k] = kind == Kind::Level && z.Edge > 0.0f ? Smooth(0.0f, z.Edge, EdgeDistance(outline, p)) : 1.0f;
			}
		if (kind == Kind::Forest)   // the spots, as Check counted them
		{
			const auto standing = Standing(ctx, outline, true);
			const float sp = z.Spacing;
			glm::vec2 lo = outline[0], hi = outline[0];
			for (const glm::vec2& p : outline) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
			const std::function<float(float, float)>& water = ctx.Colony.Ground.Water;
			for (float zz = lo.y + 0.5f * sp; zz <= hi.y; zz += sp)
				for (float x = lo.x + 0.5f * sp; x <= hi.x; x += sp)
				{
					const uint32_t h = Hash(static_cast<uint32_t>(std::lround(x * 7.0f)), static_cast<uint32_t>(std::lround(zz * 13.0f)));
					const glm::vec2 p(x + (Unit(h) - 0.5f) * 0.5f * sp, zz + (Unit(Hash(h, 1)) - 0.5f) * 0.5f * sp);
					if (!Inside(outline, p) || EdgeDistance(outline, p) < 0.5f) continue;
					bool clear = true;
					for (const auto& [n, at] : standing) clear = clear && glm::distance(at, p) >= 0.7f * sp;
					if (water) if (const float level = water(p.x, p.y); level > kNoWater && ctx.Do.GroundHeight() && ctx.Do.GroundHeight()(p.x, p.y) < level + 0.1f) clear = false;
					if (clear) z.Spots.push_back(p);
				}
		}
		Refresh(ctx, name, z);
		std::string what;
		if (kind == Kind::Level)
			what = "level to " + Num(height, 2) + " m (" + Num(survey.Cut, 0) + " m3 to dig, " + Num(survey.Fill, 0) + " m3 to fill" + (survey.Clear ? ", " + std::to_string(survey.Clear) + (survey.Clear == 1 ? " thing to clear first" : " things to clear first") : std::string()) + ")";
		else if (kind == Kind::Clear) what = "clear" + (survey.Clear ? " (" + std::to_string(survey.Clear) + " things to clear, then the grass)" : std::string(" (the grass)"));
		else what = "plant a wood of " + std::to_string(z.Spots.size()) + " saplings";
		Logged(ctx, "the clan is to work " + name + ": " + what);
		std::string reply = name + " marked: " + what + ", " + Num(survey.Area, 0) + " m2";
		if (kind == Kind::Level)
		{
			bool tool = false;
			if (ctx.World.Items)
			{
				tool = ctx.Store.CountTagged(*ctx.World.Items, kToolTag) > 0;
				for (const TribeMember& m : ctx.Members) tool = tool || (!m.Dead && m.Body && m.Body->Bag().CountTagged(*ctx.World.Items, kToolTag) > 0);
			}
			if (!tool) reply += "; nobody has a digging tool yet: the work waits for one";
		}
		return { true, reply };
	}

	std::string Earthworks::Find(const std::string& work) const
	{
		if (m_Zones.count(work)) return work;
		if (m_Zones.count(kPrefix + work)) return kPrefix + work;
		return std::string();
	}

	const Earthworks::Zone* Earthworks::Of(const std::string& name) const
	{
		const auto it = m_Zones.find(name);
		return it == m_Zones.end() ? nullptr : &it->second;
	}

	Earthworks::Reply Earthworks::SetHeight(TribeContext& ctx, const std::string& work, float height)
	{
		const std::string name = Find(work);
		if (name.empty()) return { false, "the clan has no work " + work };
		Zone& z = m_Zones[name];
		if (z.What != Kind::Level) return { false, name + " is no level" };
		if (const std::function<float(float, float)>& water = ctx.Colony.Ground.Water)
			for (int j = 0; j < z.Rows; ++j)
				for (int i = 0; i < z.Columns; ++i)
				{
					const size_t k = static_cast<size_t>(j * z.Columns + i);
					if (z.Weight[k] <= 0.5f) continue;
					const glm::vec2 p = SampleAt(z, i, j);
					const float t = z.Base[k] + z.Weight[k] * (height - z.Base[k]);
					if (const float level = water(p.x, p.y); level > kNoWater && t < level + kWaterMargin)
						return { false, "the ground would be under the water: at least " + Num(level + kWaterMargin, 1) + " m here" };
				}
		z.Height = height;
		z.Done = false;
		Refresh(ctx, name, z);
		Logged(ctx, name + " is to be levelled to " + Num(height, 2) + " m now");
		return { true, name + ": level to " + Num(height, 2) + " m" };
	}

	Earthworks::Reply Earthworks::Remove(TribeContext& ctx, const std::string& work)
	{
		const std::string name = Find(work);
		if (name.empty()) return { false, "the clan has no work " + work };
		std::vector<std::string> lift;
		for (const auto& [node, mark] : ctx.Colony.Designations.Marks()) if (mark.Field == name) lift.push_back(node);
		for (const std::string& node : lift) ctx.Colony.Designations.Undesignate(ctx, node);
		m_Zones.erase(name);
		m_Open.erase(name);
		m_Blocked.erase(name);
		Logged(ctx, name + " is given up: the ground stays as it is");
		return { true, name + " removed (the ground stays as it is)" };
	}

	// ------------------------------------------------------------------ the work left
	void Earthworks::Refresh(TribeContext& ctx, const std::string& name, Zone& z)
	{
		std::set<int>& open = m_Open[name];
		std::set<int>& blocked = m_Blocked[name];
		open.clear();
		blocked.clear();
		if (z.Done) return;
		const int patches = PatchColumns(z) * PatchRows(z);
		if (z.What == Kind::Forest)
		{
			const auto standing = Standing(ctx, z.Outline, true);
			for (int k = 0; k < static_cast<int>(z.Spots.size()); ++k)
			{
				if (z.Planted.count(k)) continue;
				bool free = true;   // (something came to stand there since it was marked: the spot is given up)
				for (const auto& [n, at] : standing) free = free && glm::distance(at, z.Spots[static_cast<size_t>(k)]) >= 1.2f;
				if (!free) { z.Planted.insert(k); continue; }
				open.insert(k);
			}
		}
		else
		{
			// what stands in it is marked to clear; a spent node goes for good; the patches under what is still there wait
			for (const auto& [node, at] : Standing(ctx, z.Outline, true))
			{
				std::string id = node;
				const AbilitySystemComponent* a = ctx.World.Gameplay ? ctx.World.Gameplay->Find(node) : nullptr;
				PropKind pk;
				int index = 0;
				if (!a && ParseSceneryName(node, pk, index))
				{
					// the prop itself (its species names the node it becomes), then that node, made now if it is not yet
					std::vector<SceneryProp> found;
					ctx.ColonyDo->Scenery().Around(at - glm::vec2(0.1f), at + glm::vec2(0.1f), found);
					const SceneryProp* prop = nullptr;
					for (const SceneryProp& p : found) if (p.Name == node) prop = &p;
					const ResourceNodeDef* def = prop ? FarmZones::SceneryDef(ctx, *prop) : nullptr;
					if (!def) continue;   // (scenery the data has no node for: left standing)
					id = FarmZones::SceneryNode(*def, index);
					a = ctx.World.Gameplay ? ctx.World.Gameplay->Find(id) : nullptr;
					if (!a) a = FarmZones::Convert(ctx, *prop, id, name);
				}
				if (!a) continue;
				if (ResourceSystem::Amount(*a) <= 0)
				{
					bool busy = false;
					for (const TribeMember& m : ctx.Members) busy = busy || (!m.Dead && m.Detail == id && (m.Job == "gather" || m.Job == "designate"));
					if (!busy) { FarmZones::ClearAway(ctx, id, name); continue; }
				}
				else ctx.Colony.Designations.Clear(ctx, id, kClearPriority, name);
				for (int p = 0; p < patches; ++p)
				{
					const glm::vec2 c = PatchCentre(z, p);
					if (std::abs(at.x - c.x) <= 0.5f * kPatch + 0.6f && std::abs(at.y - c.y) <= 0.5f * kPatch + 0.6f) blocked.insert(p);
				}
			}
			for (int p = 0; p < patches; ++p)
			{
				if (blocked.count(p)) continue;
				bool counts = false, work = false;
				ForSamples(z, p, [&](int k, glm::vec2 at)
				{
					counts = true;
					if (z.What == Kind::Level && ctx.Do.GroundHeight())
					{
						const float t = z.Base[static_cast<size_t>(k)] + z.Weight[static_cast<size_t>(k)] * (z.Height - z.Base[static_cast<size_t>(k)]);
						work = work || std::abs(ctx.Do.GroundHeight()(at.x, at.y) - t) > kTolerance;
					}
				});
				if (!counts) continue;
				if (z.What == Kind::Clear ? !z.Worked.count(p) : work) open.insert(p);
			}
		}
		if (open.empty() && blocked.empty())
		{
			z.Done = true;
			Logged(ctx, "finishes " + name + (z.What == Kind::Level ? " (" + Num(z.Moved, 0) + " m3 of ground moved)" : std::string()));
		}
	}

	float Earthworks::Progress(const TribeContext& ctx, const std::string& name) const
	{
		const Zone* z = Of(name);
		if (!z) return 0.0f;
		if (z->Done) return 1.0f;
		if (z->What == Kind::Forest) return z->Spots.empty() ? 1.0f : static_cast<float>(z->Planted.size()) / static_cast<float>(z->Spots.size());
		if (z->What == Kind::Clear)
		{
			int all = 0;
			const int patches = PatchColumns(*z) * PatchRows(*z);
			for (int p = 0; p < patches; ++p) { bool counts = false; ForSamples(*z, p, [&](int, glm::vec2) { counts = true; }); all += counts ? 1 : 0; }
			return all ? std::min(1.0f, static_cast<float>(z->Worked.size()) / static_cast<float>(all)) : 1.0f;
		}
		double total = 0.0, left = 0.0;
		for (int j = 0; j < z->Rows; ++j)
			for (int i = 0; i < z->Columns; ++i)
			{
				const size_t k = static_cast<size_t>(j * z->Columns + i);
				if (z->Weight[k] <= 0.0f) continue;
				const float t = z->Base[k] + z->Weight[k] * (z->Height - z->Base[k]);
				total += std::abs(t - z->Base[k]);
				if (ctx.Do.GroundHeight()) { const glm::vec2 p = SampleAt(*z, i, j); const float gap = std::abs(ctx.Do.GroundHeight()(p.x, p.y) - t); left += gap > kTolerance ? gap : 0.0f; }
			}
		return total <= 1e-6 ? 1.0f : static_cast<float>(std::clamp(1.0 - left / total, 0.0, 1.0));
	}

	void Earthworks::Post(TribeContext& ctx)
	{
		if (m_Zones.empty() || ctx.Time - m_LastPost < static_cast<double>(kPostSeconds)) return;
		m_LastPost = ctx.Time;
		for (auto& [name, z] : m_Zones) if (!z.Done) Refresh(ctx, name, z);
	}

	// ------------------------------------------------------------------ the people
	bool Earthworks::HasTool(const TribeContext& ctx, const TribeMember& m) const
	{
		if (!ctx.World.Items || !m.Body) return false;
		return m.Body->Bag().CountTagged(*ctx.World.Items, kToolTag) > 0 || ctx.Store.CountTagged(*ctx.World.Items, kToolTag) > 0;
	}

	int Earthworks::Workers(const TribeContext& ctx, const std::string& name) const
	{
		int n = 0;
		for (const TribeMember& m : ctx.Members) n += !m.Dead && m.Job == "earthwork" && m.Detail.rfind(name + "|", 0) == 0 ? 1 : 0;
		return n;
	}

	std::vector<int> Earthworks::Claimed(const TribeContext& ctx, const std::string& name, const TribeMember* except) const
	{
		std::vector<int> out;
		for (const TribeMember& m : ctx.Members)
		{
			if (&m == except || m.Dead || m.Job != "earthwork") continue;
			std::string work;
			std::vector<int> items;
			if (ParseDetail(m.Detail, work, items) && work == name) out.insert(out.end(), items.begin(), items.end());
		}
		return out;
	}

	void Earthworks::Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& opts) const
	{
		if (m_Zones.empty() || m.Player || m.Dead || !m.Body || ctx.People.IsChild(ctx.Config.Society, m.Name)) return;
		const glm::vec2 pos = ctx.Do.Where(m);
		const UtilityOption* best = nullptr;
		UtilityOption o;
		for (const auto& [name, z] : m_Zones)
		{
			if (z.Done) continue;
			const auto open = m_Open.find(name);
			if (open == m_Open.end() || open->second.empty()) continue;
			if (z.What == Kind::Level && (!HasTool(ctx, m) || !ctx.ColonyDo->TechWhyNot("farm", "till").empty() || !ctx.Colony.Ground)) continue;
			if (z.What == Kind::Clear && !ctx.ColonyDo->TechWhyNot("farm", "till").empty()) continue;
			if (z.What == Kind::Forest && (!ctx.ColonyDo->TechWhyNot(kForestVerb, "").empty() || Planting(ctx, &m).empty())) continue;   // (T419: arboriculture, and seed or saplings)
			const bool mine = m.Job == "earthwork" && m.Detail.rfind(name + "|", 0) == 0;
			if (!mine && Workers(ctx, name) >= kMostWorkers) continue;
			const std::vector<int> taken = Claimed(ctx, name, &m);
			float nearest = 1e30f;
			glm::vec2 at(0.0f);
			for (const int p : open->second)
			{
				if (std::find(taken.begin(), taken.end(), p) != taken.end()) continue;
				const glm::vec2 c = z.What == Kind::Forest ? z.Spots[static_cast<size_t>(p)] : PatchCentre(z, p);
				const float d = glm::distance(pos, c);
				if (d < nearest) { nearest = d; at = c; }
			}
			if (nearest >= 1e29f) continue;
			const float role = 0.75f + 0.25f * std::clamp(ctx.Do.MemberWeight(m, "build"), 0.0f, 1.0f);   // (anyone digs; the builders first)
			const float reach = Falloff(nearest, 120.0f);
			const float day = ctx.Do.AgendaFactor(m.Role, "gather", ctx.Do.Hour(), ctx.Do.CurrentSeason());
			UtilityOption c;
			c.Kind = "earthwork";
			c.Target = name;
			c.Where = at;
			c.Score = kScore * role * reach * day;
			Factor(c, "the player's work", kScore);
			Factor(c, "role", role);
			Factor(c, "distance", reach);
			if (day != 1.0f) Factor(c, "agenda", day);
			c.Note = name + ": " + (z.What == Kind::Level ? "levels the ground" : z.What == Kind::Clear ? "clears the ground" : "plants saplings") + ", " + std::to_string(open->second.size())
				+ (z.What == Kind::Forest ? " left" : " patches left");
			if (!best || c.Score > o.Score) { o = c; best = &o; }
		}
		if (best) opts.push_back(o);
	}

	bool Earthworks::Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o)
	{
		const auto zit = m_Zones.find(o.Target);
		const auto open = m_Open.find(o.Target);
		if (zit == m_Zones.end() || open == m_Open.end() || zit->second.Done || !m.Body) return false;
		const Zone& z = zit->second;
		const std::vector<int> taken = Claimed(ctx, o.Target, &m);
		// the nearest free patches (or spots), each from the last
		std::vector<int> trip;
		glm::vec2 from = ctx.Do.Where(m);
		std::vector<glm::vec2> where;
		while (static_cast<int>(trip.size()) < kSpotsPerTrip)
		{
			int pick = -1;
			float nearest = 1e30f;
			glm::vec2 at(0.0f);
			for (const int p : open->second)
			{
				if (std::find(taken.begin(), taken.end(), p) != taken.end() || std::find(trip.begin(), trip.end(), p) != trip.end()) continue;
				glm::vec2 c = z.What == Kind::Forest ? z.Spots[static_cast<size_t>(p)] : PatchCentre(z, p);
				if (z.What != Kind::Forest && !m.Body->CanStandAt(c))   // (a patch in the water or on a step: worked from a sample of it one can stand on)
				{
					bool found = false;
					float near2 = 1e30f;
					ForSamples(z, p, [&](int, glm::vec2 s) { if (m.Body->CanStandAt(s) && glm::distance(s, c) < near2) { near2 = glm::distance(s, c); at = s; found = true; } });
					if (!found) continue;
					c = at;
				}
				const float d = glm::distance(from, c);
				if (d < nearest) { nearest = d; pick = p; at = c; }
			}
			if (pick < 0) break;
			trip.push_back(pick);
			where.push_back(at);
			from = at;
		}
		if (trip.empty()) return false;
		if (z.What == Kind::Level && ctx.World.Items && m.Body->Bag().CountTagged(*ctx.World.Items, kToolTag) == 0)
		{
			// it takes a digging tool from the store (and keeps it, as a farmer its hoe)
			const ItemDef* tool = ctx.Store.BestTool(*ctx.World.Items, kToolTag);
			if (!tool || ctx.Store.Transfer(*ctx.World.Items, m.Body->Bag(), tool->Id, 1) != 1) return false;
			ctx.Do.Say(m, "takes the " + tool->Id + " from the store");
		}
		const float seconds = z.What == Kind::Level ? kWorkSeconds : z.What == Kind::Clear ? kCutSeconds : kPlantSeconds;
		std::string orders, detail = o.Target + "|";
		char step[96];
		for (size_t i = 0; i < trip.size(); ++i)
		{
			std::snprintf(step, sizeof step, "%sgoto %.2f %.2f | wait %.1f", i ? " | " : "", static_cast<double>(where[i].x), static_cast<double>(where[i].y), static_cast<double>(seconds));
			orders += step;
			detail += (i ? " " : "") + std::to_string(trip[i]);
		}
		if (!ctx.Do.Order(m, orders)) return false;
		const bool again = m.Job == "earthwork";
		m.Job = "earthwork";
		m.Detail = detail;
		if (!again)
			ctx.Do.Say(m, std::string("goes to ") + (z.What == Kind::Level ? "dig and fill the ground of " : z.What == Kind::Clear ? "clear the ground of " : "plant saplings in ") + o.Target);
		return true;
	}

	bool Earthworks::Finish(TribeContext& ctx, TribeMember& m, const std::string& job)
	{
		if (job != "earthwork") return false;
		std::string name;
		std::vector<int> trip;
		if (!ParseDetail(m.Detail, name, trip) || !m.Body) return true;
		const auto zit = m_Zones.find(name);
		if (zit == m_Zones.end() || zit->second.Done) return true;   // (removed, or done by others while it was on its way)
		Zone& z = zit->second;
		// how far it got: all of the trip, or (it failed on the way) up to the spot it stands by
		const glm::vec2 pos = ctx.Do.Where(m);
		size_t done = trip.size();
		if (ctx.Do.HasFailed(m))
		{
			done = 0;
			for (size_t i = 0; i < trip.size(); ++i)
			{
				const glm::vec2 c = z.What == Kind::Forest ? z.Spots[static_cast<size_t>(trip[i])] : PatchCentre(z, trip[i]);
				if (glm::distance(pos, c) <= 0.5f * kPatch + 1.0f) done = i + 1;
			}
		}
		int worked = 0;
		for (size_t i = 0; i < done; ++i)
		{
			const int p = trip[i];
			if (z.What == Kind::Forest)
			{
				if (z.Planted.count(p) || !ctx.World.Entities || !ctx.World.Gameplay) continue;
				// T419: a sapling planted is a young tree at once, a tree seed a seedling (nodes.json growsInto: it grows into a young tree, then a tree)
				const std::string item = Planting(ctx, &m);
				if (item.empty()) break;   // (nothing left to plant: the work waits, Report says why)
				const char* node = item == kSaplingItem ? kSapling : kSeedling;
				const auto def = ctx.Defs.find(node);
				if (def == ctx.Defs.end()) continue;
				const glm::vec2 at = z.Spots[static_cast<size_t>(p)];
				ResourceSpot spot;
				spot.Node = node;
				spot.Position = glm::vec3(at.x, ctx.Do.GroundHeight() ? ctx.Do.GroundHeight()(at.x, at.y) : 0.0f, at.y);
				const uint32_t h = Hash(static_cast<uint32_t>(m_PlantedCount + 1), 977u);
				spot.Yaw = 360.0f * Unit(h);
				spot.Scale = 0.4f + 0.2f * Unit(Hash(h, 2));
				// the tree of the world that draws it: the one of the nearest tree that stands round it (the wood keeps the kind of the land)
				float nearest = 1e30f;
				if (ctx.ColonyDo->Scenery())
				{
					std::vector<SceneryProp> found;
					ctx.ColonyDo->Scenery().Around(at - glm::vec2(40.0f), at + glm::vec2(40.0f), found);
					for (const SceneryProp& s : found)
						if (s.Kind == PropKind::Tree && glm::distance(glm::vec2(s.Position.x, s.Position.z), at) < nearest) { nearest = glm::distance(glm::vec2(s.Position.x, s.Position.z), at); spot.Variant = s.Variant; }
				}
				if (spot.Variant < 0)
					for (const auto& [id, e] : ctx.World.Entities->All())
						if (e.Prop && e.Prop->Kind == PropKind::Tree) { spot.Variant = e.Prop->Variant; break; }
				EntityId made = NullEntity;
				for (int tries = 0; tries < 64 && made == NullEntity; ++tries) made = BuildNodeAt(*ctx.World.Entities, spot, def->second, ++m_PlantedCount, "planted ");
				Entity* e = ctx.World.Entities->Find(made);
				if (!e || !e->Gameplay) continue;
				// what it took: from the planter's bag first, then from the store
				if (m.Body->Bag().Remove(item, 1) == 0) ctx.Store.Remove(item, 1);
				// it grows (T419): the timer of its growsInto and the tree of the world that will draw it
				if (!def->second.GrowsInto.empty()) ResourceSystem::Plant(*e, spot.Variant);
				AbilitySystemComponent* a = ctx.World.Gameplay->Create(e->Name);
				a->FromComponent(*e->Gameplay);
				z.Planted.insert(p);
				++worked;
				continue;
			}
			z.Worked.insert(p);
			++worked;
			if (z.What == Kind::Clear || !ctx.Colony.Ground) continue;
			// the ground of the patch's disc moves toward the target, at most the rate, fading at its rim
			glm::vec2 c = PatchCentre(z, p);
			if (glm::distance(pos, c) > 0.5f * kPatch + 1.0f && i + 1 == done) c = pos;   // (worked from where it stood)
			const float rate = ctx.World.Items && m.Body->Bag().CountTagged(*ctx.World.Items, kToolTag) > 0 ? kRate : kHandRate;
			const Zone& zone = z;
			z.Moved += ctx.Colony.Ground.Shape(c - glm::vec2(kReach), c + glm::vec2(kReach), [&zone, c, rate](float x, float zz, float h)
			{
				const float r = glm::distance(glm::vec2(x, zz), c);
				const float f = 1.0f - Smooth(0.75f * kReach, kReach, r);
				if (f <= 0.0f) return h;
				const float fx = (x - zone.Origin.x) / kCell, fz = (zz - zone.Origin.y) / kCell;
				if (fx < 0.0f || fz < 0.0f || fx > static_cast<float>(zone.Columns - 1) || fz > static_cast<float>(zone.Rows - 1)) return h;
				const float t = Target(zone, x, zz);
				return h + std::clamp(t - h, -rate * f, rate * f);
			});
		}
		if (worked > 0)
		{
			ctx.Do.Practise(m, "build", "build", static_cast<float>(worked));   // (earthworks train building)
			if (z.What == Kind::Forest) ctx.Do.Say(m, "plants " + std::to_string(worked) + (worked == 1 ? " sapling in " : " saplings in ") + name);
			m_LastPost = -1e9;   // (the next Post looks at the work again at once)
			Refresh(ctx, name, z);
		}
		return true;
	}

	// ------------------------------------------------------------------ T419: what a wood is planted with
	std::string Earthworks::Planting(const TribeContext& ctx, const TribeMember* m)
	{
		for (const char* item : { kSaplingItem, kSeed })
		{
			if (m && m->Body && m->Body->Bag().Count(item) > 0) return item;
			if (ctx.Store.Count(item) > 0) return item;
		}
		return {};
	}

	std::string Earthworks::Waits(const TribeContext& ctx, const std::string& name) const
	{
		const Zone* z = Of(name);
		if (!z || z->Done || z->What != Kind::Forest || z->Planted.size() >= z->Spots.size()) return {};
		if (const std::string why = ctx.ColonyDo->TechWhyNot(kForestVerb, ""); !why.empty()) return "the clan " + why;
		if (!Planting(ctx, nullptr).empty()) return {};
		for (const TribeMember& m : ctx.Members) if (!m.Dead && !Planting(ctx, &m).empty()) return {};
		return "no tree seed nor sapling in the store";
	}

	// ------------------------------------------------------------------ texts
	std::string Earthworks::Report(const TribeContext& ctx, const std::string& name) const
	{
		const Zone* z = Of(name);
		if (!z) return "no work " + name;
		std::string s = name + ": ";
		if (z->What == Kind::Level) s += "level to " + Num(z->Height, 2) + " m, edge " + Num(z->Edge, 1) + " m" + (z->Grass ? ", grass back" : "");
		else if (z->What == Kind::Clear) s += "clear";
		else s += "forest, " + std::to_string(z->Planted.size()) + " of " + std::to_string(z->Spots.size()) + " saplings";
		s += ", " + Num(PolygonArea(z->Outline), 0) + " m2";
		if (z->Done) s += ", done";
		else
		{
			s += ", " + std::to_string(static_cast<int>(std::lround(100.0f * Progress(ctx, name)))) + " % done";
			const auto open = m_Open.find(name);
			const auto blocked = m_Blocked.find(name);
			if (open != m_Open.end()) s += ", " + std::to_string(open->second.size()) + (z->What == Kind::Forest ? " to plant" : " patches left");
			if (blocked != m_Blocked.end() && !blocked->second.empty()) s += " (" + std::to_string(blocked->second.size()) + " wait for something to be cleared)";
			if (const std::string why = Waits(ctx, name); !why.empty()) s += ", waits: " + why;
			const int n = Workers(ctx, name);
			if (n > 0) s += ", " + std::to_string(n) + " at work";
		}
		if (z->What == Kind::Level) s += ", " + Num(z->Moved, 1) + " m3 moved";
		return s;
	}

	std::string Earthworks::List(const TribeContext& ctx) const
	{
		if (m_Zones.empty()) return "the clan has no works";
		std::string s;
		for (const auto& [name, z] : m_Zones) s += (s.empty() ? "" : "\n") + Report(ctx, name);
		return s;
	}

	// ------------------------------------------------------------------ saving
	std::string Earthworks::ToJson() const
	{
		Json zones = Json::object();
		for (const auto& [name, z] : m_Zones)
		{
			Json o = { { "kind", KindName(z.What) }, { "height", z.Height }, { "edge", z.Edge }, { "grass", z.Grass }, { "spacing", z.Spacing }, { "origin", Json::array({ z.Origin.x, z.Origin.y }) },
				{ "columns", z.Columns }, { "rows", z.Rows }, { "moved", z.Moved }, { "done", z.Done }, { "since", z.Since } };
			Json outline = Json::array();
			for (const glm::vec2& p : z.Outline) outline.push_back(Json::array({ p.x, p.y }));
			o["outline"] = outline;
			o["base"] = z.Base;
			o["weight"] = z.Weight;
			o["worked"] = z.Worked;
			Json spots = Json::array();
			for (const glm::vec2& p : z.Spots) spots.push_back(Json::array({ p.x, p.y }));
			o["spots"] = spots;
			o["planted"] = z.Planted;
			zones[name] = o;
		}
		return Json{ { "zones", zones }, { "next", m_Next }, { "planted", m_PlantedCount } }.dump();
	}

	bool Earthworks::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return false;
		std::map<std::string, Zone> zones;
		try
		{
			if (const auto zs = j.find("zones"); zs != j.end())
			{
				if (!zs->is_object()) return false;
				for (const auto& [name, o] : zs->items())
				{
					Zone z;
					if (!ParseKind(o.at("kind").get<std::string>(), z.What)) return false;
					z.Height = o.at("height").get<float>();
					z.Edge = o.at("edge").get<float>();
					z.Grass = o.at("grass").get<bool>();
					z.Spacing = o.at("spacing").get<float>();
					z.Origin = { o.at("origin").at(0).get<float>(), o.at("origin").at(1).get<float>() };
					z.Columns = o.at("columns").get<int>();
					z.Rows = o.at("rows").get<int>();
					z.Moved = o.at("moved").get<float>();
					z.Done = o.at("done").get<bool>();
					z.Since = o.at("since").get<double>();
					for (const Json& p : o.at("outline")) z.Outline.push_back({ p.at(0).get<float>(), p.at(1).get<float>() });
					z.Base = o.at("base").get<std::vector<float>>();
					z.Weight = o.at("weight").get<std::vector<float>>();
					z.Worked = o.at("worked").get<std::set<int>>();
					for (const Json& p : o.at("spots")) z.Spots.push_back({ p.at(0).get<float>(), p.at(1).get<float>() });
					z.Planted = o.at("planted").get<std::set<int>>();
					const size_t n = static_cast<size_t>(std::max(0, z.Columns)) * static_cast<size_t>(std::max(0, z.Rows));
					if (z.Outline.size() < 3 || z.Base.size() != n || z.Weight.size() != n) return false;
					zones[name] = std::move(z);
				}
			}
			const int next = j.value("next", 1), planted = j.value("planted", 0);
			m_Zones = std::move(zones);
			m_Next = next;
			m_PlantedCount = planted;
		}
		catch (const Json::exception&)
		{
			return false;
		}
		m_Open.clear();
		m_Blocked.clear();
		m_LastPost = -1e9;
		return true;
	}

	// ---- the player's calls on the tribe (its context)
	Earthworks::Reply Earthworks::Mark(Tribe& tribe, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, bool grass, float spacing) { TribeContext ctx = tribe.Context(); return Mark(ctx, kind, outline, height, edge, grass, spacing); }
	Earthworks::Reply Earthworks::Check(const Tribe& tribe, Kind kind, const std::vector<glm::vec2>& outline, float height, float edge, float spacing, Survey* survey) { return Check(tribe.Context(), kind, outline, height, edge, spacing, survey); }
	Earthworks::Reply Earthworks::SetHeight(Tribe& tribe, const std::string& work, float height) { TribeContext ctx = tribe.Context(); return SetHeight(ctx, work, height); }
	Earthworks::Reply Earthworks::Remove(Tribe& tribe, const std::string& work) { TribeContext ctx = tribe.Context(); return Remove(ctx, work); }
	std::string Earthworks::List(const Tribe& tribe) const { return List(tribe.Context()); }
	std::string Earthworks::Report(const Tribe& tribe, const std::string& name) const { return Report(tribe.Context(), name); }
	float Earthworks::Progress(const Tribe& tribe, const std::string& name) const { return Progress(tribe.Context(), name); }
}
