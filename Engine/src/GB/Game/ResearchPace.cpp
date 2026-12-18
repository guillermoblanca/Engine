// T432: how fast a technology is being learnt (see ResearchPace.h).
#include "GB/Game/ResearchPace.h"
#include "GB/Game/PostDuty.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/UseLearning.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		// The tries `a` still needs on average: each try finds it with its chance (Experiment's roll) and, failed, adds its chance x progress x
		// curiosity to the understanding, which finds it for sure at 1. The expected number of tries made before it is found.
		double TriesLeft(const TechTree& tree, const TechDef& t, int failures, float understood, float prereq, float curiosity)
		{
			double expected = 0.0, still = 1.0, p = understood;
			int n = failures;
			for (int k = 0; k < 400 && still > 1e-4; ++k, ++n)
			{
				const double chance = std::min(1.0, static_cast<double>(t.Discovery.Experiment) * prereq * (1.0 + static_cast<double>(tree.Rules.Growth) * n));
				expected += still;   // this try is made if it was not found before
				const double step = chance * static_cast<double>(tree.Rules.ExperimentProgress) * std::max(0.0f, curiosity);
				if (chance >= 1.0 || p + step >= 1.0 - 1e-5) break;   // found for sure at this try
				still *= 1.0 - chance;
				p += step;
				if (step <= 0.0 && chance <= 0.0) return -1.0;   // it never gets there
			}
			return expected;
		}
	}

	ResearchPace::Estimate ResearchPace::Of(const TribeContext& ctx, const std::string& tech)
	{
		Estimate e;
		e.HourSeconds = std::max(1.0f, ctx.Config.Needs.DaySeconds / 24.0f);
		const ClanKnowledge& k = ctx.Knowledge;
		const TechTree* tree = k.Techs();
		const TechDef* def = tree ? tree->Find(tech) : nullptr;
		if (!def || k.Clan().count(tech)) { e.Known = true; return e; }
		const bool current = ctx.Colony.Research.Current(ctx) == tech;
		const ResearchStationRule* rule = ResearchSeats::Rule(ctx);
		bool standing = false;
		if (rule)
			for (const TribePlaced& p : ctx.Do.Placements())
				if (p.State.Done && p.Def && p.Def->Station == rule->Station) standing = true;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead) continue;
			const AgentKnowledge* a = k.Of(m.Name);
			if (!a) continue;
			if (a->Known.count(tech)) { e.Known = true; e.People.clear(); e.Seconds = -1.0; return e; }
			Person person;
			person.Member = m.Name;
			if (const auto l = a->Ledger.find(tech); l != a->Ledger.end()) person.Tries = l->second.Tries;
			if (const auto p = a->Progress.find(tech); p != a->Progress.end()) person.Share = std::clamp(p->second, 0.0f, 1.0f);
			person.On = m.Job == "experiment" && m.Detail == tech;
			const bool researcher = PostDuty::Holds(ctx, m, "research") || !ResearchSeats::PostOf(ctx, m.Name).empty();
			const bool works = person.On || person.Tries > 0 || (current && researcher);
			if (works && k.CanInvent(m.Name, tech))
			{
				int failures = 0;
				if (const auto f = a->Tries.find(tech); f != a->Tries.end()) failures = f->second;
				const double tries = TriesLeft(*tree, *def, failures, person.Share, k.Pace(m.Name, tech), UseLearning::Pace(ctx, m));
				if (tries >= 0.0)
				{
					// a cycle: the try (at a seat of a standing station, or longer at the camp) and the wait before the next (none for a researcher)
					ResearchSeats::Seat seat;
					if (person.On) { if (!ResearchSeats::SeatOf(ctx, m.Name).empty()) seat.Index = 0; }
					else if (standing) seat.Index = 0;
					const float slow = ResearchSeats::Seconds(ctx, seat, 1.0f);
					const double cycle = static_cast<double>(def->Discovery.Seconds) * slow * (researcher ? 1.0 : 2.0);
					person.Seconds = tries * cycle;
					if (e.Seconds < 0.0 || person.Seconds < e.Seconds) e.Seconds = person.Seconds;
				}
			}
			if (person.Tries > 0 || person.Share > 0.0f) e.People.push_back(std::move(person));   // (one at its first try is in the Knowledge card's "who is on it")
		}
		std::sort(e.People.begin(), e.People.end(), [](const Person& x, const Person& y)
		{
			if (std::fabs(x.Share - y.Share) > 1e-6f) return x.Share > y.Share;
			if (x.Tries != y.Tries) return x.Tries > y.Tries;
			return x.Member < y.Member;
		});
		return e;
	}
	ResearchPace::Estimate ResearchPace::Of(const Tribe& t, const std::string& tech) { return Of(t.Context(), tech); }

	std::string ResearchPace::Span(double seconds, float hourSeconds)
	{
		const double hours = seconds / std::max(1.0, static_cast<double>(hourSeconds));
		if (hours < 1.0) return "~" + std::to_string(std::max(10, static_cast<int>(std::lround(hours * 6.0)) * 10)) + " min";
		if (hours < 48.0) return "~" + std::to_string(static_cast<int>(std::lround(hours))) + " h";
		return "~" + std::to_string(static_cast<int>(std::lround(hours / 24.0))) + " days";
	}

	std::string ResearchPace::Text(const Estimate& e)
	{
		if (e.Known) return std::string();
		if (!e.Paced()) return "no pace yet: nobody has tried it";
		return "at this pace: " + Span(e.Seconds, e.HourSeconds);
	}
}
