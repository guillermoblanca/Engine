#pragma once
// TL1 + TL2 (documentation/01_diseno/TALLERES.md §2.1, §2.3, §2.5, §7.1): the time a batch takes and the building as a workshop with its
// input and its output.
//
// TL1, the time of a batch. A recipe with "seconds" takes them at pace 1; the maker's aptitude for crafting (SkillRules::Speed, x Profession for
// its own trade: the rule that already speeds up gathering) and a workshop's speed shorten it:
//   pace = workshop.speed x (1 + work.skills.speed x level/max x (profession? 1.5 : 1));  time = seconds / pace
// A recipe without "seconds" made outside an active workshop takes economy.production.seconds as always, whatever the aptitude (M0: with no
// new data the game is the same). BatchSeconds is the one rule: the clan's "make" (ExecuteEconomy), a member's own tool ("craft") and the
// workshops use it.
//
// TL2, the workshop. A finished building whose data has "workshop" (BuildingDef::Workshop) is a workshop, known by its name ("Quern 1"). It
// is ACTIVE while it has a living worker assigned or an order that is not auto (TL3/TL4 give the player the orders; TL8 will give them to the
// AI). An inactive workshop changes nothing: anyone makes its recipes at its station as before.
//  - Its input and its output are places of the clan's ledger (ClanStores, keys "<building>#in" and "<building>#out"): the clan's total stays
//    one (Tribe::Store), the ledger says which part lies in them. They work with no store building standing.
//  - The input is RESERVED: what is available for anything else (the plan, a "make" of another recipe, eating) is the total less what the
//    inputs of the active workshops hold (Free, Unreserve). When the clan is really hungry (FoodStock::Days < 1) the reserve of food is let go.
//  - The output is open: ClanStores::Source offers it as it does a store building (the baker takes the flour at the quern).
//  - The plan still decides what the clan wants. A step whose recipe an active workshop makes is not posted loose: it is posted tied to the
//    workshop, "make <recipe>@<building>", and only its workers take it. The worker fills the input for several batches in one trip (from the
//    fire's share or the store buildings that hold it), then works the batch in slices of Rules::Slice seconds: the progress is kept in the
//    workshop, so a batch left half made (it went to eat) goes on where it was. Others carry to it ("haul supply@<building>") when its input is
//    low while it works, and from it ("haul out@<building>") to the store when its output holds economy.logistics.haulAt.
//  - The same test of room before posting and before making (lesson 22): the output's room and the clan's StoreCap of the product.
//
// TL3, the workers and the ladder of precedence (§2.2). A person has one workshop at most (`game workshop <b> assign <person>`). The work of its
// workshop goes before its table of priorities (WorkPriorities: a rank of its own, kRank, ahead of every category, even one at "-": TA-2) and
// before the rest of its work; with nothing to do there it goes back to its table. A critical need (ColonyOrders::Unfit: hunger or thirst under
// half of CriticalHunger, rest under 20, mood sunk) cuts it: the workshop's make scores 0 for it, so its claim is let go. With workers assigned
// only they make its recipes, unless the player lets others help (`others on`, off by default: TA-3); with none, anyone.
//
// TL4, the orders of a workshop (§2.4): an ordered list of recipes, each with a mode. The worker makes the first one that is asked for, has its
// inputs (in its input or free in the clan) and fits (its output and the clan's StoreCap); the recipes of the workshop with no order are "auto",
// after the list. Why each one is skipped is read with Orders() (for the sheet).
//   auto       when the clan wants it (a step of the production plan)
//   keep N     the clan's stock goal of its product (StockGoals: one number per item, TA-4); asked while the clan has less
//   count N    N more units of its product, then the order goes (a want of the plan while it lasts)
//   forever    while its output and the clan's cap take a batch (a want of the plan too, under the same test: lesson 22)
//   pause      never (a half batch of it is not finished: it waits while nothing else is started there, which drops it)
// A workshop is ACTIVE with a living worker or an order that is not auto (§2.1); with such orders and no worker anyone works it.
//
// The tribe owns one (Tribe::Shops()) and calls it from one line in each place (TribeEconomy.cpp; WorkPriorities for the rank). With no
// workshop at work nothing runs and nothing is saved ("workshops"); the ledger's places are saved with the stores. CPU only, deterministic
// (maps by name, data order).
#include <glm/vec2.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;
	class Inventory;
	struct TribeMember;
	struct Recipe;
	struct Job;
	struct UtilityOption;
	struct BuildingDef;
	struct ProductionWant;

	// T10 K12b-2: it talks to the tribe through the context (GB/Game/TribeContext.h: the clan's core, ctx.Do and ctx.ColonyDo); each Tribe& form
	// is for the hosts that hold a tribe, on tribe.Context().
	class Workshops
	{
	public:
		// TALLERES §3.6 (economy.workshops): the defaults until the data pass (TL10) gives them a reader in the economy rules.
		struct Rules
		{
			float SupplyBelow = 0.5f;    // share of the input under which others are asked to carry to it while it works
			float ShiftSeconds = 500.0f; // only to show batches a day (TL9) and for the AI (TL8)
			float Slice = 15.0f;         // seconds of one stretch of work: the batch's progress is kept after each
		};
		Rules Config;

		enum class Mode { Auto, Keep, Count, Forever, Pause };
		struct Order
		{
			std::string Recipe;
			Mode Kind = Mode::Auto;
			int N = 0;                          // keep: the goal it set (the clan's goal, when there is one, rules); count: the units still to make
			bool operator==(const Order&) const = default;
		};
		struct Shop
		{
			std::vector<std::string> Workers;   // assigned, in the order they were
			std::string Recipe;                 // the batch under way ("" = none)
			float Done = 0.0f;                  // seconds of work it has had
			bool Others = false;                // TL3: others may help with its recipes while it has workers (TA-3)
			std::vector<Order> Orders;          // TL4: the list, first first
			bool operator==(const Shop&) const = default;
		};
		// an order and why the worker would skip it now ("" = it would make it)
		struct OrderState
		{
			Order What;
			std::string Why;
		};
		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};
		static constexpr int kRank = 1;   // TL3: the rank of a worker's own workshop in WorkPriorities (the first category starts at 16)
		struct Site
		{
			std::string Name;
			const BuildingDef* Def = nullptr;
			glm::vec2 Pos{ 0.0f };
		};

		// ---- TL1: the time of a batch
		// seconds / (speed x (1 + skillSpeed x skillEffect)); recipeSeconds 0 and speed 0 (no workshop): plainSeconds as it is
		static float BatchTime(float recipeSeconds, float plainSeconds, float speed, float skillSpeed, float skillEffect);
		// for a member: its crafting aptitude; `shop` the active workshop it works at (nullptr: none)
		static float BatchSeconds(const TribeContext& ctx, const TribeMember& m, const Recipe& r, const BuildingDef* shop = nullptr);
		static float BatchSeconds(const Tribe& tribe, const TribeMember& m, const Recipe& r, const BuildingDef* shop = nullptr);
		// the wait of a member's own tool ("craft"): "wait 1" as always when the recipe has no seconds
		static std::string CraftWait(const TribeContext& ctx, const TribeMember& m, const std::string& recipe);
		static std::string CraftWait(const Tribe& tribe, const TribeMember& m, const std::string& recipe);

		// ---- identity
		static std::string In(const std::string& building) { return building + "#in"; }
		static std::string Out(const std::string& building) { return building + "#out"; }
		// a key of the ledger that is a workshop's place: its building and whether it is the output
		static bool IsPlace(const std::string& key, std::string* building = nullptr, bool* output = nullptr);
		// a finished building of the clan with a workshop
		static bool Find(const TribeContext& ctx, const std::string& building, Site& out);
		static bool Find(const Tribe& tribe, const std::string& building, Site& out);
		// the recipes made there: those of its station and its workshop.recipes, that the clan knows (by id)
		static std::vector<const Recipe*> RecipesOf(const TribeContext& ctx, const BuildingDef& def);
		static std::vector<const Recipe*> RecipesOf(const Tribe& tribe, const BuildingDef& def);
		bool Active(const TribeContext& ctx, const std::string& building) const;
		bool Active(const Tribe& tribe, const std::string& building) const;
		bool AnyActive(const TribeContext& ctx) const;
		bool AnyActive(const Tribe& tribe) const;
		const Shop* Of(const std::string& building) const;

		// TL3: the player's orders come here (Command). Reply in English.
		bool Assign(TribeContext& ctx, const std::string& building, const std::string& member, std::string* why = nullptr);
		bool Assign(Tribe& tribe, const std::string& building, const std::string& member, std::string* why = nullptr);
		bool Unassign(TribeContext& ctx, const std::string& building, const std::string& member);
		bool Unassign(Tribe& tribe, const std::string& building, const std::string& member);
		// the standing workshop a person is assigned to ("" = none): its post (the person's sheet, `game home`)
		std::string WorkplaceOf(const TribeContext& ctx, const std::string& member) const;
		std::string WorkplaceOf(const Tribe& tribe, const std::string& member) const;
		// a job or an option that is the make of a member's own workshop: first, ahead of its table (WorkPriorities)
		bool Mine(const TribeContext& ctx, const TribeMember& m, const std::string& kind, const std::string& target) const;
		bool Mine(const Tribe& tribe, const TribeMember& m, const std::string& kind, const std::string& target) const;
		// "workshops N/M staffed" (with a worker / finished workshops of the clan); "" with no workshop state (`game status`)
		std::string Line(const TribeContext& ctx) const;
		std::string Line(const Tribe& tribe) const;

		// ---- TL4: the orders (index from 1)
		Reply AddOrder(TribeContext& ctx, const std::string& building, const std::string& recipe, const std::string& mode, int n);
		Reply AddOrder(Tribe& tribe, const std::string& building, const std::string& recipe, const std::string& mode, int n);
		Reply MoveOrder(const std::string& building, int index, bool up);
		Reply RemoveOrder(TribeContext& ctx, const std::string& building, int index);
		Reply RemoveOrder(Tribe& tribe, const std::string& building, int index);
		Reply SetMode(TribeContext& ctx, const std::string& building, int index, const std::string& mode, int n);
		Reply SetMode(Tribe& tribe, const std::string& building, int index, const std::string& mode, int n);
		// each order of the list and why the worker would skip it now (for the sheet)
		std::vector<OrderState> Orders(const TribeContext& ctx, const std::string& building) const;
		std::vector<OrderState> Orders(const Tribe& tribe, const std::string& building) const;
		// TL9 (the sheet, read only): the recipe its worker would work now ("" none) and, when none, why (English, as `game workshop` says it after
		// "idle: "): "no orders: add a recipe" (T389: nothing is asked of it) or "skips <recipe> (<why>), ..."; each why is "lacks <item id>"
		// (T389: the first input it lacks), "no room for <item>", "paused", "done", "has N of M", "the clan wants none now" or "not made here now"
		std::string Next(const TribeContext& ctx, const std::string& building, std::string* why = nullptr) const;
		std::string Next(const Tribe& tribe, const std::string& building, std::string* why = nullptr) const;
		static const char* ModeName(Mode mode);
		// `game workshop <building> [assign <p> | unassign <p> | others on|off | order add <recipe> <mode> [n] | order move <i> up|down |
		// order remove <i> | order mode <i> <mode> [n]]`: the words after "workshop" ("_" for the spaces of the building's and the people's names)
		Reply Command(TribeContext& ctx, const std::vector<std::string>& words);
		Reply Command(Tribe& tribe, const std::vector<std::string>& words);

		// ---- the reserve
		int Reserved(const TribeContext& ctx, const std::string& item) const;
		int Reserved(const Tribe& tribe, const std::string& item) const;
		// the store less what the inputs reserve: the store itself when nothing is reserved, else a copy in `scratch`
		const Inventory& Free(const TribeContext& ctx, Inventory& scratch) const;
		const Inventory& Free(const Tribe& tribe, Inventory& scratch) const;
		void Unreserve(const TribeContext& ctx, std::map<std::string, int>& stock) const;
		void Unreserve(const Tribe& tribe, std::map<std::string, int>& stock) const;

		// ---- the tribe's hooks (TribeEconomy.cpp)
		bool Owns(const TribeContext& ctx, const std::string& recipe) const;   // an active workshop makes it: no loose "make" of it
		bool Owns(const Tribe& tribe, const std::string& recipe) const;
		void Post(TribeContext& ctx);                                    // its make, supply and haul jobs (and lets go of the inactive)
		void Post(Tribe& tribe);
		float JobScore(const TribeContext& ctx, const TribeMember& m, const Job& job) const;   // < 0: not a workshop's job
		float JobScore(const Tribe& tribe, const TribeMember& m, const Job& job) const;
		void Where(const TribeContext& ctx, const std::string& target, glm::vec2& where) const;
		void Where(const Tribe& tribe, const std::string& target, glm::vec2& where) const;
		int Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o);   // -1 not a workshop's, 0 could not start, 1 started
		int Execute(Tribe& tribe, TribeMember& m, const UtilityOption& o);
		bool Finish(TribeContext& ctx, TribeMember& m, const std::string& job);   // true: it was a workshop's job
		bool Finish(Tribe& tribe, TribeMember& m, const std::string& job);
		void Wants(const TribeContext& ctx, std::vector<ProductionWant>& out) const;   // TL4: count and forever ask the plan for their product
		void Wants(const Tribe& tribe, std::vector<ProductionWant>& out) const;

		// ---- for people and checks
		// "Quern 1: active; workers Ana; in grain 12/18; out flour 4/12; batch flour 25% (15/60 s)" (English; `game workshop`)
		std::string Status(const TribeContext& ctx, const std::string& building) const;
		std::string Status(const Tribe& tribe, const std::string& building) const;
		std::string Report(const TribeContext& ctx) const;   // every workshop of the clan, one line each
		std::string Report(const Tribe& tribe) const;
		static std::vector<std::string> Violations(const TribeContext& ctx);   // SimQA: each place of a standing workshop, within its room
		static std::vector<std::string> Violations(const Tribe& tribe);

		bool Empty() const { return m_Shops.empty(); }
		void Clear() { m_Shops.clear(); m_Slices.clear(); }
		std::string ToJson() const;
		bool FromJson(const std::string& json);   // false (and nothing changed) on a mistake

	private:
		// the recipe the workshop works now: the batch under way (unless paused), else the first order it can start, else the first plan step of
		// the rest of its recipes ("" none); `states` (when given): each listed order and why it was skipped
		std::string Pick(const TribeContext& ctx, const Site& site, std::string* why = nullptr, std::vector<OrderState>* states = nullptr) const;
		std::string Asked(const TribeContext& ctx, const Order& o, const Recipe& r) const;   // "" it is asked for; else why not
		bool Planned(const TribeContext& ctx, const std::string& recipe) const;              // a step of the clan's plan
		static bool Kept(const Shop& shop) { return !shop.Workers.empty() || !shop.Orders.empty() || shop.Others; }
		void DropKeep(TribeContext& ctx, const std::string& building, const Order& gone) const;   // the stock goal of a keep that ends (unless another keeps it)
		const Order* Listed(const std::string& building, const std::string& recipe) const;
		bool Room(const TribeContext& ctx, const Site& site, const Recipe& r) const;      // its output and the clan's cap take a batch
		// its input, with what is free, holds a batch: "" it does; else the id of the first input it lacks (T389)
		std::string Lacks(const TribeContext& ctx, const Site& site, const Recipe& r) const;
		// fills the input for as many batches as it holds (ledger moves); the first store building it takes from in `from` ("" the fire)
		int Fill(TribeContext& ctx, const Site& site, const Recipe& r, const glm::vec2& at, glm::vec2* from) const;
		std::map<std::string, Shop> m_Shops;      // building -> its workshop state (only those with workers or a batch)
		std::map<std::string, float> m_Slices;    // member -> seconds of the stretch it went to work (not saved: a load loses one stretch)
	};
}
