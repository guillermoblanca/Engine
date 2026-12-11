#include "GB/Game/ClanEnsembles.h"
#include "GB/Game/ClanJournal.h"
#include "GB/Game/TribeContext.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/GameplayWorld.h"
#include <cstdio>

namespace GB
{
	std::vector<EnsemblePiece> ClanEnsembles::Pieces(const TribeContext& ctx) const
	{
		std::vector<EnsemblePiece> out;
		if (!ctx.World.Buildings) return out;
		for (const TribePlaced& p : ctx.Do.Placements()) out.push_back({ p.Def->Id, p.Name, p.Pos, p.State.Done });
		return out;
	}

	const std::vector<EnsembleState>& ClanEnsembles::States(const TribeContext& ctx) const
	{
		if (!m_Rules || !ctx.World.Buildings) { m_Cache.clear(); return m_Cache; }
		if (m_At < 0.0 || ctx.Time < m_At || ctx.Time - m_At >= 1.0 || m_Cache.size() != m_Rules->Sets.size())
		{
			m_Cache = EvaluateEnsembles(*m_Rules, Pieces(ctx));
			m_At = ctx.Time;
		}
		return m_Cache;
	}

	std::string ClanEnsembles::Report(const TribeContext& ctx) const
	{
		std::string s;
		for (const EnsembleState& e : States(ctx))
		{
			s += e.Def->Id + " (" + e.Def->Name + "): " + (e.Complete ? std::string("complete") : std::to_string(e.Have) + " of " + std::to_string(e.Def->Slots.size()));
			s += " - gives " + DescribeGives(e.Def->Gives);
			if (!e.Complete)
			{
				std::string lacks;
				for (size_t k = 0; k < e.Def->Slots.size(); ++k)
					if (e.Filled[k].empty()) lacks += (lacks.empty() ? "" : "; ") + e.Def->Slots[k].front() + (e.Def->Slots[k].size() > 1 ? " or another" : "");
				s += " - lacks " + lacks;
			}
			s += "\n";
		}
		return s;
	}

	void ClanEnsembles::Announce(TribeContext& ctx)
	{
		if (!m_Rules) return;
		char t[48];
		std::snprintf(t, sizeof t, "%6.1f ", ctx.Time);
		std::set<std::string> standing;
		for (const EnsembleState& e : States(ctx))
			if (e.Complete)
			{
				standing.insert(e.Def->Id);
				if (m_Seeded && !m_Standing.count(e.Def->Id))
					ctx.Journal.Lines().push_back(std::string(t) + "the clan completes the set " + e.Def->Name + " (" + e.Def->Id + "): " + DescribeGives(e.Def->Gives));
			}
		for (const std::string& id : m_Standing)
			if (m_Seeded && !standing.count(id))
				if (const EnsembleDef* d = m_Rules->Find(id))
					ctx.Journal.Lines().push_back(std::string(t) + "the clan loses the set " + d->Name + " (" + d->Id + ")");
		m_Standing = std::move(standing);
		m_Seeded = true;
		if (!ctx.World.Gameplay) return;
		const float rate = Bonus(ctx).Build;
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (p.State.Done) continue;
			AbilitySystemComponent* a = ctx.World.Gameplay->Find(p.Name);
			if (!a) continue;
			AttributeSet& at = a->Attributes();
			if (at.Has("WorkRate")) { if (at.Base("WorkRate") != rate) at.SetBase("WorkRate", rate); }
			else if (rate != 1.0f) at.Define("WorkRate", rate, 0.1f, 10.0f);
		}
	}
}
