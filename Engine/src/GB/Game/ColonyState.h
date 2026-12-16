#pragma once
#include "GB/Game/ClanEnsembles.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/Earthworks.h"
#include "GB/Game/Masonry.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/HouseModules.h"
#include "GB/Game/MealLog.h"
#include "GB/Game/RecipeChoices.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/Routes.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/Workshops.h"

// T10 K4b-2 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md): the colony's state of the tribe, behind Tribe::m_Colony (a pimpl), so
// Tribe.h only declares these types. The fields are those Tribe had, in the same order, with the same defaults; their names are those of
// TribeColonyRefs (GB/Game/TribeContext.h) and of the tribe's accessors. Only the tribe and its components include this header.
namespace GB
{
	struct ColonyState
	{
		ClanStores Stores;   // T255: which store building holds what of m_Store (the rest lies by the fire)
		ColonyOrders Orders; // T268: who holds a direct order (saved under "orders" when someone does)
		ColonyDesignations Designations;   // T270: the player's marks and site queue (saved under "designations" when there is one)
		WorkPriorities WorkTable;   // T306: the people's tables of work priorities (saved under "priorities" when there is one)
		StockGoals Goals;      // T307: the stock goals (saved under "stock" when there is one)
		FarmZones Zones;       // T280: the player's farm zones (saved under "farmzones" when there is one)
		ResearchQueue Research;   // T324: the player's research queue (saved under "research" when there is one)
		HouseModules Modules;     // TALLERES 10 (prototype): the modules of the houses (saved under "modules" when there is one)
		RecipeChoices Choices;   // TL4 (prototype): the recipes forbidden or kept per building (saved under "recipeChoices" when there is one)
		Workshops Shops;               // TL2: the workshops' workers and batches (saved under "workshops" when there is one)
		MealLog Meals;       // T277: what was eaten (only counts; not saved)
		Routes RouteLog;       // T372: the last legs of each person's walks (only presentation; not saved)
		bool PlayerClan = false;                     // T388: the player's clan of the colony (SetPlayerClan; saved as "playerClan")
		// UNI-2: B's slots of the tribe, here as the rest (TribeColonyRefs gives them to the components)
		Earthworks Works;              // the player's works on the ground (saved under "earthworks" when there is one)
		GroundHost Ground;             // how the ground is changed (the host's; not saved)
		ClanEnsembles Ensembles;       // the building ensembles (not saved: the buildings give them back)
		ClanMasonry Masonry;           // the stone each building is built of and what it gives (not saved: the buildings' Built.<item> give it back)
	};
}
