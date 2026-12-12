#include "GB/Game/ResearchSeats.h"
#include "GB/Game/Tribe.h"
#include <cmath>
#include <vector>

// T380: the seats of the research stations and what moved each technology on (ResearchSeats.h).
namespace GB
{
	namespace
	{
		std::string Share(float v)
		{
			return std::to_string(static_cast<int>(std::lround(std::max(0.0f, v) * 100.0f))) + "%";
		}

		// "use (+8%)", or "use 0" when it gave nothing
		std::string Origin(const char* name, float gave)
		{
			return gave > 5e-4f ? std::string(name) + " (+" + Share(gave) + ")" : std::string(name) + " 0";
		}
	}

	const ResearchStationRule* ResearchSeats::Rule(const TribeContext& ctx)
	{
		const TechTree* tree = ctx.Knowledge.Techs();
		return tree && !tree->Rules.ResearchStation.Station.empty() ? &tree->Rules.ResearchStation : nullptr;
	}

	std::string ResearchSeats::Key(const std::string& building, int index) { return building + "#" + std::to_string(index + 1); }

	bool ResearchSeats::Taken(const TribeContext& ctx, const std::string& key, const std::string& by)
	{
		const auto& held = ctx.Claims.All();
		const auto it = held.find(key);
		if (it == held.end() || it->second == by) return false;
		// a claim counts while its member is still at its try (one cut short leaves it behind: the seat is free again)
		for (const TribeMember& m : ctx.Members)
			if (m.Name == it->second) return !m.Dead && m.Job == "experiment";
		return false;
	}

	ResearchSeats::Seat ResearchSeats::Free(const TribeContext& ctx, const TribeMember& m)
	{
		Seat best;
		const ResearchStationRule* rule = Rule(ctx);
		if (!rule) return best;
		const glm::vec2 from = ctx.Do.Where(m);
		float bestGap = 0.0f;
		const int seats = std::max(1, rule->Seats);
		for (const TribePlaced& p : ctx.Do.Placements())   // (by name: the first of two as near wins)
		{
			if (!p.State.Done || !p.Def || p.Def->Station != rule->Station) continue;
			const float gap = glm::distance(from, p.Pos);
			if (best.Found() && gap >= bestGap) continue;
			for (int i = 0; i < seats; ++i)
			{
				if (Taken(ctx, Key(p.Name, i), m.Name)) continue;
				best.Building = p.Name;
				best.Index = i;
				best.Where = SiteFrontTurned(p.Pos, *p.Def, p.Yaw, 0.8f * (static_cast<float>(i) - 0.5f * static_cast<float>(seats - 1)));
				bestGap = gap;
				break;
			}
		}
		return best;
	}

	float ResearchSeats::Seconds(const TribeContext& ctx, const Seat& seat, float seconds)
	{
		const ResearchStationRule* rule = Rule(ctx);
		if (!rule || seat.Found() || rule->Without <= 0.0f) return seconds;
		return seconds / rule->Without;   // (at the camp: fewer tries in the same time)
	}

	void ResearchSeats::Sit(TribeContext& ctx, const TribeMember& m, const Seat& seat)
	{
		Stand(ctx, m);
		if (seat.Found()) ctx.Claims.Claim(Key(seat.Building, seat.Index), m.Name);
	}

	void ResearchSeats::Stand(TribeContext& ctx, const TribeMember& m)
	{
		std::vector<std::string> mine;
		for (const auto& [key, who] : ctx.Claims.All())
			if (who == m.Name && key.find('#') != std::string::npos) mine.push_back(key);
		for (const std::string& key : mine)
		{
			const std::string building = key.substr(0, key.rfind('#'));
			for (const TribePlaced& p : ctx.Do.Placements())
				if (p.Name == building) { ctx.Claims.Release(key); break; }   // (only the seats of a building: nothing else is named so)
		}
	}

	std::string ResearchSeats::SeatOf(const TribeContext& ctx, const std::string& member)
	{
		const ResearchStationRule* rule = Rule(ctx);
		if (!rule) return {};
		for (const auto& [key, who] : ctx.Claims.All())
		{
			if (who != member) continue;
			const size_t hash = key.rfind('#');
			if (hash == std::string::npos) continue;
			const std::string building = key.substr(0, hash);
			for (const TribePlaced& p : ctx.Do.Placements())
				if (p.Name == building && p.Def && p.Def->Station == rule->Station) return building;
		}
		return {};
	}

