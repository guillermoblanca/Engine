#pragma once
// T424 (MODO_COLONIA §4.3 and "Trabajo recurrente"; the director's game of 2026-12-16: "no puedo asignar tareas recurrentes"): the post the
// player gives a person of its clan in the colony: "woodcutter", "forager", "builder"... (the posts are data: work.categories.posts,
// WorkCategories.h). While it holds one, the work its jobs cover ranks kRank for that person in its table of priorities (WorkPriorities.h),
// ahead of every category (the first starts at 16), only behind the needs a person cannot put off (its own critical hunger or thirst), a direct
// order (ColonyOrders: it does not go through the decision) and a mark of priority 1 of the player (ColonyObey::Cut takes it off the post for it,
// and its job then ranks 1). The clan's own shortage of food does not take it off its post (the player chose it). While its post has work the
// leisure that is nothing in particular (talking, socialising, a rite, wandering) is worth WorkPriorities::kBelow as much; eating, drinking,
// sleeping, warming up, carrying to the store and fetching a tool are untouched. When its post has no work now, it does what its table (or, with
// none, the clan's AI) says, as before.
//
// The work of a post. What the board and the brain offer it (a gather job of its items, a build, a hunt...) ranks first, as above; and a post of
// things a node gives (wood, stone, fiber, clay, wild food) has work of its own too (Options): the nearest node of them the clan knows within
// the work reach, while the store has room for them (StoreCap). So the woodcutter fells whenever there is a tree at hand and the store can take
// the wood, and does what its table says when there is none or the store is full of it.
//
// Whose. Only the player's clan in the colony mode: the table of priorities owns it (WorkPriorities::Posts) and asks it only while it is on
// (WorkPriorities::Active, the host's switch). The clans of the AI and GBSim never set one, so nothing changes for them.
// Saved under the tribe's "posts" section, only when someone holds a post. CPU only, deterministic (people by name).
#include "GB/AI/Utility.h"
#include <map>
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;
	struct TribeMember;
	struct WorkPostDef;

	class WorkPosts
	{
	public:
		static constexpr int kRank = 2;   // the rank of the work of a person's post (WorkPriorities: after a workshop's, 1; before any category, 16+)
		struct Reply
		{
			bool Ok = false;
			std::string Text;   // English (the commands' answers and the tests read it)
		};

		// Gives a person a post ("none": takes it away). Refused: nobody of that name living, a player's character, a post the data has not.
		Reply Set(const TribeContext& ctx, const std::string& member, const std::string& post);
		// The post a person holds ("" = none).
		std::string Of(const std::string& member) const;
		const WorkPostDef* DefOf(const TribeContext& ctx, const std::string& member) const;
		// Whether its post covers a job id of the table (WorkPriorities::JobOf; "" never).
		bool Covers(const TribeContext& ctx, const std::string& member, const std::string& job) const;
		// Decide (one line in Tribe::DecideJobs): the gather a post of things a node gives offers its holder (nothing when there is no such node at
		// hand, the store is full of them or the bag can take no more of them: then the post has no work now).
		static void Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options);
		// T431: why its post of things a node gives has no work now ("the store is full of wood", "nobody knows where there is clay", "carries a
		// full load to the store"); "" when it has (or the post is not of such things). `items` (when given) gets the items its post covers.
		static std::string NoWork(const TribeContext& ctx, const TribeMember& m, std::vector<std::string>* items = nullptr);
		// T431: what a person with a post gathered today, by item (the bar of its post: PostDuty); the counts start again at midnight. One line
		// in Tribe::Finish ("gather"), only while someone holds a post.
		void Gathered(const TribeContext& ctx, const TribeMember& m, const std::string& item, int n);
		int Today(const TribeContext& ctx, const std::string& member, const std::string& item) const;
		// "Eli woodcutter, Ana forager" ("nobody has a post" with none): `game posts`.
		std::string List(const TribeContext& ctx) const;
		// "woodcutter (wood), forager (forage), ...": the posts of the data, for the commands' usage.
		static std::string Known(const TribeContext& ctx);

		const std::map<std::string, std::string>& All() const { return m_Posts; }
		bool Empty() const { return m_Posts.empty(); }
		void Clear() { m_Posts.clear(); m_Today.clear(); m_Day = -1; }
		void Drop(const std::string& member) { m_Posts.erase(member); }

		// Saving (the tribe's "posts" section, only written when someone holds one; T431: with "today", what each gathered today, version 1 still:
		// a save without it has none).
		std::string ToJson() const;
		bool FromJson(const std::string& json);   // false (and nothing changed) on a mistake

	private:
		std::map<std::string, std::string> m_Posts;   // member -> post id
		std::map<std::string, std::map<std::string, int>> m_Today;   // T431: member -> item -> units gathered on day m_Day
		long long m_Day = -1;
	};
}
