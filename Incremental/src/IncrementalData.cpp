#include "IncrementalData.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <nlohmann/json.hpp>

#ifndef GB_INCREMENTAL_CONTENT_DIR
#define GB_INCREMENTAL_CONTENT_DIR "assets/data/incremental"
#endif

namespace GB::Incremental
{
	using Json = nlohmann::json;

	namespace
	{
		std::string ReadJson(const std::string& path, Json& out)
		{
			std::ifstream in(path);
			if (!in) return "cannot open " + path;
			out = Json::parse(in, nullptr, false);
			if (out.is_discarded() || !out.is_object()) return path + " is not a JSON object";
			return "";
		}

		glm::vec3 Vec3(const Json& j, const char* key, glm::vec3 fallback)
		{
			const auto it = j.find(key);
			if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
			return { (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
		}

		glm::vec2 Vec2(const Json& j, const char* key, glm::vec2 fallback)
		{
			const auto it = j.find(key);
			if (it == j.end() || !it->is_array() || it->size() != 2) return fallback;
			return { (*it)[0].get<float>(), (*it)[1].get<float>() };
		}

		std::map<std::string, int> ReadCounts(const Json& j)
		{
			std::map<std::string, int> m;
			if (j.is_object())
				for (const auto& [k, v] : j.items())
					if (v.is_number()) m[k] = v.get<int>();
			return m;
		}
	}

	std::string DefaultContentDir() { return GB_INCREMENTAL_CONTENT_DIR; }

	float Zone::Inside(glm::vec2 p) const
	{
		const float a = glm::radians(Rotation), c = std::cos(a), s = std::sin(a);
		const glm::vec2 d = p - Center;
		const glm::vec2 local{ d.x * c + d.y * s, -d.x * s + d.y * c };
		if (Rect)
		{
			// a rounded rectangle's signed distance, positive inside
			const float r = std::min(Corner, std::min(Radii.x, Radii.y));
			const glm::vec2 q = glm::abs(local) - (Radii - glm::vec2(r));
			const float outside = glm::length(glm::max(q, glm::vec2(0.0f))) + std::min(std::max(q.x, q.y), 0.0f) - r;
			return -outside;
		}
		const float e = std::sqrt((local.x * local.x) / (Radii.x * Radii.x) + (local.y * local.y) / (Radii.y * Radii.y));
		if (e <= 1.0f) return (1.0f - e) * std::min(Radii.x, Radii.y);
		// metres past the edge along the ray from the centre (close enough to the true distance for the radii of the plan)
		return -(e - 1.0f) * glm::length(local) / e;
	}

	float Zone::Outside(glm::vec2 p) const
	{
		return std::max(-Inside(p), 0.0f);
	}

	float Zone::HeightAt(glm::vec2 p) const
	{
		if (!Sloped) return Height;
		const float a = glm::radians(Axis);
		const glm::vec2 axis{ std::cos(a), std::sin(a) };
		// the extent of the outline along the axis (in the zone's rotated frame)
		const float r = glm::radians(Rotation), c = std::cos(r), s = std::sin(r);
		const glm::vec2 la{ axis.x * c + axis.y * s, -axis.x * s + axis.y * c };
		const float extent = Rect ? std::abs(la.x) * Radii.x + std::abs(la.y) * Radii.y
			: 1.0f / std::sqrt((la.x * la.x) / (Radii.x * Radii.x) + (la.y * la.y) / (Radii.y * Radii.y));
		const float t = std::clamp(0.5f + 0.5f * glm::dot(p - Center, axis) / extent, 0.0f, 1.0f);
		return Height + (Height2 - Height) * t;
	}

	float Path::Length() const
	{
		float l = 0.0f;
		for (size_t i = 1; i < Points.size(); ++i) l += glm::length(Points[i].At - Points[i - 1].At);
		return l;
	}

	const Zone* IslandDesc::FindZone(const std::string& id) const
	{
		for (const Zone& z : Zones) if (z.Id == id) return &z;
		return nullptr;
	}

	int Economy::RepeatCost(int base, int n) const
	{
		if (n < 1) n = 1;
		return static_cast<int>(std::lround(static_cast<double>(base) * std::pow(static_cast<double>(RepeatCostGrowth), n - 1)));
	}

	float Economy::PrestigeMultiplier(double coinsThisRun) const
	{
		if (coinsThisRun <= 0.0 || PrestigeCoinsDivisor <= 0.0f) return PrestigeBase;
		return PrestigeBase + PrestigeK * static_cast<float>(std::sqrt(coinsThisRun / PrestigeCoinsDivisor));
	}

	const Tool* Hands::FindTool(const std::string& id) const
	{
		for (const Tool& t : Tools) if (t.Id == id) return &t;
		return nullptr;
	}

	const PerkTree* Hands::FindTree(const std::string& id) const
	{
		for (const PerkTree& t : Trees) if (t.Id == id) return &t;
		return nullptr;
	}

	const NodeRule* Hands::FindNode(const std::string& element) const
	{
		for (const NodeRule& n : Nodes) if (n.Element == element) return &n;
		return nullptr;
	}

	const Perk* Hands::FindPerk(const std::string& id) const
	{
		for (const Perk& p : Perks) if (p.Id == id) return &p;
		return nullptr;
	}

	std::string Content::Load(const std::string& dir)
	{
		*this = Content{};
		Dir = dir;
		try
		{
			Json j;
			if (std::string e = ReadJson(dir + "/island.json", j); !e.empty()) return e;
			IslandDesc& is = Island;
			is.Seed = j.value("seed", 1u);
			is.Size = j.value("size", 236.0f);
			is.Center = Vec2(j, "center", glm::vec2(0.0f));
			is.Resolution = j.value("resolution", 473u);
			is.SeaLevel = j.value("seaLevel", 0.0f);
			is.SeaFloor = j.value("seaFloor", -7.0f);
			for (const Json& c : j.value("coast", Json::array()))
				if (c.is_array() && c.size() == 2) is.Coast.push_back({ c[0].get<float>(), c[1].get<float>() });
			is.CoastWander = j.value("coastWander", 1.5f);
			is.Cliff = j.value("cliff", 2.5f);
			is.BeachWidth = j.value("beachWidth", 9.0f);
			if (const auto g = j.find("ground"); g != j.end() && g->is_object())
			{
				is.SandRise = g->value("sandRise", 1.1f);
				is.RockSlope = g->value("rockSlope", 0.3f);
				is.RockPatches = g->value("rockPatches", 0.12f);
				if (const auto t = g->find("tint"); t != g->end() && t->is_object())
					for (const auto& [k, v] : t->items())
						if (v.is_array() && v.size() == 3) is.Tint[k] = { v[0].get<float>(), v[1].get<float>(), v[2].get<float>() };
			}
			if (const auto sea = j.find("sea"); sea != j.end() && sea->is_object())
			{
				auto rgb = [&](const char* key, std::array<float, 3>& out) { if (const auto c = sea->find(key); c != sea->end() && c->is_array() && c->size() == 3) out = { (*c)[0].get<float>(), (*c)[1].get<float>(), (*c)[2].get<float>() }; };
				rgb("shallow", is.SeaShallow);
				rgb("deep", is.SeaDeep);
				is.SeaClarity = sea->value("clarity", 1.8f);
			}
			for (const Json& z : j.value("zones", Json::array()))
			{
				Zone zone;
				zone.Id = z.value("id", "");
				zone.Opens = z.value("opens", "");
				zone.Center = Vec2(z, "center", glm::vec2(0.0f));
				zone.Rect = z.value("shape", "ellipse") == "rect";
				zone.Radii = zone.Rect ? Vec2(z, "half", glm::vec2(1.0f)) : Vec2(z, "radii", glm::vec2(1.0f));
				zone.Corner = z.value("corner", 0.0f);
				zone.Rough = z.value("rough", 1.0f);
				zone.Shoal = z.value("shoal", 1.0f);
				zone.Rotation = z.value("rot", 0.0f);
				zone.Height = z.value("height", 0.0f);
				zone.Sloped = z.contains("height2");
				zone.Height2 = z.value("height2", zone.Height);
				zone.Axis = z.value("axis", 90.0f);
				zone.Edge = z.value("edge", 2.0f);
				zone.Beach = z.value("beach", false);
				zone.Island = z.value("island", false);
				is.Zones.push_back(std::move(zone));
			}
			is.PathWidth = j.value("pathWidth", 3.0f);
			is.PathShoulder = j.value("pathShoulder", 2.5f);
			is.MaxGrade = j.value("maxGrade", 0.2f);
			for (const Json& pj : j.value("paths", Json::array()))
			{
				Path path;
				path.Id = pj.value("id", "");
				for (const Json& pt : pj.value("points", Json::array()))
					if (pt.is_array() && pt.size() == 3) path.Points.push_back({ { pt[0].get<float>(), pt[1].get<float>() }, pt[2].get<float>() });
				is.Paths.push_back(std::move(path));
			}
			if (const auto st = j.find("stream"); st != j.end() && st->is_object())
			{
				is.StreamWidth = st->value("width", 1.6f);
				is.StreamDepth = st->value("depth", 0.7f);
				for (const Json& pt : st->value("points", Json::array()))
					if (pt.is_array() && pt.size() == 2) is.Stream.push_back({ pt[0].get<float>(), pt[1].get<float>() });
			}
			auto features = [&](const char* key, std::vector<Feature>& out)
			{
				for (const Json& f : j.value(key, Json::array()))
				{
					out.push_back({ f.value("id", ""), f.value("opens", f.value("id", "")), f.value("resource", ""), Vec2(f, "at", glm::vec2(0.0f)), f.value("height", 0.0f), f.value("facing", 0.0f) });
					out.back().Steps = f.value("steps", 0);
					out.back().StepSpacing = f.value("stepSpacing", 0.9f);
				}
			};
			features("caves", is.Caves);
			features("passes", is.Passes);
			if (const auto sp = j.find("spawn"); sp != j.end() && sp->is_object())
			{
				is.SpawnX = sp->value("x", 0.0f);
				is.SpawnY = sp->value("y", 0.0f);
				is.SpawnYaw = sp->value("yaw", 0.0f);
			}
			is.Showroom = Vec2(j, "showroom", glm::vec2(0.0f));

			if (std::string e = ReadJson(dir + "/ages.json", j); !e.empty()) return e;
			for (const Json& a : j.value("ages", Json::array()))
				Ages.push_back({ a.value("id", ""), a.value("materialAge", ""), a.value("resource", ""), a.value("goal", ""), a.value("hito", ""), a.value("goalCost", 0) });

			if (std::string e = ReadJson(dir + "/economy.json", j); !e.empty()) return e;
			Economy& ec = Econ;
			ec.RepeatCostGrowth = j.value("repeatCostGrowth", 1.12f);
			for (const Json& m : j.value("milestones", Json::array()))
				ec.Milestones.emplace_back(m.value("count", 0), m.value("factor", 1.0f));
			if (const auto s = j.find("speedUpgrade"); s != j.end() && s->is_object())
			{
				ec.SpeedFactor = s->value("factor", 1.5f);
				ec.SpeedCostFactor = s->value("costFactor", 4.0f);
				ec.SpeedMaxLevel = s->value("maxLevel", 5);
			}
			if (const auto p = j.find("prestige"); p != j.end() && p->is_object())
			{
				ec.PrestigeBase = p->value("base", 1.0f);
				ec.PrestigeK = p->value("k", 0.25f);
				ec.PrestigeCoinsDivisor = p->value("coinsDivisor", 1000.0f);
			}
			if (const auto o = j.find("offline"); o != j.end() && o->is_object())
			{
				ec.OfflineMaxHours = o->value("maxHours", 8.0f);
				ec.OfflineRate = o->value("rate", 0.6f);
			}
			ec.AutosaveSeconds = j.value("autosaveSeconds", 30.0f);
			if (const auto c = j.find("carry"); c != j.end() && c->is_object())
			{
				ec.CarryCapacity = c->value("capacity", 6);
				if (const auto w = c->find("weight"); w != c->end()) ec.CarryWeight = ReadCounts(*w);
			}
			if (const auto s = j.find("sale"); s != j.end() && s->is_object())
			{
				ec.SaleElement = s->value("element", "");
				if (const auto pr = s->find("prices"); pr != s->end()) ec.SalePrices = ReadCounts(*pr);
				ec.SalePlanks = s->value("planksPerUse", 5);
				for (const Json& it : s->value("items", Json::array()))
					ec.SaleItems.push_back({ it.value("resource", ""), it.value("perUse", 0), it.value("bonus", "") });
			}
			for (const Json& g : j.value("goals", Json::array()))
				ec.Goals.push_back({ g.value("id", ""), g.value("resource", ""), g.value("unlocks", ""), g.value("amount", 0), g.value("replaces", ""), g.value("placed", false),
			g.value("follows", ""), g.value("hito", "") });
			if (const auto h = j.find("hitos"); h != j.end() && h->is_object())
				for (const Json& hj : h->value("list", Json::array()))
				{
					Hito hito;
					hito.Id = hj.value("id", "");
					hito.Age = hj.value("age", "");
					if (const auto c = hj.find("cost"); c != hj.end()) hito.Cost = ReadCounts(*c);
					hito.After = hj.value("after", "");
					hito.WorkSeconds = hj.value("workSeconds", 0.0f);
					ec.Hitos.push_back(std::move(hito));
				}
			if (const auto gj = j.find("generators"); gj != j.end() && gj->is_object())
			{
				ec.GeneratorTab = gj->value("tab", "");
				ec.GenGrowth = gj->value("growth", 1.15);
				ec.GenMilestoneFactor = gj->value("milestoneFactor", 2.0);
				ec.BotsShown = gj->value("botsShown", 4);
				for (const Json& m : gj->value("milestones", Json::array())) ec.GenMilestones.push_back(m.get<int>());
				for (const Json& g : gj->value("list", Json::array()))
					ec.Generators.push_back({ g.value("id", ""), g.value("after", ""), g.value("bot", ""), g.value("cost", 0.0), g.value("perSecond", 0.0) });
			}
			for (const Json& st : j.value("steps", Json::array()))
				ec.Steps.push_back({ st.value("id", ""), st.value("kind", ""), st.value("target", ""), st.value("at", ""), st.value("text", ""), st.value("opens", ""),
					st.value("amount", 0) });

			if (std::string e = ReadJson(dir + "/machines.json", j); !e.empty()) return e;
			for (const Json& m : j.value("machines", Json::array()))
			{
				Machine mc;
				mc.Id = m.value("id", "");
				mc.Age = m.value("age", "");
				mc.Removes = m.value("removes", "");
				mc.Layer = m.value("layer", 1);
				mc.Repeatable = m.value("repeatable", false);
				if (const auto c = m.find("cost"); c != m.end()) mc.Cost = ReadCounts(*c);
				Machines.push_back(std::move(mc));
			}

			if (std::string e = ReadJson(dir + "/hands.json", j); !e.empty()) return e;
			{
				Hands& h = Hand;
				h.HitSeconds = j.value("hitSeconds", 0.45f);
				h.CritMultiplier = j.value("critMultiplier", 3.0f);
				h.Reach = j.value("reach", 2.6f);
				h.WalkSpeed = j.value("walkSpeed", 3.4f);
				h.RunSpeed = j.value("runSpeed", 6.2f);
				h.CarrySpeed = j.value("carrySpeed", 3.2f);
				h.FallSeconds = j.value("fallSeconds", 1.3f);
				h.AutoHaulSeconds = j.value("autoHaulSeconds", 45.0f);
				h.ChainRadius = j.value("chainRadius", 4.5f);
				if (const auto tm = j.find("timing"); tm != j.end() && tm->is_object())
				{
					h.TimingWindow = tm->value("window", 0.09f);
					h.TimingMultiplier = tm->value("multiplier", 2.0f);
					h.StreakBonus = tm->value("streakBonus", 0.15f);
					h.StreakCap = tm->value("streakCap", 2);
				}
				if (const auto cr = j.find("cracking"); cr != j.end() && cr->is_object())
				{
					h.CrackElement = cr->value("element", "");
					h.CrackInput = cr->value("input", "cone");
					h.CrackOutput = cr->value("output", "nut");
					h.CrackHealth = cr->value("health", 9.0f);
					h.CrackOutputPer = cr->value("outputPer", 1);
				}
				if (const auto ch = j.find("chute"); ch != j.end() && ch->is_object())
				{
					h.ChuteElement = ch->value("element", "");
					h.ChuteSeconds = ch->value("seconds", 7.0f);
					h.Chutes.push_back({ h.ChuteElement, "", h.ChuteSeconds });
				}
				if (const auto lj = j.find("luck"); lj != j.end() && lj->is_object())
				{
					h.FortuneMultiplier = lj->value("fortuneMultiplier", h.FortuneMultiplier);
					h.LuckyCoins = lj->value("luckyCoins", h.LuckyCoins);
					h.GoldenCoins = lj->value("goldenCoins", h.GoldenCoins);
				}
				if (const auto bj = j.find("helpers"); bj != j.end() && bj->is_object())
				{
					h.BotHome = bj->value("home", h.BotHome);
					h.BotSpeed = bj->value("speed", h.BotSpeed);
					h.BotDamage = bj->value("damage", h.BotDamage);
					h.BotInterval = bj->value("interval", h.BotInterval);
					h.BotReach = bj->value("reach", h.BotReach);
					h.BotPlantSeconds = bj->value("plantSeconds", h.BotPlantSeconds);
					h.BotCarry = bj->value("carry", h.BotCarry);
				}
				if (const auto fj = j.find("flume"); fj != j.end() && fj->is_object())
				{
					h.Flume.Element = fj->value("element", "");
					h.Flume.To = fj->value("to", "");
					h.Flume.Seconds = fj->value("seconds", 10.0f);
					for (const Json& pt : fj->value("line", Json::array()))
						if (pt.is_array() && pt.size() == 2) h.Flume.Line.push_back({ pt[0].get<float>(), pt[1].get<float>() });
				}
				for (const Json& c : j.value("higherChutes", Json::array()))
					h.Chutes.push_back({ c.value("element", ""), c.value("to", ""), c.value("seconds", 7.0f) });
				for (const Json& t : j.value("tools", Json::array()))
				{
					Tool tool;
					tool.Id = t.value("id", "");
					tool.Element = t.value("element", "");
					tool.Damage = t.value("damage", 1.0f);
					tool.Role = t.value("role", "fell");
					tool.Interval = t.value("interval", 0.0f);
					if (const auto c = t.find("craft"); c != t.end() && c->is_object())
					{
						tool.CraftAt = c->value("at", "");
						tool.After = c->value("after", "");
						if (const auto cost = c->find("cost"); cost != c->end()) tool.CraftCost = ReadCounts(*cost);
					}
					h.Tools.push_back(std::move(tool));
				}
				for (const Json& n : j.value("nodes", Json::array()))
				{
					NodeRule node;
					node.Element = n.value("element", "");
					node.Material = n.value("material", "wood");
					node.Health = n.value("health", 1.0f);
					if (const auto y = n.find("yield"); y != n.end()) node.Yield = ReadCounts(*y);
					node.Plant = n.value("plant", false);
					node.Respawn = n.value("respawn", false);
					h.Nodes.push_back(std::move(node));
				}
				if (const auto p = j.find("plant"); p != j.end() && p->is_object())
				{
					h.StumpSeconds = p->value("stumpSeconds", 20.0f);
			h.SproutSeconds = p->value("sproutSeconds", 40.0f);
					h.YoungSeconds = p->value("youngSeconds", 80.0f);
					h.PlantScale = p->value("scale", 0.7f);
					h.PlantSeed = p->value("seed", 1);
				}
				if (const auto c = j.find("cutting"); c != j.end() && c->is_object())
				{
					h.CutResource = c->value("resource", "log");
					h.CutOutput = c->value("output", "plank");
				}
				for (const char* key : { "recipes", "autoRecipes" })
				{
					for (const Json& rj : j.value(key, Json::array()))
					{
						Hands::Recipe r;
						r.Station = rj.value("station", "");
						r.Goal = rj.value("goal", "");
						r.Input = rj.value("input", "");
						r.Output = rj.value("output", "");
						r.PerInput = rj.value("perInput", 1);
						r.PerHit = rj.value("perHit", 1);
						r.Seconds = rj.value("seconds", 0.0f);
						(std::string(key) == "recipes" ? h.Recipes : h.AutoRecipes).push_back(r);
					}
				}
				if (const auto sw = j.find("sawing"); sw != j.end() && sw->is_object())
				{
					h.SawHealth = sw->value("health", 18.0f);
					h.SawPlanks = sw->value("planksPerLog", 3);
				}
				if (const auto p = j.find("perks"); p != j.end() && p->is_object())
				{
					h.PerkLevels = p->value("levels", 5);
					h.PerkCostGrowth = p->value("costGrowth", 3.0f);
					h.CritCap = p->value("critCap", 0.3f);
					for (const Json& tj : p->value("trees", Json::array()))
					{
						PerkTree tree;
						tree.Id = tj.value("id", "");
						tree.Tool = tj.value("tool", "");
						tree.Group = tj.value("group", "");
						tree.After = tj.value("after", "");
						for (const Json& b : tj.value("branches", Json::array())) tree.Branches.push_back(b.get<std::string>());
						if (const auto bl = tj.find("branchLabels"); bl != tj.end() && bl->is_object())
							for (const auto& [k, v] : bl->items())
								if (v.is_array() && v.size() == 2) tree.BranchLabels[k] = { v[0].get<float>(), v[1].get<float>() };
						h.Trees.push_back(std::move(tree));
					}
					for (const Json& pj : p->value("list", Json::array()))
					{
						Perk perk;
						perk.Id = pj.value("id", "");
						perk.Tree = pj.value("tree", "hands");
						perk.Growth = pj.value("growth", 0.0f);
						perk.Branch = pj.value("branch", "");
						perk.Resource = pj.value("resource", "");
						perk.Cost = pj.value("cost", 1);
						perk.Levels = pj.value("levels", h.PerkLevels);
						perk.Requires = pj.value("requires", "");
						perk.RequiresLevel = pj.value("requiresLevel", 1);
						perk.Pos = Vec2(pj, "pos", glm::vec2(0.0f));
						perk.Keystone = pj.value("keystone", false);
						if (const auto e = pj.find("effects"); e != pj.end() && e->is_object())
							for (const auto& [k, v] : e->items())
								if (v.is_number()) perk.Effects[k] = v.get<float>();
						h.Perks.push_back(std::move(perk));
					}
					for (const Json& tj : p->value("teasers", Json::array()))
						h.Teasers.push_back({ tj.value("tool", ""), Vec2(tj, "pos", glm::vec2(0.0f)) });
				}
			}

			if (std::string e = ReadJson(dir + "/stations.json", j); !e.empty()) return e;
			for (const Json& s : j.value("stations", Json::array()))
			{
				Station st;
				st.Id = s.value("id", "");
				st.Age = s.value("age", "");
				st.Output = s.value("output", "");
				for (const Json& step : s.value("steps", Json::array()))
					st.Steps.push_back({ step.value("id", ""), step.value("seconds", 0.0f) });
				Stations.push_back(std::move(st));
			}

			if (std::string e = ReadJson(dir + "/elements.json", j); !e.empty()) return e;
			if (const auto p = j.find("palette"); p != j.end() && p->is_object())
				for (const auto& [hex, name] : p->items())
					Palette[hex] = name.is_string() ? name.get<std::string>() : "";
			const Json elements = j.value("elements", Json::object());   // (a named copy: items() of a temporary would dangle)
			for (const auto& [id, e] : elements.items())
			{
				if (id.rfind("_", 0) == 0) continue;   // a "_doc" entry
				Element el;
				el.Id = id;
				el.Kind = e.value("kind", "");
				if (const auto f = e.find("footprint"); f != e.end() && f->is_array() && f->size() == 2) el.Footprint = { (*f)[0].get<float>(), (*f)[1].get<float>() };
				el.Height = e.value("height", 1.0f);
				el.Obstacle = e.value("obstacle", 0.0f);
				el.Big = e.value("big", false);
				el.SitsLow = e.value("sitsLow", false);
				for (const Json& p : e.value("parts", Json::array()))
				{
					ElementPart part;
					part.Model = p.value("model", "");
					part.Position = Vec3(p, "pos", glm::vec3(0.0f));
					part.Rotation = Vec3(p, "rot", glm::vec3(0.0f));
					part.Fill = p.value("fill", 1.0f);
					if (const auto m = p.find("motion"); m != p.end() && m->is_object())
					{
						part.Move.Type = m->value("type", "");
						part.Move.Axis = Vec3(*m, "axis", glm::vec3(0.0f, 1.0f, 0.0f));
						part.Move.Rate = m->value("rpm", 0.0f);
						part.Move.Period = m->value("period", 1.0f);
						part.Move.Amplitude = m->value("amplitude", 0.0f);
						part.Move.Phase = m->value("phase", 0.0f);
					}
					el.Parts.push_back(std::move(part));
				}
				Elements[id] = std::move(el);
			}

			if (std::string e = ReadJson(dir + "/layout.json", j); !e.empty()) return e;
			for (const Json& p : j.value("placements", Json::array()))
			{
				const glm::vec2 w = PlanToWorld({ p.value("x", 0.0f), p.value("y", 0.0f) });
				Layout.push_back({ p.value("element", ""), p.value("zone", ""), w.x, w.y, p.value("yaw", 0.0f), p.value("scale", 1.0f), p.value("fill", -1.0f) });
			}
		}
		catch (const std::exception& e)
		{
			return std::string("incremental content: ") + e.what();
		}
		return Check();
	}

	std::string Content::Check() const
	{
		const IslandDesc& is = Island;
		if (is.Resolution < 17 || is.Size <= 0.0f) return "island.json: size and resolution must be positive (resolution >= 17)";
		if (is.Coast.size() < 3) return "island.json: the coast needs at least 3 points";
		for (const glm::vec2& c : is.Coast)
			if (std::abs(c.x - is.Center.x) > is.Size * 0.5f - 10.0f || std::abs(c.y - is.Center.y) > is.Size * 0.5f - 10.0f)
				return "island.json: the coast does not fit in the heightmap with 10 m of sea round it";
		if (is.Zones.empty()) return "island.json: no zones";
		std::set<std::string> zones;
		for (const Zone& z : is.Zones)
		{
			if (z.Id.empty() || !zones.insert(z.Id).second) return "island.json: empty or repeated zone id '" + z.Id + "'";
			if (z.Radii.x <= 0.0f || z.Radii.y <= 0.0f || z.Edge <= 0.0f) return "island.json: zone " + z.Id + " needs positive radii (half sizes for a rect) and edge";
			if (z.Shoal < 0.0f || z.Shoal > 1.0f) return "island.json: zone " + z.Id + " needs a shoal in [0, 1]";
			if (z.Rect && (z.Corner < 0.0f || z.Rough < 0.0f || z.Island)) return "island.json: rect zone " + z.Id + " needs corner and rough >= 0 and cannot be an island";
			if (z.Height < is.SeaLevel || z.Height2 < is.SeaLevel) return "island.json: zone " + z.Id + " lies under the sea";
		}
		for (const Path& path : is.Paths)
			if (path.Id.empty() || path.Points.size() < 2) return "island.json: path '" + path.Id + "' needs an id and two points";
		if (is.Paths.empty()) return "island.json: no paths (the climb)";

		std::set<std::string> ages;
		for (const Age& a : Ages)
		{
			if (a.Id.empty() || !ages.insert(a.Id).second) return "ages.json: empty or repeated age id '" + a.Id + "'";
			if (a.Resource.empty() || a.Goal.empty() || a.GoalCost <= 0) return "ages.json: age " + a.Id + " needs a resource, a goal and a positive goal cost";
			if (!a.Hito.empty() && !FindHito(a.Hito)) return "ages.json: age " + a.Id + " names an unknown hito " + a.Hito;
		}
		if (Ages.size() != 6) return "ages.json: v1 has six ages (GDD 4), found " + std::to_string(Ages.size());
		std::set<std::string> hitos;
		for (const Hito& h : Econ.Hitos)
		{
			if (h.Id.empty() || !hitos.insert(h.Id).second) return "economy.json: empty or repeated hito id '" + h.Id + "'";
			if (!FindAge(h.Age)) return "economy.json: hito " + h.Id + " names an unknown age " + h.Age;
			if (h.Cost.empty()) return "economy.json: hito " + h.Id + " has no cost";
			if (h.WorkSeconds <= 0.0f) return "economy.json: hito " + h.Id + " needs its workSeconds (how long its work takes once paid)";
			if (!h.After.empty() && !Econ.FindGoal(h.After)) return "economy.json: hito " + h.Id + " is offered after an unknown goal " + h.After;
			for (const auto& [res, n] : h.Cost)
				if (n <= 0) return "economy.json: hito " + h.Id + " costs nothing of " + res;
		}
		auto knownHito = [&](const std::string& id) { return id.empty() || hitos.count(id) > 0; };
		for (const Zone& z : is.Zones)
			if (!knownHito(z.Opens)) return "island.json: zone " + z.Id + " opens with an unknown hito " + z.Opens;
		for (const Feature& c : is.Caves)
			if (c.Id.empty() || !knownHito(c.Opens)) return "island.json: cave '" + c.Id + "' needs an id and a known hito";
		for (const Feature& p : is.Passes)
		{
			if (!hitos.count(p.Id)) return "island.json: pass '" + p.Id + "' is not a hito of economy.json";
			if (p.Steps < 0 || (p.Steps > 0 && p.StepSpacing <= 0.0f)) return "island.json: pass " + p.Id + " needs steps >= 0 and a positive stepSpacing";
		}
		for (const Hito& h : Econ.Hitos)
		{
			bool hasPass = false;
			for (const Feature& p : is.Passes) hasPass |= p.Id == h.Id;
			if (!hasPass) return "island.json: hito " + h.Id + " has no pass (where its work stands)";
		}

		if (Econ.RepeatCostGrowth < 1.0f) return "economy.json: repeatCostGrowth below 1";
		if (Econ.OfflineRate < 0.0f || Econ.OfflineRate > 1.0f || Econ.OfflineMaxHours < 0.0f) return "economy.json: offline rate in [0, 1] and hours >= 0";
		if (Econ.Goals.empty()) return "economy.json: no goals";
		for (const Goal& g : Econ.Goals)
			if (g.Id.empty() || g.Resource.empty() || g.Amount <= 0) return "economy.json: goal '" + g.Id + "' needs a resource and a positive amount";

		std::set<std::string> machines;
		for (const Machine& m : Machines)
		{
			if (m.Id.empty() || !machines.insert(m.Id).second) return "machines.json: empty or repeated id '" + m.Id + "'";
			if (!ages.count(m.Age)) return "machines.json: " + m.Id + " names an unknown age " + m.Age;
			if (m.Removes.empty()) return "machines.json: " + m.Id + " must say which manual work it removes";
			if (m.Cost.empty()) return "machines.json: " + m.Id + " has no cost";
			if (m.Layer < 1 || m.Layer > 5) return "machines.json: " + m.Id + " layer must be 1-5 (GDD 5)";
		}
		if (Machines.size() != 14) return "machines.json: v1 has 14 automations (GDD 5), found " + std::to_string(Machines.size());

		for (const Station& s : Stations)
		{
			if (s.Id.empty() || !ages.count(s.Age)) return "stations.json: station '" + s.Id + "' needs an id and a known age";
			const size_t most = s.Id == "coin_strike" ? 4 : 3;   // GDD 4: at most 3 steps; the coin strike is the one with 4 micro-steps
			if (s.Steps.empty() || s.Steps.size() > most) return "stations.json: " + s.Id + " has " + std::to_string(s.Steps.size()) + " steps (1-" + std::to_string(most) + ")";
			for (const StationStep& st : s.Steps)
				if (st.Seconds <= 0.0f) return "stations.json: " + s.Id + " step " + st.Id + " needs a positive time";
		}

		for (const auto& [id, e] : Elements)
		{
			static const std::set<std::string> kinds{ "node", "station", "machine", "building", "pile", "tool", "prop" };
			if (!kinds.count(e.Kind)) return "elements.json: " + id + " has an unknown kind '" + e.Kind + "'";
			if (e.Footprint.x <= 0.0f || e.Footprint.y <= 0.0f || e.Height <= 0.0f) return "elements.json: " + id + " needs a positive footprint and height (rule 5)";
			if (e.Parts.empty()) return "elements.json: " + id + " has no parts";
			for (const ElementPart& p : e.Parts)
			{
				if (p.Model.empty()) return "elements.json: " + id + " has a part without model";
				if (!IsKnownMotion(p.Move.Type)) return "elements.json: " + id + " part " + p.Model + " has an unknown motion '" + p.Move.Type + "'";
				if (p.Move.Type == "spin" ? p.Move.Rate == 0.0f : (!p.Move.Type.empty() && p.Move.Period <= 0.0f)) return "elements.json: " + id + " part " + p.Model + ": a spin needs rpm, the others a positive period";
			}
			if (e.Kind == "machine" && !e.Moves()) return "elements.json: machine " + id + " has no moving part (rule 7)";
			// the loop's nodes stand at their centre's ground (Game, NodeBase): only the still elements may sit low
			if (e.SitsLow && Hand.FindNode(id)) return "elements.json: " + id + " is a node of hands.json and cannot sit low";
		}
		for (const Placement& p : Layout)
		{
			if (!FindElement(p.Element)) return "layout.json: unknown element '" + p.Element + "'";
			const Zone* z = Island.FindZone(p.Zone);
			if (!z) return "layout.json: " + p.Element + " stands in an unknown zone '" + p.Zone + "'";
			const float out = z->Outside(WorldToPlan(p.X, p.Z));
			if (out > 6.0f) return "layout.json: " + p.Element + " stands " + std::to_string(out) + " m outside its zone " + p.Zone;
		}

		// hands.json
		const Hands& h = Hand;
		if (h.HitSeconds <= 0.0f || h.CritMultiplier < 1.0f || h.Reach <= 0.0f || h.CarrySpeed <= 0.0f || h.WalkSpeed <= 0.0f || h.RunSpeed < h.WalkSpeed || h.FallSeconds < 0.0f)
			return "hands.json: hitSeconds, reach and the speeds positive (running no slower than walking), critMultiplier at least 1";
		if (!h.FindTool("hands")) return "hands.json: the bare hands are a tool (id 'hands')";
		std::set<std::string> tools;
		for (const Tool& t : h.Tools)
		{
			if (t.Id.empty() || !tools.insert(t.Id).second) return "hands.json: empty or repeated tool id '" + t.Id + "'";
			if (t.Damage <= 0.0f) return "hands.json: tool " + t.Id + " needs a positive damage";
			if (!t.Element.empty() && !FindElement(t.Element)) return "hands.json: tool " + t.Id + " is held as an unknown element " + t.Element;
			if (!t.CraftAt.empty() && (!FindElement(t.CraftAt) || t.CraftCost.empty())) return "hands.json: tool " + t.Id + " is made at an unknown station or costs nothing";
			if (!t.After.empty() && !Econ.FindGoal(t.After)) return "hands.json: tool " + t.Id + " is made after an unknown goal " + t.After;
			if ((t.Role != "fell" && t.Role != "saw") || t.Interval < 0.0f) return "hands.json: tool " + t.Id + " needs the role fell or saw and an interval >= 0";
		}
		std::set<std::string> nodes;
		for (const NodeRule& n : h.Nodes)
		{
			if (!FindElement(n.Element) || !nodes.insert(n.Element).second) return "hands.json: node '" + n.Element + "' is not an element or is repeated";
			if (n.Health <= 0.0f || n.Yield.empty()) return "hands.json: node " + n.Element + " needs health and a yield";
		}
		if (h.SproutSeconds <= 0.0f || h.YoungSeconds <= 0.0f || h.PlantScale <= 0.0f || h.PlantSeed < 1) return "hands.json: planting needs positive times, scale and seed";
		if (h.Recipes.empty()) return "hands.json: the mill needs its recipes";
		for (const Hands::Recipe& r : h.Recipes)
			if (!FindElement(r.Station) || r.Input.empty() || r.Output.empty() || r.PerInput < 1 || r.Seconds < 0.0f)
				return "hands.json: recipe at " + r.Station + " needs a known station, an input, an output, a count and its seconds";
		for (const Goal& g : Econ.Goals)
			if (!g.Follows.empty() && (!Econ.FindGoal(g.Follows) || !Econ.FindGoal(g.Follows)->Placed)) return "economy.json: goal " + g.Id + " follows " + g.Follows + ", not a placed goal";
		for (const Hands::Recipe& r : h.AutoRecipes)
			if (!Econ.FindGoal(r.Goal) || r.Input.empty() || r.Output.empty() || r.PerInput < 1 || r.Seconds <= 0.0f)
				return "hands.json: auto recipe of " + r.Goal + " needs a known goal, an input, an output and its seconds";
		if (h.PerkLevels < 1 || h.PerkCostGrowth < 1.0f || h.CritCap < 0.0f || h.CritCap > 1.0f)
			return "hands.json: perks need levels, costGrowth >= 1 and critCap in [0, 1]";
		static const std::set<std::string> stats{ "damage", "speed", "walk", "carry", "crit", "load", "seed", "grow", "sale", "haul", "autoPlant",
			"window", "streak", "carryFree", "plankSale", "cones", "crack", "chain", "base", "critPower", "critFell", "double", "nutSale", "logChance",
			"smallCones", "sawPlanks", "beatPower", "streakBonus",
			"fellers", "carriers", "planters", "botSpeed", "botDamage", "botCarry", "luckyCoin", "fortune", "golden" };
		if (h.SawHealth <= 0.0f || h.SawPlanks < 1) return "hands.json: sawing needs a health and planks";
		std::set<std::string> trees;
		for (const PerkTree& t : h.Trees)
		{
			if (t.Id.empty() || !trees.insert(t.Id).second || t.Branches.empty()) return "hands.json: empty or repeated perk tree '" + t.Id + "', or without branches";
			if (!t.Tool.empty() && !h.FindTool(t.Tool)) return "hands.json: perk tree " + t.Id + " of an unknown tool " + t.Tool;
			if (!t.After.empty() && !Econ.FindGoal(t.After)) return "hands.json: perk tree " + t.Id + " opens after an unknown goal " + t.After;
		}
		std::set<std::string> perks;
		for (const Perk& p : h.Perks)
		{
			if (p.Id.empty() || !perks.insert(p.Id).second) return "hands.json: empty or repeated perk id '" + p.Id + "'";
			const PerkTree* tree = h.FindTree(p.Tree);
			if (!tree) return "hands.json: perk " + p.Id + " is in an unknown tree " + p.Tree;
			if (std::find(tree->Branches.begin(), tree->Branches.end(), p.Branch) == tree->Branches.end()) return "hands.json: perk " + p.Id + " is in a branch its tree has not: " + p.Branch;
			if (p.Growth != 0.0f && p.Growth < 1.0f) return "hands.json: perk " + p.Id + " gets cheaper with its levels";
			if (p.Resource.empty() || p.Cost < 1 || p.Effects.empty() || p.Levels < 1) return "hands.json: perk " + p.Id + " needs a resource, a cost, levels and effects";
			// the graph: a perk hangs from one listed before it (so there are no cycles), at a level that perk has
			if (!p.Requires.empty())
			{
				const Perk* parent = h.FindPerk(p.Requires);
				if (!parent || !perks.count(p.Requires) || p.Requires == p.Id) return "hands.json: perk " + p.Id + " hangs from " + p.Requires + ", which is not listed before it";
				if (p.RequiresLevel < 1 || p.RequiresLevel > parent->Levels) return "hands.json: perk " + p.Id + " needs a level of " + p.Requires + " it does not have";
				if (parent->Tree != p.Tree) return "hands.json: perk " + p.Id + " hangs from " + p.Requires + ", of another tree";
			}
			for (const auto& [stat, v] : p.Effects)
				if (!stats.count(stat)) return "hands.json: perk " + p.Id + " has an unknown effect " + stat;
		}
		if (h.TimingWindow < 0.0f || h.TimingMultiplier < 1.0f || h.StreakBonus < 0.0f || h.StreakCap < 1) return "hands.json: timing needs a window, multiplier >= 1, a streak bonus and cap";
		if (!h.CrackElement.empty() && (!FindElement(h.CrackElement) || h.CrackHealth <= 0.0f || h.CrackOutputPer < 1)) return "hands.json: cracking needs a known element, health and output";
		if (h.FortuneMultiplier < 1.0f || h.LuckyCoins < 1 || h.GoldenCoins < 1) return "hands.json: luck needs a fortune x >= 1 and positive coins";
		if (!Econ.FindGoal(h.BotHome) || h.BotSpeed <= 0.0f || h.BotDamage <= 0.0f || h.BotInterval <= 0.0f || h.BotReach <= 0.0f || h.BotCarry < 1)
			return "hands.json: helpers need a home goal, speed, damage, interval, reach and carry";
		if (!h.ChuteElement.empty() && (!FindElement(h.ChuteElement) || h.ChuteSeconds <= 0.0f)) return "hands.json: the chute needs a known element and its seconds";
		{
			// a higher chute rolls into one built before it
			const auto goalOf = [&](const std::string& element) { for (size_t i = 0; i < Econ.Goals.size(); ++i) if (Econ.Goals[i].Unlocks == element) return static_cast<int>(i); return -1; };
			for (const Hands::ChuteDef& c : h.Chutes)
			{
				if (c.To.empty()) continue;
				if (!FindElement(c.Element) || !h.FindChute(c.To) || c.Seconds <= 0.0f) return "hands.json: higher chute " + c.Element + " needs a known element, a chute below and its seconds";
				if (goalOf(c.Element) < 0 || goalOf(c.To) < 0 || goalOf(c.To) > goalOf(c.Element)) return "hands.json: higher chute " + c.Element + " must be a goal after the one of " + c.To;
			}
		}
		if (!h.Flume.Element.empty())
		{
			const Hands::FlumeDef& f = h.Flume;
			const Goal* by = nullptr;
			for (const Goal& g : Econ.Goals) if (g.Unlocks == f.Element) by = &g;
			bool saws = false;
			for (const Hands::Recipe& r : h.AutoRecipes) saws |= r.Goal == f.To && r.Input == h.CutResource;
			if (!FindElement(f.Element) || !by || !saws || f.Seconds <= 0.0f || f.Line.size() < 2)
				return "hands.json: the flume needs a known element a goal builds, a goal whose auto recipe saws logs (to), its seconds and a line of 2 points or more";
			// it follows the stream: every point of its line near the stream; it starts at its mouth and ends at the saw
			for (const glm::vec2& q : f.Line)
			{
				float d = 1e9f;
				for (size_t i = 1; i < is.Stream.size(); ++i)
				{
					const glm::vec2 a = is.Stream[i - 1], ab = is.Stream[i] - a;
					const float t = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
					d = std::min(d, glm::length(q - (a + ab * t)));
				}
				if (d > 3.5f) return "hands.json: the flume's line leaves the stream (a point " + std::to_string(d) + " m from it)";
			}
			const Goal* to = Econ.FindGoal(f.To);
			for (const Placement& p : Layout)
			{
				if (p.Element == f.Element && glm::length(WorldToPlan(p.X, p.Z) - f.Line.front()) > 1.5f) return "hands.json: the flume's line does not start at its mouth";
				if (to && p.Element == to->Unlocks && glm::length(WorldToPlan(p.X, p.Z) - f.Line.back()) > 4.0f) return "hands.json: the flume's line does not end at " + f.To;
			}
		}
		for (const PerkTeaser& t : h.Teasers)
			if (!h.FindTool(t.Tool)) return "hands.json: perk teaser of an unknown tool " + t.Tool;
		for (const Goal& g : Econ.Goals)
		{
			if (!FindElement(g.Unlocks)) return "economy.json: goal " + g.Id + " builds an unknown element " + g.Unlocks;
			// the goals are played in order: each one's site must stand where the player can walk from the start, or where its hito opens
			if (!g.Hito.empty() && !FindHito(g.Hito)) return "economy.json: goal " + g.Id + " waits for an unknown hito " + g.Hito;
			for (const Placement& p : Layout)
				if (p.Element == g.Unlocks)
					if (const Zone* z = Island.FindZone(p.Zone); z && !z->Opens.empty() && z->Opens != g.Hito)
						return "economy.json: goal " + g.Id + " stands in " + p.Zone + ", closed until " + z->Opens;
			if (!g.Replaces.empty() && !FindElement(g.Replaces)) return "economy.json: goal " + g.Id + " replaces an unknown element " + g.Replaces;
		}
		for (const Economy::Generator& g : Econ.Generators)
			if (g.Id.empty() || g.Cost <= 0.0 || g.PerSecond <= 0.0 || (!Econ.FindGoal(g.After) && !FindHito(g.After)) || (!g.Bot.empty() && g.Bot != "feller" && g.Bot != "carrier" && g.Bot != "planter"))
				return "economy.json: generator '" + g.Id + "' needs a cost, coins a second, a known goal or hito to open it and a known bot";
		if (!Econ.Generators.empty() && (Econ.GenGrowth <= 1.0 || Econ.GenMilestoneFactor < 1.0 || !Hand.FindTree(Econ.GeneratorTab)))
			return "economy.json: the generators need a growth over 1, a milestone factor and a known tab";
		for (const Economy::Step& st : Econ.Steps)
		{
			static const std::set<std::string> kinds{ "carry", "earned", "perks", "felled", "crafted", "goal", "hito" };
			if (st.Id.empty() || !kinds.count(st.Kind)) return "economy.json: step '" + st.Id + "' needs an id and a known kind";
			if (st.Kind == "goal" ? !Econ.FindGoal(st.Target) : st.Kind == "hito" ? !FindHito(st.Target) : st.Amount < 1)
				return "economy.json: step " + st.Id + " needs a known goal or hito, or an amount";
			if (st.Kind != "goal" && st.Kind != "hito" && st.Text.empty()) return "economy.json: step " + st.Id + " needs its text";
			if (!st.At.empty() && !FindElement(st.At)) return "economy.json: step " + st.Id + " marks an unknown element " + st.At;
		}
		if (!Econ.SaleElement.empty())
		{
			if (!FindElement(Econ.SaleElement) || Econ.SalePrices.empty() || Econ.SalePlanks < 1) return "economy.json: the sale needs a known element, prices and planksPerUse";
			for (const auto& [res, coins] : Econ.SalePrices)
				if (coins < 1) return "economy.json: " + res + " sells for nothing";
			for (const Economy::SaleItem& it : Econ.SaleItems)
				if (!Econ.SalePrices.count(it.Resource) || it.PerUse < 0) return "economy.json: the box takes " + it.Resource + ", which has no price";
		}
		// the one load: logs and planks are carried, and a log must fit in empty arms
		{
			const auto w = [&](const std::string& r) { const auto it = Econ.CarryWeight.find(r); return it == Econ.CarryWeight.end() ? 0 : it->second; };
			if (w(Hand.CutResource) < 1 || w(Hand.CutOutput) < 1 || Econ.CarryCapacity < w(Hand.CutResource))
				return "economy.json: carry needs a weight for " + Hand.CutResource + " and " + Hand.CutOutput + ", and a capacity that takes one " + Hand.CutResource;
		}
		return "";
	}

	const Economy::Generator* Economy::FindGenerator(const std::string& id) const
	{
		for (const Generator& g : Generators) if (g.Id == id) return &g;
		return nullptr;
	}

	const Goal* Economy::FindGoal(const std::string& id) const
	{
		for (const Goal& g : Goals) if (g.Id == id) return &g;
		return nullptr;
	}

	const Age* Content::FindAge(const std::string& id) const
	{
		for (const Age& a : Ages) if (a.Id == id) return &a;
		return nullptr;
	}

	const Hito* Content::FindHito(const std::string& id) const
	{
		for (const Hito& h : Econ.Hitos) if (h.Id == id) return &h;
		return nullptr;
	}

	const Element* Content::FindElement(const std::string& id) const
	{
		const auto it = Elements.find(id);
		return it == Elements.end() ? nullptr : &it->second;
	}

	std::vector<Placement> FeaturePlacements(const Content& content, const std::function<float(float, float)>& ground)
	{
		std::vector<Placement> out;
		auto yawOf = [](float facing) { const float f = glm::radians(facing); return glm::degrees(std::atan2(std::cos(f), -std::sin(f))); };
		auto add = [&](const char* element, const Feature& f, glm::vec2 offset, const std::string& hito = std::string())
		{
			if (!content.FindElement(element)) return;
			const float f0 = glm::radians(f.Facing);
			const glm::vec2 dir{ std::cos(f0), std::sin(f0) }, side{ -dir.y, dir.x };
			const glm::vec2 w = PlanToWorld(f.At + dir * offset.y + side * offset.x);
			out.push_back({ element, "", w.x, w.y, yawOf(f.Facing), 1.0f, -1.0f, hito });
		};
		for (const Feature& c : content.Island.Caves) add("cave_mouth", c, { 0.0f, 0.0f });
		// a hito may close more than one pass (hito 2: the cave and the vega path); its pillar stands at the first
		std::set<std::string> pillars;
		for (const Feature& p : content.Island.Passes)
		{
			add("rubble_pass", p, { 0.0f, 0.0f }, p.Id);
			// the hito's work: log steps along the path through the pass, facing along it (they go in as the rubble goes down)
			if (p.Steps > 0 && content.FindElement("pass_step"))
			{
				const Path* best = nullptr;
				size_t seg = 0;
				float bestD = 1e9f, along = 0.0f;
				for (const Path& path : content.Island.Paths)
				{
					float walked = 0.0f;
					for (size_t i = 1; i < path.Points.size(); ++i)
					{
						const glm::vec2 a = path.Points[i - 1].At, ab = path.Points[i].At - a;
						const float t = std::clamp(glm::dot(p.At - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
						const float d = glm::length(p.At - (a + ab * t));
						if (d < bestD) { bestD = d; best = &path; seg = i; along = walked + t * glm::length(ab); }
						walked += glm::length(ab);
					}
				}
				for (int k = 0; best && k < p.Steps; ++k)
				{
					float s = std::clamp(along + (static_cast<float>(k) - 0.5f * static_cast<float>(p.Steps - 1)) * p.StepSpacing, 0.0f, best->Length());
					for (size_t i = 1; i < best->Points.size(); ++i)
					{
						const glm::vec2 a = best->Points[i - 1].At, ab = best->Points[i].At - a;
						const float l = glm::length(ab);
						if (s > l && i + 1 < best->Points.size()) { s -= l; continue; }
						const glm::vec2 q = a + ab * std::clamp(s / std::max(l, 1e-6f), 0.0f, 1.0f), w = PlanToWorld(q);
						out.push_back({ "pass_step", "", w.x, w.y, yawOf(glm::degrees(std::atan2(ab.y, ab.x))), 1.0f, -1.0f, p.Id });
						break;
					}
				}
				(void)seg;
			}
			if (!pillars.insert(p.Id).second) continue;
			// the pillar beside the pass, off the path: the first spot whose ground is level under it (a pass is often a gate with drops
			// on both sides, and the pillar hung over one of them)
			glm::vec2 best{ 2.6f, 1.2f };
			if (const Element* pillar = content.FindElement("hito_pillar"); pillar && ground)
			{
				const glm::vec2 spots[] = { { 2.6f, 1.2f }, { -2.6f, 1.2f }, { 2.6f, -1.2f }, { -2.6f, -1.2f }, { 2.6f, 2.4f }, { -2.6f, 2.4f },
					{ 2.6f, -2.4f }, { -2.6f, -2.4f }, { 2.6f, 3.6f }, { -2.6f, 3.6f }, { 2.6f, -3.6f }, { -2.6f, -3.6f } };
				const float f0 = glm::radians(p.Facing), r = 0.5f * std::max(pillar->Footprint.x, pillar->Footprint.y);
				const glm::vec2 dir{ std::cos(f0), std::sin(f0) }, side{ -dir.y, dir.x };
				// off every walked path (the pass's own route turns back behind it): its obstacle must not stand on the walk
				auto pathDistance = [&](glm::vec2 q)
				{
					float d = 1e9f;
					for (const Path& path : content.Island.Paths)
						for (size_t i = 1; i < path.Points.size(); ++i)
						{
							const glm::vec2 a = path.Points[i - 1].At, ab = path.Points[i].At - a;
							const float t = std::clamp(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
							d = std::min(d, glm::length(q - (a + ab * t)));
						}
					return d;
				};
				const float clear = 0.5f * content.Island.PathWidth + r + 0.4f;
				float flattest = 1e9f;
				for (const glm::vec2 o : spots)
				{
					if (pathDistance(p.At + dir * o.y + side * o.x) < clear) continue;
					const glm::vec2 w = PlanToWorld(p.At + dir * o.y + side * o.x);
					const float h = ground(w.x, w.y);
					float drop = 0.0f;
					for (const glm::vec2 c : { glm::vec2(r, r), glm::vec2(-r, r), glm::vec2(r, -r), glm::vec2(-r, -r) }) drop = std::max(drop, std::fabs(ground(w.x + c.x, w.y + c.y) - h));
					if (drop < flattest - 0.02f) { flattest = drop; best = o; }
					if (drop < 0.12f) break;
				}
			}
			add("hito_pillar", p, best, p.Id);
		}
		return out;
	}

	float FlumeRun::Length() const
	{
		float l = 0.0f;
		for (size_t i = 1; i < Line.size(); ++i) l += glm::length(Line[i] - Line[i - 1]);
		return l;
	}

	FlumeRun BuildFlumeRun(const Content& content, const std::function<float(float, float)>& ground)
	{
		FlumeRun run;
		const Hands::FlumeDef& f = content.Hand.Flume;
		if (f.Line.size() < 2 || !ground) return run;
		// the ends: the mouth's spout over its ground, the head of the water saw's chute (its frame's chute, 2.86 m over its base)
		constexpr float kSpout = 0.8f, kClear = 0.45f, kSawChute = 2.86f, kStep = 1.5f;
		const Goal* to = content.Econ.FindGoal(f.To);
		float sawBase = -1e9f;
		for (const Placement& p : content.Layout)
			if (to && p.Element == to->Unlocks) sawBase = ground(p.X, p.Z);
		// the line every ~1.5 m
		std::vector<glm::vec2> pts;
		for (size_t i = 1; i < f.Line.size(); ++i)
		{
			const glm::vec2 a = PlanToWorld(f.Line[i - 1]), b = PlanToWorld(f.Line[i]);
			const int n = std::max(1, static_cast<int>(std::ceil(glm::length(b - a) / kStep)));
			for (int k = 0; k < n; ++k) pts.push_back(a + (b - a) * (static_cast<float>(k) / static_cast<float>(n)));
		}
		pts.push_back(PlanToWorld(f.Line.back()));
		std::vector<float> arc(pts.size(), 0.0f);
		for (size_t i = 1; i < pts.size(); ++i) arc[i] = arc[i - 1] + glm::length(pts[i] - pts[i - 1]);
		const float top = ground(pts.front().x, pts.front().y) + kSpout;
		const float bottom = sawBase > -1e8f ? sawBase + kSawChute : ground(pts.back().x, pts.back().y) + 1.0f;
		std::vector<float> h(pts.size());
		for (size_t i = 0; i < pts.size(); ++i)
		{
			const float t = arc.back() > 0.0f ? arc[i] / arc.back() : 0.0f;
			// a steady fall from the spout to the saw, lifted over the ground where it rises (the ends keep their own heights)
			h[i] = top + (bottom - top) * t;
			if (i > 0 && i + 1 < pts.size()) h[i] = std::max(h[i], ground(pts[i].x, pts[i].y) + kClear);
		}
		// water runs down: never climbing toward the saw
		for (size_t i = pts.size() - 1; i-- > 0;) h[i] = std::max(h[i], h[i + 1]);
		for (size_t i = 0; i < pts.size(); ++i) run.Line.push_back({ pts[i].x, h[i], pts[i].y });
		// a trestle under every point where the trough stands off the ground (the spout rests on the mouth, the end on the saw's frame)
		for (size_t i = 1; i + 1 < pts.size(); ++i)
		{
			const float g = ground(pts[i].x, pts[i].y), under = h[i] - g;
			if (under < 0.3f) continue;
			const glm::vec2 d = pts[i + 1] - pts[i - 1];
			run.Legs.push_back({ { pts[i].x, g, pts[i].y }, under, std::atan2(d.x, d.y) + 1.5707963f });
		}
		return run;
	}
}
