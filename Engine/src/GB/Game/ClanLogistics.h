#pragma once
// H18 · the logistics of the clan (E6 spoilage, E11 stores and stockpiles, N1b pantries): where a member leaves what it carries, what it is
// handed at a store, what is on its way to a building site, what goes off and how the fields grow on the clock, and the reports of all that.
//
// T10 K12a (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md): out of Tribe (TribeEconomy.cpp, and InFlight of Settlement.cpp), a
// component on the TribeContext (TribeContext.h). It owns the economy's state (fields, stockpiles, pantries and counters, saved by the tribe
// under "economy" as before; the tribe reads and writes it through Tribe::m_Econ, a reference to it). It keeps no reference to the tribe.
// What stays in the tribe for now: the production plan (it comes in as `plan`), the demands, who last brought food (it comes in as `foodBy`),
// and the economy's job pipeline (PostEconomyJobs, EconomyJobScore, EconomyOptions, ExecuteEconomy, FinishEconomy), which moves here once
// Workshops and FarmZones are on the context too (K12b-2). K12b: ClanStores and HomeMeals are, and it calls them straight (ctx.Colony.Stores, HomeMeals).
#include "GB/Game/Economy.h"
#include "GB/Game/TribeContext.h"
#include <string>

namespace GB
{
	struct ProductionPlan;   // (GB/Game/Production.h)

	class ClanLogistics
	{
	public:
		EconomyState& State() { return m_Econ; }
		const EconomyState& State() const { return m_Econ; }
		Stockpile* FindStockpile(const std::string& name);

		// Update's step 7: the day's food, then on Spoilage.Step what goes off and how the fields grow
		void StepEconomy(TribeContext& ctx, float dt);
		// At a store: a better tool of its trade and a container if it has none, from what lies at `at` ("" the fire, a store building)
		void HandOut(TribeContext& ctx, TribeMember& m, const std::string& at = std::string());
		// Where it leaves what it carries ("" the main store, "@<building>", a stockpile's name, "-" nowhere) and leaving it there. `foodBy` is
		// the tribe's record of who last brought food to the store.
		std::string DepositPlace(const TribeContext& ctx, const TribeMember& m, glm::vec2& where) const;
		int DepositAt(TribeContext& ctx, TribeMember& m, const std::string& place, std::string& foodBy);
		int InFlight(const TribeContext& ctx, const std::string& site, const std::string& item) const;   // units of `item` on their way to `site`
		// For people: what is made, spoilt, stored and grown (`plan`: the tribe's production plan), and the fields one by one
		std::string EconomyReport(const TribeContext& ctx, const ProductionPlan& plan) const;
		std::string FieldReport(const TribeContext& ctx) const;

	private:
		int ToPantry(TribeContext& ctx, TribeMember& m, const std::string& item, int count);   // N1b: what of `count` goes to its household's pantry (and is moved there)

		EconomyState m_Econ;          // H18: fields, stockpiles and counters (saved by the tribe under "economy")
	};
}
