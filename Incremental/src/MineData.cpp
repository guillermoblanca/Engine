#include "MineData.h"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	namespace
	{
		using Json = nlohmann::json;
		glm::vec2 V2(const Json& j) { return { j.at(0).get<float>(), j.at(1).get<float>() }; }
		glm::vec3 V3(const Json& j) { return { j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>() }; }
		std::vector<glm::vec2> Line(const Json& j) { std::vector<glm::vec2> out; for (const Json& p : j) out.push_back(V2(p)); return out; }
	}

	std::string MineDef::Load(const std::string& dir)
	{
		*this = MineDef{};
		const std::string path = dir + "/mine.json";
		std::error_code ec;
		if (!std::filesystem::exists(std::filesystem::path(path), ec)) return "";
		try
		{
			std::ifstream in(path);
			const Json j = Json::parse(in);
			After = j.value("after", "");
			Origin = V2(j.at("origin"));
			const Json& gate = j.at("gate");
			Cave = gate.value("cave", "");
			Inside = V2(gate.at("inside"));
			GateReach = gate.value("reach", 3.0f);
			Seed = j.value("seed", 1u);
			for (const Json& h : j.at("halls")) Halls.push_back({ h.value("id", ""), Line(h.at("line")), h.value("half", 2.0f), h.value("tall", 3.4f) });
			const Json& c = j.at("chamber");
			ChamberAt = V2(c.at("center"));
			ChamberRadii = V2(c.at("radii"));
			ChamberWall = c.value("wall", 5.0f);
			ChamberTall = c.value("tall", 12.0f);
			const Json& sky = j.at("skylight");
			SkyAt = V2(sky.at("at"));
			SkyRadius = sky.value("radius", 2.5f);
			SkyFrom = sky.value("from", 9.0f);
			SkyTo = sky.value("to", 22.0f);
			Rough = j.value("rough", 0.6f);
			Track = Line(j.at("track"));
			Branch = Line(j.value("branch", Json::array()));
			TipAt = V2(j.at("tip").at("at"));
			TipS = j.at("tip").value("s", 1.0f);
			const Json& w = j.at("wagon");
			WagonLength = w.value("length", 1.9f);
			WagonCapacity = w.value("capacity", 60);
			WagonSpeed = w.value("speed", 9.0f);
			WagonAccel = w.value("accel", 4.5f);
			WagonBrake = w.value("brake", 9.0f);
			WagonDrag = w.value("drag", 0.5f);
			for (const Json& s : j.at("stops")) Stops.push_back({ s.value("id", ""), s.value("s", 0.0f), V2(s.at("at")), s.value("capacity", 200) });
			const Json& d = j.at("deck");
			DeckHeight = d.value("height", 4.0f);
			DeckWidth = d.value("width", 2.0f);
			Deck = Line(d.at("line"));
			for (const Json& s : j.value("stairs", Json::array())) Stairs.push_back({ V2(s.at("from")), V2(s.at("to")), s.value("width", 1.5f) });
			for (const Json& u : j.value("uppers", Json::array())) Uppers.push_back({ u.value("height", 7.0f), u.value("width", 1.6f), Line(u.at("line")) });
			for (const Json& l : j.value("ladders", Json::array())) Ladders.push_back({ V2(l.at("at")), l.value("from", 0.0f), l.value("to", 4.0f), l.value("yaw", 0.0f) });
			for (const Json& part : j.at("sections")) Sections.push_back({ part.value("id", ""), part.value("after", ""), part.value("cost", 0.0), part.value("power", 1.0f) });
			const auto section = [&](const Json& o, const char* key)
			{
				const std::string id = o.value(key, "");
				const int i = FindSection(id);
				if (!id.empty() && i < 0) throw std::runtime_error(std::string(key) + " names the unknown stretch " + id);
				return i;
			};
			for (const Json& b : j.at("barriers")) Barriers.push_back({ V2(b.at("at")), b.value("face", 0.0f), b.value("half", 1.95f), b.value("until", ""), b.value("planks", false) });
			for (const Json& a : j.value("arches", Json::array())) Arches.push_back({ V2(a.at("at")), a.value("face", 0.0f), a.value("half", 2.5f), a.value("spring", 1.9f), a.value("thick", 0.3f) });
			for (const Json& r : j.value("ruins", Json::array())) Ruins.push_back({ r.value("kind", ""), V2(r.at("at")), r.value("yaw", 0.0f), r.value("size", 1.0f), section(r, "section") });
			for (const auto& [id, o] : j.at("ores").items())
				Ores[id] = { o.value("health", 60.0f), o.value("yield", 3), o.value("price", 40), o.value("material", ""), o.value("clay", ""), o.value("with", ""), o.value("loose", ""), o.value("shards", false), o.value("clear", ""), o.value("weight", 1) };
			for (const Json& k : j.at("works")) Works.push_back({ k.value("id", ""), k.value("after", ""), k.value("cost", 0.0), k.value("growth", 1.0), k.value("levels", 1) });
			for (const Json& v : j.at("veins"))
			{
				Vein n;
				n.Id = v.value("id", "");
				n.Resource = v.value("resource", "");
				n.After = v.value("after", "");
				n.At = V2(v.at("at"));
				n.Face = v.value("face", 0.0f);
				n.Height = v.value("h", 1.6f);
				n.Size = V2(v.at("size"));
				n.Deck = v.value("deck", false);
				n.Crystals = v.value("crystals", false);
				n.Section = section(v, "section");
				n.Stop = -1;
				for (size_t i = 0; i < Stops.size(); ++i) if (Stops[i].Id == v.value("stop", "")) n.Stop = static_cast<int>(i);
				if (n.Stop < 0) return "mine.json: vein " + n.Id + " names no known stop";
				if (!Ores.count(n.Resource)) return "mine.json: vein " + n.Id + " gives " + n.Resource + ", which is not in ores";
				if (!n.After.empty() && !FindWork(n.After) && FindSection(n.After) < 0) return "mine.json: vein " + n.Id + " waits for the unknown work " + n.After;
				Veins.push_back(n);
			}
			for (const Json& v : j.value("clusters", Json::array()))
			{
				Vein n;
				n.Resource = v.value("resource", "quartz");
				if (!Ores.count(n.Resource)) return "mine.json: a cluster of " + n.Resource + ", which is not in ores";
				n.At = V2(v.at("at"));
				n.Face = v.value("face", 0.0f);
				n.Height = v.value("h", 1.0f);
				n.Size = V2(v.at("size"));
				n.Crystals = true;
				Clusters.push_back(n);
			}
			for (const Section& part : Sections)
				if (part.Id.empty() || part.Cost <= 0.0 || (!part.After.empty() && !FindWork(part.After))) return "mine.json: the stretch '" + part.Id + "' needs a cost and a known after";
			for (const Barrier& b : Barriers)
				if (!FindWork(b.Until) && FindSection(b.Until) < 0) return "mine.json: a barrier waits for the unknown " + b.Until;
			for (const Work& k : Works)
				if (k.Id.empty() || k.Levels < 1 || k.Cost <= 0.0 || (!k.After.empty() && !FindWork(k.After))) return "mine.json: the work '" + k.Id + "' needs a cost, levels and a known after";
			for (const auto& [id, o] : Ores)
				if (o.Health <= 0.0f || o.Yield < 1 || o.Price < 1 || o.Weight < 1) return "mine.json: the ore " + id + " needs health, yield, price and weight";
			const Json& m = j.at("miner");
			MinerElement = m.value("element", "");
			MinerReal = m.value("real", "");
			MinerSeconds = m.value("seconds", 4.5f);
			MinerDrill = m.value("drill", 0.25f);
			HaulWait = j.at("haul").value("wait", 12.0f);
			HaulSpeed = j.at("haul").value("speed", 6.0f);
			const Json& l = j.at("lamp");
			LampModel = l.value("model", "");
			LampReal = l.value("real", "");
			LampColor = V3(l.at("color"));
			LampIntensity = l.value("intensity", 30.0f);
			LampRadius = l.value("radius", 12.0f);
			LampSize = l.value("size", 0.0f);
			if (const Json h = j.value("hand", Json::object()); !h.empty()) Hand = { V3(h.at("color")), h.value("intensity", 8.0f), h.value("radius", 9.0f), h.value("lit", 0.3f) };
			for (const Json& f : j.value("fills", Json::array())) Fills.push_back({ V3(f.at("at")), V3(f.at("color")), f.value("intensity", 30.0f), f.value("radius", 12.0f), section(f, "section"), f.value("dim", 1.0f), f.value("day", false)});
			for (const Json& part : j.at("sections"))
				for (const Json& p : part.at("lamps")) { Lamps.push_back(V3(p)); LampSection.push_back(FindSection(part.value("id", ""))); }
			if (const auto b = j.find("box"); b != j.end()) Box = { b->value("element", ""), V2(b->at("at")), b->value("yaw", 0.0f), section(*b, "section"), V3(b->at("solid")) };
			for (const Json& p : j.value("props", Json::array()))
				Props.push_back({ p.value("model", ""), p.value("real", ""), V2(p.at("at")), p.value("h", 0.0f), p.value("yaw", 0.0f), p.value("scale", 1.0f),
					p.contains("solid") ? V3(p.at("solid")) : glm::vec3(0.0f), section(p, "section"), section(p, "until"), p.value("roll", 0.0f) });
			for (const Json& p : j.value("outcrops", Json::array())) Outcrops.push_back({ V2(p.at("at")), V2(p.at("radii")), p.value("tall", 4.0f) });
			for (const Json& p : j.value("piles", Json::array()))
				Piles.push_back({ V2(p.at("at")), p.value("yaw", 0.0f), V2(p.at("size")), p.value("blocks", false), p.at("materials").get<std::vector<std::string>>(), p.value("lump", 0.12f) });
			for (const Json& p : j.value("wet", Json::array())) Wet.push_back({ p.at(0).get<float>(), p.at(1).get<float>(), p.at(2).get<float>(), p.at(3).get<float>() });
			if (const auto it = j.find("points"); it != j.end() && !Branch.empty())
			{
				Switch = { it->value("s", 6.0f), V2(it->at("at")), section(*it, "section") };
				float run = 0.0f;   // (the track's points before it, then the branch's)
				for (size_t i = 0; i < Track.size(); ++i)
				{
					if (i > 0) run += glm::length(Track[i] - Track[i - 1]);
					if (run < Switch.S) Way.push_back(Track[i]);
				}
				Way.insert(Way.end(), Branch.begin(), Branch.end());
			}
			for (const Json& p : j.value("bells", Json::array())) Bells.push_back({ p.value("id", ""), V2(p.at("at")), p.value("s", 0.0f), section(p, "section"), p.value("after", "") });
			if (const auto it = w.find("lamp"); it != w.end()) WagonLamp = { V3(it->at("color")), it->value("intensity", 0.0f), it->value("radius", 9.0f) };
			if (Track.size() < 3 || Deck.size() < 2 || Halls.empty() || Stops.empty() || Barriers.empty() || Sections.empty() || Lamps.size() + Fills.size() > 64 || MinerSeconds <= 0.0f) return "mine.json: it needs halls, a track, a deck, stops, stretches and a barrier, and at most 64 lights";
		}
		catch (const std::exception& e)
		{
			return std::string("mine.json: ") + e.what();
		}
		return "";
	}
}
