#include "IncrementalData.h"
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
			is.Size = j.value("size", 260.0f);
			is.Resolution = j.value("resolution", 257u);
			is.SeaLevel = j.value("seaLevel", 0.0f);
			is.SeaFloor = j.value("seaFloor", -6.0f);
			is.CoastNoise = j.value("coastNoise", 0.18f);
			if (const auto g = j.find("ground"); g != j.end() && g->is_object())
			{
				is.SandRise = g->value("sandRise", 0.9f);
				is.RockSlope = g->value("rockSlope", 0.28f);
				is.RockPatches = g->value("rockPatches", 0.22f);
				is.ClayRing = g->value("clayRing", "");
				is.ClayShare = g->value("clayShare", 0.6f);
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
			for (const Json& r : j.value("rings", Json::array()))
				is.Rings.push_back({ r.value("id", ""), r.value("age", ""), r.value("radius", 0.0f), r.value("height", 0.0f), r.value("beach", 0.0f) });
			if (const auto s = j.find("spawn"); s != j.end() && s->is_object())
			{
				is.SpawnX = s->value("x", 0.0f);
				is.SpawnZ = s->value("z", 0.0f);
				is.SpawnYaw = s->value("yaw", 0.0f);
			}

			if (std::string e = ReadJson(dir + "/ages.json", j); !e.empty()) return e;
			for (const Json& a : j.value("ages", Json::array()))
				Ages.push_back({ a.value("id", ""), a.value("materialAge", ""), a.value("resource", ""), a.value("goal", ""), a.value("ring", ""), a.value("goalCost", 0) });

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
			if (const auto c = j.find("carry"); c != j.end()) ec.Carry = ReadCounts(*c);
			for (const Json& g : j.value("goals", Json::array()))
				ec.Goals.push_back({ g.value("id", ""), g.value("resource", ""), g.value("unlocks", ""), g.value("amount", 0) });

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
				Layout.push_back({ p.value("element", ""), p.value("ring", ""), p.value("x", 0.0f), p.value("z", 0.0f), p.value("yaw", 0.0f), p.value("scale", 1.0f), p.value("fill", -1.0f) });
		}
		catch (const std::exception& e)
		{
			return std::string("incremental content: ") + e.what();
		}
		return Check();
	}

	std::string Content::Check() const
	{
		if (Island.Rings.empty()) return "island.json: no rings";
		if (Island.Resolution < 17 || Island.Size <= 0.0f) return "island.json: size and resolution must be positive (resolution >= 17)";
		for (size_t i = 0; i < Island.Rings.size(); ++i)
		{
			const Ring& r = Island.Rings[i];
			if (r.Id.empty()) return "island.json: a ring without id";
			if (r.Radius <= 0.0f || r.Height <= 0.0f) return "island.json: ring " + r.Id + " needs a positive radius and height";
			if (i > 0 && r.Radius <= Island.Rings[i - 1].Radius) return "island.json: ring " + r.Id + " must be wider than the one before";
			if (r.Radius * 2.0f >= Island.Size) return "island.json: ring " + r.Id + " does not fit in the heightmap";
		}
		if (!Island.Rings[0].Age.empty()) return "island.json: the first ring is there from the start (no age)";
		if (!Island.ClayRing.empty() && !FindRing(Island.ClayRing)) return "island.json: ground.clayRing names an unknown ring " + Island.ClayRing;
		if (std::hypot(Island.SpawnX, Island.SpawnZ) >= Island.Rings[0].Radius) return "island.json: the spawn must be on the first ring";

		std::set<std::string> ages;
		for (const Age& a : Ages)
		{
			if (a.Id.empty() || !ages.insert(a.Id).second) return "ages.json: empty or repeated age id '" + a.Id + "'";
			if (a.Resource.empty() || a.Goal.empty() || a.GoalCost <= 0) return "ages.json: age " + a.Id + " needs a resource, a goal and a positive goal cost";
			if (!a.Ring.empty() && !FindRing(a.Ring)) return "ages.json: age " + a.Id + " raises an unknown ring " + a.Ring;
		}
		if (Ages.size() != 6) return "ages.json: v1 has six ages (GDD 4), found " + std::to_string(Ages.size());
		for (const Ring& r : Island.Rings)
		{
			if (r.Age.empty()) continue;
			const Age* a = FindAge(r.Age);
			if (!a) return "island.json: ring " + r.Id + " names an unknown age " + r.Age;
			if (a->Ring != r.Id) return "island.json: ring " + r.Id + " opens with the age " + r.Age + ", but ages.json says that age raises '" + a->Ring + "'";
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
		}
		for (const Placement& p : Layout)
		{
			if (!FindElement(p.Element)) return "layout.json: unknown element '" + p.Element + "'";
			const int ring = RingIndex(p.Ring);
			if (ring < 0) return "layout.json: " + p.Element + " stands on an unknown ring '" + p.Ring + "'";
			const float r = std::hypot(p.X, p.Z);
			const float inner = ring > 0 ? Island.Rings[static_cast<size_t>(ring) - 1].Radius : 0.0f;
			if (r < inner - 2.0f || r > Island.Rings[static_cast<size_t>(ring)].Radius + 4.0f)
				return "layout.json: " + p.Element + " at " + std::to_string(r) + " m is not on its ring " + p.Ring;
		}
		return "";
	}

	const Age* Content::FindAge(const std::string& id) const
	{
		for (const Age& a : Ages) if (a.Id == id) return &a;
		return nullptr;
	}

	int Content::RingIndex(const std::string& id) const
	{
		for (size_t i = 0; i < Island.Rings.size(); ++i) if (Island.Rings[i].Id == id) return static_cast<int>(i);
		return -1;
	}

	const Element* Content::FindElement(const std::string& id) const
	{
		const auto it = Elements.find(id);
		return it == Elements.end() ? nullptr : &it->second;
	}

	const Ring* Content::FindRing(const std::string& id) const
	{
		for (const Ring& r : Island.Rings) if (r.Id == id) return &r;
		return nullptr;
	}
}
