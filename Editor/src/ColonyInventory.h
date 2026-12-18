#pragma once
// T448 + T449 (playtest 2026-12-18, notes 4, 7 and 22): the clan's inventory on the colony's screen.
//
// Everything the player's clan has, in one grid of big icons: what lies by the fire (the camp's pile), in each store building and workshop
// (ClanStores' ledger), in the stockpiles of the fields and, with a switch, in the bags of its people. Each thing says how many there are,
// where they lie (its tooltip), how near it is to the point where the clan stops gathering it (Tribe::StoreCap) and its stock goal, which a
// click sets with the same `game stock keep` the Stock goals use. It is the second view of the Stock tab ([What it has] | [Goals]): the bar
// that opens the tab is drawn by ObserverView.cpp. The camp's pile and a stockpile are no entity (TribeVisuals draws them as heaps): a left
// click on one opens this view filtered to it (EditorApp::PickColonyStore, from ClickSelect).
//
// ClanInventoryOf is plain data from the tribe (no ImGui): the view, `colony inventory status` and the tests read the same numbers.
#include <glm/vec2.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct ItemDef;
}

namespace GB::Editor
{
	// the filters of the grid, in the order of its buttons ("all" first)
	inline constexpr const char* kInventoryKinds[] = { "all", "food", "materials", "tools", "clothing", "other" };

	// one place where the clan's things lie
	struct InventoryPlace
	{
		std::string Key;      // "camp", a building's name, "<building>#in" / "#out" (a workshop), "pile:<name>", "bag:<person>"
		std::string Kind;     // camp | store | input | output | pile | bag
		std::string Name;     // the building, the stockpile or the person ("" for the camp)
		glm::vec2 Pos{ 0.0f };
		int Units = 0;        // what it holds now
		int Room = 0;         // what a store building takes (FoodCap + room; 0 = not counted)
	};

	// one thing the clan has (or keeps a goal of)
	struct InventoryRow
	{
		std::string Item;
		std::string Kind;                 // food | materials | tools | clothing | other
		int Stored = 0;                   // in its stores (the fire, the buildings, the workshops, the stockpiles)
		int Carried = 0;                  // in the bags of its living people
		std::map<std::string, int> At;    // place key -> units
		int Cap = 0;                      // Tribe::StoreCap: past it nobody gathers more of it
		int Goal = 0;                     // its stock goal (0 = none)
	};

	struct ClanInventory
	{
		std::vector<InventoryPlace> Places;
		std::vector<InventoryRow> Rows;   // by item id
		int Slots = 0, SlotsUsed = 0;     // the main store's kinds of thing (Tribe::Store)
		int Room = 0, RoomUsed = 0;       // the store buildings' units
		int Stored = 0, Carried = 0;      // units in all
		const InventoryPlace* Place(const std::string& key) const;
		const InventoryRow* Row(const std::string& item) const;
	};

	// the inventory of a clan now (the bags always counted apart: the view adds them when asked)
	ClanInventory ClanInventoryOf(const Tribe& t);
	// the filter a thing goes under: by the tags of its item (Item.Food..., Item.Resource..., Item.Tool / Weapon / Trap / Container..., Item.Clothing / Gear)
	std::string InventoryKindOf(const ItemDef* def);
	// where the camp's pile is drawn: the camp and the offset of TribeVisuals.cpp (kStore, the heap of what lies by the fire)
	glm::vec2 CampPileAt(const Tribe& t);

	// the view's state (`colony inventory ...`)
	struct ColonyInventoryState
	{
		bool On = false;             // the Stock tab shows the inventory (else its goals: the tab's own view, which the tests of T308-T424 read)
		std::string Filter = "all";  // one of kInventoryKinds
		std::string Search;          // the search box ("" = none)
		char SearchBuf[64] = {};
		bool ByName = false;         // order: the most first, or by name
		bool Bags = false;           // count what the people carry too
		std::string Place;           // only what lies at this place ("" = everywhere)
		std::string Hover;           // a thing held hovered (`colony inventory hover <item>`, for the captures: its tooltip with the encyclopedia)
		std::string GoalOf;          // the thing whose goal popup is open, and the number in it
		int GoalEdit = 10;
		bool OpenGoal = false;       // `colony inventory popup <item>` opens it on the next frame, as its click does
		std::string Resting;         // the thing under the mouse and since when (its tooltip adds the encyclopedia's summary after a moment)
		double RestSince = 0.0;
	};
}
