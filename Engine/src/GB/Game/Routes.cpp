// T372: the last legs of each person's walks. See Routes.h.
#include "GB/Game/Routes.h"
#include "GB/Game/HomeMeals.h"
#include "GB/Game/Tribe.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace GB
{
	namespace
	{
		std::string Coord(const glm::vec2& p)
		{
			char b[64];
			std::snprintf(b, sizeof b, "(%.1f, %.1f)", static_cast<double>(p.x), static_cast<double>(p.y));
			return b;
		}

		// the targets of an option that name no place of their own (the building near where it goes says it better)
		bool Generic(const std::string& target) { return target.empty() || target == "bag" || target == "pantry" || target == "store" || target[0] == '@' || target.rfind("store@", 0) == 0 || target.rfind("hauled", 0) == 0; }
	}

	void Routes::Record(const TribeContext& ctx, const TribeMember& m, const glm::vec2& from, const UtilityOption& o)
	{
		if (glm::distance(from, o.Where) < MinLeg) return;
		RouteLeg leg;
		leg.From = from;
		leg.To = o.Where;
		leg.Why = o.Kind + (Generic(o.Target) && o.Target != "pantry" ? std::string() : " " + o.Target);
		// the place: what the option names (a node, a site, a person), else a building of the clan it goes to (within its footprint and a little
		// more: its house to sleep or eat, the store building), else the camp
		if (!Generic(o.Target)) leg.Place = o.Target;
		float best = 1e9f;
		if (leg.Place.empty())
			for (const TribePlaced& p : ctx.Do.Placements())
			{
				if (!p.Def) continue;
				const float d = glm::distance(p.Pos, o.Where);
				if (d <= p.Def->Radius() + 2.5f && d < best) { best = d; leg.Place = p.Name; }
			}
		if (leg.Place.empty()) leg.Place = glm::distance(o.Where, ctx.Config.Economy.Camp) < 9.0f ? std::string("the camp") : std::string("open ground");
		leg.At = ctx.Do.WorldSeconds();
		const double day = std::max(1.0, static_cast<double>(ctx.Config.Needs.DaySeconds));
		leg.Day = static_cast<int>(std::floor((static_cast<double>(ctx.Config.Needs.StartHour) / 24.0 * day + leg.At) / day)) + 1;
		leg.Hour = ctx.Do.Hour();
		std::deque<RouteLeg>& legs = m_Legs[m.Name];
		legs.push_back(std::move(leg));
		while (legs.size() > kLegs) legs.pop_front();
	}

	const std::deque<RouteLeg>& Routes::Of(const std::string& person) const
	{
		static const std::deque<RouteLeg> none;
		const auto it = m_Legs.find(person);
		return it != m_Legs.end() ? it->second : none;
	}

	Routes::Path Routes::PathOf(const std::string& person) const
	{
		Path out;
		const std::deque<RouteLeg>& legs = Of(person);
		if (legs.empty()) return out;
		out.Points.push_back(legs.front().From);
		out.Labels.emplace_back();
		for (const RouteLeg& l : legs)
		{
			out.Points.push_back(l.To);
			out.Labels.push_back(l.Place);
		}
		return out;
	}

	bool Routes::Text(const TribeContext& ctx, const std::string& person, std::string& out)
	{
		const TribeMember* m = ctx.Do.FindMember(person);
		if (!m || m->Dead) { out = person + " is nobody living of your clan"; return false; }
		const std::deque<RouteLeg>& legs = ctx.Colony.RouteLog.Of(m->Name);
		out = m->Name + ": " + std::to_string(legs.size()) + (legs.size() == 1 ? " leg" : " legs") + (legs.empty() ? std::string(" yet") : ", oldest first");
		char b[64];
		for (const RouteLeg& l : legs)
		{
			const int h = static_cast<int>(l.Hour), min = static_cast<int>((l.Hour - static_cast<float>(h)) * 60.0f);
			std::snprintf(b, sizeof b, "day %d %02d:%02d ", l.Day, h, min);
			out += "\n  " + std::string(b) + l.Why + ": to " + l.Place + " " + Coord(l.To) + " from " + Coord(l.From) + ", " + std::to_string(static_cast<int>(std::lround(glm::distance(l.From, l.To)))) + " m";
		}
		return true;
	}
	bool Routes::Text(const Tribe& tribe, const std::string& person, std::string& out) { return Text(tribe.Context(), person, out); }

	std::string Routes::Beds(const TribeContext& ctx)
	{
		std::string s;
		int homed = 0, inBed = 0, homeless = 0;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead || !m.Body) continue;
			const TribeHousehold* h = ctx.Do.HouseholdOf(m.Name);
			const glm::vec2 bed = ctx.ColonyDo->SleepSpot(m), at = ctx.Do.Where(m);
			const bool there = glm::distance(bed, at) < 2.5f;
			std::string line = m.Name + ": ";
			if (h && !h->Home.empty())
			{
				++homed;
				line += "home " + h->Home;
				const Inventory* pantry = ctx.ColonyDo->Pantry(h->Id);
				if (ctx.ColonyDo->HomeDines(h->Home)) line += " (eats at home, pantry " + std::to_string(pantry ? ctx.Do.FoodIn(*pantry) : 0) + " food)";
				else if (pantry) line += " (pantry " + std::to_string(ctx.Do.FoodIn(*pantry)) + " food)";
				line += ", bed " + Coord(bed);
				if (there) ++inBed;
				int slept = 0, atHome = 0;   // its last legs to sleep, and how many went to its house
				for (const RouteLeg& l : ctx.Colony.RouteLog.Of(m.Name))
					if (l.Why == "sleep") { ++slept; atHome += l.Place == h->Home ? 1 : 0; }
				line += "; slept lately " + std::to_string(atHome) + " of " + std::to_string(slept) + " times at home";
			}
			else
			{
				++homeless;
				line += "no home, sleeps at " + Coord(bed);
			}
			line += there ? "; there now" : "; now " + (m.Job.empty() ? std::string("idle") : m.Job) + " " + std::to_string(static_cast<int>(std::lround(glm::distance(bed, at)))) + " m away";
			s += "\n  " + line;
		}
		return std::to_string(homed) + " with a home (" + std::to_string(inBed) + " in their bed now), " + std::to_string(homeless) + " without one" + s;
	}
	std::string Routes::Beds(const Tribe& tribe) { return Beds(tribe.Context()); }
}
