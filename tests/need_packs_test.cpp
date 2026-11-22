// T10 K4 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3.3): the contract of the tribe's components works without a Tribe. A
// TribeContext over test state and a fake ITribeServices are enough to ask NeedPacks (the needs of the content packs) what it answers.
#include "GB/Game/ClanJournal.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/HouseModules.h"
#include "GB/Game/NeedPacks.h"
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

	// Nothing of this is asked by Active and Level: it only has to be there.
	class FakeServices final : public ITribeServices
	{
	public:
		glm::vec2 Where(const TribeMember&) const override { return glm::vec2(0.0f); }
		size_t IndexOf(const TribeMember&) const override { return 0; }
		glm::vec2 CampSpot(const TribeMember&) const override { return glm::vec2(0.0f); }
		bool Order(TribeMember&, const std::string&) override { return false; }
		bool HasFailed(const TribeMember&) const override { return false; }
		TribePlacedList Placements() const override { return { std::make_shared<const std::vector<TribePlaced>>() }; }
		void Say(const TribeMember&, const std::string&) override {}
		int InFlight(const std::string&, const std::string&) const override { return 0; }
		void UpdateGoals() override {}
		glm::vec2 SleepSpot(const TribeMember&) const override { return glm::vec2(0.0f); }
		bool IsFood(const std::string&) const override { return false; }
		const TribeMember* FindMember(const std::string&) const override { return nullptr; }
		float SurvivalFactor(const Job&) const override { return 1.0f; }
		void TellClan(const std::string&) override {}
		void NoteClan(const std::string&) override {}
		bool ClanKnows(const Recipe&) const override { return false; }
		float Hour() const override { return 0.0f; }
		Season CurrentSeason() const override { return Season::Spring; }
		double WorldSeconds() const override { return 0.0; }
		float AgendaFactor(const std::string&, const std::string&, float, Season) const override { return 1.0f; }
		float MemberWeight(const TribeMember&, const std::string&) const override { return 1.0f; }
		std::string SkillFamilyOf(const std::string&) const override { return {}; }
		bool HasFire() const override { return false; }
		std::vector<TribeSettlementSite> SettlementSites() const override { return {}; }
		void EmitEvent(const char*, const std::string&, const std::string&, const std::string&, const std::string&) override {}
		int FoodIn(const Inventory&) const override { return 0; }
		const TribeHousehold* HouseholdOf(const std::string&) const override { return nullptr; }
		const Inventory* Pantry(const std::string&) const override { return nullptr; }
		bool ShopMine(const TribeMember&, const std::string&, const std::string&) const override { return false; }
		std::string ShopWorkplaceOf(const std::string&) const override { return {}; }
		bool ModuleUseSpot(const std::string&, glm::vec2&) const override { return false; }
		bool ModuleWorkOpenFor(const std::string&, const std::string&, const TribeMember*) const override { return false; }
		bool HomeDines(const std::string&) const override { return false; }
		bool TechKnows(const std::string&) const override { return false; }
		std::string TechWhyNot(const std::string&, const std::string&) const override { return {}; }
		std::string TransplantHeld(const std::string&, const glm::vec2&) const override { return {}; }
		std::string TransplantWhyNot(const TribeMember&, const std::string&, const glm::vec2&) const override { return {}; }
		std::string TransplantPrepare(const TribeMember&, const std::string&, ColonyMandate&) const override { return {}; }
		int TransplantStep(TribeMember&, ColonyMandate&, std::string&) override { return 0; }
		void TransplantAbandon(TribeMember&, const ColonyMandate&) override {}
		void Decide(TribeMember&) override {}
		bool Execute(TribeMember&, const UtilityOption&) override { return false; }
		void Finish(TribeMember&) override {}
		TribeMember* MemberNamed(const std::string&) override { return nullptr; }
		bool IsBusy(const TribeMember&) const override { return false; }
		std::string WhyFailed(const TribeMember&) const override { return {}; }
		int ExecuteSettlement(TribeMember&, const UtilityOption&) override { return 0; }
		bool SiteWorkable(const std::string&) const override { return false; }
		void SettlementOptions(TribeMember&, std::vector<UtilityOption>&) const override {}
		bool ExecuteSocial(TribeMember&, const UtilityOption&) override { return false; }
		std::string DepositPlace(const TribeMember&, glm::vec2&) const override { return {}; }
		float Mood(const std::string&) const override { return 0.0f; }
		void TrailNote(const std::string&) override {}
		std::map<std::string, int> SiteDemand() const override { return {}; }
		float StockWanted(const std::string&) const override { return 0.0f; }
		void Practise(TribeMember&, const std::string&, const std::string&, float) override {}
		void Tell(const std::vector<KnowledgeEvent>&) override {}
		void ShareAtlas(TribeMember&) override {}
		int StoreCap(const std::string&) const override { return 0; }
		bool KnowsNodeOf(const std::string&, bool) const override { return false; }
		bool CanGatherItem(const TribeMember&, const std::string&) const override { return false; }
		bool NeededNow(const std::string&, bool) const override { return false; }
		float FoodShortage() const override { return 0.0f; }
		std::string FirstFood(const Inventory&) const override { return {}; }
		void PostJobs() override {}
		void Share(TribeMember&) override {}
		bool MoveCamp(const glm::vec2&, const std::string&) override { return false; }
		const std::string& ClanName() const override { return m_Name; }
		float Defense() const override { return 0.0f; }
		void ClanEvent(const std::string&) override {}
		void PlanEconomy() override {}
		void PostSettlementJobs() override {}
		void PostEconomyJobs() override {}
		void PostExpedition() override {}
		void PostConflictJobs() override {}
		void PostStockGoals() override {}
		void PostBushes() override {}
		void WithdrawUnknown(JobBoard&) override {}
		float StockFor(const std::string&, size_t) const override { return 0.0f; }
		bool FoodCeilingReached() const override { return false; }
		float FoodUnitsFor(const std::string&, float, float) const override { return 0.0f; }
		float StoreKeep() const override { return 1.0f; }
		int Stored(const std::string&) const override { return 0; }
		bool ToolsReady() const override { return false; }
		float FireFuel() const override { return 0.0f; }
		bool FireBurning() const override { return false; }
		float FoodDays() const override { return 0.0f; }
		std::string CraftStation(const std::string&) const override { return {}; }
		float RoleWeight(const std::string&, const std::string&) const override { return 0.0f; }
	private:
		std::string m_Name;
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
	const TribeContext ctx{ config, {}, time, members, store, claims, memory, board, knowledge, people, journal, defs,
		{ orders, zones, modules, stores, shops, goals, work, research, routes, designations }, services };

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
