#pragma once
// H12 · the clan's exploration: its map of the world region by region (GB/World/Regions.h), the expeditions it sends to find what it lacks,
// and the check of its home that makes it move the camp when the home runs dry (see Exploration.h for the data and TribeExplore.cpp for the
// loop). Without regions (SetRegions) none of it runs.
//
// T10 K8: out of Tribe (it was the tribe's H12 of TribeExplore.cpp), a component on the TribeContext (TribeContext.h). It owns the clan's
// exploration state (saved by the tribe under "explore"), the regions and the height of the ground (links to the world, not owned) and the
// camp-site chooser of the host. It keeps no reference to the tribe itself (the chooser the host gives may hold one: H8's,
// SettlementSiteChooser, captures the tribe it is made for). The tribe's SetRegions, Regions, Exploration, SetSiteChooser, SiteScore,
// ChooseCampSite, ExploreReport, RegionLoreReport, StepExploration, ExploreOptions, ExecuteExplore, FinishExplore, ShareAtlas, PostExpedition
// and ExpeditionJobScore call these in one line, at the same places. Moving the camp (Tribe::MoveCamp) stays in the tribe: it writes the
// tribe's rules (Config.Economy.Camp); this component asks for it through the services.
#include "GB/Game/Exploration.h"
#include "GB/Game/TribeContext.h"
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	class ShoreWater;
	struct UtilityOption;

	class ClanExplore
	{
	public:
		const ExplorationState& State() const { return m_Explore; }
		ExplorationState& State() { return m_Explore; }   // (the tribe's MoveCamp, Clear and load)
		const RegionMap* Regions() const { return m_Regions; }
		const std::function<float(float, float)>& Height() const { return m_Height; }
		void SetSiteChooser(CampSiteChooser chooser) { m_SiteChooser = std::move(chooser); }

		// The regions of the world and the height of the ground (shore: the tribe's memo of the water, cleared with a new world).
		void SetRegions(const RegionMap* regions, std::function<float(float, float)> height, ShoreWater& shore);
		void ShareAtlas(const TribeContext& ctx, TribeMember& m);   // the members' map joins the clan's at the camp
		// The clock: what the members have in view, the expedition and the home (Update; shore as in SetRegions).
		void Step(TribeContext& ctx, float dt, ShoreWater& shore);
		void PostJobs(TribeContext& ctx);   // the expedition's job on the board (Tribe::PostJobs)
		float JobScore(const TribeContext& ctx, const TribeMember& m, const Job& job) const;
		void Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options);   // Decide, phase B
		bool Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o);   // "expedition" and "migrate"
		void Finish(TribeContext& ctx, TribeMember& m, const std::string& job);
		float SiteScore(const TribeContext& ctx, const glm::vec2& at) const;
		bool ChooseCampSite(const TribeContext& ctx, const CampSiteRequest& request, CampSite& site) const;
		std::string Report(const TribeContext& ctx) const;
		std::string RegionLoreReport(int region) const;
		// Nomad to settled (UNI-1: B's, moved here from the tribe; UNI-2: the clan's one settled state, ExplorationState::Settled, which the work
		// reach reads, GB/Game/WorkReach.h). `m` is at the new camp during a move (the move ends when every member of the AI is); what a place would
		// be as the clan's home (only information); the clan settles at `at` for good ("" or why not: the player's "a home here", `game settle`);
		// a person leads the clan (a player member, the colony's player clan, or the colony's player paints its fields), so the rule of Rooted
		// never settles it.
		void MarkArrived(TribeContext& ctx, const TribeMember& m);
		SiteSurvey SurveySite(const TribeContext& ctx, const glm::vec2& at) const;
		std::string SettleAt(TribeContext& ctx, const glm::vec2& at);
		static bool LedByPlayer(const TribeContext& ctx);
		// UNI-2: the other two ways, looked at every step of the tribe (with or without regions; nothing once settled): the clan settles where its
		// camp is when its first building with "settles" stands (BuildingDef::Settles: the hut, ARRANQUE_NOMADA §D3.8; any clan, the player's
		// too), and a clan of the AI by itself when MigrationRules::Rooted finished buildings of its own stand (not while it is on the move).
		void CheckSettled(TribeContext& ctx);
		// T464 (GB/Game/ColonyAutonomy.h): the player calls the expedition for `item` ("" or why not); where one for it would go ("" none; `why`).
		std::string Call(TribeContext& ctx, const std::string& item);
		std::string RegionFor(const TribeContext& ctx, const std::string& item, std::string& why) const;

	private:
		void RefreshLore(const TribeContext& ctx);
		bool ChooseExpeditionRegion(const TribeContext& ctx, const std::string& item, int& region, std::string& why) const;
		void StepExpedition(TribeContext& ctx, float step);
		void Begin(TribeContext& ctx, const std::string& item, int region, const std::string& why, bool prospect, bool asked);   // an expedition sets off forming (the clan's, prospectors or the player's)
		void EndExpedition(TribeContext& ctx);
		void CheckHome(TribeContext& ctx, float step);
		void Settle(TribeContext& ctx, const std::string& why);   // the clan is settled from now on: the clan hears it ("settles for good at (x, z)" + why), the telemetry too ("settle")

		ExplorationState m_Explore;   // H12: the clan's map, its expedition and its moves (saved by the tribe under "explore")
		const RegionMap* m_Regions = nullptr;
		std::function<float(float, float)> m_Height;
		CampSiteChooser m_SiteChooser;
	};
}
