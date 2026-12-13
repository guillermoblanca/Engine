#include "GB/Game/ResearchSeats.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/Workshops.h"
#include "GB/AI/Utility.h"
#include <algorithm>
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

		// "Lore_stone_1" -> "Lore stone 1" (the words of a command)
		std::string Joined(const std::vector<std::string>& words, size_t from, size_t to)
		{
			std::string s;
			for (size_t i = from; i < to && i < words.size(); ++i) s += (s.empty() ? "" : " ") + words[i];
			for (char& c : s) if (c == '_') c = ' ';
			return s;
		}

		const TribeMember* Living(const TribeContext& ctx, const std::string& name)
		{
			for (const TribeMember& m : ctx.Members) if (m.Name == name && !m.Dead) return &m;
			return nullptr;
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
		// T412: a seat someone living is assigned to is that one's, whatever it does now
		for (const auto& [member, post] : ctx.Colony.Research.Posts())
			if (member != by && Key(post.Building, post.Seat) == key && Living(ctx, member)) return true;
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
		if (const Seat mine = PostSeat(ctx, m); mine.Found()) return mine;   // T412: a posted member sits at its own seat, at no other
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
				best.Where = SeatWhere(p, i, seats);
				bestGap = gap;
				break;
			}
		}
		return best;
	}

	glm::vec2 ResearchSeats::SeatWhere(const TribePlaced& p, int index, int seats)
	{
		return SiteFrontTurned(p.Pos, *p.Def, p.Yaw, 0.8f * (static_cast<float>(index) - 0.5f * static_cast<float>(seats - 1)));
	}

	bool ResearchSeats::Station(const TribeContext& ctx, const std::string& building, TribePlaced* out)
	{
		const ResearchStationRule* rule = Rule(ctx);
		if (!rule) return false;
		for (const TribePlaced& p : ctx.Do.Placements())
			if (p.Name == building && p.State.Done && p.Def && p.Def->Station == rule->Station)
			{
				if (out) *out = p;
				return true;
			}
		return false;
	}

	// ------------------------------------------------------------------ T412: the posts
	int ResearchSeats::Places(const TribeContext& ctx, const std::string& building)
	{
		return Station(ctx, building) ? std::max(1, Rule(ctx)->Seats) : 0;
	}

	std::vector<std::string> ResearchSeats::Assigned(const TribeContext& ctx, const std::string& building)
	{
		std::vector<std::string> out(static_cast<size_t>(Places(ctx, building)));
		for (const auto& [member, post] : ctx.Colony.Research.Posts())
			if (post.Building == building && post.Seat >= 0 && post.Seat < static_cast<int>(out.size()) && out[static_cast<size_t>(post.Seat)].empty() && Living(ctx, member))
				out[static_cast<size_t>(post.Seat)] = member;
		return out;
	}
	std::vector<std::string> ResearchSeats::Assigned(const Tribe& t, const std::string& building) { return Assigned(t.Context(), building); }

	ResearchSeats::Seat ResearchSeats::PostSeat(const TribeContext& ctx, const TribeMember& m)
	{
		Seat seat;
		if (m.Dead) return seat;
		const ResearchQueue::Post* post = ctx.Colony.Research.PostOf(m.Name);
		TribePlaced p;
		if (!post || !Station(ctx, post->Building, &p)) return seat;
		const int seats = std::max(1, Rule(ctx)->Seats);
		if (post->Seat < 0 || post->Seat >= seats) return seat;
		seat.Building = p.Name;
		seat.Index = post->Seat;
		seat.Where = SeatWhere(p, post->Seat, seats);
		return seat;
	}

	std::string ResearchSeats::PostOf(const TribeContext& ctx, const std::string& member)
	{
		const TribeMember* m = Living(ctx, member);
		return m ? PostSeat(ctx, *m).Building : std::string();
	}
	std::string ResearchSeats::PostOf(const Tribe& t, const std::string& member) { return PostOf(t.Context(), member); }

	ResearchSeats::Reply ResearchSeats::Assign(TribeContext& ctx, const std::string& building, const std::string& member, std::string* left)
	{
		if (left) left->clear();
		if (!Station(ctx, building)) return { false, building + " is not a standing research station of the clan" };
		const TribeMember* m = Living(ctx, member);
		if (!m || m->Player) return { false, "no living member is called " + member };
		const std::vector<std::string> seats = Assigned(ctx, building);
		if (const auto at = std::find(seats.begin(), seats.end(), member); at != seats.end())
			return { true, building + ": " + member + " has seat " + std::to_string(at - seats.begin() + 1) + " already" };
		const auto free = std::find(seats.begin(), seats.end(), std::string());
		if (free == seats.end()) return { false, building + " has no free seat" };
		const int index = static_cast<int>(free - seats.begin());
		std::string text = building + ": " + member + " takes seat " + std::to_string(index + 1);
		// one post a person: another seat, or a workshop, is left (the answer says which)
		if (const std::string before = PostOf(ctx, member); !before.empty())
		{
			text += "; " + member + " leaves its seat at " + before;
			if (left) *left = before;
		}
		if (const std::string shop = ctx.Colony.Shops.WorkplaceOf(ctx, member); !shop.empty())
		{
			ctx.Colony.Shops.Unassign(ctx, shop, member);
			text += "; " + member + " no longer works at " + shop;
			if (left) *left = shop;
		}
		ctx.Colony.Research.SetPost(member, { building, index });
		if (ctx.Colony.Research.Current(ctx).empty()) text += "; nothing in the research queue: it works by its table until there is";
		return { true, text };
	}

	ResearchSeats::Reply ResearchSeats::Unassign(TribeContext& ctx, const std::string& building, const std::string& member)
	{
		const ResearchQueue::Post* post = ctx.Colony.Research.PostOf(member);
		if (!post || post->Building != building) return { false, member + " has no seat at " + building };
		ctx.Colony.Research.DropPost(member);
		return { true, building + ": " + member + " leaves its seat (back to its table of work)" };
	}

	bool ResearchSeats::Mine(const TribeContext& ctx, const TribeMember& m, const std::string& kind)
	{
		if (kind != "experiment" || ctx.Colony.Research.Posts().empty()) return false;
		return PostSeat(ctx, m).Found() && ColonyOrders::Unfit(ctx, m).empty();   // (a critical need cuts it, as a workshop's work)
	}

	void ResearchSeats::Weigh(const TribeContext& ctx, const TribeMember& m, UtilityOption& o)
	{
		if (o.Kind != "experiment" || !Mine(ctx, m, o.Kind) || o.Score >= kPostWant) return;
		o.Score = kPostWant;
		o.Factors.push_back({ "its research post", kPostWant });
	}

	ResearchSeats::Duty ResearchSeats::DutyOf(const TribeContext& ctx, const TribeMember& m)
	{
		Duty d;
		const Seat seat = PostSeat(ctx, m);
		if (!seat.Found()) return d;
		d.Building = seat.Building;
		if (m.Job == "experiment") { d.What = Duty::State::Working; d.Tech = m.Detail; return d; }
		d.Tech = ctx.Colony.Research.Current(ctx);
		if (d.Tech.empty()) { d.What = Duty::State::EmptyQueue; return d; }
		if (const std::string why = ColonyOrders::Unfit(ctx, m); !why.empty()) { d.What = Duty::State::Critical; d.Why = why; return d; }
		const ClanKnowledge& k = ctx.Knowledge;
		if (m.Body && ctx.World.Recipes)
			if (const std::string next = k.NextExperiment(m.Name, ctx.Time, ctx.Store, m.Body->Bag(), *ctx.World.Recipes); !next.empty())
			{
				d.What = Duty::State::Going;
				d.Tech = next;
				return d;
			}
		if (const AgentKnowledge* a = k.Of(m.Name); a && a->NextTry > ctx.Time) { d.What = Duty::State::Waiting; return d; }
		d.What = k.CanInvent(m.Name, d.Tech) ? Duty::State::Lacks : Duty::State::Cannot;
		return d;
	}
	ResearchSeats::Duty ResearchSeats::DutyOf(const Tribe& t, const TribeMember& m) { return DutyOf(t.Context(), m); }

	std::string ResearchSeats::DutyText(const Duty& d)
	{
		switch (d.What)
		{
		case Duty::State::None: return {};
		case Duty::State::Working: return "works out " + d.Tech;
		case Duty::State::Going: return "goes to its seat to work out " + d.Tech;
		case Duty::State::EmptyQueue: return "nothing in the research queue";
		case Duty::State::Critical: return "a critical need first (" + d.Why + ")";
		case Duty::State::Waiting: return "waits for its next try at " + d.Tech;
		case Duty::State::Lacks: return "lacks what " + d.Tech + " needs to be tried";
		case Duty::State::Cannot: return "cannot work out " + d.Tech + " alone";
		}
		return {};
	}

	std::string ResearchSeats::Report(const TribeContext& ctx, const std::string& building)
	{
		const ResearchStationRule* rule = Rule(ctx);
		if (!rule) return "the rules name no research station";
		if (!building.empty() && !Station(ctx, building)) return building + " is not a standing research station of the clan";
		std::string out;
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (!p.State.Done || !p.Def || p.Def->Station != rule->Station || (!building.empty() && p.Name != building)) continue;
			std::string line = p.Name + ":";
			const std::vector<std::string> seats = Assigned(ctx, p.Name);
			for (size_t i = 0; i < seats.size(); ++i)
			{
				line += std::string(i ? "," : "") + " seat " + std::to_string(i + 1) + " ";
				const TribeMember* m = seats[i].empty() ? nullptr : Living(ctx, seats[i]);
				if (!m) { line += "free"; continue; }
				line += m->Name + " (" + DutyText(DutyOf(ctx, *m)) + ")";
			}
			out += (out.empty() ? "" : "\n") + line;
		}
		if (out.empty()) return "the clan has no standing research station";
		return out;
	}

	ResearchSeats::Reply ResearchSeats::Command(TribeContext& ctx, const std::vector<std::string>& w)
	{
		const char* usage = "usage: game research seat <building> assign|unassign <person> | game research seats [<building>]";
		if (w.empty()) return { false, usage };
		if (w[0] == "seats")
		{
			const std::string building = Joined(w, 1, w.size());
			const std::string text = Report(ctx, building);
			return { Rule(ctx) && (building.empty() || Station(ctx, building)), text };
		}
		if (w[0] != "seat") return { false, usage };
		size_t k = 1;
		while (k < w.size() && w[k] != "assign" && w[k] != "unassign") ++k;
		const std::string building = Joined(w, 1, k);
		const std::string member = Joined(w, k + 1, w.size());
		if (k == w.size() || building.empty() || member.empty()) return { false, usage };
		return w[k] == "assign" ? Assign(ctx, building, member) : Unassign(ctx, building, member);
	}
	ResearchSeats::Reply ResearchSeats::Command(Tribe& t, const std::vector<std::string>& words) { TribeContext ctx = t.Context(); return Command(ctx, words); }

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
