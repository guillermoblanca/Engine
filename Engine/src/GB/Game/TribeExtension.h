#pragma once
#include "GB/Game/TribeContext.h"
#include "GB/Game/TribeTypes.h"
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

// T10 K5 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3.5): how a feature of the clan hooks into the tribe without touching its core.
//
// An extension is a class of its own the host registers with Tribe::AddExtension (one line, the same in the editor and in GBSim). The tribe owns
// it and calls its slots, each one AFTER what the tribe already does at that point, in the order the extensions were added. With no extension
// the tribe does exactly what it did before (each slot is a loop over an empty list, and no context is built for it).
//
// The rules (as for the components, GB/Game/TribeContext.h):
//   - The context is passed in each call; nobody keeps it, nor a Tribe&, a Tribe* or a TribeMember* (Members is a std::vector: a birth or an
//     admission may move it). Members go by name.
//   - Every slot has an empty body: an extension overrides only what it uses.
//
// Where each slot is called (Tribe.cpp unless said):
//   - Step:         Update, right after StepTrails.
//   - Options:      Decide, phase B, after the colony's designations (DecideJobs): new options of the extension.
//   - Factors:      Decide, after SocietyFactors and before MaslowOptions (DecideFactors): factors on the options there are.
//   - Filter:       Decide, at the end of the colony's phase C, after TechVerbs and before the choice (DecideColony): it may drop or rescore.
//   - Execute:      Execute, at the end of the chain, after ExecuteSettlement and before the default "rest": an extension that carries out the
//                   option sets `handled` and returns whether its orders were given (false: the chooser falls back on the next option).
//   - Finish:       Finish, at the end of the chain, before the member's Detail is cleared (`job` is the job that ended; Detail still says on what).
//   - OnSocietyDay: Tribe::SocietyDay (TribeSociety.cpp), at its end; a leap's years (TribeLeap.cpp) go through it too.
//   - OnJournal:    an event of the clan's history, for Tribe::Happen (TribeHistory.cpp) after the journal, whether a history keeps it or
//                   not; the events ClanJournal writes on its own (Chronicled, Gossip) do not pass through it yet.
//   - SaveKey/Save/Load: Tribe::ToJson and FromJson, after every key of the tribe. SaveKey null: nothing saved. Save leaves the value null when
//                   there is nothing to keep (no key is written). Load gets the key's value, or a null value when the save has none (an older
//                   save, or nothing was kept): it starts fresh. Load runs once the tribe's own state is loaded and cannot abort the load.
namespace GB
{
	class ITribeExtension
	{
	public:
		virtual ~ITribeExtension() = default;

		virtual void Step(TribeContext&, float) {}
		virtual void Options(TribeContext&, TribeMember&, std::vector<UtilityOption>&) {}
		virtual void Factors(TribeContext&, TribeMember&, std::vector<UtilityOption>&) {}
		virtual void Filter(TribeContext&, TribeMember&, std::vector<UtilityOption>&) {}
		virtual bool Execute(TribeContext&, TribeMember&, const UtilityOption&, bool& /*handled*/) { return false; }
		virtual void Finish(TribeContext&, TribeMember&, const std::string& /*job*/) {}
		virtual void OnSocietyDay(TribeContext&) {}
		virtual void OnJournal(TribeContext&, const std::string& /*kind*/, const std::string& /*who*/, const std::string& /*whom*/, const std::string& /*text*/) {}

		virtual const char* SaveKey() const { return nullptr; }
		virtual void Save(nlohmann::json&) const {}
		virtual void Load(const nlohmann::json&) {}
	};
}
