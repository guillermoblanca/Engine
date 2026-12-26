#include "Game.h"
#include <algorithm>
#include <cmath>

// The open order (the director 2026-12-26): what the player can go for now, in whatever order, and what the game suggests. Some of the works
// are goals with a site; the rest (Economy::Works) are bought where each belongs, and only counted here.
namespace GB::Incremental
{
	int Game::WorkIndex(const std::string& id) const
	{
		for (size_t i = 0; i < Data->Econ.Works.size(); ++i) if (Data->Econ.Works[i].Id == id) return static_cast<int>(i);
		return -1;
	}

	bool Game::WorkDone(int work) const
	{
		if (work < 0 || work >= static_cast<int>(Data->Econ.Works.size())) return false;
		const Economy::Linked& w = Data->Econ.Works[static_cast<size_t>(work)];
		if (w.Kind == "tool") return Owns(w.Target);
		if (w.Kind == "bots") return BotCount(w.Target) > 0;
		if (w.Kind == "stall") return Boxes.count(w.Target) > 0;
		if (w.Kind == "kiln") return Clay.Built;
		if (w.Kind == "claywork") return Clay.Works.count(w.Target) > 0;
		if (w.Kind == "zip") return ZipBuilt;
		if (w.Kind == "mine") return MineLevel(w.Target) > 0;
		if (w.Kind == "wheel") return AutoLevelOf(w.Target) > 0;
		if (w.Kind == "post") return std::any_of(Posts.begin(), Posts.end(), [&](const PostInstance& p) { return p.Def->Id == w.Target && p.Built; });
		return false;
	}

	bool Game::WorkOpen(int work) const
	{
		if (work < 0 || work >= static_cast<int>(Data->Econ.Works.size()) || WorkDone(work)) return false;
		const Economy::Linked& w = Data->Econ.Works[static_cast<size_t>(work)];
		if (!GateOpen(w.After)) return false;
		if (w.Kind == "tool") { const Tool* t = Data->Hand.FindTool(w.Target); return GateOpen(t->CraftAt) && GateOpen(t->After); }
		if (w.Kind == "bots") return BotOpen(w.Target);
		if (w.Kind == "stall") return StallOffered(w.Target);
		if (w.Kind == "kiln") return ClayOpen();
		if (w.Kind == "claywork") { const ClayWork* next = NextClayWork(); return next && next->Id == w.Target; }
		if (w.Kind == "zip") return ZipOpen();
		if (w.Kind == "mine") return MineWorkOpen(w.Target);
		if (w.Kind == "wheel") return Built(w.Target);
		if (w.Kind == "post") for (size_t i = 0; i < Posts.size(); ++i) if (Posts[i].Def->Id == w.Target) return PostOpen(static_cast<int>(i));
		return false;
	}

	std::map<std::string, int> Game::WorkCost(int work) const
	{
		if (work < 0 || work >= static_cast<int>(Data->Econ.Works.size())) return {};
		const Economy::Linked& w = Data->Econ.Works[static_cast<size_t>(work)];
		const auto coins = [](double n) { return std::map<std::string, int>{ { "coin", static_cast<int>(std::lround(n)) } }; };
		if (w.Kind == "tool") return Data->Hand.FindTool(w.Target)->CraftCost;
		if (w.Kind == "bots") return coins(BotCost(w.Target));
		if (w.Kind == "stall") return Data->Econ.FindStall(w.Target)->Cost;
		if (w.Kind == "kiln") return Data->Clay.Cost;
		if (w.Kind == "claywork") return Data->Clay.Works[static_cast<size_t>(Data->Clay.Find(w.Target))].Cost;
		if (w.Kind == "zip") return Data->Rides.Cost;
		if (w.Kind == "mine") return coins(std::max(MineWorkCost(w.Target), 0.0));
		if (w.Kind == "wheel") return coins(AutoLevelCost(w.Target));
		for (size_t i = 0; i < Posts.size(); ++i) if (Posts[i].Def->Id == w.Target) return coins(PostCost(static_cast<int>(i)));
		return {};
	}

