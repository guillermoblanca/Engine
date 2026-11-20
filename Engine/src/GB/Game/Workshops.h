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
// is ACTIVE while it has a living worker assigned (TL3 gives the player the order; TL8 the AI; until then only C++ assigns: Assign). An
// inactive workshop changes nothing: anyone makes its recipes at its station as before.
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
// The tribe owns one (Tribe::Shops()) and calls it from one line in each place (TribeEconomy.cpp). With no active workshop nothing runs and
// nothing is saved ("workshops"); the ledger's places are saved with the stores. CPU only, deterministic (maps by name, data order).
#include <glm/vec2.hpp>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	class Inventory;
	struct TribeMember;
	struct Recipe;
	struct Job;
	struct UtilityOption;
	struct BuildingDef;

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

		struct Shop
		{
			std::vector<std::string> Workers;   // assigned, in the order they were
			std::string Recipe;                 // the batch under way ("" = none)
			float Done = 0.0f;                  // seconds of work it has had
			bool operator==(const Shop&) const = default;
		};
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
		static float BatchSeconds(const Tribe& tribe, const TribeMember& m, const Recipe& r, const BuildingDef* shop = nullptr);
		// the wait of a member's own tool ("craft"): "wait 1" as always when the recipe has no seconds
		static std::string CraftWait(const Tribe& tribe, const TribeMember& m, const std::string& recipe);

		// ---- identity
		static std::string In(const std::string& building) { return building + "#in"; }
		static std::string Out(const std::string& building) { return building + "#out"; }
		// a key of the ledger that is a workshop's place: its building and whether it is the output
		static bool IsPlace(const std::string& key, std::string* building = nullptr, bool* output = nullptr);
		// a finished building of the clan with a workshop
		static bool Find(const Tribe& tribe, const std::string& building, Site& out);
		// the recipes made there: those of its station and its workshop.recipes, that the clan knows (by id)
		static std::vector<const Recipe*> RecipesOf(const Tribe& tribe, const BuildingDef& def);
		bool Active(const Tribe& tribe, const std::string& building) const;
		bool AnyActive(const Tribe& tribe) const;
		const Shop* Of(const std::string& building) const;

		// TL3 turns these into the player's orders (game workshop ... assign); for now C++ only. Reply in English.
		bool Assign(Tribe& tribe, const std::string& building, const std::string& member, std::string* why = nullptr);
		bool Unassign(Tribe& tribe, const std::string& building, const std::string& member);

		// ---- the reserve
		int Reserved(const Tribe& tribe, const std::string& item) const;
		// the store less what the inputs reserve: the store itself when nothing is reserved, else a copy in `scratch`
		const Inventory& Free(const Tribe& tribe, Inventory& scratch) const;
		void Unreserve(const Tribe& tribe, std::map<std::string, int>& stock) const;

		// ---- the tribe's hooks (TribeEconomy.cpp)
		bool Owns(const Tribe& tribe, const std::string& recipe) const;   // an active workshop makes it: no loose "make" of it
		void Post(Tribe& tribe);                                         // its make, supply and haul jobs (and lets go of the inactive)
		float JobScore(const Tribe& tribe, const TribeMember& m, const Job& job) const;   // < 0: not a workshop's job
		void Where(const Tribe& tribe, const std::string& target, glm::vec2& where) const;
		int Execute(Tribe& tribe, TribeMember& m, const UtilityOption& o);   // -1 not a workshop's, 0 could not start, 1 started
		bool Finish(Tribe& tribe, TribeMember& m, const std::string& job);   // true: it was a workshop's job

		// ---- for people and checks
		// "Quern 1: active; workers Ana; in grain 12/18; out flour 4/12; batch flour 25% (15/60 s)" (English; `game workshop`)
		std::string Status(const Tribe& tribe, const std::string& building) const;
		std::string Report(const Tribe& tribe) const;   // every workshop of the clan, one line each
		static std::vector<std::string> Violations(const Tribe& tribe);   // SimQA: each place of a standing workshop, within its room

		bool Empty() const { return m_Shops.empty(); }
		void Clear() { m_Shops.clear(); m_Slices.clear(); }
		std::string ToJson() const;
		bool FromJson(const std::string& json);   // false (and nothing changed) on a mistake

	private:
		// the recipe the workshop works now: the batch under way, else the first plan step of its recipes it can start ("" none)
		std::string Pick(const Tribe& tribe, const Site& site, std::string* why = nullptr) const;
		bool Room(const Tribe& tribe, const Site& site, const Recipe& r) const;      // its output and the clan's cap take a batch
		bool Inputs(const Tribe& tribe, const Site& site, const Recipe& r) const;    // its input, with what is free, holds a batch
		// fills the input for as many batches as it holds (ledger moves); the first store building it takes from in `from` ("" the fire)
		int Fill(Tribe& tribe, const Site& site, const Recipe& r, const glm::vec2& at, glm::vec2* from) const;
		std::map<std::string, Shop> m_Shops;      // building -> its workshop state (only those with workers or a batch)
		std::map<std::string, float> m_Slices;    // member -> seconds of the stretch it went to work (not saved: a load loses one stretch)
	};
}
