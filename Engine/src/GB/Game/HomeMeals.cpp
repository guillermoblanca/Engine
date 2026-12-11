// T372: a household with dining keeps its own pantry and eats at home. See HomeMeals.h.
#include "GB/Game/HomeMeals.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/HouseModules.h"
#include <vector>

namespace GB
{
	bool HomeMeals::Dines(const TribeContext& ctx, const std::string& home)
	{
		if (home.empty()) return false;
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (!p.Def || !p.Def->Dining || !p.State.Done) continue;
			if (p.Name == home) return true;
			if (const HouseModules::Entry* e = ctx.Colony.Modules.Of(p.Name); e && e->Host == home) return true;   // a module of its yard
		}
		return false;
	}

	std::string HomeMeals::PropertyOf(const TribeContext& ctx, const std::string& member)
	{
		const TribeHousehold* h = ctx.Do.HouseholdOf(member);
		return h && Dines(ctx, h->Home) ? std::string("household") : ctx.Config.Economy.Property;
	}

	void HomeMeals::Stored(TribeContext& ctx, const TribeMember& m, const std::string& item, int count)
	{
		const TribeHousehold* h = ctx.Do.HouseholdOf(m.Name);
		if (count <= 0 || !h || !Dines(ctx, h->Home)) return;
		ctx.Do.Say(m, "leaves " + std::to_string(count) + " " + item + " in the pantry of " + h->Home);
	}

	void HomeMeals::Ate(TribeContext& ctx, const TribeMember& m)
	{
		const TribeHousehold* h = ctx.Do.HouseholdOf(m.Name);
		if (h && Dines(ctx, h->Home)) ctx.Do.Say(m, "eats at home");
	}
	void HomeMeals::Ate(Tribe& tribe, const TribeMember& m) { TribeContext ctx = tribe.Context(); Ate(ctx, m); }

	void HomeMeals::Release(TribeContext& ctx)
	{
		const std::string& property = ctx.Config.Economy.Property;
		if (ctx.Logistics.State().Pantries.empty() || !ctx.World.Items || !(property.empty() || property == "communal")) return;
		for (auto it = ctx.Logistics.State().Pantries.begin(); it != ctx.Logistics.State().Pantries.end();)
		{
			const std::string home = [&]()
			{
				for (const TribeHousehold& h : ctx.ColonyDo->Households()) if (h.Id == it->first) return h.Home;
				return std::string();
			}();
			if (Dines(ctx, home)) { ++it; continue; }
			int units = 0;
			for (const ItemSlot& s : std::vector<ItemSlot>(it->second.Stacks())) units += it->second.Transfer(*ctx.World.Items, ctx.Store, s.Id, s.Count);
			if (units > 0) ctx.Do.TellClan("takes back to the store the pantry of the " + it->first + " family (" + std::to_string(units) + " food): its house has no kitchen to eat in");
			it = ctx.Logistics.State().Pantries.erase(it);
		}
	}
	void HomeMeals::Release(Tribe& tribe) { TribeContext ctx = tribe.Context(); Release(ctx); }
}
