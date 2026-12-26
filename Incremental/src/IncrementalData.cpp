#include "IncrementalData.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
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

	std::string ControllerLine(const Hands::ControllerDef& c)
	{
		char line[192];
		std::snprintf(line, sizeof line, "\"controller\": { \"stepHeight\": %.2f, \"jumpStepHeight\": %.2f, \"maxSlope\": %.2f, \"jumpSpeed\": %.2f }",
			c.StepHeight, c.JumpStepHeight, c.MaxSlope, c.JumpSpeed);
		return line;
	}

	std::string SaveControllerLine(const std::string& path, const Hands::ControllerDef& climb)
	{
		std::string text;
		{
			std::ifstream in(path, std::ios::binary);
			if (!in) return "cannot read " + path;
			text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
		}
		const size_t key = text.find("\"controller\"");
		const size_t open = key == std::string::npos ? key : text.find('{', key);
		const size_t close = open == std::string::npos ? open : text.find('}', open);
		if (close == std::string::npos) return path + " has no \"controller\": { ... } to rewrite";
		const std::string line = ControllerLine(climb);
		text.replace(key, close + 1 - key, line);
		if (nlohmann::json::parse(text, nullptr, false).is_discarded()) return "the rewritten " + path + " would not be JSON; not saved";
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		if (!out) return "cannot write " + path;
		out << text;
		return out ? std::string() : "cannot write " + path;
	}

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

	float IslandDesc::WidestPath() const
	{
		float w = PathWidth;
		for (const Path& p : Paths) w = std::max(w, WidthOf(p));
		return w;
	}

	int Economy::RepeatCost(int base, int n) const
	{
		if (n < 1) n = 1;
		return static_cast<int>(std::lround(static_cast<double>(base) * std::pow(static_cast<double>(RepeatCostGrowth), n - 1)));
	}

	const Tool* Hands::FindRole(const std::string& role) const
	{
		for (const Tool& t : Tools) if (t.Role == role) return &t;
		return nullptr;
	}

	const Tool* Hands::FindTool(const std::string& id) const
	{
		for (const Tool& t : Tools) if (t.Id == id) return &t;
		return nullptr;
	}

	const PerkBranch* Hands::FindBranch(const std::string& id) const
	{
		for (const PerkBranch& b : Branches) if (b.Id == id) return &b;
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
				path.Width = pj.value("width", 0.0f);
				path.Opens = pj.value("opens", "");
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
			if (const auto fl = j.find("flume"); fl != j.end() && fl->is_object())
				for (const Json& pt : fl->value("line", Json::array()))
					if (pt.is_array() && pt.size() == 2) is.FlumeLine.push_back({ pt[0].get<float>(), pt[1].get<float>() });
			if (const auto ch = j.find("chutes"); ch != j.end() && ch->is_object())
				for (const auto& [element, line] : ch->items())
				{
					if (!line.is_array()) continue;
					std::vector<glm::vec2>& out = is.ChuteLines[element];
					for (const Json& pt : line)
						if (pt.is_array() && pt.size() >= 2) out.push_back({ pt[0].get<float>(), pt[1].get<float>() });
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
					ec.SaleItems.push_back({ it.value("resource", ""), it.value("perUse", 0) });
				for (const Json& st : s->value("stalls", Json::array()))
					{
					Economy::Stall b{ st.value("element", ""), st.value("after", ""), {}, {}, st.value("pays", 1.0f), st.value("opened", "") };
					if (const auto c = st.find("cost"); c != st.end()) b.Cost = ReadCounts(*c);
					if (const auto c = st.find("prices"); c != st.end()) b.Prices = ReadCounts(*c);
					ec.Stalls.push_back(std::move(b));
				}
			}
			for (const Json& g : j.value("goals", Json::array()))
			{
				ec.Goals.push_back({ g.value("id", ""), g.value("resource", ""), g.value("unlocks", ""), g.value("amount", 0), g.value("replaces", ""), g.value("placed", false),
					g.value("follows", ""), g.value("hito", "") });
				Goal& goal = ec.Goals.back();
				// "cost": { "coin": 9000, "stone": 60 }: the coins are its price, the rest the materials delivered at its site
				if (const auto c = g.find("cost"); c != g.end() && c->is_object())
					for (const auto& [res, n] : ReadCounts(*c))
					{
						if (res == "coin") { goal.Resource = res; goal.Amount = n; }
						else goal.Materials[res] = n;
					}
				for (const Json& t : g.value("gives", Json::array())) if (t.is_string()) goal.Gives.push_back(t.get<std::string>());
				goal.After = g.value("after", "");
				goal.Trade = g.value("trade", "");
				goal.Since = g.value("since", "");
				goal.Held = g.value("held", "");
				goal.Work = g.value("work", false);
				goal.Works = g.value("works", 0);
				for (const Json& t : g.value("later", Json::array())) if (t.is_string()) goal.Later.push_back(t.get<std::string>());
				if (const auto pv = g.find("provides"); pv != g.end() && pv->is_object())
					for (const auto& [k, v] : pv->items()) if (v.is_number()) goal.Provides[k] = v.get<float>();
			}
			for (const Json& w : j.value("works", Json::array()))
				ec.Works.push_back({ w.value("id", ""), w.value("kind", ""), w.value("target", w.value("id", "")), w.value("after", ""), w.value("trade", ""), w.value("opens", "") });
			if (const auto t = j.find("trades"); t != j.end() && t->is_object())
			{
				ec.TradeDiscount = t->value("discount", 0.0f);
				ec.TradeAfter = t->value("after", "");
				for (const Json& one : t->value("list", Json::array()))
					ec.Trades.push_back({ one.value("id", ""), one.value("branches", std::vector<std::string>{}), one.value("bots", false), one.value("botSpeed", 1.0f) });
			}
			if (const auto h = j.find("hitos"); h != j.end() && h->is_object())
				for (const Json& hj : h->value("list", Json::array()))
				{
					Hito hito;
					hito.Id = hj.value("id", "");
					hito.Age = hj.value("age", "");
					if (const auto c = hj.find("cost"); c != hj.end()) hito.Cost = ReadCounts(*c);
					hito.After = hj.value("after", "");
					hito.Takes = hj.value("takes", std::vector<std::string>{});
					hito.Pays = hj.value("pays", 1.0f);
					hito.WorkSeconds = hj.value("workSeconds", 0.0f);
					ec.Hitos.push_back(std::move(hito));
				}
			if (const auto bj = j.find("bots"); bj != j.end() && bj->is_object())
			{
				ec.BotGrowth = bj->value("growth", 1.9);
				for (const Json& k : bj->value("kinds", Json::array()))
				{
					ec.BotKinds.push_back({ k.value("id", ""), k.value("after", ""), k.value("capStat", ""), k.value("element", ""), k.value("cost", 0.0) });
					ec.BotKinds.back().Cap = k.value("cap", 0);
				}
				if (const auto pj = bj->find("posts"); pj != bj->end() && pj->is_object())
				{
					ec.PostElement = pj->value("element", ec.PostElement);
					for (const Json& pt : pj->value("spots", Json::array()))
						if (pt.is_array() && pt.size() == 2) ec.PostSpots.push_back({ pt[0].get<float>(), pt[1].get<float>() });
					if (const auto q = pj->find("queueAt"); q != pj->end() && q->is_array() && q->size() == 2) ec.PostQueueAt = { (*q)[0].get<float>(), (*q)[1].get<float>() };
					for (const Json& p : pj->value("list", Json::array()))
					{
						Economy::BotPost post;
						post.Id = p.value("id", "");
						post.Zone = p.value("zone", "");
						post.After = p.value("after", "");
						post.Cost = p.value("cost", 0.0);
						post.Slots = p.value("slots", 2);
						for (const Json& k : p.value("kinds", Json::array())) if (k.is_string()) post.Kinds.push_back(k.get<std::string>());
						ec.BotPosts.push_back(std::move(post));
					}
				}
			}
			for (const Json& c : j.value("keyCurve", Json::array()))
				ec.KeyCurve.push_back({ c.value("id", ""), c.value("coin", 0.0), c.value("reserved", false) });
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
				if (const auto cj = j.find("controller"); cj != j.end() && cj->is_object())
				{
					h.Controller.StepHeight = cj->value("stepHeight", h.Controller.StepHeight);
					h.Controller.JumpStepHeight = cj->value("jumpStepHeight", h.Controller.JumpStepHeight);
					h.Controller.MaxSlope = cj->value("maxSlope", h.Controller.MaxSlope);
					h.Controller.JumpSpeed = cj->value("jumpSpeed", h.Controller.JumpSpeed);
				}
				if (const auto cj = j.find("chain"); cj != j.end() && cj->is_object())
				{
					h.ChainRadius = cj->value("radius", h.ChainRadius);
					h.ChainChance = cj->value("chance", h.ChainChance);
				}
				if (const auto tm = j.find("timing"); tm != j.end() && tm->is_object())
				{
					h.TimingWindow = tm->value("window", 0.09f);
					h.TimingMultiplier = tm->value("multiplier", 2.0f);
					h.StreakBonus = tm->value("streakBonus", 0.15f);
					h.StreakCap = tm->value("streakCap", 2);
				}
				if (const auto ch = j.find("chute"); ch != j.end() && ch->is_object())
				{
					h.ChuteElement = ch->value("element", "");
					h.ChuteSeconds = ch->value("seconds", 7.0f);
					Hands::ChuteDef c;
					c.Element = h.ChuteElement;
					c.Seconds = h.ChuteSeconds;
					h.Chutes.push_back(c);
				}
				// T2, T3: chutes of other resources down to the box (economia-progresion-v3.md 6)
				for (const Json& cj : j.value("chutes", Json::array()))
				{
					Hands::ChuteDef c;
					c.Element = cj.value("element", "");
					c.Seconds = cj.value("seconds", 7.0f);
					c.To = cj.value("to", "box");
					c.Feeds = cj.value("feeds", false);
					c.Resources.clear();
					for (const Json& r : cj.value("resources", Json::array())) if (r.is_string()) c.Resources.push_back(r.get<std::string>());
					h.Chutes.push_back(std::move(c));
				}
				if (const auto lj = j.find("luck"); lj != j.end() && lj->is_object())
				{
					h.FortuneMultiplier = lj->value("fortuneMultiplier", h.FortuneMultiplier);
					h.GoldenMultiplier = lj->value("goldenMultiplier", h.GoldenMultiplier);
					h.SaleLuckyMultiplier = lj->value("saleLuckyMultiplier", h.SaleLuckyMultiplier);
					h.SaleJackpotMultiplier = lj->value("saleJackpotMultiplier", h.SaleJackpotMultiplier);
				}
				if (const auto bj = j.find("helpers"); bj != j.end() && bj->is_object())
				{
					h.BotHome = bj->value("home", h.BotHome);
					h.BotSpeed = bj->value("speed", h.BotSpeed);
					h.BotDamage = bj->value("damage", h.BotDamage);
					h.BotWood = bj->value("woodDamage", h.BotWood);
					h.BotInterval = bj->value("interval", h.BotInterval);
					h.BotReach = bj->value("reach", h.BotReach);
					h.BotCarry = bj->value("carry", h.BotCarry);
					h.BotCap = bj->value("cap", h.BotCap);
					h.BotBattery = bj->value("battery", h.BotBattery);
					h.BotRecharge = bj->value("recharge", h.BotRecharge);
					h.ChargerSlots = bj->value("chargerSlots", h.ChargerSlots);
					h.SoloCarry = bj->value("soloCarryFactor", h.SoloCarry);
					h.BotWoods = bj->value("woods", h.BotWoods);
					h.PickSeconds = bj->value("pickSeconds", h.PickSeconds);
					h.SawSeconds = bj->value("sawSeconds", h.SawSeconds);
					h.PlanksPerLoad = bj->value("planksPerLoad", h.PlanksPerLoad);
					h.StonesPerLoad = bj->value("stonesPerLoad", h.StonesPerLoad);
					h.LyingWarn = bj->value("lyingWarn", h.LyingWarn);
					h.BotWaitAfter = bj->value("waitAfter", h.BotWaitAfter);
					h.BotWaitLook = bj->value("waitLook", h.BotWaitLook);
					h.LogPile = bj->value("logPile", h.LogPile);
					h.PlankPile = bj->value("plankPile", h.PlankPile);
					for (const Json& pt : bj->value("spots", Json::array()))
						if (pt.is_array() && pt.size() == 2) h.ChargerSpots.push_back({ pt[0].get<float>(), pt[1].get<float>() });
					if (const auto q = bj->find("queueAt"); q != bj->end() && q->is_array() && q->size() == 2) h.QueueAt = { (*q)[0].get<float>(), (*q)[1].get<float>() };
					h.StationFloor = bj->value("stationFloor", h.StationFloor);
					h.StandTop = bj->value("standTop", h.StandTop);
					h.StandSize = bj->value("standSize", h.StandSize);
					h.StandSpots = bj->value("standSpots", h.StandSpots);
				}
				if (const auto sj = j.find("sleep"); sj != j.end() && sj->is_object())
				{
					h.BedElement = sj->value("element", h.BedElement);
					h.BedAfter = sj->value("after", h.BedAfter);
					h.SleepFade = sj->value("fade", h.SleepFade);
					h.SleepWait = sj->value("wait", h.SleepWait);
					h.NightShare = sj->value("share", h.NightShare);
					h.NightSharePerComfort = sj->value("sharePerComfort", h.NightSharePerComfort);
					h.NightCap = sj->value("capSeconds", h.NightCap);
					h.SleepRecharge = sj->value("recharge", h.SleepRecharge);
				}
				if (const auto dj = j.find("day"); dj != j.end() && dj->is_object())
					if (const std::string e = ReadDayClock(*dj, h.Day); !e.empty()) return "hands.json: day: " + e;
				if (const auto hj = j.find("house"); hj != j.end() && hj->is_object())
				{
					const auto effects = [](const Json& o, std::map<std::string, float>& out)
					{
						if (o.is_object())
							for (const auto& [k, v] : o.items())
								if (v.is_number()) out[k] = v.get<float>();
					};
					for (const Json& rj : hj->value("rooms", Json::array()))
					{
						Hands::Room room;
						room.Id = rj.value("id", "");
						room.After = rj.value("after", "");
						room.Later = rj.value("later", "");
						room.Closed = rj.value("closed", false);
						if (const auto c = rj.find("complete"); c != rj.end()) effects(*c, room.Complete);
						for (const Json& fj : rj.value("furniture", Json::array()))
						{
							Hands::Furniture f;
							f.Id = fj.value("id", "");
							f.Room = room.Id;
							f.At = fj.value("at", "");
							f.Replaces = fj.value("replaces", "");
							f.Cost = fj.value("cost", 0.0);
							f.Comfort = fj.value("comfort", 0);
							if (const auto e = fj.find("effects"); e != fj.end()) effects(*e, f.Effects);
							room.Pieces.push_back(f.Id);
							h.FurnitureList.push_back(std::move(f));
						}
						h.Rooms.push_back(std::move(room));
					}
				}
				if (const auto gj = j.find("garden"); gj != j.end() && gj->is_object())
				{
					Hands::GardenDef& gd = h.Garden;
					gd.Element = gj->value("element", "");
					gd.After = gj->value("after", "");
					for (const Json& c : gj->value("bedCosts", Json::array()))
						if (c.is_number()) gd.BedCosts.push_back(c.get<double>());
					for (const Json& cj : gj->value("crops", Json::array()))
					{
						Hands::Crop c;
						c.Id = cj.value("id", "");
						c.Stat = cj.value("stat", "");
						c.Item = cj.value("item", "");
						c.GrowSeconds = cj.value("growSeconds", c.GrowSeconds);
						c.Yield = cj.value("yield", c.Yield);
						c.Power = cj.value("power", c.Power);
						c.Seconds = cj.value("seconds", c.Seconds);
						for (const Json& s : cj.value("stages", Json::array())) if (s.is_number()) c.Stages.push_back(s.get<float>());
						for (const Json& m : cj.value("models", Json::array())) if (m.is_string()) c.Models.push_back(m.get<std::string>());
						gd.Crops.push_back(std::move(c));
					}
					if (const auto kj = gj->find("kitchen"); kj != gj->end() && kj->is_object())
					{
						gd.KitchenElement = kj->value("element", "");
						gd.DishPower = kj->value("dishPower", gd.DishPower);
						gd.DishSeconds = kj->value("dishSeconds", gd.DishSeconds);
					}
					if (const auto kj = gj->find("gardener"); kj != gj->end() && kj->is_object())
					{
						gd.Gardener = kj->value("bot", "");
						gd.GardenerSeconds = kj->value("seconds", gd.GardenerSeconds);
						gd.GardenerKeep = kj->value("keep", 0);
						gd.GardenerLoad = kj->value("load", gd.GardenerLoad);
						if (gd.GardenerSeconds <= 0.0f || gd.GardenerLoad < 1 || gd.GardenerKeep < 0) return "hands.json: the gardener needs its seconds and its load, and to keep no less than nothing";
					}
					for (const Json& aj : gj->value("automation", Json::array()))
						if (aj.is_object()) gd.Automation.push_back({ aj.value("id", ""), aj.value("kind", ""), aj.value("after", "") });
				}
				if (const auto fj = j.find("flume"); fj != j.end() && fj->is_object())
				{
					h.Flume.Element = fj->value("element", "");
					h.Flume.To = fj->value("to", "");
					h.Flume.Seconds = fj->value("seconds", 10.0f);
					for (const Json& pt : fj->value("line", Json::array()))
						if (pt.is_array() && pt.size() == 2) h.Flume.Line.push_back({ pt[0].get<float>(), pt[1].get<float>() });
				}
				if (!Island.FlumeLine.empty()) h.Flume.Line = Island.FlumeLine;   // (island.json owns the geography)
				for (const Json& t : j.value("tools", Json::array()))
				{
					Tool tool;
					tool.Id = t.value("id", "");
					tool.Element = t.value("element", "");
					tool.Damage = t.value("damage", 1.0f);
					tool.Role = t.value("role", "fell");
					tool.Interval = t.value("interval", 0.0f);
					if (const auto r = t.find("reap"); r != t.end() && r->is_object())
					{
						tool.ReapBeds = r->value("beds", 0.0f);
						tool.ReapTufts = r->value("tufts", 0.0f);
						tool.ReapExtra = r->value("extra", 0);
					}
					if (const auto m = t.find("mult"); m != t.end() && m->is_object())
						for (const auto& [k, v] : m->items())
							if (v.is_number()) tool.Mult[k] = v.get<float>();
					if (const auto c = t.find("craft"); c != t.end() && c->is_object())
					{
						tool.CraftAt = c->value("at", "");
						tool.After = c->value("after", "");
						if (const auto cost = c->find("cost"); cost != c->end()) tool.CraftCost = ReadCounts(*cost);
					}
					tool.TierAt = t.value("tierAt", tool.CraftAt);
					for (const Json& k : t.value("tiers", Json::array()))
					{
						ToolTier tier;
						tier.Id = k.value("id", "");
						tier.After = k.value("after", "");
						tier.Element = k.value("element", tool.Element);
						tier.Damage = k.value("damage", 1.0f);
						tier.Gesture = k.value("gesture", 1.0f);
						if (const auto cost = k.find("cost"); cost != k.end()) tier.Cost = ReadCounts(*cost);
						tool.Tiers.push_back(std::move(tier));
					}
					if (const auto g = t.find("gesture"); g != t.end() && g->is_object())
					{
						const std::string kind = g->value("kind", "");
						using Kind = ToolGesture::Kind;
						tool.Gesture.What = kind == "charge" ? Kind::Charge : kind == "pry" ? Kind::Pry : kind == "sway" ? Kind::Sway : Kind::None;
						tool.Gesture.Seconds = g->value("seconds", 1.0f);
						tool.Gesture.Power = g->value("power", 1.0f);
						tool.Gesture.Count = g->value("count", 1);
					}
					h.Tools.push_back(std::move(tool));
				}
				for (const Json& k : j.value("skills", Json::array()))
					h.Skills.push_back({ k.value("id", ""), k.value("after", ""), k.value("cooldown", 60.0f), k.value("seconds", 0.0f), k.value("power", 1.0f), k.value("radius", 0.0f) });
				for (const Json& n : j.value("nodes", Json::array()))
				{
					NodeRule node;
					node.Element = n.value("element", "");
					node.After = n.value("after", "");
					node.Material = n.value("material", "wood");
					node.Health = n.value("health", 1.0f);
					if (const auto y = n.find("yield"); y != n.end()) node.Yield = ReadCounts(*y);
					node.Plant = n.value("plant", false);
					node.Respawn = n.value("respawn", false);
					node.RegrowSeconds = n.value("regrowSeconds", node.RegrowSeconds);
					if (const auto o = n.find("overflow"); o != n.end())
					{
						if (o->is_string()) node.OverflowContinuous = o->get<std::string>() == "continuous";
						else if (o->is_object()) { node.OverflowPer = o->value("perHealth", 0); node.OverflowMax = o->value("max", 0); }
					}
					h.Nodes.push_back(std::move(node));
				}
				// the stages of a tree growing back: shares of its regrowSeconds
				float stumpShare = 0.15f, sproutShare = 0.35f, youngShare = 0.5f;
				if (const auto p = j.find("regrow"); p != j.end() && p->is_object())
				{
					stumpShare = p->value("stump", stumpShare);
					sproutShare = p->value("sprout", sproutShare);
					youngShare = p->value("young", youngShare);
					h.PlantScale = p->value("scale", 0.7f);
				}
				for (NodeRule& node : h.Nodes)
				{
					node.StumpSeconds = stumpShare * node.RegrowSeconds;
					node.SproutSeconds = sproutShare * node.RegrowSeconds;
					node.YoungSeconds = youngShare * node.RegrowSeconds;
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
						if (const auto lv = rj.find("levels"); lv != rj.end() && lv->is_object())
						{
							r.Levels = lv->value("count", 0);
							r.LevelCost = lv->value("cost", 0.0);
							r.LevelGrowth = lv->value("growth", 1.0);
							r.PerLevel = lv->value("perLevel", 1);
						}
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
					for (const Json& g : p->value("groups", Json::array())) h.PerkGroups.push_back(g.get<std::string>());
					for (const Json& m : p->value("multiply", Json::array())) h.PerkMultiply.push_back(m.get<std::string>());
					for (const Json& bj : p->value("branches", Json::array())) h.Branches.push_back({ bj.value("id", ""), bj.value("group", "") });
					for (const Json& pj : p->value("list", Json::array()))
					{
						Perk perk;
						perk.Id = pj.value("id", "");
						perk.Growth = pj.value("growth", 0.0f);
						perk.Branch = pj.value("branch", "");
						perk.Resource = pj.value("resource", "coin");
						perk.Cost = pj.value("cost", 1);
						perk.Levels = pj.value("levels", h.PerkLevels);
						perk.Requires = pj.value("requires", "");
						perk.RequiresLevel = pj.value("requiresLevel", 1);
						perk.Merged = std::max(1, pj.value("merged", 1));
						perk.After = pj.value("after", "");
						if (const auto al = pj.find("afterLevels"); al != pj.end() && al->is_object())
							for (const auto& [k, v] : al->items())
								if (v.is_string()) perk.AfterLevels[std::stoi(k)] = v.get<std::string>();
						if (const auto e = pj.find("effects"); e != pj.end() && e->is_object())
							for (const auto& [k, v] : e->items())
								if (v.is_number()) perk.Effects[k] = v.get<float>();
						h.Perks.push_back(std::move(perk));
					}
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
				el.Floor = { 0.0f, 0.0f, el.Footprint };
				if (const auto f = e.find("floor"); f != e.end() && f->is_array() && f->size() == 4) el.Floor = { (*f)[0].get<float>(), (*f)[1].get<float>(), (*f)[2].get<float>(), (*f)[3].get<float>() };
				el.Height = e.value("height", 1.0f);
				el.Obstacle = e.value("obstacle", 0.0f);
				el.Big = e.value("big", false);
				el.SitsLow = e.value("sitsLow", false);
				el.Site = e.value("site", false);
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
		// the mine: its ores are sold and carried like the rest (at the island's box too)
		if (std::string e = Mine.Load(dir); !e.empty()) return e;
		if (std::string e = Hours.Load(dir); !e.empty()) return e;
		if (std::string e = Elders.Load(dir); !e.empty()) return e;
		if (!Elders.List.empty() && !Econ.FindGoal(Elders.WrenchAt)) return "elders.json: the wrench is made at no known bench";
		{
			const auto known = [&](const std::map<std::string, int>& cost, const std::string& after)
			{
				const bool gate = after.empty() || Econ.FindGoal(after) || std::any_of(Econ.Hitos.begin(), Econ.Hitos.end(), [&](const Hito& h) { return h.Id == after; });
				return gate && std::all_of(cost.begin(), cost.end(), [](const auto& c) { return c.second > 0; });
			};
			if (!known(Elders.WrenchCost, Elders.WrenchAfter)) return "elders.json: the wrench waits for no known goal, or costs nothing";
			for (const ElderDef& e : Elders.List) if (!known(e.Cost, e.After)) return "elders.json: " + e.Id + " waits for no known goal, or costs nothing";
			if (std::string e = Clay.Load(dir); !e.empty()) return e;
			if (!Clay.Node.empty())
			{
				const NodeRule* pit = Hand.FindNode(Clay.Node);
				if (!pit || !pit->Yield.count(Clay.Input)) return "clay.json: no node gives " + Clay.Input;
				if (!known(Clay.Cost, Clay.After)) return "clay.json: the kiln waits for no known goal, or costs nothing";
				if (!Econ.SalePrices.count(Clay.Output) || !Econ.CarryWeight.count(Clay.Output) || !Econ.CarryWeight.count(Clay.Input)) return "clay.json: clay and tiles need a weight, and tiles a price";
				if (!Clay.Bot.empty() && !Econ.FindBotKind(Clay.Bot)) return "clay.json: no such trade " + Clay.Bot;
				for (const ClayWork& w : Clay.Works) if (!known(w.Cost, "")) return "clay.json: " + w.Id + " costs nothing";
			}
		}
		if (std::string e = Rides.Load(dir); !e.empty()) return e;
		if (!Rides.Posts.empty())
		{
			if (!Econ.FindGoal(Rides.After)) return "rides.json: the zip line waits for no known goal";
			for (const auto& [res, n] : Rides.Cost) if (n <= 0) return "rides.json: the zip line costs nothing of " + res;
		}
		if (std::string e = Rounds.Load(dir); !e.empty()) return e;
		for (const LampDef& d : Rounds.Lamps)
		{
			const auto gate = [&](const std::string& id) { return Econ.FindGoal(id) || std::any_of(Econ.Hitos.begin(), Econ.Hitos.end(), [&](const Hito& h) { return h.Id == id; }); };
			for (const std::string& t : d.Tools) if (!Hand.FindTool(t)) return "rounds.json: " + d.Id + " gives no known tool " + t;
			for (const std::string& b : d.Bots) if (!Econ.FindBotKind(b)) return "rounds.json: " + d.Id + " wakes no known trade " + b;
			for (const auto& [goal, after] : d.Built) if (!Econ.FindGoal(goal) || !gate(after)) return "rounds.json: " + d.Id + " builds no known goal " + goal + " after " + after;
			for (const std::string& s : d.Mine) if (std::none_of(Mine.Sections.begin(), Mine.Sections.end(), [&](const MineDef::Section& m) { return m.Id == s; })) return "rounds.json: " + d.Id + " lights no known stretch " + s;
			if (!d.Tier.empty() && std::none_of(Hand.Tools.begin(), Hand.Tools.end(), [&](const Tool& t) { return std::any_of(t.Tiers.begin(), t.Tiers.end(), [&](const ToolTier& k) { return k.Id == d.Tier; }); }))
				return "rounds.json: " + d.Id + " knows no tier " + d.Tier;
		}
		if (std::string e = Carpentry.Load(dir); !e.empty()) return e;
		if (!Carpentry.Designs.empty())
		{
			if (!Econ.FindGoal(Carpentry.After) || !FindElement(Carpentry.House)) return "carpentry.json: the bench needs a known goal and a known house";
			for (const FurnitureDesign& d : Carpentry.Designs)
			{
				if (!Econ.SalePrices.count(d.Id) || !Econ.CarryWeight.count(d.Id)) return "carpentry.json: " + d.Id + " needs a price and a weight";
				for (const auto& [res, n] : d.Cost) if (n <= 0 || res == "coin") return "carpentry.json: " + d.Id + " is made of things, some of each";
			}
		}
		if (std::string e = Village.Load(dir); !e.empty()) return e;
		if (!Village.Parts.empty())
		{
			if (!Econ.FindGoal(Village.After) && std::none_of(Econ.Hitos.begin(), Econ.Hitos.end(), [&](const Hito& o) { return o.Id == Village.After; })) return "village.json: it waits for no known goal";
			for (const ForgeDesign& d : Village.Designs) if (!Econ.SalePrices.count(d.Id) || !Econ.CarryWeight.count(d.Id)) return "village.json: " + d.Id + " needs a price and a weight";
			for (const AskDef* a : { &Village.Market, &Village.Errand })
				for (const std::string& r : a->Goods) if (!Econ.SalePrices.count(r)) return "village.json: somebody asks for " + r + ", which has no price";
			for (const std::string& s : Village.DrinkStats) if (s != "walk" && s != "load" && s != "damage") return "village.json: water does nothing to " + s;
		}
		if (std::string e = Fishing.Load(dir); !e.empty()) return e;
		for (const FishDef& d : Fishing.Fish)
		{
			if (!Econ.SalePrices.count(d.Id) || !Econ.CarryWeight.count(d.Id)) return "fishing.json: " + d.Id + " needs a price and a weight";
			if (std::none_of(Fishing.Waters.begin(), Fishing.Waters.end(), [&](const FishingWater& w) { return w.Place == d.Place; })) return "fishing.json: " + d.Id + " lives in no water";
		}
		for (const FishingWater& w : Fishing.Waters)
			if (w.Radius <= 0.0f || (!w.After.empty() && !Econ.FindGoal(w.After) && std::none_of(Econ.Hitos.begin(), Econ.Hitos.end(), [&](const Hito& o) { return o.Id == w.After; })))
				return "fishing.json: the water " + w.Id + " needs a radius and a known goal";
		if (!Hand.Garden.Gardener.empty() && !Econ.FindBotKind(Hand.Garden.Gardener)) return "hands.json: no such trade " + Hand.Garden.Gardener;
		for (const std::string& r : Hours.Goods) if (!Econ.SalePrices.count(r)) return "hours.json: the order asks for " + r + ", which has no price";
		if (!Hours.LanternBot.empty() && !Econ.FindBotKind(Hours.LanternBot)) return "hours.json: no such trade " + Hours.LanternBot;
		if (!Hours.OrderAfter.empty() && !Econ.FindGoal(Hours.OrderAfter)) return "hours.json: the order waits for no known goal";
		for (const auto& [id, ore] : Mine.Ores)
		{
			if (Econ.SalePrices.count(id)) return "mine.json: the ore " + id + " has a price in economy.json too";
			Econ.SalePrices[id] = ore.Price;
			Econ.CarryWeight[id] = ore.Weight;
		}
		if (!Mine.After.empty() && !Econ.FindGoal(Mine.After)) return "mine.json: after names no known goal";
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
		{
			if (path.Id.empty() || path.Points.size() < 2) return "island.json: path '" + path.Id + "' needs an id and two points";
			if (path.Width < 0.0f) return "island.json: path " + path.Id + " has a negative width";
		}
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
		// a zone, a cave or a pass opens with a hito's work or a goal's building (decisiones 2026-12-22 2: the house's F2 opens the vega, F4 the mine)
		auto knownGate = [&](const std::string& id) { return id.empty() || hitos.count(id) > 0 || Econ.FindGoal(id); };
		for (const Zone& z : is.Zones)
			if (!knownGate(z.Opens)) return "island.json: zone " + z.Id + " opens with an unknown hito or goal " + z.Opens;
		for (const Feature& c : is.Caves)
			if (c.Id.empty() || c.Opens.empty() || !knownGate(c.Opens)) return "island.json: cave '" + c.Id + "' needs an id and a known hito or goal";
		for (const Feature& p : is.Passes)
		{
			if (p.Id.empty() || !knownGate(p.Id)) return "island.json: pass '" + p.Id + "' is not a hito nor a goal of economy.json";
			if (p.Steps < 0 || (p.Steps > 0 && p.StepSpacing <= 0.0f)) return "island.json: pass " + p.Id + " needs steps >= 0 and a positive stepSpacing";
		}
		// a hito of this version (offered after a goal) stands at its pass; the later ones (the clay's and the copper's) may have none yet
		for (const Hito& h : Econ.Hitos)
		{
			bool hasPass = false;
			for (const Feature& p : is.Passes) hasPass |= p.Id == h.Id;
			if (!hasPass && !h.After.empty()) return "island.json: hito " + h.Id + " has no pass (where its work stands)";
		}
		for (const auto& [element, line] : is.ChuteLines)
			if (line.size() < 2) return "island.json: the chute line of " + element + " needs two points or more";

		if (Econ.RepeatCostGrowth < 1.0f) return "economy.json: repeatCostGrowth below 1";
		if (Econ.OfflineRate < 0.0f || Econ.OfflineRate > 1.0f || Econ.OfflineMaxHours < 0.0f) return "economy.json: offline rate in [0, 1] and hours >= 0";
		if (Econ.Goals.empty()) return "economy.json: no goals";
		for (const Goal& g : Econ.Goals)
		{
			if (g.Id.empty() || g.Resource.empty() || g.Amount <= 0) return "economy.json: goal '" + g.Id + "' needs a resource and a positive amount";
			for (const auto& [res, n] : g.Materials)
				if (n <= 0 || res == g.Resource) return "economy.json: goal " + g.Id + " takes nothing of " + res + ", or names its price twice";
		}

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
		if (const Hands::ControllerDef& c = h.Controller; c.StepHeight <= 0.0f || c.StepHeight > 1.0f || c.JumpStepHeight < c.StepHeight || c.JumpStepHeight > 2.0f
			|| c.MaxSlope <= 0.0f || c.MaxSlope > 2.0f || c.JumpSpeed <= 0.0f || c.JumpSpeed > Hands::kMaxJumpSpeed)
			return "hands.json: controller wants 0 < stepHeight <= 1, stepHeight <= jumpStepHeight <= 2, 0 < maxSlope <= 2 and 0 < jumpSpeed <= " + std::to_string(Hands::kMaxJumpSpeed).substr(0, 3);
		if (!h.FindTool("hands")) return "hands.json: the bare hands are a tool (id 'hands')";
		std::set<std::string> tools;
		for (const Tool& t : h.Tools)
		{
			if (t.Id.empty() || !tools.insert(t.Id).second) return "hands.json: empty or repeated tool id '" + t.Id + "'";
			if (t.Damage <= 0.0f) return "hands.json: tool " + t.Id + " needs a positive damage";
			if (!t.Element.empty() && !FindElement(t.Element)) return "hands.json: tool " + t.Id + " is held as an unknown element " + t.Element;
			if (!t.CraftAt.empty() && (!FindElement(t.CraftAt) || t.CraftCost.empty())) return "hands.json: tool " + t.Id + " is made at an unknown station or costs nothing";
			if (!t.After.empty() && !Econ.FindGoal(t.After) && !FindHito(t.After)) return "hands.json: tool " + t.Id + " is made after an unknown goal " + t.After;
			if ((t.Role != "fell" && t.Role != "saw" && t.Role != "reap" && t.Role != "fish" && t.Role != "light") || t.Interval < 0.0f) return "hands.json: tool " + t.Id + " needs the role fell, saw, reap, fish or light and an interval >= 0";
			if (t.ReapBeds < 0.0f || t.ReapTufts < 0.0f || t.ReapExtra < 0) return "hands.json: tool " + t.Id + " reaps less than nothing";
			for (const auto& [material, x] : t.Mult)
				if (x <= 0.0f) return "hands.json: tool " + t.Id + " needs a positive multiplier on " + material;
			if (!t.Tiers.empty() && !FindElement(t.TierAt)) return "hands.json: tool " + t.Id + " is remade at an unknown station";
			float damage = 1.0f, gesture = 1.0f;
			for (const ToolTier& k : t.Tiers)
			{
				if (k.Id.empty() || !FindElement(k.Element) || k.Cost.empty()) return "hands.json: tool " + t.Id + " has a tier without id, element or cost";
				if (k.Damage <= damage || k.Gesture < gesture) return "hands.json: tier " + k.Id + " of " + t.Id + " is no better than the one before";
				if (!k.After.empty() && !Econ.FindGoal(k.After) && std::none_of(Econ.Hitos.begin(), Econ.Hitos.end(), [&](const Hito& o) { return o.Id == k.After; }))
					return "hands.json: tier " + k.Id + " of " + t.Id + " waits for an unknown goal " + k.After;
				damage = k.Damage;
				gesture = k.Gesture;
			}
			if (t.Gesture.What != ToolGesture::Kind::None && (t.Gesture.Seconds <= 0.0f || t.Gesture.Power <= 1.0f || t.Gesture.Count < 1))
				return "hands.json: the gesture of " + t.Id + " needs seconds, a power over 1 and a count";
		}
		std::set<std::string> skills;
		for (const SkillDef& s : h.Skills)
		{
			if (s.Id.empty() || !skills.insert(s.Id).second || s.Cooldown <= s.Seconds || s.Power <= 0.0f) return "hands.json: skill '" + s.Id + "' repeated, or its cooldown is not longer than its seconds";
			if (!s.After.empty() && !Econ.FindGoal(s.After)) return "hands.json: skill " + s.Id + " waits for an unknown goal " + s.After;
		}
		std::set<std::string> nodes;
		for (const NodeRule& n : h.Nodes)
		{
			if (!FindElement(n.Element) || !nodes.insert(n.Element).second) return "hands.json: node '" + n.Element + "' is not an element or is repeated";
			if (n.Health <= 0.0f || n.Yield.empty()) return "hands.json: node " + n.Element + " needs health and a yield";
			if ((n.Plant || n.Tuft()) && (n.RegrowSeconds <= 0.0f || n.SproutSeconds <= 0.0f || n.YoungSeconds <= 0.0f || n.StumpSeconds < 0.0f))
				return "hands.json: tree " + n.Element + " needs its regrowSeconds and the regrow shares";
			if (n.OverflowPer < 0 || n.OverflowMax < 0 || (n.OverflowContinuous && n.Plant)) return "hands.json: node " + n.Element + " has a wrong overflow (continuous is for veins)";
		}
		if (h.PlantScale <= 0.0f) return "hands.json: regrow needs a scale";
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
		static const std::set<std::string> stats{ "damage", "speed", "crit", "critPower", "fortune", "golden", "walk", "carry", "carryFree", "load",
			"sale", "saleLucky", "saleJackpot", "botGather", "botDamage", "botSpeed", "botCarry", "capPorter", "capMason", "capFeller", "botCharge", "botSaw" };
		if (h.SawHealth <= 0.0f || h.SawPlanks < 1) return "hands.json: sawing needs a health and planks";
		for (const std::string& m : h.PerkMultiply)
			if (!stats.count(m)) return "hands.json: perks multiply an unknown stat " + m;
		std::set<std::string> branches, groups(h.PerkGroups.begin(), h.PerkGroups.end());
		if (h.Branches.empty() || groups.size() != h.PerkGroups.size()) return "hands.json: the tree needs its branches and groups (not repeated)";
		for (const PerkBranch& b : h.Branches)
			if (b.Id.empty() || !branches.insert(b.Id).second || !groups.count(b.Group)) return "hands.json: empty or repeated branch '" + b.Id + "', or of an unknown group " + b.Group;
		// a goal built or a hito open (the house's phases are goals: house1 opens the automatons' nodes, house2 the level II, house3 the caps 3-4)
		// (knownGate, above: a goal or a hito)
		std::set<std::string> perks;
		for (const Perk& p : h.Perks)
		{
			if (p.Id.empty() || !perks.insert(p.Id).second) return "hands.json: empty or repeated perk id '" + p.Id + "'";
			if (!branches.count(p.Branch)) return "hands.json: perk " + p.Id + " is in an unknown branch " + p.Branch;
			if (p.Growth != 0.0f && p.Growth < 1.0f) return "hands.json: perk " + p.Id + " gets cheaper with its levels";
			if (p.Resource.empty() || p.Cost < 1 || p.Effects.empty() || p.Levels < 1) return "hands.json: perk " + p.Id + " needs a resource, a cost, levels and effects";
			// a node hangs from one listed before it (so there are no cycles), at a level that node has, of its own branch
			if (!p.Requires.empty())
			{
				const Perk* parent = h.FindPerk(p.Requires);
				if (!parent || !perks.count(p.Requires) || p.Requires == p.Id) return "hands.json: perk " + p.Id + " hangs from " + p.Requires + ", which is not listed before it";
				if (p.RequiresLevel < 1 || p.RequiresLevel > parent->Levels) return "hands.json: perk " + p.Id + " needs a level of " + p.Requires + " it does not have";
				if (parent->Branch != p.Branch) return "hands.json: perk " + p.Id + " hangs from " + p.Requires + ", of another branch";
			}
			if (!knownGate(p.After)) return "hands.json: perk " + p.Id + " opens after an unknown goal or hito " + p.After;
			for (const auto& [level, gate] : p.AfterLevels)
				if (level < 1 || level > p.Levels || !knownGate(gate)) return "hands.json: perk " + p.Id + " has a wrong afterLevels entry (level " + std::to_string(level) + ", " + gate + ")";
			for (const auto& [stat, v] : p.Effects)
				if (!stats.count(stat)) return "hands.json: perk " + p.Id + " has an unknown effect " + stat;
		}
		if (h.TimingWindow < 0.0f || h.TimingMultiplier < 1.0f || h.StreakBonus < 0.0f || h.StreakCap < 1) return "hands.json: timing needs a window, multiplier >= 1, a streak bonus and cap";
		if (h.FortuneMultiplier < 1.0f || h.GoldenMultiplier < 1.0f || h.SaleLuckyMultiplier < 1.0f || h.SaleJackpotMultiplier < 1.0f) return "hands.json: luck needs its multipliers >= 1";
		if (h.ChainRadius <= 0.0f || h.ChainChance < 0.0f || h.ChainChance > 1.0f) return "hands.json: the chain needs a radius and a chance in [0, 1]";
		if (!FindElement(h.BotHome) || h.BotSpeed <= 0.0f || h.BotDamage <= 0.0f || h.BotInterval <= 0.0f || h.BotReach <= 0.0f || h.BotCarry < 1)
			return "hands.json: helpers need a home element (the station), speed, damage, interval, reach and carry";
		if (h.BotBattery <= 0.0f || h.BotRecharge <= 0.0f || h.ChargerSlots < 1 || static_cast<int>(h.ChargerSpots.size()) < h.ChargerSlots || h.SoloCarry <= 0.0f ||
			h.PickSeconds <= 0.0f || h.SawSeconds <= 0.0f || h.PlanksPerLoad < 1 || h.StonesPerLoad < 1)
			return "hands.json: helpers need a battery, a recharge, charger slots with their spots, the solo factor, pick and saw seconds and the loads";
		if (!FindElement(h.LogPile) || !FindElement(h.PlankPile) || !FindElement(h.BedElement) || (!h.BedAfter.empty() && !Econ.FindGoal(h.BedAfter)))
			return "hands.json: helpers name unknown piles, or sleep an unknown bed or goal";
		if (h.NightShare < 0.0f || h.NightSharePerComfort < 0.0f || h.NightCap <= 0.0f) return "hands.json: sleep needs a share, a share per comfort and its cap seconds";
		{
			// the house's rooms and furniture: known phases, a spot for every piece (its own placement, or the one it is at), coins only, the
			// effects the stats know; the night's share at most 30 % with every piece bought (propuesta-casa-y-dormir.md 4.5 point 9)
			static const std::set<std::string> known{ "load", "walk", "botSpeed", "restShare", "restCap", "botRecharge", "battery", "dishes", "dishSeconds", "buffPower", "cropSale" };
			std::set<std::string> ids;
			float share = h.NightShare;
			for (const Hands::Room& r : h.Rooms)
			{
				if (r.Id.empty() || (!r.After.empty() && !Econ.FindGoal(r.After))) return "hands.json: house room '" + r.Id + "' needs an id and a known goal (after)";
				if (r.Closed && r.Later.empty()) return "hands.json: house room " + r.Id + " is closed and needs its later";
				for (const auto& [k, v] : r.Complete) if (!known.count(k)) return "hands.json: house room " + r.Id + " completes an unknown stat " + k;
				if (!r.Closed) for (const auto& [k, v] : r.Complete) if (k == "restShare") share += v;
			}
			for (const Hands::Furniture& f : h.FurnitureList)
			{
				if (f.Id.empty() || !ids.insert(f.Id).second || !FindElement(f.Id)) return "hands.json: house furniture '" + f.Id + "' needs a unique id that is an element";
				if (f.Cost < 0.0 || f.Comfort < 0) return "hands.json: house furniture " + f.Id + " needs a cost and a comfort of 0 or more";
				for (const auto& [k, v] : f.Effects) if (!known.count(k)) return "hands.json: house furniture " + f.Id + " has an unknown stat " + k;
				if (!f.Replaces.empty() && !h.FindFurniture(f.Replaces)) return "hands.json: house furniture " + f.Id + " replaces an unknown piece " + f.Replaces;
				const std::string spot = f.At.empty() ? f.Id : f.At;
				bool placed = false;
				for (const Placement& p : Layout) placed |= p.Element == spot;
				if (!placed) return "hands.json: house furniture " + f.Id + " has no spot (no placement of " + spot + " in layout.json)";
				const Hands::Room* room = h.FindRoom(f.Room);
				if (room && !room->Closed)
				{
					share += h.NightSharePerComfort * static_cast<float>(f.Comfort);
					if (const auto it = f.Effects.find("restShare"); it != f.Effects.end()) share += it->second;
				}
			}
			if (share > 0.30f + 1e-4f) return "hands.json: the night's share reaches " + std::to_string(share) + " with every piece (at most 0.30)";
		}
		if (const Hands::GardenDef& gd = h.Garden; !gd.Element.empty())
		{
			// the garden: a bed element placed, a known gate, a price for every bed, crops that are sold and carried with a known stat, their
			// three looks in order, the kitchen's hearth a piece of furniture
			int beds = 0;
			for (const Placement& p : Layout) beds += p.Element == gd.Element;
			if (!FindElement(gd.Element) || beds == 0 || (!gd.After.empty() && !Econ.FindGoal(gd.After) && !FindHito(gd.After)))
				return "hands.json: garden needs a placed element and a known goal (after)";
			if (static_cast<int>(gd.BedCosts.size()) < beds) return "hands.json: garden has " + std::to_string(beds) + " beds and " + std::to_string(gd.BedCosts.size()) + " bedCosts";
			for (const double c : gd.BedCosts) if (c < 0.0) return "hands.json: garden bedCosts must be 0 or more";
			if (gd.Crops.empty()) return "hands.json: garden needs crops";
			std::set<std::string> crops;
			for (const Hands::Crop& c : gd.Crops)
			{
				if (c.Id.empty() || !crops.insert(c.Id).second) return "hands.json: garden crop '" + c.Id + "' needs a unique id";
				if (c.Stat != "walk" && c.Stat != "load" && c.Stat != "damage") return "hands.json: garden crop " + c.Id + " gives an unknown stat " + c.Stat + " (walk, load, damage)";
				if (c.GrowSeconds <= 0.0f || c.Yield < 1 || c.Power <= 0.0f || c.Seconds <= 0.0f) return "hands.json: garden crop " + c.Id + " needs growSeconds, yield, power and seconds";
				if (!Econ.SalePrices.count(c.Id) || !Econ.CarryWeight.count(c.Id)) return "hands.json: garden crop " + c.Id + " needs its price (economy.json sale prices) and its weight (carry weight)";
				if (c.Stages.size() != 3 || c.Models.size() != 3 || c.Stages[0] != 0.0f || !(c.Stages[1] > 0.0f && c.Stages[1] < c.Stages[2]) || c.Stages[2] != 1.0f || c.Item.empty())
					return "hands.json: garden crop " + c.Id + " needs three stages (0, a share, 1), their three models and its item";
				for (const Economy::SaleItem& it : Econ.SaleItems)
					if (it.Resource == c.Id) return "economy.json: sale items must not list the crop " + c.Id + " (the box would sell the stock kept for the orders)";
			}
			if (!gd.KitchenElement.empty() && !h.FindFurniture(gd.KitchenElement)) return "hands.json: garden kitchen " + gd.KitchenElement + " is not a piece of the house";
			if (gd.DishPower <= 0.0f || gd.DishSeconds <= 0.0f) return "hands.json: garden kitchen needs dishPower and dishSeconds";
			for (const Hands::GardenDef::Later& l : gd.Automation)
				if (l.Id.empty() || (!l.After.empty() && !Econ.FindGoal(l.After))) return "hands.json: garden automation '" + l.Id + "' needs an id and a known goal (after)";
		}
		for (const Hands::Recipe& r : h.AutoRecipes)
			if (r.Levels < 0 || (r.Levels > 0 && (r.LevelCost <= 0.0 || r.LevelGrowth < 1.0 || r.PerLevel < 1)))
				return "hands.json: auto recipe of " + r.Goal + " has wrong levels";
		if (!h.ChuteElement.empty() && (!FindElement(h.ChuteElement) || h.ChuteSeconds <= 0.0f)) return "hands.json: the chute needs a known element and its seconds";
		for (const Hands::ChuteDef& c : h.Chutes)
		{
			bool built = false;
			for (const Goal& g : Econ.Goals) built |= g.Unlocks == c.Element;
			if (!FindElement(c.Element) || !built || c.Seconds <= 0.0f || c.Resources.empty() || (c.To != "pile" && c.To != "box"))
				return "hands.json: chute " + c.Element + " needs a known element a goal builds, its seconds, what it takes and where it goes (pile or box)";
			for (const std::string& r : c.Resources)
				if (c.To == "box" && !Econ.SalePrices.count(r)) return "hands.json: chute " + c.Element + " sells " + r + " at the box, which has no price";
			if (!c.Logs() && !is.ChuteLines.count(c.Element)) return "island.json: chute " + c.Element + " runs to the box and needs its line (chutes)";
		}
		for (const Economy::Stall& st : Econ.Stalls)
		{
			const bool known = Econ.FindGoal(st.After) || std::any_of(Econ.Hitos.begin(), Econ.Hitos.end(), [&](const Hito& o) { return o.Id == st.After; });
			if (!FindElement(st.Element) || !known) return "economy.json: stall " + st.Element + " needs a known element and the goal or hito that opens it";
			if (st.Pays <= 0.0f || st.Pays > 1.0f) return "economy.json: stall " + st.Element + " pays a share of the price, over 0 and up to 1";
			for (const auto& [res, n] : st.Cost) if (n <= 0) return "economy.json: stall " + st.Element + " costs nothing of " + res;
			for (const auto& [res, n] : st.Prices) if (n <= 0 || !Econ.SalePrices.count(res)) return "economy.json: stall " + st.Element + " prices " + res + ", which the box does not buy";
		}
		if (!Mine.Box.Element.empty() && !Econ.FindStall(Mine.Box.Element)) return "mine.json: its box is no stall of economy.json";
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
		for (const Goal& g : Econ.Goals)
		{
			if (!FindElement(g.Unlocks)) return "economy.json: goal " + g.Id + " builds an unknown element " + g.Unlocks;
			// the goals are played in order: each one's site must stand where the player can walk from the start, or where its hito opens
			if (!g.Hito.empty() && !FindHito(g.Hito)) return "economy.json: goal " + g.Id + " waits for an unknown hito " + g.Hito;
			for (const Placement& p : Layout)
				if (p.Element == g.Unlocks)
					if (const Zone* z = Island.FindZone(p.Zone); z && !z->Opens.empty() && z->Opens != g.Hito)
						return "economy.json: goal " + g.Id + " stands in " + p.Zone + ", closed until " + z->Opens;
			if ((!g.After.empty() && !Econ.FindGoal(g.After)) || (!g.Since.empty() && !Econ.FindGoal(g.Since)) || (!g.Held.empty() && !Econ.FindGoal(g.Held)) || (!g.Trade.empty() && !Econ.FindTrade(g.Trade)))
				return "economy.json: goal " + g.Id + " names an unknown goal (after, since) or trade";
			// never a dead end: the works a house asks for are offered before it (each opens with something that does not wait for that house)
			if (g.Works > 0)
			{
				std::set<std::string> there{ "" };   // the goals and the hitos that do not wait for it
				for (bool more = true; more;)
				{
					more = false;
					for (const Goal& o : Econ.Goals)
						if (o.Id != g.Id && o.Works < g.Works && there.count(o.Hito) && there.count(o.After) && there.insert(o.Id).second) more = true;
					for (const Hito& o : Econ.Hitos)
						if (!o.After.empty() && there.count(o.After) && there.insert(o.Id).second) more = true;
				}
				int offered = 0;
				for (const Goal& o : Econ.Goals) offered += o.Work && there.count(o.Id);
				// (what a look may not have, and the potter that needs the kiln, are not counted on)
				for (const Economy::Linked& w : Econ.Works) offered += there.count(w.After) && !w.OfLook() && w.Target != Clay.Bot;
				if (offered <= g.Works) return "economy.json: goal " + g.Id + " asks for " + std::to_string(g.Works) + " works of " + std::to_string(offered) + ": nothing to choose";
			}
			if (!g.Replaces.empty() && !FindElement(g.Replaces)) return "economy.json: goal " + g.Id + " replaces an unknown element " + g.Replaces;
			for (const std::string& t : g.Gives)
				if (!Hand.FindTool(t)) return "economy.json: goal " + g.Id + " gives an unknown tool " + t;
		}
		{
			std::set<std::string> ids;
			for (const Economy::Linked& w : Econ.Works)
			{
				bool known = w.Kind == "zip" ? Rides.After == w.After : w.Kind == "kiln" ? Clay.After == w.After : w.Kind == "claywork" ? Clay.Find(w.Target) >= 0 : w.Kind == "mine" ? Mine.FindWork(w.Target) && Mine.After == w.After : false;
				if (const Tool* t = Hand.FindTool(w.Target); w.Kind == "tool") known = t && !t->CraftAt.empty() && t->CraftCost.count("coin");
				if (const Economy::BotKind* k = Econ.FindBotKind(w.Target); w.Kind == "bots") known = k != nullptr;
				if (const Economy::Stall* s = Econ.FindStall(w.Target); w.Kind == "stall") known = s && !s->Cost.empty();
				if (w.Kind == "post") known = std::any_of(Econ.BotPosts.begin(), Econ.BotPosts.end(), [&](const Economy::BotPost& p) { return p.Id == w.Target; });
				if (w.Kind == "wheel") known = std::any_of(Hand.AutoRecipes.begin(), Hand.AutoRecipes.end(), [&](const Hands::Recipe& r) { return r.Goal == w.Target && r.Levels > 0; });
				if (!known || w.Id.empty() || Econ.FindGoal(w.Id) || !ids.insert(w.Id).second || !Econ.FindTrade(w.Trade) || w.Opens.empty() || (!Econ.FindGoal(w.After) && !FindHito(w.After)))
					return "economy.json: the work '" + w.Id + "' needs an id of its own, a kind that has its target, a known goal or hito (after), a trade and what it opens";
			}
		}
		{
			static const std::set<std::string> trades{ "porter", "mason", "sawyer", "feller", "lamplighter", "potter", "gardener" }, caps{ "capPorter", "capMason", "capFeller" };
			for (const Economy::BotKind& k : Econ.BotKinds)
				if (!trades.count(k.Id) || k.Cost <= 0.0 || (!Econ.FindGoal(k.After) && !FindHito(k.After)) || (k.Cap <= 0 && !caps.count(k.CapStat)) || (k.Cap > 0 && !k.CapStat.empty()) || !FindElement(k.Element))
					return "economy.json: bot kind '" + k.Id + "' needs a known trade, a cost, a known goal to open it, its cap stat or a fixed cap (not both) and a known element";
			std::set<std::string> postIds;
			for (const Economy::BotPost& p : Econ.BotPosts)
			{
				bool placed = false;
				for (const Placement& pl : Layout) placed |= pl.Element == Econ.PostElement && pl.Zone == p.Zone;
				bool kinds = !p.Kinds.empty();
				for (const std::string& k : p.Kinds) kinds &= Econ.FindBotKind(k) != nullptr;
				if (p.Id.empty() || !postIds.insert(p.Id).second || !FindElement(Econ.PostElement) || !placed || p.Cost <= 0.0 || p.Slots < 1 ||
					p.Slots > static_cast<int>(Econ.PostSpots.size()) || !kinds || !(p.After.empty() || Econ.FindGoal(p.After) || std::any_of(Econ.Hitos.begin(), Econ.Hitos.end(), [&](const Hito& one) { return one.Id == p.After; })))
					return "economy.json: bot post '" + p.Id + "' needs its own id, a " + Econ.PostElement + " placed in its zone " + p.Zone + ", a cost, places up to the spots, known trades and a known goal or hito";
			}
			if (!Econ.BotKinds.empty() && Econ.BotGrowth <= 1.0) return "economy.json: the bots need a growth over 1";
			for (const Goal& g : Econ.Goals)
				for (const auto& [k, v] : g.Provides)
					if ((k != "battery" && k != "chargerSlots" && k != "botAxe") || v <= 0.0f || (k == "chargerSlots" && static_cast<int>(h.ChargerSpots.size()) < static_cast<int>(v)))
						return "economy.json: goal " + g.Id + " provides an unknown or wrong " + k + " (battery, chargerSlots up to the spots, botAxe)";
		}
		{
			std::set<std::string> taken;
			for (const Economy::Trade& t : Econ.Trades)
			{
				if (t.Id.empty() || Econ.TradeDiscount <= 0.0f || Econ.TradeDiscount >= 1.0f || (!Econ.TradeAfter.empty() && !Econ.FindGoal(Econ.TradeAfter)))
					return "economy.json: trade '" + t.Id + "' needs an id, a discount under 1 and a known goal";
				for (const std::string& b : t.Branches)
					if (!taken.insert(b).second || std::none_of(Hand.Branches.begin(), Hand.Branches.end(), [&](const PerkBranch& o) { return o.Id == b; }))
						return "economy.json: trade " + t.Id + ": the branch " + b + " is unknown or another trade's";
			}
			for (const Hito& hi : Econ.Hitos)
				for (const std::string& res : hi.Takes)
					if (!Econ.SalePrices.count(res) || !hi.Cost.count("coin") || hi.Pays <= 0.0f) return "economy.json: hito " + hi.Id + " takes " + res + ", which has no price";
		}
		for (const Economy::Step& st : Econ.Steps)
		{
			static const std::set<std::string> kinds{ "carry", "earned", "perks", "felled", "crafted", "goal", "hito", "tool", "bots", "harvested", "mined" };
			if (st.Id.empty() || !kinds.count(st.Kind)) return "economy.json: step '" + st.Id + "' needs an id and a known kind";
			const bool named = st.Kind == "goal" || st.Kind == "hito" || st.Kind == "tool";
			if (st.Kind == "bots" && !Econ.FindBotKind(st.Target)) return "economy.json: step " + st.Id + " counts an unknown trade " + st.Target;
			if (st.Kind == "goal" ? !Econ.FindGoal(st.Target) : st.Kind == "hito" ? !FindHito(st.Target) : st.Kind == "tool" ? !Hand.FindTool(st.Target) : st.Amount < 1)
				return "economy.json: step " + st.Id + " needs a known goal, hito or tool, or an amount";
			if (!named && st.Text.empty()) return "economy.json: step " + st.Id + " needs its text";
			if (!st.At.empty() && !FindElement(st.At)) return "economy.json: step " + st.Id + " marks an unknown element " + st.At;
		}
		// the key purchases: in order of price, every id once; a reserved id is of a later block (not in the game), the others a goal, a tool or a hito
		{
			std::set<std::string> ids;
			double last = 0.0;
			for (const Economy::CurveEntry& c : Econ.KeyCurve)
			{
				if (c.Id.empty() || !ids.insert(c.Id).second || c.Coin <= last) return "economy.json: keyCurve entry '" + c.Id + "' is empty, repeated or not dearer than the one before";
				last = c.Coin;
				const bool known = Econ.FindGoal(c.Id) || Hand.FindTool(c.Id) || FindHito(c.Id);
				if (known == c.Reserved) return "economy.json: keyCurve entry " + c.Id + (c.Reserved ? " is reserved but exists" : " is not a goal, a tool nor a hito");
			}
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

	const Economy::BotKind* Economy::FindBotKind(const std::string& id) const
	{
		for (const BotKind& k : BotKinds) if (k.Id == id) return &k;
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
			if (!content.FindHito(p.Id) || !pillars.insert(p.Id).second) continue;   // a pass a goal opens has no pillar (it opens with the goal)
			// the pillar beside the pass, off the path: the first spot whose ground is level under it (a pass is often a gate with drops
			// on both sides, and the pillar hung over one of them). Always on the open side (the pass faces its closed zone): past the rubble nobody
			// could get at it to pay (2026-12-26: hito 1's stood 3.5 m from the nearest one could stand)
			glm::vec2 best{ 2.6f, -1.2f };
			if (const Element* pillar = content.FindElement("hito_pillar"); pillar && ground)
			{
				std::vector<glm::vec2> spots;
				for (float back = 1.2f; back < 5.1f; back += 0.4f)
					for (const float off : { 2.6f, 2.2f, 3.0f, 1.9f, 1.6f }) for (const float hand : { 1.0f, -1.0f }) spots.push_back({ hand * off, -back });
				const float f0 = glm::radians(p.Facing), r = 0.5f * std::max(pillar->Footprint.x, pillar->Footprint.y);
				const glm::vec2 dir{ std::cos(f0), std::sin(f0) }, side{ -dir.y, dir.x };
				// at most on the edge of a walked path (the pass's own route turns back behind it): its obstacle must not stand on the walk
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
				const glm::vec2 before = PlanToWorld(p.At - dir * 2.0f);
				const float level = ground(before.x, before.y);   // (where one stands to pay: not up on the wall beside it)
				float flattest = 1e9f;
				for (const glm::vec2 o : spots)
				{
					if (pathDistance(p.At + dir * o.y + side * o.x) < 1.5f) continue;
					const glm::vec2 w = PlanToWorld(p.At + dir * o.y + side * o.x);
					const float h = ground(w.x, w.y);
					float drop = std::max(0.0f, std::fabs(h - level) - 1.0f);
					for (const glm::vec2 c : { glm::vec2(r, r), glm::vec2(-r, r), glm::vec2(r, -r), glm::vec2(-r, -r), glm::vec2(1.4f * r, 0.0f), glm::vec2(-1.4f * r, 0.0f), glm::vec2(0.0f, 1.4f * r), glm::vec2(0.0f, -1.4f * r) }) drop = std::max(drop, std::fabs(ground(w.x + c.x, w.y + c.y) - h));
					if (drop < flattest - 0.02f) { flattest = drop; best = o; }
					if (drop < 0.18f) break;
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
