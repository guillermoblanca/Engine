#pragma once
#include "GB/Game/Logistics.h"
#include "GB/Game/TribeTypes.h"
#include <cstddef>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// T10 K4 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3.3): the contract between Tribe and its components.
//
// A component of the tribe (NeedPacks is the first) keeps no reference to it. Each of its functions gets a TribeContext: references to the
// shared core of the clan (its rules, its links to the world, the clock, the members, the store, the claims, the clan's memory, the job board,
// the knowledge, the society and the journal) and ITribeServices, the tribe's methods a component may call (Do.Where(m), Do.Order(m, ...)).
//
// The rules:
//   - The context is built by the tribe and passed in each call; nobody keeps it (not in a member, not in a lambda, not in a static).
//   - Members go by name or by index within a call; never a TribeMember* kept from one call to the next (Members is a std::vector: a birth or
//     an admission may move it).
//   - A const TribeContext& is for the functions that only read: its references are not made const by it, so they promise it.
//   - What a component needs and is not here is added when the cut that needs it comes (a reference here, or one service there), not before.
namespace GB
{
	class ClanJournal;      // (GB/Game/ClanJournal.h; the rest of the core comes with TribeTypes.h)
	class GameplayWorld;

	// The tribe's methods a component calls. The tribe implements it with one-line calls on its own methods, which stay non-virtual: the
	// virtual call is only paid going through the context. Each one does what the tribe's method of the same name does (Tribe.h).
	class ITribeServices
	{
	public:
		virtual glm::vec2 Where(const TribeMember& m) const = 0;            // where it is now (the body, or the abstract agent)
		virtual size_t IndexOf(const TribeMember& m) const = 0;             // its index in Members
		virtual glm::vec2 CampSpot(const TribeMember& m) const = 0;         // its place at the camp
		virtual bool Order(TribeMember& m, const std::string& orders) = 0;   // hands it a task list (false: refused)
		virtual bool HasFailed(const TribeMember& m) const = 0;             // its last orders failed
		virtual TribePlacedList Placements() const = 0;                     // every site and building of the clan, by name
		virtual void Say(const TribeMember& m, const std::string& text) = 0;   // a line of the member: the log, the chronicle, the telemetry, the history
		// For K4b (ColonyDesignations, ResearchQueue and TechTiers, Routes):
		virtual int InFlight(const std::string& site, const std::string& item) const = 0;   // units of `item` on their way to `site`
		virtual void UpdateGoals() = 0;                                      // the clan's next steps for its experiments
		virtual glm::vec2 SleepSpot(const TribeMember& m) const = 0;         // its bed, else a free bed, else its place at the camp

	protected:
		virtual ~ITribeServices() = default;   // never deleted through the interface: the tribe owns what implements it
	};

	// The tribe's links to the world (not owned; any of them may be null, as in the tribe).
	struct TribeWorldRefs
	{
		GameplayWorld* Gameplay = nullptr;
		const ItemLibrary* Items = nullptr;
		const std::map<std::string, BuildingDef>* Buildings = nullptr;
	};

	struct TribeContext
	{
		const TribeConfig& Config;
		TribeWorldRefs World;
		const double& Time;                     // the tribe's clock (Tribe::Time)
		std::vector<TribeMember>& Members;
		Inventory& Store;                       // the clan's store
		NodeClaims& Claims;                     // node -> the worker that goes there
		SpatialMemory& ClanMemory;              // what the clan remembers of the world
		JobBoard& Board;                        // the clan's jobs and who holds them
		ClanKnowledge& Knowledge;
		Society& People;
		ClanJournal& Journal;                   // read the log and the chronicle here; a member's line goes out through Do.Say
		ITribeServices& Do;
	};
}