	int Game::WorksBuilt() const
	{
		int n = 0;
		for (const SiteInstance& s : Sites) n += s.Target->Work && s.Built;
		for (size_t i = 0; i < Data->Econ.Works.size(); ++i) n += WorkDone(static_cast<int>(i)) && GateOpen(Data->Econ.Works[i].After);
		return n;
	}

	bool Game::WorksWanted() const
	{
		for (size_t i = 0; i < Sites.size(); ++i)
			if (const SiteInstance& s = Sites[i]; s.Target->Works > 0 && !s.Built && !s.Held && (s.Target->Hito.empty() || HitoOpen(s.Target->Hito)) && (s.Target->After.empty() || Built(s.Target->After)))
				return WorksBuilt() < s.Target->Works;
		return false;
	}

	bool Game::AllBuilt() const
	{
		for (const SiteInstance& s : Sites) if (!s.Built) return false;
		for (size_t i = 0; i < Hitos.size(); ++i) if (HitoOffered(static_cast<int>(i))) return false;
		return true;
	}

	bool Game::CanPin(const std::string& id) const
	{
		for (size_t i = 0; i < Sites.size(); ++i) if (Sites[i].Target->Id == id) return SiteOpen(static_cast<int>(i));
		return HitoOffered(HitoIndex(id)) || WorkOpen(WorkIndex(id));
	}

	Meta Game::CurrentMeta() const
	{
		// the player's choice; else what the game suggests: the cheapest thing open, be it a work, the house or the hito. A work of another trade
		// than the player's counts double: theirs first. The works that are no goal are suggested only while a house waits for more of them
		if (!Pinned.empty())
		{
			for (size_t i = 0; i < Sites.size(); ++i) if (Sites[i].Target->Id == Pinned && SiteOpen(static_cast<int>(i))) return { Meta::Kind::Site, static_cast<int>(i) };
			if (const int h = HitoIndex(Pinned); HitoOffered(h)) return { Meta::Kind::Hito, h };
			if (const int w = WorkIndex(Pinned); WorkOpen(w)) return { Meta::Kind::Work, w };
		}
		Meta best;
		double least = 0.0;
		const auto consider = [&](Meta what, double coins, const std::string& trade)
		{
			const double price = coins * (!trade.empty() && !TradeId.empty() && trade != TradeId ? 2.0 : 1.0);
			if (best.What == Meta::Kind::End || price < least) { best = what; least = price; }
		};
		const auto coinsOf = [](const std::map<std::string, int>& cost) { const auto it = cost.find("coin"); return it == cost.end() ? 0.0 : static_cast<double>(it->second); };
		for (size_t i = 0; i < Hitos.size(); ++i)
			if (HitoOffered(static_cast<int>(i))) consider({ Meta::Kind::Hito, static_cast<int>(i) }, coinsOf(Hitos[i].Def->Cost), "");
		for (size_t i = 0; i < Sites.size(); ++i)
			if (SiteOpen(static_cast<int>(i))) consider({ Meta::Kind::Site, static_cast<int>(i) }, Sites[i].Target->Amount, Sites[i].Target->Work ? Sites[i].Target->Trade : "");
		if (WorksWanted())
			for (size_t i = 0; i < Data->Econ.Works.size(); ++i)
				if (WorkOpen(static_cast<int>(i))) consider({ Meta::Kind::Work, static_cast<int>(i) }, coinsOf(WorkCost(static_cast<int>(i))), Data->Econ.Works[i].Trade);
		return best;
	}

	int Game::CurrentSiteIndex() const
	{
		const Meta m = CurrentMeta();
		return m.What == Meta::Kind::Site ? m.Index : -1;
	}

	int Game::WorkNeeds(const std::string& resource) const
	{
		const Meta m = CurrentMeta();
		if (m.What != Meta::Kind::Work || resource == "coin") return 0;
		const std::map<std::string, int> cost = WorkCost(m.Index);
		const auto it = cost.find(resource);
		return it == cost.end() ? 0 : it->second;
	}

	int Game::NeededNow(const std::string& resource) const
	{
		int n = WorkNeeds(resource);
		for (size_t i = 0; i < Sites.size(); ++i)
			if (const int k = MaterialNeeded(static_cast<int>(i), resource); k > 0 && SiteOpen(static_cast<int>(i))) n += k;
		return n;
	}
}
