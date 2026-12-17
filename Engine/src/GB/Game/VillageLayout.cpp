// The layout of a village (see VillageLayout.h).
#include "GB/Game/VillageLayout.h"
#include "GB/Game/SettlementPlanner.h"
#include "GB/Game/Society.h"
#include "GB/Gameplay/ShippedContent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>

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
			if (key != "default" && key != "grammars" && key != "note" && key != "bias" && key != "hysteresis" && key != "reassess" && key != "fieldSouth" && key != "fieldWater" && key != "growth") return "layouts: unknown key '" + key + "'";
		VillageLayoutRules r = live;
		std::string error;
		if (!Number(*section, "bias", r.Bias, 0.0f, 0.9f, error, "layouts") || !Number(*section, "hysteresis", r.Hysteresis, 0.0f, 5.0f, error, "layouts")
			|| !Number(*section, "fieldSouth", r.FieldSouth, 0.0f, 1.0f, error, "layouts") || !Number(*section, "fieldWater", r.FieldWater, 0.0f, 1.0f, error, "layouts")) return error;
		if (const auto g = section->find("growth"); g != section->end())
		{
			if (!g->is_object()) return "layouts.growth: expected { from, perPerson, most, zones }";
			for (const auto& [key, v] : g->items()) if (key != "from" && key != "perPerson" && key != "most" && key != "zones" && key != "quarters" && key != "note") return "layouts.growth: unknown key '" + key + "'";
			if (const auto q = g->find("quarters"); q != g->end())
			{
				if (!q->is_object()) return "layouts.growth.quarters: expected { from, size, gap, radius }";
				for (const auto& [key, v] : q->items()) if (key != "from" && key != "size" && key != "gap" && key != "radius" && key != "note") return "layouts.growth.quarters: unknown key '" + key + "'";
				float qf = static_cast<float>(r.QuarterFrom), qs = static_cast<float>(r.QuarterSize);
				if (!Number(*q, "from", qf, 0.0f, 1000.0f, error, "layouts.growth.quarters") || !Number(*q, "size", qs, 1.0f, 100.0f, error, "layouts.growth.quarters")
					|| !Number(*q, "gap", r.QuarterGap, 0.0f, 200.0f, error, "layouts.growth.quarters") || !Number(*q, "radius", r.QuarterRadius, 2.0f, 100.0f, error, "layouts.growth.quarters")) return error;
				r.QuarterFrom = static_cast<int>(qf);
				r.QuarterSize = static_cast<int>(qs);
			}
			float from = static_cast<float>(r.GrowFrom);
			if (!Number(*g, "from", from, 0.0f, 10000.0f, error, "layouts.growth") || !Number(*g, "perPerson", r.GrowPerPerson, 0.0f, 100.0f, error, "layouts.growth")
				|| !Number(*g, "most", r.GrowMost, 0.0f, 1000.0f, error, "layouts.growth")) return error;
			r.GrowFrom = static_cast<int>(from);
			if (const auto z = g->find("zones"); z != g->end())
			{
				if (!z->is_array()) return "layouts.growth.zones: an array of zones";
				r.GrowZones.clear();
				for (const Json& n : *z) { if (!n.is_string()) return "layouts.growth.zones: an array of zones"; r.GrowZones.push_back(n.get<std::string>()); }
			}
		}
		if (const auto m = section->find("reassess"); m != section->end())
		{
			if (!m->is_array()) return "layouts.reassess: an array of people counts, rising";
			r.Reassess.clear();
			for (const Json& n : *m)
			{
				if (!n.is_number_integer() || n.get<int>() < 1 || (!r.Reassess.empty() && n.get<int>() <= r.Reassess.back())) return "layouts.reassess: an array of people counts, rising";
				r.Reassess.push_back(n.get<int>());
			}
		}
		if (const auto g = section->find("grammars"); g != section->end())
		{
			if (!g->is_object()) return "layouts.grammars: expected an object of id -> grammar";
			for (const auto& [id, o] : g->items())
			{
				const std::string where = "layouts.grammars." + id;
				if (!o.is_object()) return where + ": expected an object";
				for (const auto& [key, v] : o.items())
					if (key != "name" && key != "plazaRadius" && key != "face" && key != "bandWeight" && key != "bandScale" && key != "bands" && key != "note"
						&& key != "shape" && key != "axis" && key != "axisLength" && key != "anchorRadius" && key != "homeBand" && key != "score"
						&& key != "requires" && key != "follow" && key != "streetOffset" && key != "block" && key != "setback" && key != "jitter" && key != "skew"
						&& key != "civicLots" && key != "lotSize")
						return where + ": unknown key '" + key + "'";
				VillageGrammar d;
				d.Id = id;
				d.Name = o.value("name", id);
				if (!Number(o, "plazaRadius", d.PlazaRadius, 0.0f, 60.0f, error, where) || !Number(o, "bandWeight", d.BandWeight, 0.0f, 10.0f, error, where)
					|| !Number(o, "bandScale", d.BandScale, 1.0f, 200.0f, error, where))
					return error;
				float lots = 0.0f;
				if (!Number(o, "civicLots", lots, 0.0f, 4.0f, error, where) || !Number(o, "lotSize", d.LotSize, 3.0f, 30.0f, error, where)) return error;
				if (lots != std::floor(lots)) return where + ".civicLots: a whole number 0..4";
				d.CivicLots = static_cast<int>(lots);
				if (!Number(o, "axisLength", d.AxisLength, 4.0f, 1000.0f, error, where) || !Number(o, "anchorRadius", d.AnchorRadius, 4.0f, 200.0f, error, where)) return error;
				if (!Number(o, "streetOffset", d.StreetOffset, 0.0f, 100.0f, error, where) || !Number(o, "block", d.Block, 6.0f, 200.0f, error, where)
					|| !Number(o, "jitter", d.Jitter, 0.0f, 5.0f, error, where) || !Number(o, "skew", d.Skew, 0.0f, 1.0f, error, where))
					return error;
				if (const auto f = o.find("follow"); f != o.end())
				{
					if (!f->is_string() || (f->get<std::string>() != "straight" && f->get<std::string>() != "shore")) return where + ".follow: straight or shore";
					d.Follow = f->get<std::string>();
				}
				if (const auto b = o.find("setback"); b != o.end())
				{
					if (!b->is_array() || b->size() != 2 || !(*b)[0].is_number() || !(*b)[1].is_number() || (*b)[0].get<float>() < 0.0f || (*b)[1].get<float>() <= (*b)[0].get<float>())
						return where + ".setback: [min, max] in metres, 0 <= min < max";
					d.Setback = { (*b)[0].get<float>(), (*b)[1].get<float>() };
				}
				if (const auto rq = o.find("requires"); rq != o.end())
				{
					if (!rq->is_object()) return where + ".requires: { \"techs\": [ ids ], \"buildings\": [ ids ] }";
					for (const auto& [key, v] : rq->items())
					{
						if (key != "techs" && key != "buildings") return where + ".requires: unknown key '" + key + "'";
						if (!v.is_array()) return where + ".requires." + key + ": an array of ids";
						for (const Json& need : v)
						{
							if (!need.is_string()) return where + ".requires." + key + ": an array of ids";
							(key == "techs" ? d.RequireTechs : d.RequireBuildings).push_back(need.get<std::string>());
						}
					}
				}
				if (const auto f = o.find("shape"); f != o.end())
				{
					if (!f->is_string() || (f->get<std::string>() != "ring" && f->get<std::string>() != "line" && f->get<std::string>() != "clusters" && f->get<std::string>() != "grid"))
						return where + ".shape: ring, line, clusters or grid";
					d.Shape = f->get<std::string>();
				}
				if (const auto f = o.find("axis"); f != o.end())
				{
					if (!f->is_string() || (f->get<std::string>() != "water" && f->get<std::string>() != "neighbour")) return where + ".axis: water or neighbour";
					d.Axis = f->get<std::string>();
				}
				if (const auto b = o.find("homeBand"); b != o.end())
				{
					if (!b->is_array() || b->size() != 2 || !(*b)[0].is_number() || !(*b)[1].is_number() || (*b)[0].get<float>() < 0.0f || (*b)[1].get<float>() <= (*b)[0].get<float>())
						return where + ".homeBand: [min, max] in metres, 0 <= min < max";
					d.HomeBand = { (*b)[0].get<float>(), (*b)[1].get<float>() };
				}
				if (const auto sc = o.find("score"); sc != o.end())
				{
					if (!sc->is_object()) return where + ".score: an object of factor -> weight";
					static const std::pair<const char*, float GrammarWeights::*> kWeights[] = { { "base", &GrammarWeights::Base }, { "water", &GrammarWeights::Water },
						{ "slope", &GrammarWeights::Slope }, { "threat", &GrammarWeights::Threat }, { "fertile", &GrammarWeights::Fertile },
						{ "lineages", &GrammarWeights::Lineages }, { "neighbour", &GrammarWeights::Neighbour }, { "trade", &GrammarWeights::Trade },
						{ "rise", &GrammarWeights::Rise }, { "open", &GrammarWeights::Open } };
					for (const auto& [key, v] : sc->items())
					{
						bool known = false;
						for (const auto& [name, member] : kWeights)
							if (key == name)
							{
								if (!v.is_number() || v.get<float>() < -5.0f || v.get<float>() > 5.0f) return where + ".score." + key + ": a weight in -5..5";
								d.Score.*member = v.get<float>();
								known = true;
							}
						if (!known) return where + ".score: unknown factor '" + key + "'";
					}
				}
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
		if (it == g.Bands.end()) return glm::vec2(0.0f);
		glm::vec2 band = it->second;
		// phase 3: what smells or burns stands past the houses' band (on the village's edge, not out of it): from the houses' outer edge,
		// at least kRepelBand metres deep
		if (const auto homes = g.Bands.find("homes"); def.Layout.Repel > 0.0f && homes != g.Bands.end() && LayoutZoneOf(def) != "homes")
		{
			band.x = std::max(band.x, homes->second.y);
			band.y = std::max(band.y, band.x + kRepelBand);
		}
		return band;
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

	// ---- phase 2

	float LineagesFactor(int lineages) { return std::clamp((static_cast<float>(lineages) - 1.0f) / 4.0f, 0.0f, 1.0f); }

	float GrammarFit(const VillageGrammar& g, const VillageSiteFacts& f)
	{
		const GrammarWeights& w = g.Score;
		return w.Base + w.Water * f.Water + w.Slope * f.Slope + w.Threat * f.Threat + w.Fertile * f.Fertile + w.Lineages * LineagesFactor(f.Lineages)
			+ w.Neighbour * f.Neighbour + w.Trade * f.Trade + w.Rise * f.Rise + w.Open * f.Open;
	}

	float VillageTradeFactor(int trades) { return std::clamp(static_cast<float>(trades) / static_cast<float>(kTradesFull), 0.0f, 1.0f); }

	bool VillageFactsMoved(const VillageLayoutRules& rules, const VillageSiteFacts& then, const VillageSiteFacts& now)
	{
		if (std::fabs(now.Neighbour - then.Neighbour) >= kFactsMoved || std::fabs(now.Trade - then.Trade) >= kFactsMoved
			|| std::fabs(LineagesFactor(now.Lineages) - LineagesFactor(then.Lineages)) >= kFactsMoved || std::fabs(now.Water - then.Water) >= 2.0f * kFactsMoved)
			return true;
		for (const auto& [id, g] : rules.Grammars)
			if (GrammarAllowed(g, then) != GrammarAllowed(g, now)) return true;
		return false;
	}

	float GrammarBias(const std::string& seedKey, const std::string& grammar, float bias)
	{
		uint32_t h = 2166136261u;   // FNV-1a: the same on every platform
		for (const char c : seedKey + "|" + grammar) { h ^= static_cast<uint8_t>(c); h *= 16777619u; }
		h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12;
		const float u = static_cast<float>(h % 10007u) / 10006.0f;   // 0..1
		return 1.0f + bias * (2.0f * u - 1.0f);
	}

	bool GrammarAllowed(const VillageGrammar& g, const VillageSiteFacts& f)
	{
		for (const std::string& t : g.RequireTechs)
			if (std::find(f.Techs.begin(), f.Techs.end(), t) == f.Techs.end()) return false;
		if (g.RequireBuildings.empty()) return true;
		for (const std::string& b : g.RequireBuildings)
			if (std::find(f.Standing.begin(), f.Standing.end(), b) != f.Standing.end()) return true;
		return false;
	}

	std::string ChooseGrammar(const VillageLayoutRules& rules, const VillageSiteFacts& f, const std::string& seedKey, const std::string& current,
		std::map<std::string, float>* scores)
	{
		std::string best;
		float top = -1e30f;
		for (const auto& [id, g] : rules.Grammars)
		{
			if (!GrammarAllowed(g, f)) continue;   // (not weighed: the clan lacks what it needs)
			const float v = GrammarFit(g, f) * GrammarBias(seedKey, id, rules.Bias);
			if (scores) (*scores)[id] = v;
			const float held = id == current ? v + rules.Hysteresis : v;
			if (held > top) { top = held; best = id; }
		}
		return best;
	}

	VillageSiteFacts ProbeVillageSite(const glm::vec2& centre, const std::function<float(float, float)>& height, const std::function<float(const glm::vec2&)>& waterDepth,
		const std::function<float(float, float)>& fertility, bool farms, const std::vector<glm::vec2>& neighbours, int killedInFights, int lineages)
	{
		VillageSiteFacts f;
		constexpr int kAngles = 24;
		auto dir = [](int k) { const float a = static_cast<float>(k) * 6.2831853f / static_cast<float>(kAngles); return glm::vec2(std::sin(a), std::cos(a)); };
		if (waterDepth)
			for (float r = 5.0f; r <= 60.0f && f.Water <= 0.0f; r += 5.0f)
			{
				glm::vec2 sum(0.0f);
				int wet = 0;
				for (int k = 0; k < kAngles; ++k)
					if (waterDepth(centre + dir(k) * r) > 0.2f) { sum += dir(k); ++wet; }
				if (wet > 0)
				{
					f.Water = std::clamp(1.0f - (r - 15.0f) / 45.0f, 0.0f, 1.0f);
					f.WaterDir = glm::length(sum) > 1e-3f ? glm::normalize(sum) : glm::vec2(0.0f);
					if (f.Water <= 0.0f) break;
				}
			}
		if (height)
		{
			float lo = 1e30f, hi = -1e30f;
			for (const float r : { 10.0f, 20.0f })
				for (int k = 0; k < kAngles; ++k)
				{
					const glm::vec2 p = centre + dir(k) * r;
					if (waterDepth && waterDepth(p) > 0.2f) continue;
					const float y = height(p.x, p.y);
					lo = std::min(lo, y);
					hi = std::max(hi, y);
				}
			if (hi >= lo) f.Slope = std::clamp((hi - lo) / 40.0f / 0.3f, 0.0f, 1.0f);   // the drop across 40 m; a grade of 0.3 is 1
			float round = 0.0f;   // step 3: the centre over the dry ground 40-70 m round it
			int n = 0;
			for (const float r : { 40.0f, 55.0f, 70.0f })
				for (int k = 0; k < kAngles; ++k)
				{
					const glm::vec2 p = centre + dir(k) * r;
					if (waterDepth && waterDepth(p) > 0.2f) continue;
					round += height(p.x, p.y);
					++n;
				}
			if (n > 0) f.Rise = std::clamp((height(centre.x, centre.y) - round / static_cast<float>(n)) / kRiseFull, 0.0f, 1.0f);
		}
		if (waterDepth)   // step 3: open water, a lake's or the sea's, where the water runs on from its first shore
		{
			int open = 0;
			for (int k = 0; k < kAngles; ++k)
			{
				float first = -1.0f, run = 0.0f;
				for (float r = 5.0f; r <= 150.0f + kOpenRun; r += 5.0f)
				{
					const bool wet = waterDepth(centre + dir(k) * r) > 0.2f;
					if (first < 0.0f) { if (wet && r <= 150.0f) first = r; else if (r > 150.0f) break; continue; }
					if (!wet) break;
					run = r - first + 5.0f;
					if (run >= kOpenRun) break;
				}
				if (run >= kOpenRun) ++open;
			}
			f.Open = std::clamp(static_cast<float>(open) / static_cast<float>(kOpenRays), 0.0f, 1.0f);
		}
		if (fertility && farms)
		{
			float sum = 0.0f;
			for (int k = 0; k < kAngles; ++k) { const glm::vec2 p = centre + dir(k) * 30.0f; sum += std::clamp(fertility(p.x, p.y), 0.0f, 1.0f); }
			f.Fertile = sum / static_cast<float>(kAngles);
		}
		f.Threat = std::clamp(static_cast<float>(killedInFights) / 2.0f, 0.0f, 1.0f);
		f.Lineages = lineages;
		float nearest = 1e30f;
		for (const glm::vec2& n : neighbours)
			if (const float d = glm::distance(n, centre); d < nearest && d > 1e-3f) { nearest = d; f.NeighbourDir = (n - centre) / d; }
		if (nearest < 1e29f) f.Neighbour = std::clamp(1.0f - (nearest - 100.0f) / 500.0f, 0.0f, 1.0f);
		return f;
	}

	std::string LineageOf(const Society& people, const std::string& member)
	{
		std::string at = member;
		for (int guard = 0; guard < 64; ++guard)
		{
			const Person* p = people.Find(at);
			if (!p) break;
			if (!p->Mother.empty() && people.Find(p->Mother)) at = p->Mother;
			else if (!p->Father.empty() && people.Find(p->Father)) at = p->Father;
			else break;
		}
		return at;
	}

	std::vector<std::string> DenseLineages(const Society& people, const std::vector<std::string>& living, int dense)
	{
		std::map<std::string, int> count;
		for (const std::string& m : living) ++count[LineageOf(people, m)];
		std::vector<std::string> out;
		for (const auto& [lineage, n] : count) if (n >= dense) out.push_back(lineage);
		return out;
	}

	std::string HouseholdLineage(const Society& people, const std::vector<std::string>& members, const LayoutFrame& frame)
	{
		for (const std::string& m : members)
			if (const std::string l = LineageOf(people, m); frame.Anchors.count(l)) return l;
		return {};
	}

	const glm::vec2* LayoutAnchor(const LayoutFrame& f, const BuildingDef& def, const std::string& lineage)
	{
		if (!f.Grammar || f.Grammar->Shape != "clusters" || lineage.empty() || LayoutZoneOf(def) != "homes") return nullptr;
		const auto it = f.Anchors.find(lineage);
		return it == f.Anchors.end() ? nullptr : &it->second;
	}

	float MarchToWater(const std::function<float(const glm::vec2&)>& depth, const glm::vec2& at, const glm::vec2& dir, float most)
	{
		if (!depth || glm::dot(dir, dir) < 1e-6f) return most;
		for (float t = 0.0f; t < most; t += 1.0f)
			if (depth(at + dir * t) > 0.2f)
			{
				float lo = std::max(0.0f, t - 1.0f), hi = t;   // (to a tenth of a metre)
				for (int k = 0; k < 4; ++k) { const float m = 0.5f * (lo + hi); (depth(at + dir * m) > 0.2f ? hi : lo) = m; }
				return hi;
			}
		return most;
	}

	namespace
	{
		bool ShoreStreet(const LayoutFrame& f) { return f.Grammar && f.Grammar->Shape == "line" && f.Grammar->Follow == "shore" && f.ShoreDistance && glm::dot(f.WaterDir, f.WaterDir) > 1e-6f; }
		// the nearest street of a grid: its foot from `at` and how far it is
		void GridStreet(const LayoutFrame& f, const glm::vec2& at, glm::vec2& foot, float& distance)
		{
			const float b = std::max(1.0f, f.Grammar->Block);
			const glm::vec2 perp(-f.Axis.y, f.Axis.x);
			const glm::vec2 d = at - f.Centre;
			const float u = glm::dot(d, f.Axis), v = glm::dot(d, perp);
			const float su = std::round(u / b) * b, sv = std::round(v / b) * b;
			if (std::fabs(u - su) <= std::fabs(v - sv)) { foot = f.Centre + f.Axis * su + perp * v; distance = std::fabs(u - su); }
			else { foot = f.Centre + f.Axis * u + perp * sv; distance = std::fabs(v - sv); }
		}
	}

	std::vector<glm::vec2> LayoutStreetPoints(const LayoutFrame& f, float step)
	{
		std::vector<glm::vec2> out;
		if (!f.Grammar) return out;
		const VillageGrammar& g = *f.Grammar;
		step = std::max(step, 0.25f);
		for (float x = -g.PlazaRadius; x <= g.PlazaRadius; x += step)   // the plaza, trodden
			for (float z = -g.PlazaRadius; z <= g.PlazaRadius; z += step)
				if (x * x + z * z <= g.PlazaRadius * g.PlazaRadius) out.push_back(f.Centre + glm::vec2(x, z));
		float extent = g.PlazaRadius + 8.0f, along = g.PlazaRadius + 4.0f;   // the built ground: as far as the buildings stand
		float widest = 0.0f;   // (a building past the widest band is an old camp's, left behind: it draws no street)
		for (const auto& [zone, band] : g.Bands) widest = std::max(widest, band.y);
		for (const auto& [d, p] : f.Around)
		{
			if (widest > 0.0f && glm::distance(p, f.Centre) > widest + 2.0f) continue;
			extent = std::max(extent, glm::distance(p, f.Centre) + 2.0f);
			along = std::max(along, std::fabs(glm::dot(p - f.Centre, f.Axis)) + 4.0f);
		}
		if (g.Shape == "line")
		{
			const float half = std::min(0.5f * g.AxisLength, along);
			for (float t = -half; t <= half; t += step)
			{
				glm::vec2 p = f.Centre + f.Axis * t;
				if (ShoreStreet(f)) p += f.WaterDir * (f.ShoreDistance(p) - g.StreetOffset);
				out.push_back(p);
			}
		}
		else if (g.Shape == "grid")
		{
			const float b = std::max(1.0f, g.Block);
			const glm::vec2 perp(-f.Axis.y, f.Axis.x);
			const int n = static_cast<int>(std::ceil(extent / b));
			for (int k = -n; k <= n; ++k)
				for (float t = -extent; t <= extent; t += step)
					for (const glm::vec2 p : { f.Centre + f.Axis * (static_cast<float>(k) * b) + perp * t, f.Centre + perp * (static_cast<float>(k) * b) + f.Axis * t })
						if (glm::distance(p, f.Centre) <= extent) out.push_back(p);
		}
		return out;
	}

	glm::vec2 LayoutTarget(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at, const std::string& lineage)
	{
		if (!f.Grammar) return f.Centre;
		if (const glm::vec2* anchor = LayoutAnchor(f, def, lineage)) return *anchor;
		if (f.HasQuarter && def.Shelter > 0 && (def.Housing.empty() || def.Housing == "family") && glm::distance(at, f.Quarter) > 1.0f) return f.Quarter;   // (a quarter's house faces its own middle)
		glm::vec2 foot = f.Centre;
		if (ShoreStreet(f)) foot = at + f.WaterDir * (f.ShoreDistance(at) - f.Grammar->StreetOffset);   // the street that follows the shore
		else if (f.Grammar->Shape == "line") foot = f.Centre + f.Axis * glm::dot(at - f.Centre, f.Axis);
		else if (f.Grammar->Shape == "grid") { float d = 0.0f; GridStreet(f, at, foot, d); }
		else return f.Centre;
		return glm::distance(foot, at) < 0.5f ? f.Centre : foot;   // (on the street itself: towards the centre)
	}

	float LayoutDistance(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at, const std::string& lineage)
	{
		if (f.Grammar && f.Grammar->Shape == "line" && !def.Layout.Plaza)
		{
			if (ShoreStreet(f)) return std::fabs(f.ShoreDistance(at) - f.Grammar->StreetOffset);
			return glm::distance(at, LayoutTarget(f, def, at, lineage));
		}
		if (const glm::vec2* anchor = LayoutAnchor(f, def, lineage)) return glm::distance(at, *anchor);
		return glm::distance(at, f.Centre);   // (a grid sorts its zones by the bands from the centre; the street is its setback)
	}

	glm::vec2 LayoutBandIn(const LayoutFrame& f, const BuildingDef& def, const std::string& lineage)
	{
		if (!f.Grammar) return glm::vec2(0.0f);
		if (def.Layout.Band.y <= 0.0f && LayoutAnchor(f, def, lineage)) return f.Grammar->HomeBand;
		glm::vec2 band = LayoutBandOf(*f.Grammar, def);
		if (f.Grow > 0.0f && band.y > 0.0f)
		{
			const std::string zone = LayoutZoneOf(def);
			if (std::find(f.GrowZones.begin(), f.GrowZones.end(), zone) != f.GrowZones.end())
			{
				if (zone == "defense") band.x += f.Grow;   // (the walls go out with the edge)
				band.y += f.Grow;
			}
		}
		return band;
	}

	float FieldWayScore(const VillageLayoutRules& rules, const glm::vec2& dir, const glm::vec2& waterDir)
	{
		return rules.FieldSouth * dir.y + rules.FieldWater * std::max(0.0f, glm::dot(dir, waterDir));
	}

	bool LayoutSeeks(const std::string& entry, const BuildingDef& d)
	{
		if (entry.rfind("zone:", 0) == 0) return LayoutZoneOf(d) == entry.substr(5);
		return d.Id == entry;
	}

	bool LayoutSeeksResource(const std::string& entry)
	{
		return entry.rfind("node:", 0) == 0 || entry.rfind("item:", 0) == 0 || entry == "forest" || entry == "water";
	}

	float LayoutTradeScore(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at)
	{
		const bool home = LayoutZoneOf(def) == "homes";
		if (def.Layout.Repel <= 0.0f && def.Layout.Seek.empty() && !home) return 0.0f;
		float resource = 0.0f, work = 0.0f;   // by what it works (its resource), and a house by its household's work place
		if (f.ResourceGap)
			for (const std::string& s : def.Layout.Seek)
				if (LayoutSeeksResource(s))
					if (const float gap = f.ResourceGap(s, at); gap >= 0.0f) resource = std::max(resource, 1.0f / (1.0f + gap / kResourceHalf));
		if (home && f.HasWork) work = 1.0f / (1.0f + std::max(0.0f, glm::distance(at, f.Work) - 4.0f) / kSeekHalf);
		const float mine = 0.5f * std::max(def.Footprint.x, def.Footprint.y);
		float smoke = 0.0f, like = 0.0f;
		for (const auto& [d, p] : f.Around)
		{
			if (!d || (d == &def && glm::distance(p, at) < 0.01f)) continue;
			const float gap = std::max(0.0f, glm::distance(p, at) - mine - 0.5f * std::max(d->Footprint.x, d->Footprint.y));
			if (def.Layout.Repel > 0.0f && LayoutZoneOf(*d) == "homes") smoke = std::max(smoke, 1.0f - gap / def.Layout.Repel);
			if (home && d->Layout.Repel > 0.0f) smoke = std::max(smoke, 1.0f - gap / d->Layout.Repel);
			for (const std::string& s : def.Layout.Seek)
				if (!LayoutSeeksResource(s) && LayoutSeeks(s, *d)) like = std::max(like, 1.0f / (1.0f + gap / kSeekHalf));
		}
		return -kRepelWeight * std::sqrt(std::max(0.0f, smoke)) + kSeekWeight * like + kResourceWeight * resource + kWorkWeight * work;
	}

	namespace
	{
		bool FamilyHome(const BuildingDef& d) { return d.Shelter > 0 && (d.Housing.empty() || d.Housing == "family") && LayoutZoneOf(d) == "homes"; }
	}

	bool LayoutQuarter(const LayoutFrame& f, const VillageLayoutRules& rules, glm::vec2& out)
	{
		if (!f.Grammar || rules.QuarterFrom <= 0 || f.Grammar->Shape == "grid" || f.Grammar->Shape == "clusters") return false;
		const auto hb = f.Grammar->Bands.find("homes");
		const float core = (hb != f.Grammar->Bands.end() ? hb->second.y : f.Grammar->HomeBand.y) + f.Grow;
		std::vector<glm::vec2> homes, outside;
		for (const auto& [d, p] : f.Around)
			if (d && FamilyHome(*d)) { homes.push_back(p); if (glm::distance(p, f.Centre) > core + 0.5f * rules.QuarterGap) outside.push_back(p); }
		if (static_cast<int>(homes.size()) < rules.QuarterFrom) return false;
		// the quarters there are: the houses past the core, grouped (in the order they come)
		struct Q { glm::vec2 Sum{ 0.0f }; int N = 0; glm::vec2 At() const { return Sum / static_cast<float>(N); } };
		std::vector<Q> quarters;
		for (const glm::vec2& p : outside)
		{
			Q* in = nullptr;
			for (Q& q : quarters) if (glm::distance(q.At(), p) < 2.0f * rules.QuarterRadius) { in = &q; break; }
			if (!in) { quarters.push_back({}); in = &quarters.back(); }
			in->Sum += p;
			++in->N;
		}
		const Q* fill = nullptr;   // the fullest one with room
		for (const Q& q : quarters) if (q.N < rules.QuarterSize && (!fill || q.N > fill->N)) fill = &q;
		if (fill) { out = fill->At(); return true; }
		// a new one: of 16 ways round, the one with the most free ground, away from the water and from the other quarters
		const float r = core + rules.QuarterGap;
		const bool wet = glm::dot(f.WaterDir, f.WaterDir) > 1e-6f;
		float best = -1e30f;
		for (int i = 0; i < 16; ++i)
		{
			const float a = 6.2831853f * static_cast<float>(i) / 16.0f;
			const glm::vec2 dir(std::cos(a), std::sin(a));
			const glm::vec2 at = f.Centre + dir * r;
			if (f.ShoreDistance && wet && glm::dot(dir, f.WaterDir) > 0.0f && f.ShoreDistance(at) < rules.QuarterRadius) continue;   // (not on the water)
			float free = 30.0f;
			for (const auto& [d, p] : f.Around) free = std::min(free, glm::distance(p, at));
			for (const Q& q : quarters) free = std::min(free, 0.5f * glm::distance(q.At(), at));
			float score = free - (wet ? 10.0f * std::max(0.0f, glm::dot(dir, f.WaterDir)) : 0.0f);
			if (f.Grammar->Shape == "line") score += 8.0f * std::fabs(glm::dot(dir, f.Axis));   // (a street village grows along its street)
			if (score > best) { best = score; out = at; }
		}
		return best > -1e29f;
	}

	float LayoutScoreIn(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at, const std::string& lineage)
	{
		if (!f.Grammar) return LayoutTradeScore(f, def, at);
		const VillageGrammar& g = *f.Grammar;
		const glm::vec2 band = LayoutBandIn(f, def, lineage);
		float out = 0.0f;
		if (f.HasQuarter && FamilyHome(def))   // a house of a new quarter: near it, not in the core's band
			out = 2.0f * std::max(0.0f, glm::distance(at, f.Quarter) - f.QuarterRadius);
		else if (band.y > 0.0f)
		{
			const float d = LayoutDistance(f, def, at, lineage);
			out = std::max(0.0f, band.x - d) + std::max(0.0f, d - band.y);
		}
		if (g.Shape == "line" && !def.Layout.Plaza)
			out += 0.5f * std::max(0.0f, std::fabs(glm::dot(at - f.Centre, f.Axis)) - 0.5f * g.AxisLength);
		if (g.Shape == "grid" && !def.Layout.Plaza)   // a grid's building stands with its edge Setback from its street: never on it, never in the block's middle
		{
			glm::vec2 foot;
			float street = 0.0f;
			GridStreet(f, at, foot, street);
			const float edge = street - 0.5f * std::min(def.Footprint.x, def.Footprint.y);
			out += 2.0f * (std::max(0.0f, g.Setback.x - edge) + std::max(0.0f, edge - g.Setback.y));
		}
		return -g.BandWeight * out / std::max(1.0f, g.BandScale) + LayoutTradeScore(f, def, at) + LayoutLotScore(f, def, at);
	}

	std::vector<glm::vec2> CivicLotsOf(const LayoutFrame& f)
	{
		std::vector<glm::vec2> out;
		if (!f.Grammar || f.Grammar->CivicLots <= 0) return out;
		const VillageGrammar& g = *f.Grammar;
		const float r = g.PlazaRadius + 0.5f * g.LotSize + 0.5f;
		const bool wet = glm::dot(f.WaterDir, f.WaterDir) > 1e-6f;
		// the places a lot may have, best first: the first CivicLots of them are the lots while they are free. One another building already
		// stands on (built under the camp's grammar, before the village chose its own, or with nowhere else to go) passes its lot to the next:
		// the lots are kept from the camp's first day, and a later grammar does not draw them on top of a workshop.
		std::vector<glm::vec2> places;
		if (g.Shape == "grid")
		{
			const glm::vec2 perp(-f.Axis.y, f.Axis.x);
			const float h = 0.5f * std::max(g.Block, g.LotSize);
			for (const float k : { 1.0f, 3.0f })
				for (const glm::vec2 d : { f.Axis + perp, -f.Axis - perp, f.Axis - perp, -f.Axis + perp }) places.push_back(f.Centre + d * (h * k));
		}
		else if (g.Shape == "line")
		{
			const glm::vec2 perp(-f.Axis.y, f.Axis.x);
			const glm::vec2 land = wet ? (glm::dot(perp, f.WaterDir) > 0.0f ? -perp : perp) : perp;
			const float step = g.LotSize + 1.0f;
			for (const float k : { 0.0f, 1.0f, -1.0f, 2.0f, -2.0f, 3.0f, -3.0f })
			{
				places.push_back(f.Centre + land * r + f.Axis * (k * step));
				if (!wet) places.push_back(f.Centre - land * r + f.Axis * (k * step));   // (a street on the water: across it is the shore)
			}
		}
		else
		{
			const glm::vec2 base = wet ? -glm::normalize(f.WaterDir) : f.Axis;
			const glm::vec2 side(-base.y, base.x);
			for (const float ring : { r, r + g.LotSize + 1.0f })
				for (const glm::vec2 d : { base, side, -side, -base, glm::normalize(base + side), glm::normalize(base - side), glm::normalize(side - base), glm::normalize(-side - base) })
					places.push_back(f.Centre + d * ring);
		}
		const float half = 0.5f * g.LotSize;
		for (const glm::vec2& p : places)
		{
			if (static_cast<int>(out.size()) >= g.CivicLots) break;
			bool civic = false;
			if (LotTaken(f, p, &civic) && !civic)
			{
				bool any = false;   // (a lot building there too: it is that one's)
				for (const auto& [d, q] : f.Around) any = any || (d && d->Layout.Lot && glm::distance(q, p) < half);
				if (!any) continue;
			}
			if (f.ShoreDistance && f.ShoreDistance(p) < half) continue;   // (not at the water's edge)
			out.push_back(p);
		}
		return out;
	}

	bool LotTaken(const LayoutFrame& f, const glm::vec2& lot, bool* civic)
	{
		if (!f.Grammar) return false;
		const float half = 0.5f * f.Grammar->LotSize;
		for (const auto& [d, p] : f.Around)
			if (d && glm::distance(p, lot) < half)
			{
				if (civic) *civic = d->Layout.Lot;
				return true;
			}
		return false;
	}

	float LayoutLotScore(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at)
	{
		if (!f.Grammar || f.Grammar->CivicLots <= 0 || def.Layout.Plaza) return 0.0f;
		const float size = f.Grammar->LotSize, mine = 0.5f * std::max(def.Footprint.x, def.Footprint.y);
		float best = 0.0f;
		for (const glm::vec2& lot : CivicLotsOf(f))
		{
			if (LotTaken(f, lot)) continue;
			const float d = glm::distance(at, lot);
			if (def.Layout.Lot) best = std::max(best, 1.0f - d / size);
			else best = std::max(best, 1.0f - std::max(0.0f, d - mine) / (0.5f * size));
		}
		return (def.Layout.Lot ? kLotWeight : -kLotWeight) * std::max(0.0f, best);
	}

	glm::vec2 LayoutSnap(const LayoutFrame& f, const BuildingDef& def, const glm::vec2& at)
	{
		if (!f.Grammar || f.Grammar->Shape != "grid" || def.Layout.Plaza) return at;
		glm::vec2 foot;
		float street = 0.0f;
		GridStreet(f, at, foot, street);
		if (street < 1e-3f) return at;
		// the lot: its edge in the middle of the Setback, never past the block's middle (a building too big for it stays where it is)
		const float want = 0.5f * std::min(def.Footprint.x, def.Footprint.y) + 0.5f * (f.Grammar->Setback.x + f.Grammar->Setback.y);
		if (want > 0.5f * f.Grammar->Block) return at;
		return foot + (at - foot) * (want / street);
	}

	float LayoutPull(const LayoutFrame& f, const glm::vec2& at, float reach)
	{
		const glm::vec2 d = at - f.Centre;
		float metres = glm::length(d);
		if (f.Grammar && f.Grammar->Shape == "line")
		{
			const float along = std::fabs(glm::dot(d, f.Axis));
			metres = std::sqrt(std::max(0.0f, glm::dot(d, d) - along * along)) + kAlongPull * along;
		}
		return -0.5f * metres / std::max(1.0f, reach);
	}

	bool VillagePlan::Update(const VillageLayoutRules& rules, bool settled, const VillageSiteFacts& facts, const glm::vec2& centre, const std::string& seedKey,
		int people, const std::vector<std::string>& lineages, const std::function<bool(const glm::vec2&)>& dry, const std::function<float(const glm::vec2&)>& waterDepth)
	{
		m_Depth = waterDepth;
		const std::string before = m_Grammar;
		const bool moved = glm::distance(centre, m_Centre) > 30.0f;
		if (moved || settled != m_Settled) { m_Anchors.clear(); m_Mark = -1; m_Threat = false; m_Chosen = false; }
		m_Settled = settled;
		m_Centre = centre;
		m_People = people;
		m_Facts = facts;
		int mark = -1;
		for (size_t i = 0; i < rules.Reassess.size(); ++i) if (people >= rules.Reassess[i]) mark = static_cast<int>(i);
		const bool threat = facts.Threat > 0.0f;
		if (!settled) m_Grammar = rules.Default;   // the camp's
		else if (!m_Chosen || mark > m_Mark || (threat && !m_Threat) || VillageFactsMoved(rules, m_ChosenOn, facts))
		{
			m_ChosenOn = facts;
			m_Scores.clear();
			m_Grammar = ChooseGrammar(rules, facts, seedKey, m_Chosen ? m_Grammar : std::string(), &m_Scores);   // (on settling: no grammar held yet)
			m_Chosen = true;
			m_Mark = mark;
			m_Threat = threat;
		}
		if (m_Grammar != before && !before.empty()) ++m_Changes;
		const VillageGrammar* g = rules.Find(m_Grammar);
		if (g && (g->Shape == "line" || g->Shape == "grid"))
		{
			const glm::vec2 way = g->Axis == "neighbour" ? facts.NeighbourDir : facts.WaterDir;
			// along the shore: the street runs across the way to the water; towards the neighbour: along the way to it
			if (glm::dot(way, way) > 1e-6f) m_Axis = g->Axis == "neighbour" ? glm::normalize(way) : glm::normalize(glm::vec2(-way.y, way.x));
			if (g->Shape == "grid")   // a grid's streets on whole steps of 15 degrees: its buildings, turned in those steps, stand square to them
			{
				const float a = std::round(std::atan2(m_Axis.x, m_Axis.y) / 0.2617994f) * 0.2617994f;
				m_Axis = { std::sin(a), std::cos(a) };
			}
		}
		if (g && g->Shape == "clusters")
		{
			const float start = (GrammarBias(seedKey, "anchors", 1.0f) - 1.0f) * 3.14159f;   // each clan its own turn of the hamlets
			for (const std::string& lineage : lineages)
			{
				if (m_Anchors.count(lineage)) continue;
				std::optional<glm::vec2> best;
				float far = -1.0f;
				for (int k = 0; k < 12; ++k)
				{
					const float a = start + static_cast<float>(k) * 0.5236f;
					const glm::vec2 p = centre + glm::vec2(std::sin(a), std::cos(a)) * g->AnchorRadius;
					if (dry && !dry(p)) continue;
					float nearest = 1e30f;
					for (const auto& [id, q] : m_Anchors) nearest = std::min(nearest, glm::distance(p, q));
					if (facts.Water > 0.0f) nearest -= 0.25f * g->AnchorRadius * std::max(0.0f, glm::dot(glm::normalize(p - centre), facts.WaterDir));   // (away from the water)
					if (nearest > far) { far = nearest; best = p; }
				}
				if (best) m_Anchors[lineage] = *best;
			}
		}
		return m_Grammar != before && !before.empty();
	}

	LayoutFrame VillagePlan::Frame(const VillageLayoutRules& rules) const
	{
		LayoutFrame f;
		f.Grammar = rules.Find(m_Grammar);
		f.Centre = m_Centre;
		f.Axis = m_Axis;
		f.Anchors = m_Anchors;
		f.WaterDir = m_Facts.WaterDir;
		f.GrowZones = rules.GrowZones;
		if (m_Depth && glm::dot(f.WaterDir, f.WaterDir) > 1e-6f)
			f.ShoreDistance = [depth = m_Depth, dir = f.WaterDir](const glm::vec2& p) { return MarchToWater(depth, p, dir); };
		return f;
	}

	namespace
	{
		using Json = nlohmann::json;
		Json FactsJson(const VillageSiteFacts& f)
		{
			return Json{ { "water", f.Water }, { "waterDir", { f.WaterDir.x, f.WaterDir.y } }, { "slope", f.Slope }, { "threat", f.Threat }, { "fertile", f.Fertile },
				{ "rise", f.Rise }, { "open", f.Open },
				{ "lineages", f.Lineages }, { "neighbour", f.Neighbour }, { "neighbourDir", { f.NeighbourDir.x, f.NeighbourDir.y } }, { "trade", f.Trade },
				{ "techs", f.Techs }, { "standing", f.Standing } };
		}
		glm::vec2 Vec(const Json& j, const char* key)
		{
			const Json& v = j.at(key);
			return { v.at(0).get<float>(), v.at(1).get<float>() };
		}
		VillageSiteFacts FactsOf(const Json& j)
		{
			VillageSiteFacts f;
			f.Water = j.at("water").get<float>();
			f.WaterDir = Vec(j, "waterDir");
			f.Slope = j.at("slope").get<float>();
			f.Threat = j.at("threat").get<float>();
			f.Fertile = j.at("fertile").get<float>();
			f.Rise = j.value("rise", 0.0f);   // (step 3; older saves have neither)
			f.Open = j.value("open", 0.0f);
			f.Lineages = j.at("lineages").get<int>();
			f.Neighbour = j.at("neighbour").get<float>();
			f.NeighbourDir = Vec(j, "neighbourDir");
			f.Trade = j.at("trade").get<float>();
			f.Techs = j.at("techs").get<std::vector<std::string>>();
			f.Standing = j.at("standing").get<std::vector<std::string>>();
			return f;
		}
	}

	std::string VillagePlan::ToJson() const
	{
		Json anchors = Json::object();
		for (const auto& [id, p] : m_Anchors) anchors[id] = { p.x, p.y };
		Json scores = Json::object();
		for (const auto& [id, v] : m_Scores) scores[id] = v;
		const Json j{ { "grammar", m_Grammar }, { "settled", m_Settled }, { "chosen", m_Chosen }, { "centre", { m_Centre.x, m_Centre.y } },
			{ "axis", { m_Axis.x, m_Axis.y } }, { "anchors", anchors }, { "mark", m_Mark }, { "threat", m_Threat }, { "changes", m_Changes },
			{ "people", m_People }, { "facts", FactsJson(m_Facts) }, { "chosenOn", FactsJson(m_ChosenOn) }, { "scores", scores } };
		return j.dump();
	}

	bool VillagePlan::FromJson(const std::string& json)
	{
		try
		{
			const Json j = Json::parse(json);
			VillagePlan p;
			p.m_Grammar = j.at("grammar").get<std::string>();
			p.m_Settled = j.at("settled").get<bool>();
			p.m_Chosen = j.at("chosen").get<bool>();
			p.m_Centre = Vec(j, "centre");
			p.m_Axis = Vec(j, "axis");
			for (const auto& [id, v] : j.at("anchors").items()) p.m_Anchors[id] = { v.at(0).get<float>(), v.at(1).get<float>() };
			p.m_Mark = j.at("mark").get<int>();
			p.m_Threat = j.at("threat").get<bool>();
			p.m_Changes = j.at("changes").get<int>();
			p.m_People = j.at("people").get<int>();
			p.m_Facts = FactsOf(j.at("facts"));
			p.m_ChosenOn = FactsOf(j.at("chosenOn"));
			for (const auto& [id, v] : j.at("scores").items()) p.m_Scores[id] = v.get<float>();
			*this = std::move(p);
			return true;
		}
		catch (const std::exception&) { return false; }
	}

	std::string VillagePlan::Line() const
	{
		char b[320];
		std::snprintf(b, sizeof b, "village: %s (%s, %d changes, %d people; water %.2f open %.2f slope %.2f rise %.2f threat %.2f fertile %.2f lineages %d neighbour %.2f trade %.2f; %d anchors; scores",
			m_Grammar.empty() ? "none" : m_Grammar.c_str(), m_Settled ? "settled" : "camp", m_Changes, m_People, static_cast<double>(m_Facts.Water),
			static_cast<double>(m_Facts.Open), static_cast<double>(m_Facts.Slope), static_cast<double>(m_Facts.Rise), static_cast<double>(m_Facts.Threat), static_cast<double>(m_Facts.Fertile), m_Facts.Lineages,
			static_cast<double>(m_Facts.Neighbour), static_cast<double>(m_Facts.Trade), static_cast<int>(m_Anchors.size()));
		std::string out = b;
		for (const auto& [id, v] : m_Scores) { std::snprintf(b, sizeof b, " %s %.2f", id.c_str(), static_cast<double>(v)); out += b; }
		return out + ")";
	}

	void LayoutPlacement(SitePlacement& where, const BuildingDef& def, const glm::vec2& centre)
	{
		LayoutPlacement(where, def, RingFrame(DefaultVillageLayoutRules().Pick(), centre));
	}

	void LayoutPlacement(SitePlacement& where, const BuildingDef& def, const LayoutFrame& frame, const std::string& lineage)
	{
		where.Centre = frame.Centre;
		where.PlazaRadius = 0.0f;
		where.FaceCentre = false;
		where.FaceTarget = nullptr;
		where.Jitter = where.Skew = 0.0f;
		where.Snap = nullptr;
		if (!frame.Grammar) return;
		if (frame.Grammar->Shape == "grid" && !def.Layout.Plaza)
			where.Snap = [frame, d = &def](const glm::vec2& p) { return LayoutSnap(frame, *d, p); };
		where.PlazaRadius = frame.Grammar->PlazaRadius;
		where.FaceCentre = LayoutFaces(*frame.Grammar, def);
		where.Jitter = frame.Grammar->Jitter;
		where.Skew = frame.Grammar->Skew;
		if (where.FaceCentre && (frame.Grammar->Shape != "ring" || !frame.Anchors.empty() || frame.HasQuarter))
			where.FaceTarget = [frame, d = &def, lineage](const glm::vec2& p) { return LayoutTarget(frame, *d, p, lineage); };
	}

	namespace
	{
		// a piece's lineage as the measure sees it: a house of a clusters village counts to its nearest anchor
		std::string MeasuredLineage(const LayoutFrame& f, const LayoutPiece& p)
		{
			if (!f.Grammar || f.Grammar->Shape != "clusters" || LayoutZoneOf(*p.Def) != "homes" || f.Anchors.empty()) return {};
			std::string best;
			float d = 1e30f;
			for (const auto& [id, q] : f.Anchors) if (const float e = glm::distance(p.Pos, q); e < d) { d = e; best = id; }
			return best;
		}
		float Widest(const LayoutFrame& f)
		{
			float widest = 0.0f;
			for (const auto& [zone, band] : f.Grammar->Bands) widest = std::max(widest, band.y);
			if (f.Grammar->Shape == "line") widest = std::max(widest, 0.5f * f.Grammar->AxisLength + 10.0f);
			if (f.Grammar->Shape == "clusters") widest = std::max(widest, f.Grammar->AnchorRadius + f.Grammar->HomeBand.y);
			return widest;
		}
	}

	LayoutStats MeasureLayout(const VillageGrammar& g, const std::vector<LayoutPiece>& pieces, const glm::vec2& centre)
	{
		return MeasureLayout(RingFrame(&g, centre), pieces);
	}

	LayoutStats MeasureLayout(const LayoutFrame& f, const std::vector<LayoutPiece>& pieces)
	{
		LayoutStats s;
		if (!f.Grammar) return s;
		const VillageGrammar& g = *f.Grammar;
		s.Grammar = g.Id;
		std::map<std::string, std::vector<float>> distances;
		std::map<std::string, glm::vec2> bearings;
		float error = 0.0f;
		const float widest = Widest(f);
		for (const LayoutPiece& p : pieces)
		{
			if (!p.Def || (p.Def->Module.Any() && !p.Def->Module.Standalone)) continue;   // (a yard's module stands where its house is)
			const float d = glm::distance(p.Pos, f.Centre);
			if (widest > 0.0f && d > widest) { ++s.Elsewhere; continue; }
			++s.Count;
			const std::string zone = LayoutZoneOf(*p.Def);
			const std::string lineage = MeasuredLineage(f, p);
			distances[zone].push_back(d);
			if (d > 1e-3f) bearings[zone] += (p.Pos - f.Centre) / d;
			const glm::vec2 band = LayoutBandIn(f, *p.Def, lineage);
			const float bd = LayoutDistance(f, *p.Def, p.Pos, lineage);
			if (band.y > 0.0f) { ++s.Banded; if (bd >= band.x && bd <= band.y) ++s.InBand; }
			if (LayoutFaces(g, *p.Def)) { ++s.Facing; error += FacingError(p.Pos, p.Yaw, LayoutTarget(f, *p.Def, p.Pos, lineage)); }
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
		for (const glm::vec2& lot : CivicLotsOf(f))   // the civic lots: who took each (the nearest piece within half a lot)
		{
			++s.Lots;
			const LayoutPiece* who = nullptr;
			float near = 0.5f * f.Grammar->LotSize;
			for (const LayoutPiece& p : pieces) if (p.Def && glm::distance(p.Pos, lot) < near) { near = glm::distance(p.Pos, lot); who = &p; }
			if (who) ++(who->Def->Layout.Lot ? s.LotsCivic : s.LotsOther);
			if (who && !who->Def->Layout.Lot) s.LotOthers.push_back(who->Def->Id);
		}
		return s;
	}

	TradeStats MeasureTrades(const std::vector<LayoutPiece>& pieces)
	{
		TradeStats s;
		auto gapOf = [](const LayoutPiece& a, const LayoutPiece& b)
		{
			return std::max(0.0f, glm::distance(a.Pos, b.Pos) - 0.5f * std::max(a.Def->Footprint.x, a.Def->Footprint.y) - 0.5f * std::max(b.Def->Footprint.x, b.Def->Footprint.y));
		};
		float gaps = 0.0f;
		for (const LayoutPiece& p : pieces)
		{
			if (!p.Def) continue;
			if (p.Def->Layout.Repel > 0.0f) ++s.Repellers;
			if (LayoutZoneOf(*p.Def) == "homes")
			{
				++s.Houses;
				bool smoked = false;
				for (const LayoutPiece& q : pieces) if (q.Def && q.Def->Layout.Repel > 0.0f && gapOf(p, q) < q.Def->Layout.Repel) smoked = true;
				if (smoked) ++s.Smoked;
			}
			if (p.Def->Layout.Seek.empty()) continue;
			float best = -1.0f;
			for (const LayoutPiece& q : pieces)
				if (q.Def && &q != &p)
					for (const std::string& e : p.Def->Layout.Seek)
						if (LayoutSeeks(e, *q.Def) && (best < 0.0f || gapOf(p, q) < best)) best = gapOf(p, q);
			if (best < 0.0f) continue;
			++s.Seekers;
			gaps += best;
			if (best <= 2.0f * kSeekHalf) ++s.SeekMet;
		}
		s.SeekGap = s.Seekers ? gaps / static_cast<float>(s.Seekers) : 0.0f;
		return s;
	}

	std::string TradesLine(const TradeStats& s, float commute)
	{
		char b[200];
		std::snprintf(b, sizeof b, "trades: smoke on %d/%d houses (%d repellers), seek met %d/%d (gap %.1f m)", s.Smoked, s.Houses, s.Repellers, s.SeekMet, s.Seekers,
			static_cast<double>(s.SeekGap));
		std::string out = b;
		if (commute >= 0.0f) { std::snprintf(b, sizeof b, ", commute %.1f m", static_cast<double>(commute)); out += b; }
		return out;
	}

	std::string LayoutLine(const LayoutStats& s)
	{
		char b[256];
		std::snprintf(b, sizeof b, "layout: %s, %d buildings, %d/%d in band, facing off %.0f deg (%d), %d in the plaza, legibility %.0f", s.Grammar.c_str(), s.Count, s.InBand,
			s.Banded, static_cast<double>(s.FacingError), s.Facing, s.InPlaza, static_cast<double>(s.Legibility));
		std::string out = b;
		if (s.Lots > 0)
		{
			std::snprintf(b, sizeof b, ", lots %d civic %d other of %d", s.LotsCivic, s.LotsOther, s.Lots);
			out += b;
			for (size_t i = 0; i < s.LotOthers.size(); ++i) out += (i ? "," : " (") + s.LotOthers[i] + (i + 1 == s.LotOthers.size() ? ")" : "");
		}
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
		return LayoutCsv(clan, RingFrame(&g, centre), pieces);
	}

	std::string LayoutCsv(const std::string& clan, const LayoutFrame& f, const std::vector<LayoutPiece>& pieces)
	{
		if (!f.Grammar) return {};
		const float widest = Widest(f);
		std::string out;
		char b[384];
		for (const LayoutPiece& p : pieces)
		{
			if (!p.Def || (p.Def->Module.Any() && !p.Def->Module.Standalone)) continue;
			const glm::vec2 d = p.Pos - f.Centre;
			const float dist = glm::length(d);
			const float bearing = dist > 1e-3f ? glm::degrees(std::atan2(d.x, d.y)) : 0.0f;
			const std::string lineage = MeasuredLineage(f, p);
			const glm::vec2 band = LayoutBandIn(f, *p.Def, lineage);
			const float bd = LayoutDistance(f, *p.Def, p.Pos, lineage);
			const bool faces = LayoutFaces(*f.Grammar, *p.Def);
			std::snprintf(b, sizeof b, "%s,%s,%s,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%d,%d,%d\n", clan.c_str(), p.Def->Id.c_str(),
				LayoutZoneOf(*p.Def).c_str(), static_cast<double>(p.Pos.x), static_cast<double>(p.Pos.y), static_cast<double>(dist), static_cast<double>(bearing),
				static_cast<double>(p.Yaw), static_cast<double>(faces ? FacingError(p.Pos, p.Yaw, LayoutTarget(f, *p.Def, p.Pos, lineage)) : 0.0f),
				static_cast<double>(band.x), static_cast<double>(band.y), band.y > 0.0f && bd >= band.x && bd <= band.y ? 1 : 0, faces ? 1 : 0, p.Done ? 1 : 0,
				widest > 0.0f && dist > widest ? 1 : 0);
			out += b;
		}
		return out;
	}
}
