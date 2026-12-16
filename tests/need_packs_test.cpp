// T10 K4 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3.3): the contract of the tribe's components works without a Tribe. A
// TribeContext over test state and a fake of the services it asks (ITribeBase, INeedPackServices) are enough to ask NeedPacks (the needs of the content packs) what it answers.
#include "GB/Game/ClanEnsembles.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/ClanLogistics.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/Earthworks.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/HouseModules.h"
#include "GB/Game/Masonry.h"
#include "GB/Game/NeedPacks.h"
#include "GB/Game/RecipeChoices.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/Routes.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/Workshops.h"
#include "GB/Gameplay/Techs.h"
#include <cstdio>
#include <memory>
#include <string>

using namespace GB;

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}

	// Nothing of this is asked by Active and Level: it only has to be there. T10 K11b: NeedPacks asks the shared services and its own (IndexOf;
	// K12a: IndexOf went up to the shared ones, ClanLogistics asks it too), so the fake implements just those two interfaces, not every service of the tribe.
	class FakeServices final : public ITribeBase, public INeedPackServices
	{
	public:
		glm::vec2 Where(const TribeMember&) const override { return glm::vec2(0.0f); }
		size_t IndexOf(const TribeMember&) const override { return 0; }
		glm::vec2 CampSpot(const TribeMember&) const override { return glm::vec2(0.0f); }
		bool Order(TribeMember&, const std::string&) override { return false; }
		bool HasFailed(const TribeMember&) const override { return false; }
		TribePlacedList Placements() const override { return { std::make_shared<const std::vector<TribePlaced>>() }; }
		void Say(const TribeMember&, const std::string&) override {}
		bool IsFood(const std::string&) const override { return false; }
		const TribeMember* FindMember(const std::string&) const override { return nullptr; }
		void TellClan(const std::string&) override {}
		float Hour() const override { return 0.0f; }
		Season CurrentSeason() const override { return Season::Spring; }
		double WorldSeconds() const override { return 0.0; }
		float AgendaFactor(const std::string&, const std::string&, float, Season) const override { return 1.0f; }
		float MemberWeight(const TribeMember&, const std::string&) const override { return 1.0f; }
		std::string SkillFamilyOf(const std::string&) const override { return {}; }
		bool HasFire() const override { return false; }
		int FoodIn(const Inventory&) const override { return 0; }
		const TribeHousehold* HouseholdOf(const std::string&) const override { return nullptr; }
		bool IsBusy(const TribeMember&) const override { return false; }
		int StoreCap(const std::string&) const override { return 0; }
		int Stored(const std::string&) const override { return 0; }   // (K12a: up to ITribeBase)
		int CarryLimit(const TribeMember&) const override { return 0; }   // (K12b: up to ITribeBase)
		float FoodDays() const override { return 0.0f; }                  // (K12b-2: up to ITribeBase)
		bool CanFarm(const TribeMember&) const override { return false; }  // (K12b-2: up to ITribeBase)
		void Practise(TribeMember&, const std::string&, const std::string&, float) override {}   // (K12b-2: up to ITribeBase)
		const std::function<float(float, float)>& GroundHeight() const override { static const std::function<float(float, float)> none; return none; }   // (UNI-2: up to ITribeBase)
	};
}

int GBTest_need_packs(int, char**)
{
	TribeConfig config;
	double time = 0.0;
	std::vector<TribeMember> members(1);
	members[0].Name = "Ana";
	Inventory store(8);
	NodeClaims claims;
	SpatialMemory memory;
	JobBoard board;
	ClanKnowledge knowledge;
	const TechTree tree{};        // no technologies: the clan knows none, and a need's technology gates it
	knowledge.SetTechs(&tree);
	Society people;
	ClanJournal journal;
	FakeServices services;
	const std::map<std::string, ResourceNodeDef> defs;
	ColonyOrders orders;   // (K4b-1: the colony's slots of the tribe, which NeedPacks does not ask)
	FarmZones zones;
	HouseModules modules;
	ClanStores stores;
	Workshops shops;
	StockGoals goals;
	WorkPriorities work;
	ResearchQueue research;
	Routes routes;
	ColonyDesignations designations;
	RecipeChoices choices;
	ClanLogistics logistics;   // (K12b: the stores and the economy's state, which NeedPacks does not ask)
	Earthworks works;          // (UNI-2: B's colony slots, which NeedPacks does not ask)
	GroundHost ground;
	ClanEnsembles ensembles;
	ClanMasonry masonry;
	const TribeContext ctx{ config, {}, time, members, store, claims, memory, board, knowledge, people, journal, logistics, defs,
		{ orders, zones, modules, stores, shops, goals, work, research, routes, designations, choices, works, ground, ensembles, masonry }, services, &services };

	NeedDef faith;
	faith.Id = "faith";
	faith.Tech = "rites";
	Check(!NeedPacks::Active(ctx, faith), "a need whose technology the clan does not know is not active");
	NeedDef rest;
	rest.Id = "leisure";
	Check(NeedPacks::Active(ctx, rest), "a need with no technology and no size is active");
	rest.Members = 2;
	Check(!NeedPacks::Active(ctx, rest), "a need that asks for more living members than the clan has is not active");
	Check(NeedPacks::Level(ctx, members[0], rest) == 100.0f, "a member with no attribute of the need is at 100");

	if (failures == 0) std::printf("need_packs: ok\n");
	return failures == 0 ? 0 : 1;
}
