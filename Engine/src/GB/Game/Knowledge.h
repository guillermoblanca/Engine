#pragma once
#include "GB/Gameplay/Items.h"
#include "GB/Gameplay/Techs.h"
#include <glm/glm.hpp>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GB
{
	// Knowledge per agent and per clan (H11, E4 + E5): who knows which technology (GB/Gameplay/Techs.h), how it is found and how it spreads.
	//
	// - Each AGENT knows some technologies (Known), is half-way through understanding others (Progress, 0..1: at 1 it knows it) and remembers how many
	//   times it tried each one (Tries). It joins knowing the technologies of the start (TechDef::Known), so with era-1 content it makes what it made
	//   before technologies existed.
	// - The CLAN knows what its members have told it at the camp (Share, like the clan's spatial memory) and loses a technology when nobody alive knows it.
	// - Discovery, all three deterministic (a hash of the seed, the names and the counters; no global random number generator):
	//   (T181: what a technology requires is no gate: each requirement known speeds every way below by KnowledgeRules::PrereqBonus, each one missing
	//   slows it by MissingPrereqFactor. The gate is physical: TechDef::Physical, checked by the tribe through SetPhysical.)
	//   EXPERIMENTING: an agent with the materials of a recipe of a technology it does not know (in the store or its bag) tries it; each try succeeds with the chance Discovery.Experiment, which grows with each failure (Rules.Growth), takes
	//     Discovery.Seconds and may spoil one unit of material (Discovery.Waste).
	//   OBSERVING: whoever is within Rules.ObserveRadius of someone who uses a technology (makes one of its recipes, works one of its nodes) gains
	//     Discovery.Observe of understanding.
	//   TEACHING: every Rules.LessonSeconds the camp holds a lesson: each idle learner there gains Discovery.Teach of the first technology (by id) that
	//     someone else at the camp knows and it can learn.
	// Without technologies (SetTechs(nullptr), the default) everything is known and nothing is gated: the code that does not care keeps working.

	// T380 (documentation/01_diseno/HOGARES_Y_SABER.md B8): where the understanding of a technology came from.
	enum class LearnFrom { Trying, Using, Watching, Lessons, Other };
	// What moved one technology on for one agent, by origin (the share of understanding each gave, 0..1): the tries made and what they gave, using
	// its material (UseLearning), watching someone use it, the camp's lessons, and the rest (an envoy, a talk). Read by `game research why`
	// (ResearchSeats::Why); it goes when the technology is learnt.
	struct ResearchLedger
	{
		int Tries = 0;
		float Trying = 0.0f, Using = 0.0f, Watching = 0.0f, Lessons = 0.0f, Other = 0.0f;
		bool operator==(const ResearchLedger&) const = default;
	};

	struct AgentKnowledge
	{
		std::set<std::string> Known;                  // technology ids
		std::map<std::string, float> Progress;        // understanding of what it is learning (watching, being taught), 0..1
		std::map<std::string, int> Tries;             // experiments made with each technology it has not found yet
		double NextTry = 0.0;                         // it does not experiment again before this time (the tribe's clock)
		std::vector<std::string> Other;               // names a save gave it that are not technologies ("place.camp"): kept as they came
		std::map<std::string, ResearchLedger> Ledger; // T380: what moved each technology it is learning on (saved with "knowledge-clan")
		bool operator==(const AgentKnowledge&) const = default;
	};

	// What the knowledge needs to know of an agent at a moment (the tribe fills it from its members).
	struct KnowledgeAgent
	{
		std::string Name;
		glm::vec2 Pos{ 0.0f };
		bool Alive = true;
		bool AtCamp = false;   // close enough to the camp to teach and to learn there
		bool Idle = false;     // free to attend a lesson (resting, warming up, chatting...)
		// H9 + H10 (GB/Game/Society.h): how fast it learns (a child learns faster) and how well it teaches (an elder better) in a lesson, and whom it
		// would rather learn from (its parents, then those it likes best): the first of them at the camp who can teach it is its teacher.
		float Learn = 1.0f, Teach = 1.0f;
		std::vector<std::string> Mentors;
	};

	// Something worth writing in the log: who ("" = the clan) and what.
	struct KnowledgeEvent
	{
		std::string Who;
		std::string Text;
		std::string Other;   // the teacher of a lesson ("" otherwise): the tribe makes them closer (H10)
		std::string Tech;    // T181: the technology learnt, when the event is that it was learnt ("" otherwise)
	};

	class ClanKnowledge
	{
	public:
		// The technologies (they must outlive this); nullptr = nothing is gated. Agents that joined before keep what they know and learn those of the start.
		void SetTechs(const TechTree* techs);
		const TechTree* Techs() const { return m_Techs; }
		bool Gated() const { return m_Techs != nullptr; }
		// T181: whether the world lets the clan learn a technology now (its TechDef::Physical: the material found, the station there). The tribe
		// sets it (UseLearning::Physical); unset, everything physical is there. It is the only gate: `requires` only speeds or slows (PrereqFactor).
		void SetPhysical(std::function<bool(const std::string& tech)> physical) { m_Physical = std::move(physical); }
		bool Physical(const std::string& tech) const { return !m_Physical || m_Physical(tech); }
		// T181 (2): an agent's intellect (0..1; the tribe sets it from the society's gene, UseLearning::Intellect). Unset: 1, every idea within reach.
		void SetIntellect(std::function<float(const std::string& name)> intellect) { m_Intellect = std::move(intellect); }
		float Intellect(const std::string& name) const { return m_Intellect ? m_Intellect(name) : 1.0f; }
		// It can learn it and has the intellect to work it out alone: intellect >= the technology's complexity (the gate of experimenting); T323:
		// and its tier is open to the clan (TierOpen).
		bool CanInvent(const std::string& name, const std::string& tech) const;
		// T373 (documentation/01_diseno/HOGARES_Y_SABER.md B5): whether the clan may come to know `tech` at all. The tribe sets it (UseLearning::Bind:
		// the player's clan in the colony mode learns only what its research queue holds, ResearchQueue::Allows); unset, or a technology the clan
		// knows already (teaching it among its people), always. CanLearn asks it, so every way of learning (trying, using, watching, a lesson, a
		// talk, an envoy) and the clan's goals (SetGoals) go through it.
		void SetChosen(std::function<bool(const std::string& tech)> chosen) { m_Chosen = std::move(chosen); }
		bool Chosen(const std::string& tech) const { return !m_Chosen || m_Clan.count(tech) != 0 || m_Chosen(tech); }

		// ---- T323 (ARBOL_TECNICO.md §11.4): the steps of the tree. The open step only grows (GB/Game/TechTiers.h works it out from the clan's
		// goals and calls RaiseTier). Without steps in the rules (or without technologies) it is kNoTierGate: nothing is held back.
		int OpenTier() const;
		int TierOf(const std::string& tech) const;            // the technology's step (0 not in the tree; one with no tier: kMaxTier while the tree has steps, else 0)
		// 2026-12-16: a technology the material leads to (an age's whose materials the clan holds and whose requirements it knows: MaterialAges::Led)
		// is open one step beyond the open one: copper in the store of a clan that fires pots is how a smith's village starts, before the village
		// is large enough for the step. Set by the tribe with its goals (not saved: worked out again then).
		bool TierOpen(const std::string& tech) const { const int t = TierOf(tech); return t <= OpenTier() || (t <= OpenTier() + 1 && m_Led.count(tech) != 0); }
		void SetLed(std::set<std::string> led) { m_Led = std::move(led); }
		const std::set<std::string>& Led() const { return m_Led; }
		// Opens the steps up to `tier` (never closes one): true when it went up.
		bool RaiseTier(int tier);
		// Forgets every agent and what the clan knows (the clan starts again with the technologies of the start).
		void Clear();

		// An agent joins knowing the technologies of the start (nothing happens if it is there already); Leave forgets it.
		void Join(const std::string& name);
		void Leave(const std::string& name);
		// H13: an agent from another clan joins with what it knew there (and the technologies of the start). It replaces what this clan had of the name.
		void Admit(const std::string& name, const AgentKnowledge& knows);
		// H13: someone of another clan shows `learner` a technology (a meeting of envoys): it gains `amount` of understanding when it can learn it.
		// T380: `from` says what it counts as in the agent's ledger (UseLearning: Using; an envoy, a talk: Other).
		std::vector<KnowledgeEvent> Instruct(const std::string& learner, const std::string& tech, float amount, const std::string& how, LearnFrom from = LearnFrom::Other);
		const AgentKnowledge* Of(const std::string& name) const;
		const std::map<std::string, AgentKnowledge>& Agents() const { return m_Agents; }
		// What the clan knows: what its members told it at the camp, and the technologies of the start.
		const std::set<std::string>& Clan() const { return m_Clan; }

		// ---- queries (all true without technologies)
		bool Knows(const std::string& name, const std::string& tech) const;
		// It does not know it yet and the world lets the clan learn it (Physical). What it requires is not a gate any more (T181): see Pace.
		bool CanLearn(const std::string& name, const std::string& tech) const;
		// T181: how fast `name` learns `tech` by what it knows of what it requires (PrereqFactor of the tree; 1 without technologies).
		float Pace(const std::string& name, const std::string& tech) const;
		bool CanMake(const std::string& name, const std::string& recipe) const;
		bool CanGather(const std::string& name, const std::string& node) const;
		// The recipes of `book` the agent knows how to make, for RecipeBook::WhyNot / Craft (an unknown agent knows the common ones only).
		std::set<std::string> KnownRecipes(const std::string& name, const RecipeBook& book) const;

		// ---- the editor and tests: "" or what is wrong. GrantClan teaches it to every agent and to the clan.
		std::string Grant(const std::string& name, const std::string& tech);
		std::string GrantClan(const std::string& tech);

		// ---- discovery
		// The technology the agent would experiment with now ("" = none): the first by id that it can learn, can be found by trying, it is not waiting
		// to try again and one of whose recipes has its inputs in `store` and `bag` together. `recipe` gets that recipe.
		std::string NextExperiment(const std::string& name, double now, const Inventory& store, const Inventory& bag, const RecipeBook& book, std::string* recipe = nullptr) const;
		// The clan's next steps (F5 in documentation/04_produccion/qa/QA_SIMULACION.md: the experiments went to whatever came first by id, trapping, and basketry, which opens the
		// cabin, came on day 4 or never): NextExperiment tries these first, in this order. The tribe sets them (Tribe::UpdateGoals).
		// T373: a goal the clan may not learn (Chosen) is dropped: nobody tries it and nobody gathers for it.
		void SetGoals(std::vector<std::string> goals);
		const std::vector<std::string>& Goals() const { return m_Goals; }
		// One try with that technology at `now` (the agent has spent its Seconds already): it finds it or not, and may spoil a unit of material (from the
		// store first). Nothing happens when there is nothing to try.
		// T181: `curiosity` scales what a failed try adds to the understanding (UseLearning::Pace); what it requires scales the chance and that too.
		// T181 (2): only what it CanInvent is chosen or tried (intellect >= complexity); what it learns from others (watching, lessons, talk, use,
		// another clan) goes at GraspFactor of its intellect.
		std::vector<KnowledgeEvent> Experiment(const std::string& name, double now, Inventory& store, Inventory& bag, const RecipeBook& book, float curiosity = 1.0f);
		// T380: the wait until `name`'s next try (NextTry - now) times `factor` (a try at the camp with no research seat: the whole cycle slows alike)
		void SlowNextTry(const std::string& name, double now, double factor)
		{
			const auto it = m_Agents.find(name);
			if (it != m_Agents.end() && factor > 1.0 && it->second.NextTry > now) it->second.NextTry = now + (it->second.NextTry - now) * factor;
		}
		// `doer` made `recipe` / worked `node` at `where`: those around who do not know the technology it used understand a bit more of it.
		std::vector<KnowledgeEvent> WitnessRecipe(const std::string& doer, const std::string& recipe, const glm::vec2& where, const std::vector<KnowledgeAgent>& agents);
		std::vector<KnowledgeEvent> WitnessNode(const std::string& doer, const std::string& node, const glm::vec2& where, const std::vector<KnowledgeAgent>& agents);
		std::vector<KnowledgeEvent> Witness(const std::string& doer, const std::string& tech, const glm::vec2& where, const std::vector<KnowledgeAgent>& agents);
		// The agent, at the camp, tells the clan what it knows.
		std::vector<KnowledgeEvent> Share(const std::string& name);
		// The clock of the lessons: true when one is due (the caller then builds the view of the agents and calls Lesson).
		bool Tick(float dt);
		// A lesson at the camp, and the clan forgetting what no living agent knows any more.
		std::vector<KnowledgeEvent> Lesson(const std::vector<KnowledgeAgent>& agents);

		// ---- for people
		std::string Status(const std::string& name) const;   // "knows ...; learning ... 34%; tried ... x2"
		std::string ClanStatus() const;
		// U6: the technologies the clan is working out and does not know yet: the furthest any member has got (0..1) and who is on it (tried it or
		// understands some of it), the furthest first.
		struct ResearchLine { std::string Tech; float Progress = 0.0f; std::vector<std::string> Who; };
		std::vector<ResearchLine> Research() const;
		std::string Name(const std::string& tech) const;      // the technology's name, or its id

		// ---- saving (docs/GUARDADO.md): what each agent knows as names ("tech.<id>", plus the Other names) for Save::ActorState::Knowledge, and the
		// rest (the clan, what is half learnt, the tries, the clocks) as the "knowledge-clan" section.
		std::vector<std::string> Names(const std::string& name) const;
		// An empty list (a save from before knowledge) leaves the agent as it is (the technologies of the start).
		void SetNames(const std::string& name, const std::vector<std::string>& names);
		std::string ToJson() const;
		// Reads it back over the agents there are (agents it names that are not there are skipped). False (nothing changes) when it is not readable.
		bool FromJson(const std::string& json);

	private:
		double Roll(const std::string& name, const std::string& tech, int salt, int n) const;   // deterministic 0..1
		void Learn(const std::string& name, AgentKnowledge& k, const std::string& tech);
		void Understand(const std::string& name, AgentKnowledge& k, const std::string& tech, float amount, const std::string& how, LearnFrom from, std::vector<KnowledgeEvent>& out);

		const TechTree* m_Techs = nullptr;
		std::function<bool(const std::string&)> m_Physical;   // T181 (not saved: the tribe sets it again)
		std::function<float(const std::string&)> m_Intellect;   // T181 (2) (not saved: the gene is the society's)
		std::function<bool(const std::string&)> m_Chosen;   // T373 (not saved: the tribe sets it again; the host says whose clan is the player's)
		std::map<std::string, AgentKnowledge> m_Agents;
		std::set<std::string> m_Clan;
		std::vector<std::string> m_ClanOther;   // names of a save that are not technologies, kept
		std::vector<std::string> m_Goals;       // SetGoals (saved: the experiments read them before the next plan sets them again)
		int m_Tier = 0;                          // T323: the highest step opened (saved as "tier" when above 0)
		std::set<std::string> m_Led;             // 2026-12-16: TierOpen one step further (MaterialAges::Led)
		float m_LessonTimer = 0.0f;
	};
}
