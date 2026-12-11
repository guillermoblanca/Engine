// The layout of a village (see VillageLayout.h).
#include "GB/Game/VillageLayout.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Gameplay/ShippedContent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		bool Number(const Json& o, const char* key, float& out, float lo, float hi, std::string& error, const std::string& where)
		{
			const auto it = o.find(key);
			if (it == o.end()) return true;
			if (!it->is_number() || it->get<float>() < lo || it->get<float>() > hi) { error = where + "." + key + ": a number out of range"; return false; }
			out = it->get<float>();
			return true;
		}
	}

	const VillageGrammar* VillageLayoutRules::Find(const std::string& id) const
	{
		const auto it = Grammars.find(id);
		return it == Grammars.end() ? nullptr : &it->second;
	}

	std::string LoadVillageLayoutRules(const std::string& json, VillageLayoutRules& live)
	{
		const Json doc = Json::parse(json, nullptr, false);
		if (doc.is_discarded() || !doc.is_object()) return "the content is not a JSON object";
		const auto section = doc.find("layouts");
		if (section == doc.end()) return {};
		if (!section->is_object()) return "layouts: expected an object";
		for (const auto& [key, v] : section->items())
			if (key != "default" && key != "grammars" && key != "note") return "layouts: unknown key '" + key + "'";
		VillageLayoutRules r = live;
		std::string error;
		if (const auto g = section->find("grammars"); g != section->end())
		{
			if (!g->is_object()) return "layouts.grammars: expected an object of id -> grammar";
			for (const auto& [id, o] : g->items())
			{
				const std::string where = "layouts.grammars." + id;
				if (!o.is_object()) return where + ": expected an object";
				for (const auto& [key, v] : o.items())
					if (key != "name" && key != "plazaRadius" && key != "face" && key != "bandWeight" && key != "bandScale" && key != "bands" && key != "note")
						return where + ": unknown key '" + key + "'";
				VillageGrammar d;
				d.Id = id;
				d.Name = o.value("name", id);
				if (!Number(o, "plazaRadius", d.PlazaRadius, 0.0f, 60.0f, error, where) || !Number(o, "bandWeight", d.BandWeight, 0.0f, 10.0f, error, where)
					|| !Number(o, "bandScale", d.BandScale, 1.0f, 200.0f, error, where))
					return error;
				if (const auto f = o.find("face"); f != o.end())
				{
					if (!f->is_string() || (f->get<std::string>() != "plaza" && f->get<std::string>() != "none")) return where + ".face: plaza or none";
					d.Face = f->get<std::string>();
				}
				if (const auto b = o.find("bands"); b != o.end())
				{
					if (!b->is_object()) return where + ".bands: expected an object of zone -> [min, max]";
					for (const auto& [zone, band] : b->items())
					{
						if (!band.is_array() || band.size() != 2 || !band[0].is_number() || !band[1].is_number() || band[0].get<float>() < 0.0f
							|| band[1].get<float>() <= band[0].get<float>() || band[1].get<float>() > 500.0f)
							return where + ".bands." + zone + ": [min, max] in metres, 0 <= min < max <= 500";
						d.Bands[zone] = { band[0].get<float>(), band[1].get<float>() };
					}
				}
				r.Grammars[id] = std::move(d);
			}
		}
		if (const auto d = section->find("default"); d != section->end())
		{
			if (!d->is_string()) return "layouts.default: the id of a grammar";
			r.Default = d->get<std::string>();
		}
		if (!r.Default.empty() && !r.Find(r.Default)) return "layouts.default: no grammar '" + r.Default + "'";
		live = std::move(r);
		return {};
	}

	const VillageLayoutRules& DefaultVillageLayoutRules()
	{
		static const VillageLayoutRules rules = ShippedSection<VillageLayoutRules>([](const std::string& doc, VillageLayoutRules& r) { return LoadVillageLayoutRules(doc, r); });
		return rules;
	}

	std::string LayoutZoneOf(const BuildingDef& def)
	{
		if (!def.Zone.empty()) return def.Zone;
		return def.Shelter > 0 ? "homes" : std::string();
	}

	glm::vec2 LayoutBandOf(const VillageGrammar& g, const BuildingDef& def)
	{
		if (def.Layout.Band.y > 0.0f) return def.Layout.Band;
		const auto it = g.Bands.find(LayoutZoneOf(def));
		return it == g.Bands.end() ? glm::vec2(0.0f) : it->second;
	}

	bool LayoutFaces(const VillageGrammar& g, const BuildingDef& def)
	{
		if (def.Module.Any() && !def.Module.Standalone) return false;
		return (def.Layout.Face.empty() ? g.Face : def.Layout.Face) == "plaza";
	}

	float FaceYaw(const glm::vec2& at, const glm::vec2& centre)
	{
		const glm::vec2 d = centre - at;
		if (glm::dot(d, d) < 1e-6f) return 0.0f;
		// the front of a building turned `yaw` looks along (sin yaw, cos yaw) (SettlementPlanner's Turned of (0, 1))
		float yaw = std::round(glm::degrees(std::atan2(d.x, d.y)) / 15.0f) * 15.0f;
		if (yaw <= -180.0f) yaw += 360.0f;
		return yaw == 0.0f ? 0.0f : yaw;   // (no -0)
	}

	float FacingError(const glm::vec2& at, float yaw, const glm::vec2& centre)
	{
		const glm::vec2 d = centre - at;
		if (glm::dot(d, d) < 1e-6f) return 0.0f;
		const float a = glm::radians(yaw);
		const float c = std::clamp(glm::dot(glm::normalize(d), glm::vec2(std::sin(a), std::cos(a))), -1.0f, 1.0f);
		return glm::degrees(std::acos(c));
	}

	float LayoutScore(const VillageGrammar& g, const BuildingDef& def, const glm::vec2& at, const glm::vec2& centre)
	{
		const glm::vec2 band = LayoutBandOf(g, def);
		if (band.y <= 0.0f) return 0.0f;
		const float d = glm::distance(at, centre);
		const float out = std::max(0.0f, band.x - d) + std::max(0.0f, d - band.y);
		return -g.BandWeight * out / std::max(1.0f, g.BandScale);
	}

	void LayoutPlacement(SitePlacement& where, const BuildingDef& def, const glm::vec2& centre)
	{
		where.Centre = centre;
		where.PlazaRadius = 0.0f;
		where.FaceCentre = false;
		if (const VillageGrammar* grammar = DefaultVillageLayoutRules().Pick())
		{
			where.PlazaRadius = grammar->PlazaRadius;
			where.FaceCentre = LayoutFaces(*grammar, def);
		}
	}

	LayoutStats MeasureLayout(const VillageGrammar& g, const std::vector<LayoutPiece>& pieces, const glm::vec2& centre)
	{
		LayoutStats s;
		s.Grammar = g.Id;
		std::map<std::string, std::vector<float>> distances;
		std::map<std::string, glm::vec2> bearings;
		float error = 0.0f;
		float widest = 0.0f;
		for (const auto& [zone, band] : g.Bands) widest = std::max(widest, band.y);
		for (const LayoutPiece& p : pieces)
		{
			if (!p.Def || (p.Def->Module.Any() && !p.Def->Module.Standalone)) continue;   // (a yard's module stands where its house is)
			const float d = glm::distance(p.Pos, centre);
			if (widest > 0.0f && d > widest) { ++s.Elsewhere; continue; }
			++s.Count;
			const std::string zone = LayoutZoneOf(*p.Def);
			distances[zone].push_back(d);
			if (d > 1e-3f) bearings[zone] += (p.Pos - centre) / d;
			const glm::vec2 band = LayoutBandOf(g, *p.Def);
			if (band.y > 0.0f) { ++s.Banded; if (d >= band.x && d <= band.y) ++s.InBand; }
			if (LayoutFaces(g, *p.Def)) { ++s.Facing; error += FacingError(p.Pos, p.Yaw, centre); }
			if (g.PlazaRadius > 0.0f && !LayoutInPlaza(*p.Def) && d < g.PlazaRadius) ++s.InPlaza;
		}
		for (auto& [zone, list] : distances)
		{
			std::sort(list.begin(), list.end());
			LayoutZoneStats& z = s.Zones[zone];
			z.Count = static_cast<int>(list.size());
			z.MedianDistance = list.size() % 2 ? list[list.size() / 2] : 0.5f * (list[list.size() / 2 - 1] + list[list.size() / 2]);
			z.Spread = 1.0f - glm::length(bearings[zone]) / static_cast<float>(list.size());
		}
		s.FacingError = s.Facing ? error / static_cast<float>(s.Facing) : 0.0f;
		const float inBand = s.Banded ? static_cast<float>(s.InBand) / static_cast<float>(s.Banded) : 1.0f;
		const float facing = 1.0f - s.FacingError / 180.0f;
		const float plaza = s.Count ? 1.0f - static_cast<float>(s.InPlaza) / static_cast<float>(s.Count) : 1.0f;
		s.Legibility = 100.0f * (inBand + facing + plaza) / 3.0f;
		return s;
	}

	std::string LayoutLine(const LayoutStats& s)
	{
		char b[256];
		std::snprintf(b, sizeof b, "layout: %s, %d buildings, %d/%d in band, facing off %.0f deg (%d), %d in the plaza, legibility %.0f", s.Grammar.c_str(), s.Count, s.InBand,
			s.Banded, static_cast<double>(s.FacingError), s.Facing, s.InPlaza, static_cast<double>(s.Legibility));
		std::string out = b;
		if (s.Elsewhere > 0) out += ", " + std::to_string(s.Elsewhere) + " elsewhere";
		for (const auto& [zone, z] : s.Zones)
		{
			std::snprintf(b, sizeof b, "; %s %d at %.0f m spread %.2f", zone.empty() ? "other" : zone.c_str(), z.Count, static_cast<double>(z.MedianDistance), static_cast<double>(z.Spread));
			out += b;
		}
		return out;
	}

	const char* LayoutCsvHeader() { return "clan,building,zone,x,z,distance,bearing,yaw,facing_error,band_min,band_max,in_band,faces,done,elsewhere\n"; }

	std::string LayoutCsv(const std::string& clan, const VillageGrammar& g, const std::vector<LayoutPiece>& pieces, const glm::vec2& centre)
	{
		float widest = 0.0f;
		for (const auto& [zone, band] : g.Bands) widest = std::max(widest, band.y);
		std::string out;
		char b[384];
		for (const LayoutPiece& p : pieces)
		{
			if (!p.Def || (p.Def->Module.Any() && !p.Def->Module.Standalone)) continue;
			const glm::vec2 d = p.Pos - centre;
			const float dist = glm::length(d);
			const float bearing = dist > 1e-3f ? glm::degrees(std::atan2(d.x, d.y)) : 0.0f;
			const glm::vec2 band = LayoutBandOf(g, *p.Def);
			const bool faces = LayoutFaces(g, *p.Def);
			std::snprintf(b, sizeof b, "%s,%s,%s,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%d,%d,%d\n", clan.c_str(), p.Def->Id.c_str(),
				LayoutZoneOf(*p.Def).c_str(), static_cast<double>(p.Pos.x), static_cast<double>(p.Pos.y), static_cast<double>(dist), static_cast<double>(bearing),
				static_cast<double>(p.Yaw), static_cast<double>(faces ? FacingError(p.Pos, p.Yaw, centre) : 0.0f), static_cast<double>(band.x), static_cast<double>(band.y),
				band.y > 0.0f && dist >= band.x && dist <= band.y ? 1 : 0, faces ? 1 : 0, p.Done ? 1 : 0, widest > 0.0f && dist > widest ? 1 : 0);
			out += b;
		}
		return out;
	}
}
