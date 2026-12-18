#pragma once
// D114 (note 24 of documentation/01_diseno/PLAYTEST_2026-12-18_PROPUESTAS.md: "I cannot find cereal seed and do not understand how to get it"):
// looking for wild seed on the ground. The player orders someone of the clan to `forage <x> <z>` (`game order <name|sel> forage <x> <z>`; the
// radial over the ground: "Look for seeds"). The member walks there and searches the ground: economy.farming.forage.searches searches of
// `seconds` each, at spots within `radius` of the place; each finds at most one seed of the table of the ground's biome where it searched
// (`biomes`: biome -> seed -> chance; "default" for a biome the table does not name), so a meadow may give grain or barley seed, at a low chance,
// a wood tree seed and acorns, a shore flax. What it found it carries to the store, and the order is done.
//
// It is a verb of ColonyOrders (one line in Give and one in Step) with the mandate's own fields: At is the place, Steps the searches begun,
// Waits the seeds found and Spent the trip to the store; nothing new is saved. The biome comes from the host (GroundHost::Biome, the editor's
// world; a host without one gives the "default" table). The searches are deterministic: the member's name, the order's start and the search's
// number pick what it finds (no dice). CPU only.
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/Economy.h"
#include <cstdint>
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;
	struct TribeMember;

	class SeedForage
	{
	public:
		enum class Outcome { Going, Done, Failed };
		static constexpr const char* kJob = "forage";   // the member's job while it searches (the order's own: the tribe's Finish knows nothing of it)
		static bool OwnJob(const std::string& job) { return job == kJob; }

		// `forage <x> <z>`: the place, as the order's At ("" or why not: no forage in the data, bad words, out of reach, out of the work reach).
		static std::string Prepare(TribeContext& ctx, TribeMember& m, const std::vector<std::string>& args, ColonyMandate& d);
		// One step of the order (the member is not busy). `ended` and `failed`: the job that just ended and whether its orders failed (read
		// before ColonyOrders closed it).
		static Outcome Step(TribeContext& ctx, TribeMember& m, ColonyMandate& d, const std::string& ended, bool failed, std::string& why);
		static std::string Describe(const ColonyMandate& d);   // "look for seeds at 10.0, 4.0"

		// What a search finds on `biome` with the hash `h` ("" = nothing): the biome's table, else "default"; the seeds in id order, each its chance.
		static std::string Roll(const ForageRules& rules, const std::string& biome, uint32_t h);
		// The hash of a search: the member, the order's start (tribe seconds) and the search's number.
		static uint32_t SearchHash(const std::string& member, double since, int search);
	};
}
