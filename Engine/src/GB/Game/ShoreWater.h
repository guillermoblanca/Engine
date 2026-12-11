#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <utility>

namespace GB
{
	class ITribeBody;
	class Inventory;
	class ItemLibrary;
	class AbilitySystemComponent;

	// T396 (O2 of documentation/01_diseno/ARRANQUE_NOMADA.md, D3.2): drinking at the shore of a river or a lake, for any clan (the player's and the
	// AI's: one logic). A member with no water in its bag and no well nearer walks to the dry ground nearest to it by the water, drinks its fill
	// there ("drinks at the river") and fills its bag with `Fill` units of water (the waterskin: the well's own "water" item, nothing new). The lake
	// is not used up: the cost is the walk, which is what keeps a camp by the water and, later, makes a clan dig a well.
	//
	// Every water of the world is fresh: the terrain has no salt water (no sea, no salinity in GB/World), so any water deep enough to drink from
	// counts. The water is the body's (ITribeBody::WaterDepthAt): the editor's actor and GBSim's stand-in read the same world (SimWaterDepth), so
	// GBSim drinks where the game does. A body that cannot say (the tests' stand-ins) has no water: nothing changes for it.
	//
	// The data: rules/tribe.json, "tribe": { "shore": { "reach", "seconds", "fill", "maxDistance" } } (§D8). Without the key the clan never drinks
	// at the shore (as before). Nothing to save: the shore point is a function of the place asked from and the terrain (a memo by cell).
	struct ShoreRules
	{
		bool On = false;            // the key is in the data
		float Reach = 1.5f;         // metres from the water a member drinks from
		float Seconds = 5.0f;       // how long it stays at the water
		int Fill = 2;               // units of water it carries away in its bag
		float MaxDistance = 60.0f;  // the farthest shore it walks to
		bool operator==(const ShoreRules&) const = default;
	};

	// Reads "shore" from the object of the "tribe" section (its JSON text); "" when fine or absent (On stays as it was), else why (nothing changed).
	std::string LoadShoreRules(const std::string& tribeSection, ShoreRules& rules);

	class ShoreWater
	{
	public:
		// The dry ground by the water nearest to `from`, within rules.MaxDistance: true and `spot`, else false. Searched on rays from the middle of
		// the 10 m cell `from` falls in (so the answer is the cell's, kept, and the same whoever asks and whenever).
		bool Find(const ITribeBody& body, const glm::vec2& from, const ShoreRules& rules, glm::vec2& spot) const;
		// Is there water to drink within reach of `at` (rules.Reach, and a metre more for where the walk stops)?
		static bool AtWater(const ITribeBody& body, const glm::vec2& at, const ShoreRules& rules);
		// At the water: it drinks until it is not thirsty (each sip is `waterThirst`, as a unit of water), then fills its bag up to rules.Fill units
		// of `water`. How many sips it drank.
		static int Drink(AbilitySystemComponent& who, Inventory& bag, const ItemLibrary& items, const ShoreRules& rules, int waterThirst);
		void Clear() { m_Cells.clear(); }

	private:
		mutable std::map<std::pair<int, int>, std::pair<bool, glm::vec2>> m_Cells;   // cell -> (a shore within reach, where)
	};
}
