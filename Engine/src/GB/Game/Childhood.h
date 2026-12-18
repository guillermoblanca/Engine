#pragma once
// D18 (PLAYTEST_2026-12-18 note 23, the director's decision): children do not work. Below `NoWorkBelow` years a child does no work at all (it eats,
// sleeps, plays, talks and follows its kin); from then until it comes of age (life.childUntil: adulthood, the one age every other system reads) it
// runs light errands only: the work jobs listed in `Errands` (ids of work.categories: "forage", "fiber", "haul"), a gather only by hand (no node
// that asks for a tool) and nothing farther than `Reach` metres from the camp; and it carries at most `Carry` units before it goes to the store.
// Building, felling, mining, hunting, crafting, farming and research are never errands.
//
// What is work comes from the categories of the colony's table (WorkCategories::JobOf): an option or a job that no category takes (eat, drink,
// sleep, deposit, talk...) is free, and a child may do it at any age. A clan whose data has no categories has no work to tell apart, and the
// filter lets everything through (the shipped data has them).
//
// Rules: "childhood" in rules/society.json (SocietyRules::Childhood). The tribe calls it from one line in each place: the last pass before its
// choice (Tribe::DecideColony: Options), the score of the board's jobs (Tribe::ClaimJob: AllowsJob), what a member carries (Tribe::CarryLimit:
// Carry), the cut of the player's marks (ColonyObey::Cut: Allows) and the direct orders (ColonyOrders::Give and Turn: RefusesOrder).
// Stateless and deterministic: nothing is saved.
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;
	struct TribeMember;
	struct UtilityOption;
	struct Job;

	struct ChildhoodRules
	{
		float NoWorkBelow = 4.0f;                    // years: younger, no work at all
		std::vector<std::string> Errands = { "forage", "fiber", "haul" };   // the work jobs (work.categories) a child of NoWorkBelow or more may do
		float Reach = 40.0f;                         // metres from the camp an errand may take it (0: no limit)
		float Carry = 3.0f;                          // units a child carries before it goes to the store (0: as an adult)
		bool operator==(const ChildhoodRules&) const = default;
	};

	class Childhood
	{
	public:
		enum class Stage { Adult, Infant, Errands };   // Infant: below NoWorkBelow (no work); Errands: from it to life.childUntil
		// The stage of a person of `age` years, with `adultAt` = life.childUntil.
		static Stage StageAt(const ChildhoodRules& rules, float age, float adultAt);
		// Why a person of that stage may not do a piece of work ("" = it may). `job` is the work's job id (WorkCategories::JobOf; "" = free work),
		// `tool` whether it asks for a tool, `fromCamp` how far from the camp it is (metres; < 0 = unknown, not checked).
		static std::string Refuses(const ChildhoodRules& rules, Stage stage, const std::string& job, bool tool, float fromCamp);

		// ---- on a member of a clan
		static Stage StageOf(const TribeContext& ctx, const TribeMember& m);
		// The work of `kind` on `target` (at `where`, when given: the reach of an errand is checked), for that member ("" = it may).
		static std::string Refuses(const TribeContext& ctx, const TribeMember& m, const std::string& kind, const std::string& target, const glm::vec2* where = nullptr);
		static bool Allows(const TribeContext& ctx, const TribeMember& m, const std::string& kind, const std::string& target) { return Refuses(ctx, m, kind, target).empty(); }
		// A job of the board (its kind and target only: where it is done is checked on the options).
		static bool AllowsJob(const TribeContext& ctx, const TribeMember& m, const Job& job);
		// Drops the options a child may not take (the last pass before the choice).
		static void Options(const TribeContext& ctx, const TribeMember& m, std::vector<UtilityOption>& options);
		// What it carries at most: `limit` for an adult, at most Carry for a child.
		static int Carry(const TribeContext& ctx, const TribeMember& m, int limit);
		// Why it refuses a direct order (ColonyOrders: "goto", "use", "build", "deliver", "talk", "follow", "transplant", "hunt", "fell", "quarry")
		// ("" = it takes it): goto, talk and follow at any age; use and deliver as errands (a use of a node far away too: the player sends it); build,
		// transplant, hunt, fell and quarry never. Asked when the order is given and at each turn of it (a save from before D18).
		static std::string RefusesOrder(const TribeContext& ctx, const TribeMember& m, const std::string& verb, const std::string& target);
	};
}
