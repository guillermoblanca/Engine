#pragma once
// T464 (documentation/01_diseno/AUTONOMIA_Y_PROGRESION_2026-12-18.md §5 option A and §10, the director's decisions of 2026-12-18): "your
// people live by themselves and work for you". In the player's clan of the colony, life goes on alone (eating, drinking, sleeping, warming up,
// healing, feeding the fire, carrying what is held to the store, fetching a tool, talking, the rites of free time), and the productive work
// only comes from what the player asks: building sites (with their supply), stock goals, posts, marks, direct orders, the research queue and
// the workshops' orders. So, only there:
//   - the board posts no gather of the clan's own stock table (rules/tribe.json "stock"), no upkeep, no wood for the fire, no days of food: only
//     the raw inputs of the production plan, which in the colony holds only what the player asked and the sites need (Production.h, Asked);
//   - no "craft" of a trade's tool, nobody makes the tool it lacks on its own (the player asks for it with a goal or a workshop's order);
//   - the clan's review of trades changes nobody's trade (a young one coming of age still takes its household's: its first trade);
//   - no hunt of the clan's own (a goal of meat posts its hunt: StockGoals);
//   - no expedition called by the clan: what nobody knows where to find is a proposal the UI shows (Proposals) and the player accepts
//     (`game expedition <item>`, Tribe::CallExpedition);
//   - the free brain gathers no stock of its own (only food when it is hungry and the store holds none, and what a job it holds asks for), does not
//     go looking for things (only water when thirsty, and food when it is starving), and does not make its trade's tool;
//   - only a person with the post of researcher, or an assigned research seat, experiments (decision 4);
//   - whoever has nothing to do rests, and is shown idle (Idle);
//   - three suggested stock goals are set at the founding (colony.json founding.goals), marked as suggested (StockGoals::Suggested).
// Whose: the player's clan of the colony, as the host marks it: WorkPriorities::Active (T420-T431) and Tribe::PlayerClan (T388), both set by the
// director for that clan alone. The clans of the AI and GBSim get neither, so nothing changes for them (nor for a test that only switches the table on). Stateless (the suggested goals are StockGoals' state, saved with it). CPU only, deterministic.
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct TribeMember;

	// Something the clan would have done by itself, offered to the player instead (read only; the UI draws it and queues Order).
	struct ColonyProposal
	{
		std::string Kind;     // "expedition"
		std::string Item;     // what is lacking ("stone")
		std::string Text;     // English: "nobody knows where there is stone (the lore stone needs it): an expedition could look in Central Woods 16"
		std::string Region;   // where an expedition would go ("" = no region worth looking in: send someone with Go here)
		std::string Order;    // the command that accepts it ("game expedition stone"; "" when there is none)
		bool operator==(const ColonyProposal&) const = default;
	};

	class ColonyAutonomy
	{
	public:
		// Whether the rules of option A hold for this clan: the player's clan of the colony (WorkPriorities::Active and Tribe::PlayerClan).
		static bool On(const TribeContext& ctx);

		// ---- the hooks of the free brain (Tribe::DecideOptions, phase A; each is true for the clans of the AI)
		// A gather of `item` it would choose on its own: food when it is hungry and the store holds no food, what the board job it holds asks for,
		// or, for the researcher (MayExperiment), a material the next experiment of the research queue lacks (`forResearch`: Tribe::GoalInputs).
		static bool FreeGather(const TribeContext& ctx, const TribeMember& m, const std::string& item, bool hungry, bool storeFood, bool forResearch = false);
		// Making the tool of its trade on its own (never in the colony: the player asks for tools).
		static bool FreeTool(const TribeContext& ctx);
		// Going to look for `what` (a node kind, or "well"): water when thirsty, food when it has none and the store neither.
		static bool FreeExplore(const TribeContext& ctx, const std::string& what, bool food, bool lacksFood, bool storeFood);
		// Experimenting (decision 4): only a researcher by post, or a person assigned to a research seat.
		static bool MayExperiment(const TribeContext& ctx, const TribeMember& m);

		// ---- the hooks of the clan (ClanWork, ClanExplore)
		// The stock table, upkeep, fire wood and days of food of the board's gathers; the craft of a trade's tool; the clan's own hunts.
		static bool OwnStock(const TribeContext& ctx) { return !On(ctx); }
		// The review of trades: callings and the moves of a trade short of hands or of a better skill (the household's first trade stays).
		static bool OwnTrades(const TribeContext& ctx) { return !On(ctx); }
		// The clan calls an expedition, or prospectors, by itself.
		static bool OwnExpeditions(const TribeContext& ctx) { return !On(ctx); }

		// ---- the suggested goals (decision 2)
		// Once, while the clan is young (its first day): the goals of colony.json founding.goals, marked as suggested. A later load does not set
		// them again (StockGoals::Seeded is saved), nor does an older save of a clan older than a day (it is only marked seeded).
		static void Seed(TribeContext& ctx);

		// ---- what the UI reads (read only)
		// The proposals now: each thing a stock goal, a queued site's supply or a gather of the plan waits for and nobody of the clan knows where
		// to find (one per item, by name).
		static std::vector<ColonyProposal> Proposals(const Tribe& tribe);
		// The living grown-up people of the clan with nothing to do: no job of the board, no order, resting (by name). Empty off the colony.
		static std::vector<std::string> Idle(const Tribe& tribe);
		// "proposals: expedition stone: nobody knows where ... (game expedition stone)" / "no proposals": `game proposals`.
		static std::string ProposalsText(const Tribe& tribe);
		// "idle: Ana, Eli" / "nobody idle": `game idle`.
		static std::string IdleText(const Tribe& tribe);
	};
}
