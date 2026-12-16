#pragma once
// H18 · the logistics of the clan (E6 spoilage, E11 stores and stockpiles, N1b pantries): where a member leaves what it carries, what it is
// handed at a store, what is on its way to a building site, what goes off and how the fields grow on the clock, and the reports of all that.
//
// T10 K12a (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md): out of Tribe (TribeEconomy.cpp, and InFlight of Settlement.cpp), a
// component on the TribeContext (TribeContext.h). It owns the economy's state (fields, stockpiles, pantries and counters, saved by the tribe
// under "economy" as before; the tribe reads and writes it through Tribe::m_Econ, a reference to it). It keeps no reference to the tribe.
// What stays in the tribe for now: the production plan (it comes in as `plan`), the demands and who last brought food (it comes in as `foodBy`).
// K12b: ClanStores and HomeMeals are on the context, and it calls them straight (ctx.Colony.Stores, HomeMeals). K12a-2: the economy's job
// pipeline (PostEconomyJobs, EconomyJobScore, EconomyOptions, ExecuteEconomy, FinishEconomy) is here too, with Workshops and FarmZones on the
// context since K12b-2; the tribe keeps a one-line hook for each (TribeEconomy.cpp).
#include "GB/Game/Economy.h"
#include "GB/Game/TribeContext.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	struct ProductionPlan;   // (GB/Game/Production.h)

	class ClanLogistics
	{
	public:
		EconomyState& State() { return m_Econ; }
		const EconomyState& State() const { return m_Econ; }
		Stockpile* FindStockpile(const std::string& name);
		// UNI-2 (B's, out of the tribe): the land's fertility (0..1) at x, z (Tribe::SetSoil: the world's mask), the soil a new field's plots
		// start with when the farming rules have soil (unset: no known soil); and when the clan looks again for trees of the world to make nodes
		// (Felling::Supply, called from ClanWork::PostJobs; not saved: it looks again at once). Links of the host and a clock, not the economy's
		// state: a load keeps them.
		void SetSoil(std::function<float(float, float)> fertility) { m_Soil = std::move(fertility); }
		const std::function<float(float, float)>& Soil() const { return m_Soil; }
		double& FellNext() { return m_FellNext; }
		double& QuarryNext() { return m_QuarryNext; }   // D0: the same for the rocks of the world (Quarrying::Supply)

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

		// H18, the jobs: "make" for each step of `plan` that can start now, "farm" (the fields and zones) and "haul" (stockpiles, the camp's pile),
		// the workshops' own; a member's score for one of them; the option of the one it holds; starting it; and its end (its accounting)
		void PostEconomyJobs(TribeContext& ctx, const ProductionPlan& plan);
		float EconomyJobScore(const TribeContext& ctx, const TribeMember& m, const Job& job) const;
		void EconomyOptions(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options);
		bool ExecuteEconomy(TribeContext& ctx, TribeMember& m, const UtilityOption& option);
		bool FinishEconomy(TribeContext& ctx, TribeMember& m, const std::string& job);   // false: not one of its jobs

	private:
		int ToPantry(TribeContext& ctx, TribeMember& m, const std::string& item, int count);   // N1b: what of `count` goes to its household's pantry (and is moved there)
		void Brought(const TribeContext& ctx, const TribeMember& m, const std::string& item, int count);   // EconomyState::Brought and BroughtBy

		EconomyState m_Econ;          // H18: fields, stockpiles and counters (saved by the tribe under "economy")
		std::function<float(float, float)> m_Soil;   // UNI-2 (see SetSoil)
		double m_FellNext = 0.0;                     // UNI-2 (see FellNext)
		double m_QuarryNext = 0.0;                   // D0 (see QuarryNext)
	};
}
