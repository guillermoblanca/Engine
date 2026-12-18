#pragma once
// T324 (documentation/01_diseno/ARBOL_TECNICO.md §11.2.4 and §11.7.6): the player's research queue. An ordered list of technologies the
// player wants the clan to study (`game research add|remove|clear|top <tech>`). The clan's next steps (Tribe::UpdateGoals, which the
// experiments and the gathers of their materials read: ClanKnowledge::NextExperiment, Tribe::GoalInputs) start with the entries of the
// queue it can research now, in the queue's order: not known by the clan, every technology it requires known by the clan, found by trying
// (discovery.experiment > 0) and the world letting it (ClanKnowledge::Physical). So whoever works on "knowledge" (WorkPriorities, T306) tries
// the first of them it can; one the clan cannot research yet waits in its place, and a learnt one leaves the queue at the next plan.
// Discovery by luck (any experiment, watching, lessons) goes on as before in the clans of the AI. T373: in the player's clan of the colony mode
// (SetPlayer) nothing is found alone: only the queue's entries are learnt (Allows), and using their materials speeds them. With an empty queue
// and no player nothing here runs and nothing is saved ("research"), so the clans of the AI and GBSim are the same as before.
//
// The tribe owns one (Tribe::Research()) and calls it from one line in Tribe::UpdateGoals (Settlement.cpp). CPU only, deterministic.
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;

	class ResearchQueue
	{
	public:
		static constexpr size_t kMost = 32;   // the longest queue
		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};

		// Refused: a technology the tree has not, one the clan knows, one already queued (Add), a full queue. Each change sets the clan's next
		// steps again at once (Tribe::UpdateGoals).
		Reply Add(TribeContext& ctx, const std::string& tech);
		Reply Add(Tribe& tribe, const std::string& tech);
		Reply Remove(TribeContext& ctx, const std::string& tech);
		Reply Remove(Tribe& tribe, const std::string& tech);
		Reply Clear(TribeContext& ctx);
		Reply Clear(Tribe& tribe);
		// To the head of the queue (added there when it was not in it).
		Reply Top(TribeContext& ctx, const std::string& tech);
		Reply Top(Tribe& tribe, const std::string& tech);
		// T339 (K-c): to place `place` of the queue (1-based, clamped to the queue), for the drag of the Knowledge tab (`game research move <tech> <n>`).
		Reply Move(TribeContext& ctx, const std::string& tech, int place);
		Reply Move(Tribe& tribe, const std::string& tech, int place);
		const std::vector<std::string>& All() const { return m_Queue; }

		// The clan can research it now (see above).
		static bool Researchable(const TribeContext& ctx, const std::string& tech);
		static bool Researchable(const Tribe& tribe, const std::string& tech);
		// The first entry it can research now ("" = none: the clan chooses as before).
		std::string Current(const TribeContext& ctx) const;
		std::string Current(const Tribe& tribe) const;
		// What the clan can research now and is not queued, in id order (the UI's list to add from), and how many unknown technologies are not
		// shown because it cannot yet (ARBOL_TECNICO §11.2.5: never by name).
		static std::vector<std::string> Open(const TribeContext& ctx, const std::vector<std::string>& except = {});
		static std::vector<std::string> Open(const Tribe& tribe, const std::vector<std::string>& except = {});
		// T338 (D6): `shown` keeps only the technologies the views draw (TechStatus::ShownFilter: those with a tier); empty = all of them.
		static int Hidden(const TribeContext& ctx, const std::function<bool(const std::string&)>& shown = {});
		static int Hidden(const Tribe& tribe, const std::function<bool(const std::string&)>& shown = {});
		// "research queue: 1. pottery 34% researching; 2. weaving waits for spinning | can research: ...; ? 12 more" (`game research`).
		std::string List(const TribeContext& ctx, const std::function<bool(const std::string&)>& shown = {}) const;
		std::string List(const Tribe& tribe, const std::function<bool(const std::string&)>& shown = {}) const;
		// What an entry is doing: "researching", "next", "waits for <tech>", "cannot be found by trying", "the world does not let it", "needs tier <n>" (T323), "known".
		static std::string Status(const TribeContext& ctx, const std::string& tech, bool current);

		// ---- T373 (documentation/01_diseno/HOGARES_Y_SABER.md B5, P1): the player's clan learns only what it chose
		// The host (WorldDirector::Update) says whose queue rules its clan's learning: the player's clan in the colony mode. A change sets the clan's
		// next steps again (UpdateGoals). Not saved: the host says it again every update, as with WorkPriorities::SetActive.
		void SetPlayer(TribeContext& ctx, bool on);
		void SetPlayer(Tribe& tribe, bool on);
		bool Player() const { return m_Player; }
		// Whether the clan may come to know `tech` now (ClanKnowledge::Chosen, set by UseLearning::Bind): always off the player's clan; in it, an
		// entry of the queue whose every requirement the clan knows (the next ones of the queue, as Researchable but also by a lesson, a use or
		// an envoy). So no way of learning opens a technology alone, and using a material only speeds the queue's projects.
		bool Allows(const TribeContext& ctx, const std::string& tech) const;
		bool Allows(const Tribe& tribe, const std::string& tech) const;
		// "Research this" over a node of kind `kind` (the radial): the technology it leads to that the player may research or has queued: the
		// one that lets the clan gather it, then the ones its material leads to (Use.Materials, the strongest first), then those whose recipes
		// take it. "" = none (nothing shown: the unknown stays hidden).
		static std::string ForNode(const TribeContext& ctx, const std::string& kind);
		static std::string ForNode(const Tribe& tribe, const std::string& kind);

		// ---- the tribe's hook
		// Tribe::UpdateGoals: drops the entries the clan knows (and ids the tree has not) and puts the researchable ones first, in order.
		void Lead(TribeContext& ctx, std::vector<std::string>& goals);

		// ---- T432 (documentation/01_diseno/PROPUESTA_INVESTIGACION_2026-12-17.md R1 and R6)
		// R1, the tribe's hook on its "experiment" option (Tribe.cpp): in the player's clan (Player) a try of a queued technology is worth kWant,
		// the first entry of the queue a member can try now (the option offers only that one: ClanKnowledge::NextExperiment, the queue first; the
		// proposal's 0.6 for the second never comes up). Measured on master (T432): the queue's entries were already goals of the clan (0.9, not
		// the 0.2 of curiosity), and what put them off was the basics the clan lacked (UseLearning::Room: no fire, no beds, little food: Use.Damp x
		// curiosity, 0.15 at the nomad start; PROPUESTA_INVESTIGACION §1, 0 tries in 8 hours). So, with the clan's food in the store (UseLearning::
		// Fed), the missing fire and beds put it off only down to kRoomFloor. A critical need, a direct order and the work table still go first
		// (WorkPriorities); `trade`: the technology gives the tool of its trade (its want, higher, stays). True (and `want`, `room` changed) when it
		// applies; the clans of the AI never.
		static constexpr float kWant = 0.9f;
		static constexpr float kRoomFloor = 0.75f;
		bool Want(const TribeContext& ctx, const std::string& tech, bool trade, float& want, float& room) const;
		// R6: how long (seconds of the tribe's clock) the player's clan has had something in the queue it can research now and nobody tried any:
		// since the later of the last try of a living member (AgentKnowledge::NextTry, at or a little after its try) and the time the queue got its
		// first entry (Since, saved). 0 off the player's clan or with nothing it can research now. WorldAlerts raises "research" past a day.
		double Quiet(const TribeContext& ctx) const;
		double Since() const { return m_Since; }

		// ---- T412 (HOGARES_Y_SABER T412): the research posts, who the player assigned to which seat of a research station. Only the state
		// lives here (saved with the queue); what it means (the seat, the rank of the work, the commands) is ResearchSeats'.
		struct Post
		{
			std::string Building;   // the building's name ("Lore stone 1")
			int Seat = 0;           // which of its seats (0-based)
			bool operator==(const Post&) const = default;
		};
		const std::map<std::string, Post>& Posts() const { return m_Posts; }   // member -> its seat
		const Post* PostOf(const std::string& member) const
		{
			const auto it = m_Posts.find(member);
			return it == m_Posts.end() ? nullptr : &it->second;
		}
		void SetPost(const std::string& member, const Post& post) { m_Posts[member] = post; }
		bool DropPost(const std::string& member) { return m_Posts.erase(member) != 0; }

		bool Empty() const { return m_Queue.empty() && m_Posts.empty(); }
		void Reset() { m_Queue.clear(); m_Posts.clear(); m_Since = 0.0; }

		// Saving (the tribe's "research" section, only written with a queue or a post; T412: "posts" only when there is one; T432: "since" with a
		// queue, version 1 still: a save without it counts from the start of the clock).
		std::string ToJson() const;
		bool FromJson(const std::string& json);   // false (and nothing changed) on a mistake

	private:
		static std::string Name(const TribeContext& ctx, const std::string& tech);
		std::vector<std::string> m_Queue;   // technology ids, the first first
		bool m_Player = false;              // T373: the player's clan in the colony mode (SetPlayer)
		std::map<std::string, Post> m_Posts;   // T412: member -> its research seat
		double m_Since = 0.0;                  // T432: when the queue got its first entry (the tribe's clock; Quiet)
	};
}
