// T372: a household with dining keeps its own pantry and eats at home. See HomeMeals.h.
#include "GB/Game/HomeMeals.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/HouseModules.h"
#include <vector>

namespace GB
{
	bool HomeMeals::Dines(const Tribe& tribe, const std::string& home)
	{
		if (home.empty()) return false;
		for (const Tribe::Placed& p : tribe.Placements())
		{
			if (!p.Def || !p.Def->Dining || !p.State.Done) continue;
			if (p.Name == home) return true;
			if (const HouseModules::Entry* e = tribe.Modules().Of(p.Name); e && e->Host == home) return true;   // a module of its yard
		}
		return false;
	}

	std::string HomeMeals::PropertyOf(const Tribe& tribe, const std::string& member)
	{
		const Tribe::Household* h = tribe.HouseholdOf(member);
		return h && Dines(tribe, h->Home) ? std::string("household") : tribe.Config.Economy.Property;
	}

	void HomeMeals::Stored(Tribe& tribe, const TribeMember& m, const std::string& item, int count)
	{
		const Tribe::Household* h = tribe.HouseholdOf(m.Name);
		if (count <= 0 || !h || !Dines(tribe, h->Home)) return;
		tribe.Say(m, "leaves " + std::to_string(count) + " " + item + " in the pantry of " + h->Home);
	}

	void HomeMeals::Ate(Tribe& tribe, const TribeMember& m)
	{
		const Tribe::Household* h = tribe.HouseholdOf(m.Name);
		if (h && Dines(tribe, h->Home)) tribe.Say(m, "eats at home");
	}

	void HomeMeals::Release(Tribe& tribe)
	{
		const std::string& property = tribe.Config.Economy.Property;
		if (tribe.m_Econ.Pantries.empty() || !tribe.m_Items || !(property.empty() || property == "communal")) return;
		for (auto it = tribe.m_Econ.Pantries.begin(); it != tribe.m_Econ.Pantries.end();)
		{
			const std::string home = [&]()
			{
				for (const Tribe::Household& h : tribe.Households()) if (h.Id == it->first) return h.Home;
				return std::string();
			}();
			if (Dines(tribe, home)) { ++it; continue; }
			int units = 0;
			for (const ItemSlot& s : std::vector<ItemSlot>(it->second.Stacks())) units += it->second.Transfer(*tribe.m_Items, tribe.m_Store, s.Id, s.Count);
			if (units > 0) tribe.TellClan("takes back to the store the pantry of the " + it->first + " family (" + std::to_string(units) + " food): its house has no kitchen to eat in");
			it = tribe.m_Econ.Pantries.erase(it);
		}
	}
}
