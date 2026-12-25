#include "Carpentry.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace GB::Incremental
{
	std::string CarpentryDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/carpentry.json");
		if (!f) return "";
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			After = j.at("after").get<std::string>();
			const nlohmann::json& b = j.at("bench");
			House = b.at("house").get<std::string>();
			Bench = { b.at("x").get<float>(), b.at("z").get<float>() };
			Top = b.value("top", Top);
			Width = b.value("width", Width);
			const nlohmann::json& s = j.at("strokes");
			Period = s.at("period").get<float>();
			Window = s.at("window").get<float>();
			Good = s.at("good").get<int>();
			Rest = s.at("rest").get<float>();
			Order = j.at("order").get<int>();
			KeepTiles = j.value("keepTiles", 0);
			Opened = j.value("opened", "");
			for (const nlohmann::json& d : j.at("designs"))
			{
				FurnitureDesign n;
				n.Id = d.at("id").get<std::string>();
				n.Joints = d.at("joints").get<int>();
				n.Cost = d.at("cost").get<std::map<std::string, int>>();
				n.Model = d.value("model", "");
				if (Find(n.Id) || n.Joints < 1 || n.Cost.empty()) return "carpentry.json: " + n.Id + " needs its own id, its joints and its cost";
				Designs.push_back(std::move(n));
			}
		}
		catch (const nlohmann::json::exception& e) { return std::string("carpentry.json: ") + e.what(); }
		if (Period <= 0.0f || Window <= 0.0f || Window >= 0.5f || Good < 1 || Rest < 0.0f || Order < 1 || Designs.empty()) return "carpentry.json: the strokes, the order and the designs";
		return "";
	}

	const FurnitureDesign* CarpentryDef::Find(const std::string& id) const
	{
		for (const FurnitureDesign& d : Designs) if (d.Id == id) return &d;
		return nullptr;
	}

	bool Game::CarpentryOpen() const { return !Data->Carpentry.Designs.empty() && GateOpen(Data->Carpentry.After); }

	bool Game::CarpenterBench(glm::vec2& at, float& yaw) const
	{
		for (const SiteInstance& s : Sites)
		{
			if (s.Def->Id != Data->Carpentry.House) continue;
			const float r = glm::radians(s.Yaw), c = std::cos(r), n = std::sin(r);
			const glm::vec2& l = Data->Carpentry.Bench;
			at = s.At + glm::vec2(c * l.x + n * l.y, -n * l.x + c * l.y);
			yaw = s.Yaw;
			return true;
		}
		return false;
	}

	const FurnitureDesign* Game::DesignNow() const
	{
		const CarpentryDef& d = Data->Carpentry;
		if (const FurnitureDesign* on = d.Find(Carpentry.Piece)) return on;
		if (const FurnitureDesign* chosen = d.Find(Carpentry.Choice)) return chosen;
		return d.Designs.empty() ? nullptr : &d.Designs.front();
	}

	void Game::CycleDesign()
	{
		const Ordered said(*this, "cycleDesign", {});
		const std::vector<FurnitureDesign>& all = Data->Carpentry.Designs;
		if (all.empty() || !Carpentry.Piece.empty()) return;   // (what is on the bench is finished first)
		size_t at = 0;
		for (size_t i = 0; i < all.size(); ++i) if (all[i].Id == Carpentry.Choice) at = i;
		Carpentry.Choice = all[(at + 1) % all.size()].Id;
	}

	float Game::CarveMark() const
	{
		const float t = std::fmod(Carpentry.Mark / Data->Carpentry.Period, 1.0f);
		return t < 0.5f ? 2.0f * t : 2.0f - 2.0f * t;
	}

	CarveResult Game::Carve(float mark)
	{
		const float early = mark < 0.0f ? 0.0f : 0.4f;   // (it comes from another's game: a moment earlier or later than here)
		if (mark < 0.0f) mark = CarveMark();
		const Ordered said(*this, "carve", { mark });
		const CarpentryDef& d = Data->Carpentry;
		CarpentryState& k = Carpentry;
		const FurnitureDesign* f = DesignNow();
		if (!CarpentryOpen() || !f) return CarveResult::None;
		if (k.Piece.empty())
		{
			if (!CanAfford(f->Cost)) return CarveResult::None;
			Pay(f->Cost);
			k.Piece = f->Id;
			k.Joined = 0;
			k.Mark = 0.0f;
			k.Wait = d.Rest;
			return CarveResult::Started;
		}
		if (k.Wait > early) return CarveResult::None;
		const bool good = std::fabs(mark - 0.5f) <= d.Window;
		k.Joined += good ? d.Good : 1;
		k.Wait = d.Rest;
		if (k.Joined < f->Joints) return good ? CarveResult::Good : CarveResult::Joint;
		// done: in the arms while it fits, or else kept at home
		if (Room(f->Id) >= 1) ++Me().Carried[f->Id]; else ++Stock[f->Id];
		k.Piece.clear();
		k.Joined = 0;
		++k.Made;
		return CarveResult::Done;
	}

	void Game::TickCarpentry(float dt)
	{
		if (Carpentry.Piece.empty()) return;
		Carpentry.Mark = std::fmod(Carpentry.Mark + dt, Data->Carpentry.Period);
		Carpentry.Wait = std::max(0.0f, Carpentry.Wait - dt);
	}
}
