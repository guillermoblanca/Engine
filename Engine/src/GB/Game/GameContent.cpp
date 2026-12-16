#include "GB/Game/GameContent.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Game/Yard.h"
#include "GB/Game/Ensembles.h"
#include "GB/Game/Masonry.h"
#include "GB/Game/VillageLayout.h"

namespace GB
{
	ContentSection RoleContentSection(std::map<std::string, TribeRole>& roles)
	{
		return StagedSection("roles", { "roles" },
			[](const std::string& json, std::map<std::string, TribeRole>& r) { return LoadRoles(json, r); },
			nullptr, roles);
	}

	ContentSection InteractiveContentSection(std::map<std::string, InteractiveDef>& defs)
	{
		return StagedSection("interactives", { "interactives" },
			[](const std::string& json, std::map<std::string, InteractiveDef>& d) { return LoadInteractives(json, d); },
			nullptr, defs);
	}

	ContentSection SpeciesContentSection(std::map<std::string, SpeciesDef>& species)
	{
		return StagedSection("species", { "species" },
			[](const std::string& json, std::map<std::string, SpeciesDef>& s) { return LoadSpecies(json, s); },
			nullptr, species);
	}

	void AddWorldContentSections(ContentPacks& packs, std::map<std::string, InteractiveDef>& interactives, std::map<std::string, SpeciesDef>& species)
	{
		packs.AddSection(InteractiveContentSection(interactives));
		packs.AddSection(SpeciesContentSection(species));
	}

	ContentSection CameraContentSection(GameCameraParams& params)
	{
		return StagedSection("cameras", { "cameras" },
			[](const std::string& json, GameCameraParams& p) { return LoadGameCameraParams(json, p); },
			nullptr, params);
	}

	void AddCameraContentSections(ContentPacks& packs, GameCameraParams& params)
	{
		packs.AddSection(CameraContentSection(params));
	}

	ContentSection TribeRulesContentSection(TribeAgenda& agenda, TribeEconomy& economy)
	{
		return StagedSection("tribe", { "tribe" },
			[](const std::string& json, TribeAgenda& a, TribeEconomy& e) { return LoadTribeRules(json, a, e); },
			nullptr, agenda, economy);
	}

	ContentSection WorkContentSection(WorkRules& work)
	{
		return StagedSection("work", { "work" },
			[](const std::string& json, WorkRules& w) { return LoadWorkRules(json, w); },
			nullptr, work);
	}

	ContentSection ExplorationContentSection(ExplorationRules& rules)
	{
		return StagedSection("exploration", { "exploration" },
			[](const std::string& json, ExplorationRules& r) { return LoadExplorationRules(json, r); },
			nullptr, rules);
	}

	void AddExplorationContentSection(ContentPacks& packs, ExplorationRules& rules)
	{
		packs.AddSection(ExplorationContentSection(rules));
	}

	ContentSection SocietyContentSection(SocietyRules& society)
	{
		return StagedSection("society", { "society" },
			[](const std::string& json, SocietyRules& s) { return LoadSocietyRules(json, s); },
			nullptr, society);
	}

	void AddSocietyContentSections(ContentPacks& packs, SocietyRules& society) { packs.AddSection(SocietyContentSection(society)); }
	ContentSection EconomyContentSection(EconomyRules& rules)
	{
		return StagedSection("economy", { "economy" },
			[](const std::string& json, EconomyRules& r) { return LoadEconomyRules(json, r); },
			nullptr, rules);
	}

	void AddEconomyContentSection(ContentPacks& packs, EconomyRules& rules)
	{
		packs.AddSection(EconomyContentSection(rules));
	}

	ContentSection DiplomacyContentSection(DiplomacyRules& rules)
	{
		return StagedSection("diplomacy", { "diplomacy" },
			[](const std::string& json, DiplomacyRules& r) { return LoadDiplomacyRules(json, r); },
			nullptr, rules);
	}

	void AddDiplomacyContentSection(ContentPacks& packs, DiplomacyRules& rules) { packs.AddSection(DiplomacyContentSection(rules)); }

	ContentSection CombatContentSection(CombatRules& rules)
	{
		return StagedSection("combat", { "combat" },
			[](const std::string& json, CombatRules& r) { return LoadCombatRules(json, r); },
			nullptr, rules);
	}

	void AddCombatContentSection(ContentPacks& packs, CombatRules& rules)
	{
		packs.AddSection(CombatContentSection(rules));
	}

	ContentSection PlayerContentSection(PlayerRules& rules)
	{
		return StagedSection("player", { "player" },
			[](const std::string& json, PlayerRules& r) { return LoadPlayerRules(json, r); },
			nullptr, rules);
	}

	ContentSection ControlsContentSection(ControlRules& controls)
	{
		return StagedSection("controls", { "controls" },
			[](const std::string& json, ControlRules& c) { return LoadControls(json, c); },
			nullptr, controls);
	}

	void AddPlayerContentSections(ContentPacks& packs, PlayerRules& rules, ControlRules& controls)
	{
		packs.AddSection(PlayerContentSection(rules));
		packs.AddSection(ControlsContentSection(controls));
	}

	void AddGameContentSections(ContentPacks& packs, ItemLibrary& items, RecipeBook& recipes, std::map<std::string, ResourceNodeDef>& nodes,
		std::map<std::string, TribeRole>& roles, TribeAgenda* agenda, TribeEconomy* economy, WorkRules* work, TechTree* techs, std::map<std::string, BuildingDef>* buildings)
	{
		packs.AddSection(ItemContentSection(items, recipes, nodes, techs, buildings));   // (with neither, the plain items section)
		packs.AddSection(RoleContentSection(roles));
		if (agenda && economy) packs.AddSection(TribeRulesContentSection(*agenda, *economy));
		if (work) packs.AddSection(WorkContentSection(*work));
	}

