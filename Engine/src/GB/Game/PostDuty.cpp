// T431: the post rules its working hours, the researcher, the farmer's care and the bar of each post (see PostDuty.h).
#include "GB/Game/PostDuty.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/Schedule.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkCategories.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/WorkPosts.h"
#include "GB/Game/Workshops.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		std::string Percent(float v) { return std::to_string(static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 100.0f))) + "%"; }

		// the work a person is at now, as the table reads it ("approach" is the walk to a node it gathers; the store, a deposit of what it gathered)
		bool AtPost(const TribeContext& ctx, const TribeMember& m)
		{
			if (m.Job.empty()) return false;
			const std::string kind = m.Job == "approach" ? std::string("gather") : m.Job;
			return ctx.Colony.WorkTable.Posts().Covers(ctx, m.Name, WorkPriorities::JobOf(ctx, &m, kind, m.Detail));
		}

		bool Needs(const std::string& job) { return job == "eat" || job == "drink" || job == "sleep" || job == "warm" || job == "recover"; }

		// why an on-duty researcher is not at a try now ("" = it is about to: the option is there)
		std::string ResearchWhy(const TribeContext& ctx, const TribeMember& m, std::string& tech)
		{
			const ClanKnowledge& k = ctx.Knowledge;
			if (ctx.Colony.Research.All().empty()) return "the research queue is empty";
			tech = ctx.Colony.Research.Current(ctx);
			if (tech.empty()) { tech = ctx.Colony.Research.All().front(); return "nothing in the research queue can be researched now"; }
			if (m.Body && ctx.World.Recipes)
				if (const std::string next = k.NextExperiment(m.Name, ctx.Time, ctx.Store, m.Body->Bag(), *ctx.World.Recipes); !next.empty()) { tech = next; return {}; }
			if (const AgentKnowledge* a = k.Of(m.Name); a && a->NextTry > ctx.Time) return "waits for its next try at " + tech;
			if (!k.CanInvent(m.Name, tech)) return "cannot work out " + tech + " alone";
			if (const TechTree* tree = k.Techs())
				if (const TechDef* def = tree->Find(tech); def && ctx.World.Recipes)
					for (const std::string& rid : def->Recipes)
						if (const Recipe* r = ctx.World.Recipes->Find(rid))
							for (const auto& [item, n] : r->Inputs)
								if (ctx.Store.Count(item) + (m.Body ? m.Body->Bag().Count(item) : 0) < n) return "lacks " + item + " at hand for " + tech;
			return "cannot try " + tech + " now";
		}
	}

	bool PostDuty::OnDuty(const TribeContext& ctx, const TribeMember& m)
	{
		if (!ctx.Colony.WorkTable.Posted(m)) return false;
		const auto role = ctx.Config.Roles.find(m.Role);
		const float shift = role != ctx.Config.Roles.end() ? role->second.NightShift : 0.0f;
		const DayShape day{ ctx.Config.Needs.NightFrom, ctx.Config.Needs.NightTo, ctx.Config.Agenda.DuskHours, ctx.Config.DuskShift };
		return PartOfDay(day, ctx.Do.Hour(), ctx.Do.CurrentSeason(), shift) == DayPart::Day;
	}

	bool PostDuty::Holds(const TribeContext& ctx, const TribeMember& m, const std::string& job)
	{
		return ctx.Colony.WorkTable.Posted(m) && ctx.Colony.WorkTable.Posts().Covers(ctx, m.Name, job);
	}

	void PostDuty::Floor(const TribeContext& ctx, const TribeMember& m, std::vector<UtilityOption>& options)
	{
		if (!Holds(ctx, m, "research") || !OnDuty(ctx, m) || !ColonyOrders::Unfit(ctx, m).empty()) return;
		const glm::vec2 at = ctx.Do.Where(m);
		for (UtilityOption& o : options)
		{
			if (o.Kind != "experiment") continue;
			const float want = kResearchWant * Falloff(glm::distance(at, o.Where), 60.0f);
			if (o.Score >= want) continue;
			o.Score = want;
			o.Factors.push_back({ "your post", want });
		}
	}

	void PostDuty::Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options)
	{
		const FarmRules& f = ctx.Config.Econ.Farming;
		if (f.CareGain <= 0.0f || !m.Body || !Holds(ctx, m, "tend") || !ctx.Do.CanFarm(m)) return;
		size_t index = 0;
		std::vector<size_t> plots;
		std::string crop;
		if (!ctx.Colony.Zones.Pick(ctx, "care", 1, index, plots, crop) || plots.empty()) return;
		const Field& field = ctx.Logistics.State().Fields[index];
		UtilityOption o;
		o.Kind = "farm";
		o.Target = "care";
		o.Where = field.PlotPos(plots.front());
		const float reach = Falloff(glm::distance(ctx.Do.Where(m), o.Where), 100.0f);
		const float agenda = ctx.Do.AgendaFactor(m.Role, "gather", ctx.Do.Hour(), ctx.Do.CurrentSeason());
		o.Score = kCareWant * reach * agenda;
		o.Commit = 5.0f;
		o.Factors.push_back({ "your post", kCareWant });
		o.Factors.push_back({ "distance", reach });
		if (agenda != 1.0f) o.Factors.push_back({ "agenda", agenda });
		o.Note = field.Name + ": its post";
		options.push_back(o);
	}

	bool PostDuty::NoWait(const TribeContext& ctx, const TribeMember& m)
	{
		return Holds(ctx, m, "research") && OnDuty(ctx, m);
	}

	float PostDuty::CareGain(const TribeContext& ctx, const TribeMember& m)
	{
		const float gain = ctx.Config.Econ.Farming.CareGain;
		return gain > 0.0f && Holds(ctx, m, "tend") ? gain : 0.0f;
	}

	PostDuty::Bar PostDuty::Of(const TribeContext& ctx, const TribeMember& m)
	{
		Bar b;
		const WorkPosts& posts = ctx.Colony.WorkTable.Posts();
		const WorkPostDef* def = posts.DefOf(ctx, m.Name);
		if (!def || !ctx.Colony.WorkTable.Posted(m)) return b;
		b.Post = def->Id;
		const WorkCategories& cats = ctx.Config.Work.Categories;
		std::string why;   // what keeps the post's work from it (its own kind of reason below)
		if (cats.Covers(*def, "research"))
		{
			b.What = Bar::Kind::Research;
			std::string tech = m.Job == "experiment" ? m.Detail : std::string();
			if (tech.empty()) why = ResearchWhy(ctx, m, tech);
			b.Subject = tech;
			if (!tech.empty())
			{
				const ResearchSeats::Explanation x = ResearchSeats::Explain(ctx, tech);
				if (x.What == ResearchSeats::Explanation::State::Learning) b.Fraction = std::clamp(x.Share, 0.0f, 1.0f);
				else if (x.What == ResearchSeats::Explanation::State::ClanKnows || x.What == ResearchSeats::Explanation::State::MemberKnows) b.Fraction = 1.0f;
			}
		}
		else if (cats.Covers(*def, "tend"))
		{
			b.What = Bar::Kind::Care;
			const std::vector<Field>& fields = ctx.Logistics.State().Fields;
			float sum = 0.0f;
			int n = 0;
			for (const Field& f : fields)
				for (const FieldPlot& p : f.Plots)
					if (p.State == "sown" || p.State == "sprout" || p.State == "grown") { sum += p.Care; ++n; }
			if (n > 0)
			{
				b.Fraction = sum / static_cast<float>(n);
				b.Bonus = ctx.Config.Econ.Farming.CareMost * b.Fraction;
			}
			else why = fields.empty() ? "the clan has no field" : "nothing grows in the fields";
		}
		else if (cats.Covers(*def, "build"))
		{
			b.What = Bar::Kind::Build;
			const TribePlacedList placed = ctx.Do.Placements();
			const TribePlaced* site = nullptr;
			for (const TribePlaced& p : placed)
				if (!p.State.Done && p.Def && (site == nullptr || ((m.Job == "build" || m.Job == "deliver") && p.Name == m.Detail))) site = &p;
			if (site) { b.Subject = site->Name; b.Fraction = std::clamp(site->State.Progress, 0.0f, 1.0f); }
			else why = "no building site";
		}
		else if (cats.Covers(*def, "tools") || cats.Covers(*def, "cook") || cats.Covers(*def, "make"))
		{
			b.What = Bar::Kind::Make;
			const std::string recipe = m.Job == "make" || m.Job == "craft" ? m.Detail.substr(0, m.Detail.find('@')) : std::string();
			const Recipe* r = recipe.empty() || !ctx.World.Recipes ? nullptr : ctx.World.Recipes->Find(recipe);
			if (r)
			{
				b.Subject = r->Output;
				const float seconds = std::max(1.0f, Workshops::BatchSeconds(ctx, m, *r));
				b.Fraction = std::clamp(static_cast<float>(ctx.Time - m.Mind.Current.Since) / seconds, 0.0f, 1.0f);
			}
			else why = "nothing to make now";
		}
		else
		{
			std::vector<std::string> items;
			why = WorkPosts::NoWork(ctx, m, &items);
			b.What = items.empty() ? Bar::Kind::Other : Bar::Kind::Gather;
			// its thing: the one the player keeps a goal of, else the one it gathered most today, else the first
			std::string best;
			int most = 0;
			for (const std::string& item : items)
			{
				if (ctx.Colony.Goals.All().count(item)) { best = item; break; }
				if (const int n = posts.Today(ctx, m.Name, item); n > most) { most = n; best = item; }
			}
			if (best.empty() && !items.empty()) best = items.front();
			if (!best.empty())
			{
				b.Subject = best;
				b.Today = posts.Today(ctx, m.Name, best);
				b.Have = ctx.Store.Count(best);
				const auto goal = ctx.Colony.Goals.All().find(best);
				b.Capped = goal == ctx.Colony.Goals.All().end();
				b.Of = b.Capped ? ctx.Do.StoreCap(best) : goal->second;
				if (b.Of > 0) b.Fraction = std::clamp(static_cast<float>(b.Have) / static_cast<float>(b.Of), 0.0f, 1.0f);
			}
			else if (why.empty()) why = "no work of its post now";
		}
		b.Working = AtPost(ctx, m) || (b.What == Bar::Kind::Gather && m.Job == "deposit");   // (carrying what it gathered to the store is its work too)
		if (b.Working) return b;
		// not at it now: why (the order of what goes first)
		if (ctx.Colony.Orders.Has(m.Name)) b.Why = "an order of yours first";
		else if (const std::string unfit = ColonyOrders::Unfit(ctx, m); !unfit.empty()) b.Why = "a critical need first (" + unfit + ")";
		else if (!OnDuty(ctx, m)) b.Why = "out of its hours";
		else if (!why.empty()) b.Why = why;
		else if (Needs(m.Job)) b.Why = "its needs first";
		else if (!m.Job.empty()) b.Why = "finishes what it was doing first";
		return b;
	}

	std::string PostDuty::Text(const Bar& b)
	{
		switch (b.What)
		{
		case Bar::Kind::None: return {};
		case Bar::Kind::Research: return b.Subject.empty() ? std::string("no technology") : b.Subject + " " + (b.Fraction < 0.0f ? std::string("0%") : Percent(b.Fraction));
		case Bar::Kind::Care:
			if (b.Fraction < 0.0f) return "no crop";
			return "care " + Percent(b.Fraction) + ", harvest +" + std::to_string(static_cast<int>(std::lround(b.Bonus * 100.0f))) + "%";
		case Bar::Kind::Gather:
			return "today " + std::to_string(b.Today) + " " + b.Subject + "; " + (b.Capped ? std::string("store ") : std::string()) + b.Subject + " " + std::to_string(b.Have)
				+ " / " + std::to_string(b.Of);
		case Bar::Kind::Build: return b.Subject.empty() ? std::string("no site") : b.Subject + " " + Percent(b.Fraction);
		case Bar::Kind::Make: return b.Subject.empty() ? std::string("nothing") : b.Subject + " " + Percent(b.Fraction);
		case Bar::Kind::Other: return "-";
		}
		return {};
	}

	std::string PostDuty::Report(const TribeContext& ctx)
	{
		std::string out;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead || m.Player) continue;
			const Bar b = Of(ctx, m);
			if (b.Post.empty()) continue;
			out += (out.empty() ? "" : "\n") + m.Name + " " + b.Post + " " + (b.Fraction < 0.0f ? std::string("-") : Percent(b.Fraction)) + ": " + Text(b)
				+ (b.Working ? std::string("; at work") : b.Why.empty() ? std::string() : "; waits: " + b.Why);
		}
		return out.empty() ? std::string("nobody has a post") : out;
	}
}
