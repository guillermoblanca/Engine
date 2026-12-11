#pragma once
// The clan's building ensembles (GB/Game/Ensembles.h: the sets its buildings make, a hearth by a house, a workbench by the storage... and what
// the complete ones give together: defense, store slots, keeping, the builders' pace, warmth and company round them).
//
// UNI-2 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3): B's ensembles were the tribe's (m_Ensembles and its cache); now a slot of
// the colony (ColonyState::Ensembles, ctx.Colony.Ensembles) that keeps no reference to the tribe: it reads the clan's sites and buildings and
// the clock through the context. The tribe's SetEnsembles, EnsembleSet, EnsemblePieces, Ensembles, EnsembleBonus and EnsembleReport call it in
// one line, and its PlanSettlement calls Announce. Nothing is saved (the buildings give it back). CPU only, deterministic.
#include "GB/Game/Ensembles.h"
#include <set>
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;

	class ClanEnsembles
	{
	public:
		// The rules (they must outlive the tribe; null: no set counts). The same rules again: look again now.
		void Set(const EnsembleRules* rules) { if (rules != m_Rules) m_Seeded = false; m_Rules = rules; m_At = -1.0; }
		const EnsembleRules* Rules() const { return m_Rules; }
		std::vector<EnsemblePiece> Pieces(const TribeContext& ctx) const;      // the clan's sites and buildings as the sets see them
		// Every set of the rules with the standing buildings (looked at again every second of the clan's time: a building stands or falls far more
		// seldom, and ShelterNeeds asks for every member on every step)
		const std::vector<EnsembleState>& States(const TribeContext& ctx) const;
		EnsembleGives Bonus(const TribeContext& ctx) const { return CombinedGives(States(ctx)); }   // what the complete ones give together
		std::string Report(const TribeContext& ctx) const;                     // one line per set: complete or how far, and what it gives
		// PlanSettlement: the log tells when a set is completed (or broken), and the work of the clan's open sites goes as fast as its builders'
		// yard lets it (the sites' WorkRate)
		void Announce(TribeContext& ctx);
		void Forget() { m_Standing.clear(); m_Seeded = false; m_At = -1.0; }   // (Tribe::Clear)

	private:
		const EnsembleRules* m_Rules = nullptr;
		mutable std::vector<EnsembleState> m_Cache;
		mutable double m_At = -1.0;
		std::set<std::string> m_Standing;   // the sets the log last said stand (it tells when one is completed or broken)
		bool m_Seeded = false;              // (the first look only learns what stands: a village founded whole, a load, says nothing)
	};
}