	ContentSection SocialContentSection(SocialRules& rules)
	{
		return StagedSection("social", { "social" },
			[](const std::string& json, SocialRules& r) { return LoadSocialRules(json, r); },
			nullptr, rules);
	}

	void AddSocialContentSection(ContentPacks& packs, SocialRules& rules) { packs.AddSection(SocialContentSection(rules)); }

	void AddNatureContentSection(ContentPacks& packs, NatureConfig& nature)
	{
		packs.AddSection(StagedSection("nature", { "nature" }, [](const std::string& json, NatureConfig& n) { return LoadNatureSection(json, n); }, nullptr, nature));
	}

	void AddContentSections(ContentPacks& packs, const ContentTargets& to)
	{
		static std::map<std::string, TribeRole> noRoles;   // (the items section comes with the roles one; a caller without roles reads them into nothing)
		if (to.Items && to.Recipes && to.Nodes)
			AddGameContentSections(packs, *to.Items, *to.Recipes, *to.Nodes, to.Roles ? *to.Roles : noRoles, to.Agenda, to.Economy, to.Work, to.Techs, to.Buildings);
		if (to.Explore) AddExplorationContentSection(packs, *to.Explore);
		if (to.Econ) AddEconomyContentSection(packs, *to.Econ);
		if (to.Combat) AddCombatContentSection(packs, *to.Combat);
		if (to.Player && to.Controls) AddPlayerContentSections(packs, *to.Player, *to.Controls);
		if (to.Interactives && to.Species) AddWorldContentSections(packs, *to.Interactives, *to.Species);
		if (to.Cameras) AddCameraContentSections(packs, *to.Cameras);
		if (to.Social) AddSocialContentSection(packs, *to.Social);
		if (to.Society) AddSocietyContentSections(packs, *to.Society);
		if (to.Diplomacy) AddDiplomacyContentSection(packs, *to.Diplomacy);
		if (to.Nature) AddNatureContentSection(packs, *to.Nature);
		if (to.Needs) packs.AddSection(StagedSection("needs", { "needs" }, [](const std::string& json, NeedBook& b) { return LoadNeeds(json, b); }, nullptr, *to.Needs));   // V5
		if (to.Trails) packs.AddSection(StagedSection("trails", { "trails" }, [](const std::string& json, TrailRules& r) { return LoadTrailRules(json, r); }, nullptr, *to.Trails));   // T5c
		// T14: the climate (an application with the world sections and no climate target still reads and checks it, into nothing)
		static ClimateRules unreadClimate;
		if (to.Climate || (to.Interactives && to.Species))
			packs.AddSection(StagedSection("climate", { "climate" }, [](const std::string& json, ClimateRules& r) { return LoadClimate(json, r); }, nullptr, to.Climate ? *to.Climate : unreadClimate));
		if (to.Metrics) packs.AddSection(StagedSection("metrics", { "metrics" }, [](const std::string& json, SocietyMetricRules& r) { return LoadSocietyMetricRules(json, r); }, nullptr, *to.Metrics));   // T204
		if (to.Director) packs.AddSection(StagedSection("director", { "director", "stages" }, [](const std::string& json, DirectorRules& r) { return LoadDirectorRules(json, r); }, nullptr, *to.Director));   // T195
		if (to.Alerts) packs.AddSection(StagedSection("alerts", { "alerts" }, [](const std::string& json, AlertRules& r) { return LoadAlertRules(json, r); }, nullptr, *to.Alerts));   // T220
		if (to.Founding) packs.AddSection(StagedSection("founding", { "founding" }, [](const std::string& json, FoundingRules& r) { return LoadFoundingRules(json, r); }, nullptr, *to.Founding));   // T310
		// TALLERES section 10 (prototype): the yards of the houses; read and checked here, used from DefaultYardRules (GB/Game/Yard.h)
		static YardRules unreadYards;
		if (to.Buildings) packs.AddSection(StagedSection("yards", { "yards" }, [](const std::string& json, YardRules& r) { return LoadYardRules(json, r); }, nullptr, unreadYards));
		// the ensembles of buildings (GB/Game/Ensembles.h); read and checked here, used from DefaultEnsembleRules
		static EnsembleRules unreadEnsembles;
		if (to.Buildings) packs.AddSection(StagedSection("ensembles", { "ensembles" }, [](const std::string& json, EnsembleRules& r) { return LoadEnsembleRules(json, r); }, nullptr, unreadEnsembles));
		// the kinds of stone (GB/Game/Masonry.h); read and checked here, used from DefaultMasonryRules
		static MasonryRules unreadStones;
		if (to.Buildings) packs.AddSection(StagedSection("stones", { "stones" }, [](const std::string& json, MasonryRules& r) { return LoadMasonryRules(json, r); }, nullptr, unreadStones));
		// the layouts of the villages (GB/Game/VillageLayout.h); read and checked here, used from DefaultVillageLayoutRules
		static VillageLayoutRules unreadLayouts;
		if (to.Buildings) packs.AddSection(StagedSection("layouts", { "layouts" }, [](const std::string& json, VillageLayoutRules& r) { return LoadVillageLayoutRules(json, r); }, nullptr, unreadLayouts));
	}
}