	ResearchSeats::Explanation ResearchSeats::Explain(const TribeContext& ctx, const std::string& tech)
	{
		Explanation x;
		const ClanKnowledge& k = ctx.Knowledge;
		const TechTree* tree = k.Techs();
		if (!tree) return x;
		if (!tree->Find(tech)) { x.What = Explanation::State::NoTech; return x; }
		if (k.Clan().count(tech)) { x.What = Explanation::State::ClanKnows; return x; }
		// the member furthest on with it (by progress, then by what it tried; the first by name among equals)
		const AgentKnowledge* lead = nullptr;
		float leadAt = -1.0f;
		int leadTries = -1;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead) continue;
			const AgentKnowledge* a = k.Of(m.Name);
			if (!a) continue;
			if (a->Known.count(tech)) { x.What = Explanation::State::MemberKnows; x.Knower = m.Name; return x; }
			const auto p = a->Progress.find(tech);
			const float at = p == a->Progress.end() ? 0.0f : p->second;
			const auto l = a->Ledger.find(tech);
			const int tries = l == a->Ledger.end() ? 0 : l->second.Tries;
			if (at > leadAt + 1e-6f || (at > leadAt - 1e-6f && tries > leadTries)) { lead = a; leadAt = at; leadTries = tries; x.Lead = m.Name; }
		}
		x.What = Explanation::State::Learning;
		x.Share = std::max(0.0f, leadAt);
		if (lead)
			if (const auto l = lead->Ledger.find(tech); l != lead->Ledger.end()) x.Ledger = l->second;
		for (const TribeMember& m : ctx.Members)
			if (!m.Dead && m.Job == "experiment" && m.Detail == tech) x.On.push_back({ m.Name, SeatOf(ctx, m.Name) });
		if (const ResearchStationRule* rule = Rule(ctx))
		{
			x.Rule = true;
			x.Station = rule->Station;
			x.Without = rule->Without;
			x.Seats = std::max(1, rule->Seats);
			for (const TribePlaced& p : ctx.Do.Placements())
				if (p.State.Done && p.Def && p.Def->Station == rule->Station) ++x.Standing;
			if (const auto* defs = ctx.World.Buildings)
				for (const auto& [id, def] : *defs)   // (the first by id: the data's lore stone)
					if (def.Station == rule->Station) { x.StationBuilding = id; break; }
		}
		return x;
	}
	ResearchSeats::Explanation ResearchSeats::Explain(const Tribe& t, const std::string& tech) { return Explain(t.Context(), tech); }

	std::string ResearchSeats::Why(const TribeContext& ctx, const std::string& tech)
	{
		const Explanation x = Explain(ctx, tech);
		switch (x.What)
		{
		case Explanation::State::NoTree: return "there are no technologies loaded (everything is known)";
		case Explanation::State::NoTech: return "no technology '" + tech + "'";
		case Explanation::State::ClanKnows: return tech + ": the clan knows it";
		case Explanation::State::MemberKnows: return tech + ": " + x.Knower + " knows it (the clan does not yet)";
		case Explanation::State::Learning: break;
		}
		const ResearchLedger& ledger = x.Ledger;
		std::string s = tech + " " + Share(x.Share) + ": tries " + std::to_string(ledger.Tries);
		if (ledger.Trying > 5e-4f) s += " (+" + Share(ledger.Trying) + ")";
		s += ", " + Origin("use", ledger.Using) + ", " + Origin("watching", ledger.Watching) + ", " + Origin("lessons", ledger.Lessons);
		if (ledger.Other > 5e-4f) s += ", " + Origin("other clans and talk", ledger.Other);
		std::string now;
		for (const Explanation::Now& n : x.On) now += (now.empty() ? "" : ", ") + n.Member + " at " + (n.Seat.empty() ? std::string("the camp") : n.Seat);
		return s + "; " + (now.empty() ? std::string("nobody on it now") : now);
	}
	std::string ResearchSeats::Why(const Tribe& t, const std::string& tech) { return Why(t.Context(), tech); }
}
