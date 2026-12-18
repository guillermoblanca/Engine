// H12 · exploration, expeditions and migration: the part of the tribe that knows the world region by region (GB/World/Regions.h), sends parties
// to find what the clan lacks and moves the camp when its home runs dry. Kept apart from Tribe.cpp (the senses, the needs and the decision of each
// member) and TribeWork.cpp (who does what), as H7 was; the hooks there are few: Update calls StepExploration, Decide calls ExploreOptions, Execute
// and Finish hand "expedition" and "migrate" here, Share tells the clan's map (ShareAtlas), PostJobs posts the expedition and JobScore asks
// ExpeditionJobScore. Without regions (SetRegions) none of it runs. Deterministic like the rest: maps in id order, ties to the first, no randomness.
//
// The loop (see docs/EXPLORACION.md):
//  * Map. Every SeeEvery seconds each member marks the scout cells it has in view (vision range) as its own; at the camp they join the clan's
//    atlas with what it remembers, region by region (explored share, the nodes it knows there, the last visit).
//  * Scarcity. A gather job (the store wants an item) that nobody can take because nobody knows a node of that item, for Scarcity seconds, makes
//    the clan post an "expedition <item>" job for the region where finding it is likeliest for the trip: the chance (the clan saw some there; else
//    the share of the region's ground on which the item's node grows, by the data's spawn biomes, times what is still unexplored), the travel
//    (TravelScale) and the danger (RiskWeight). Members who can gather the item claim it like any job (role and aptitude); with MinParty (or with
//    whoever there is after Gather seconds) the party takes some food and goes: each walks the scout points and comes back, and tells at the camp.
//  * Migration. Every Every seconds the home (HomeRadius around the camp) is scored by what the clan knows grows there (SiteScore). A home poorer
//    than Poor x the best it was, without food, or without water, for After seconds, makes the clan move to a better place it knows (the site
//    chooser: H8's when it gives one, ChooseCampSite until then): the store and the campfire go with the camp and the members walk there.
//
// T10 K8: the loop lives in ClanExplore (GB/Game/ClanExplore.h), a component on the tribe's context. What stays here: the tribe's one-line
// calls on it, the clan's line (TellClan), the queries the economy and the clans ask too (KnowsNodeOf, ForeignNeeds, CanGatherItem) and
// MoveCamp, which writes the tribe's rules (the camp).
#include "GB/Game/Tribe.h"
#include "GB/Game/ClanCampfire.h"
#include "GB/Game/WorkReach.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace GB
{
	namespace
	{
		std::string Place(const glm::vec2& p)
		{
			return "(" + std::to_string(static_cast<int>(std::lround(p.x))) + ", " + std::to_string(static_cast<int>(std::lround(p.y))) + ")";
		}
	}

	// ------------------------------------------------------------------ setting up
	void Tribe::SetRegions(const RegionMap* regions, std::function<float(float, float)> height) { m_ExplorePart.SetRegions(regions, std::move(height), m_Shore); }

	void Tribe::TellClan(const std::string& text) { m_Journal.TellClan(*this, m_Time, Config.Simulation.LogLines, text); }

	// ------------------------------------------------------------------ what the clan knows
	// A node is worth knowing about while it has something or grows back (an empty bush regrows; a quarried rock does not).
	bool Tribe::KnowsNodeOf(const std::string& item, bool clanOnly) const
	{
		const WorkReach::Area& reach = m_ReachPart->Now(Context());   // O5: a node outside the work reach is as good as unknown (the clan looks for one within; GB/Game/WorkReach.h)
		auto knows = [&](const SpatialMemory& memory)
		{
			for (const auto& [name, e] : memory.All())
			{
				const auto def = m_Defs.find(e.Kind);
				if (def != m_Defs.end() && (def->second.Item == item || def->second.ExtraItem == item) && (e.Amount != 0 || def->second.RegenSeconds > 0.0f) && reach.Within(e.Pos, reach.GatherBeyond)) return true;   // (a tree gives branches too)
			}
			return false;
		};
		if (knows(m_Clan)) return true;
		if (clanOnly) return false;
		for (const TribeMember& m : m_Members)
			if (!m.Dead && m.Body && knows(m.Mind.Memory)) return true;
		return false;
	}

	std::map<std::string, int> Tribe::ForeignNeeds() const
	{
		std::map<std::string, int> out;
		for (const auto& [item, n] : m_Plan.Raw) if (n > 0 && !KnowsNodeOf(item, false)) out[item] = n;
		return out;
	}

	bool Tribe::CanGatherItem(const TribeMember& m, const std::string& item) const
	{
		if (m.Dead || !m.Body) return false;
		for (const auto& [kind, def] : m_Defs)
			if ((def.Item == item || def.ExtraItem == item) && (def.RequiresTag.empty() || m.Body->Bag().CountTagged(*m_Items, def.RequiresTag) > 0)) return true;
		return false;
	}

	// ------------------------------------------------------------------ T10 K8: one-line calls on ClanExplore (GB/Game/ClanExplore.h)
	void Tribe::ShareAtlas(TribeMember& m) { m_ExplorePart.ShareAtlas(Context(), m); }   // (the services' ShareAtlas: Share, ClanPerception)
	void Tribe::StepExploration(float dt) { TribeContext ctx = Context(); m_ExplorePart.CheckSettled(ctx); m_ExplorePart.Step(ctx, dt, m_Shore); }   // (UNI-2: settled first, GB/Game/ClanExplore.h)
	void Tribe::PostExpedition() { TribeContext ctx = Context(); m_ExplorePart.PostJobs(ctx); }
	float Tribe::ExpeditionJobScore(const TribeMember& m, const Job& job) const { return m_ExplorePart.JobScore(Context(), m, job); }
	void Tribe::ExploreOptions(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options) { m_ExplorePart.Options(ctx, m, options); }
	bool Tribe::ExecuteExplore(TribeMember& m, const UtilityOption& option) { TribeContext ctx = Context(); return m_ExplorePart.Execute(ctx, m, option); }
	void Tribe::FinishExplore(TribeMember& m, const std::string& job) { TribeContext ctx = Context(); m_ExplorePart.Finish(ctx, m, job); }
	float Tribe::SiteScore(const glm::vec2& at) const { return m_ExplorePart.SiteScore(Context(), at); }
	bool Tribe::ChooseCampSite(const CampSiteRequest& request, CampSite& site) const { return m_ExplorePart.ChooseCampSite(Context(), request, site); }
	std::string Tribe::ExploreReport() const { return m_ExplorePart.Report(Context()); }
	std::string Tribe::RegionLoreReport(int region) const { return m_ExplorePart.RegionLoreReport(region); }
	// nomad to settled (UNI-1: B's, in ClanExplore)
	void Tribe::MarkArrived(const TribeMember& m) { TribeContext ctx = Context(); m_ExplorePart.MarkArrived(ctx, m); }
	bool Tribe::LedByPlayer() const { return ClanExplore::LedByPlayer(Context()); }
	SiteSurvey Tribe::SurveySite(const glm::vec2& at) const { return m_ExplorePart.SurveySite(Context(), at); }
	std::string Tribe::SettleAt(const glm::vec2& at) { TribeContext ctx = Context(); return m_ExplorePart.SettleAt(ctx, at); }
	std::vector<ColonyProposal> Tribe::Proposals() const { return ColonyAutonomy::Proposals(*this); }   // T464
	std::vector<std::string> Tribe::IdlePeople() const { return ColonyAutonomy::Idle(*this); }   // T464
	std::string Tribe::CallExpedition(const std::string& item) { TribeContext ctx = Context(); return m_ExplorePart.Call(ctx, item); }   // T464
	std::string Tribe::ExpeditionRegionFor(const std::string& item, std::string& why) const { return m_ExplorePart.RegionFor(Context(), item, why); }   // T464

	// ------------------------------------------------------------------ the move
	bool Tribe::MoveCamp(const glm::vec2& to, const std::string& why)
	{
		bool alive = false;
		for (const TribeMember& m : m_Members) alive = alive || (!m.Dead && m.Body);
		if (!alive) return false;
		ExplorationState& x = m_ExplorePart.State();
		MigrationRecord r;
		r.From = Config.Economy.Camp;
		r.To = to;
		r.At = m_Time;
		r.Why = why;
		if (m_ExplorePart.Regions()) if (const RegionSummary* g = m_ExplorePart.Regions()->Find(m_ExplorePart.Regions()->RegionAt(to))) r.Region = g->Name;
		Config.Economy.Camp = to;
		if (m_ExplorePart.Height()) Config.Economy.CampY = m_ExplorePart.Height()(to.x, to.y);
		if (!ClanCampfire::Def(m_Buildings)) { if (HasFire()) BuildFire(FireFuel()); }   // the campfire is built again at the new camp with the fuel it had (the store is the camp's: it goes too)
		else   // D116: the campfire is a building: it stays behind, the fire goes out, and a new one is raised at the new camp (the AI's planner; the player by hand)
		{
			{ TribeContext ctx = Context(); ClanCampfire::PullDown(ctx, nullptr); }
			if (m_Fire && m_Entities)
				if (const EntityId e = m_Entities->FindByName(Config.FireName); e != NullEntity) m_Entities->Destroy(e);   // (its ability system stays: BuildFire takes it again)
			m_Fire = false;
			m_WasBurning = false;
		}
		for (TribeMember& m : m_Members) { m.HasSpot = false; m.SpotTries = 0; }
		if (x.Current.Active())
		{
			for (const std::string& who : x.Current.Party) m_Board.Release(who);
			TellClan("calls the expedition to " + x.Current.RegionName + " home: it is moving");
			x.Current = Expedition();
		}
		x.Moves.push_back(r);
		if (x.Moves.size() > 16) x.Moves.erase(x.Moves.begin());
		x.Moving = true;
		x.Arrived.clear();
		x.CampSince = m_Time;
		x.Peak = 0.0f;
		x.Poor = 0.0f;
		x.PoorWhy.clear();
		TellClan("moves its camp from " + Place(r.From) + " to " + Place(to) + (r.Region.empty() ? "" : " in " + r.Region) + ": " + why);
		return true;
	}
}
