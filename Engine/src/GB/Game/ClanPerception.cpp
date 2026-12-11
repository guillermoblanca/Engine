// The clan's senses (see ClanPerception.h): the sights of the scene, a member's look, what it hears, what it tells the clan at the camp, the
// clan's map of its home ground, a member's scan of its memory, why it does not go for a kind of node, and the productivity map.
// T10 K7: the bodies are the tribe's of before (Tribe.cpp), moved as they were; only the reads of the tribe go through the context.
#include "GB/Game/ClanPerception.h"
#include "GB/Game/WorkReach.h"
#include "GB/AI/Memory.h"
#include "GB/AI/Needs.h"
#include "GB/AI/Utility.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Scene/Entity.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		constexpr float kPi = 3.14159265f;
		constexpr float kSightCell = 16.0f;      // the cells the sights are filed in
	}

	// What Tribe::Clear resets of the senses (the revision, the set and the missing flag of the last listing are kept, as they were)
	void ClanPerception::Clear()
	{
		m_Searches.clear();
		m_HomeTimer = 0.0f;
		m_HomeKnown = false;
		m_Sounds.Clear();
		m_Sights.clear();
		m_SightIndex.clear();
		m_Occluders.clear();
		m_ByKind.clear();
		m_SightSystems.clear();
		m_SightCells.clear();
		m_AgentCells.clear();
		m_NodeSights = 0;
		m_SightsWorld = nullptr;
		m_SightsTime = -1e9;
		m_OccBuilt.clear();
		m_OccGrid.Clear();
	}

	std::string ClanPerception::WhyNot(const TribeContext& ctx, const TribeMember& m, const std::string& kind) const
	{
		const auto def = ctx.Defs.find(kind);
		if (def != ctx.Defs.end() && ctx.Store.Count(def->second.Item) >= ctx.Do.StoreCap(def->second.Item))
			return "the store has enough " + def->second.Item + " (" + std::to_string(ctx.Store.Count(def->second.Item)) + "/" + std::to_string(ctx.Do.StoreCap(def->second.Item)) + ")";
		// what it remembers of that kind: it decides on its memory, not on what the world has (at the start it knows nothing)
		int known = 0, empty = 0, claimed = 0, away = 0, outside = 0;
		const WorkReach::Area* reach = ctx.Reach ? &ctx.Reach->Now(ctx) : nullptr;   // O5
		for (const auto& [name, e] : m.Mind.Memory.All())
		{
			if (e.Kind != kind) continue;
			++known;
			if (e.Amount == 0) ++empty;
			else if (ctx.Claims.HeldByOther(name, m.Name)) ++claimed;
			else if (reach && !reach->Within(e.Pos, reach->GatherBeyond)) ++outside;   // (UNI-3: a gathering trip goes past R)
			else if (const auto u = m.Unreachable.find(name); u != m.Unreachable.end() && u->second.first > ctx.Time) ++away;
		}
		if (known == 0) return "it knows no " + kind + " yet";
		if (empty == known) return "every " + kind + " it knows is empty: it waits for them to regrow or looks for more";
		if (outside > 0 && outside + empty == known) return "the " + kind + " it knows lie outside the work reach (" + WorkReach::kOutside + ")";
		if (claimed > 0 && claimed + empty == known) return "the " + kind + " nodes it knows are taken by others";
		if (away > 0) return "the " + kind + " it knows could not be reached a moment ago";
		return "the " + kind + " it knows are not worth the walk now";
	}

	// The clan knows its home ground (it was founded there and walks it every day): every node within HomeRadius + HomeFalloff of the camp is on the
	// clan's map with what it holds, refreshed every 30 s, and the members learn it at the camp (Share). Without it the nine reed beds of a
	// village's own patch, 40 m off on the far side, were never seen: 2 reed gathers in 20 minutes while every shelter waited for its roof.
	void ClanPerception::KnowHome(TribeContext& ctx, float dt, std::map<std::string, glm::vec2>& posCache, size_t& cacheEntities)
	{
		m_HomeTimer -= dt;
		if (m_HomeTimer > 0.0f) return;
		const bool founding = !m_HomeKnown;
		m_HomeTimer = 30.0f;
		if (m_Sights.empty()) Refresh(ctx, posCache, cacheEntities);
		const float radius = ctx.Config.Exploration.HomeRadius + ctx.Config.Exploration.HomeFalloff;   // (the home ground and its edge: a village's own patch reaches ~85 m)
		for (const Sight& s : m_Sights)
		{
			if (glm::distance(s.Pos, ctx.Config.Economy.Camp) > radius) continue;
			const AbilitySystemComponent* node = ctx.World.Gameplay->Find(s.Name);
			const int amount = node && node->Attributes().Has("Amount") ? ResourceSystem::Amount(*node) : s.Amount;
			ctx.ClanMemory.Observe({ s.Name, s.Kind, s.Pos, amount, ctx.Time, false });
		}
		if (founding)   // the first members were born there: they know it already, without waiting for their first visit to the camp
			for (TribeMember& m : ctx.Members) if (!m.Dead) m.Mind.Memory.Merge(ctx.ClanMemory);
		m_HomeKnown = true;
	}

	std::vector<ClanPerception::ProductivityCell> ClanPerception::ProductivityMap(const TribeContext& ctx, const std::string& item, float cell, float radius, float reach) const
	{
		std::vector<ProductivityCell> out;
		cell = std::max(cell, 2.0f);
		struct Source { glm::vec2 Pos; float Worth; };
		std::vector<Source> sources;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			const auto def = ctx.Defs.find(e.Kind);
			if (def == ctx.Defs.end() || (def->second.Item != item && def->second.ExtraItem != item)) continue;
			if (glm::distance(e.Pos, ctx.Config.Economy.Camp) > radius + 3.0f * reach) continue;
			const float amount = static_cast<float>(e.Amount >= 0 ? e.Amount : def->second.Capacity);
			sources.push_back({ e.Pos, amount * (def->second.RegenSeconds > 0.0f ? 2.0f : 1.0f) });
		}
		if (sources.empty()) return out;
		const int n = static_cast<int>(std::ceil(radius / cell));
		for (int j = -n; j <= n; ++j)
			for (int i = -n; i <= n; ++i)
			{
				const glm::vec2 p = ctx.Config.Economy.Camp + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * cell;
				if (glm::distance(p, ctx.Config.Economy.Camp) > radius) continue;
				float v = 0.0f;
				for (const Source& s : sources) v += s.Worth * Falloff(glm::distance(p, s.Pos), reach);
				if (v > 0.01f) out.push_back({ p, v });
			}
		return out;
	}

	void ClanPerception::Refresh(const TribeContext& ctx, std::map<std::string, glm::vec2>& posCache, size_t& cacheEntities)
	{
		m_SightsTime = ctx.Time;
		auto cellOf = [](const glm::vec2& p) { return (static_cast<long long>(static_cast<int>(std::floor(p.x / kSightCell))) << 32) ^ static_cast<long long>(static_cast<unsigned>(static_cast<int>(std::floor(p.y / kSightCell)))); };
		bool occluders = false;
		// A new revision with the same nodes and wells (an animal born or killed, a building's system made) changes nothing here: only a node or a
		// well made or removed lists them again (the three clans of a big world rebuilt eleven thousand sights at every birth).
		if (m_SightsWorld == ctx.World.Gameplay && m_SightsRevision != ctx.World.Gameplay->Revision() && !m_SightsMissing)
		{
			const auto& nodes = ctx.World.Gameplay->WithTag("Resource.Node");
			const auto& wells = ctx.World.Gameplay->WithTag("Interactive.Well");
			bool same = nodes.size() + wells.size() == m_SightSet.size();
			for (size_t i = 0; same && i < nodes.size(); ++i) same = m_SightSet[i].first == nodes[i].System && m_SightSet[i].second == *nodes[i].Name;
			for (size_t i = 0; same && i < wells.size(); ++i) same = m_SightSet[nodes.size() + i].first == wells[i].System && m_SightSet[nodes.size() + i].second == *wells[i].Name;
			if (same) m_SightsRevision = ctx.World.Gameplay->Revision();
		}
		// (a node whose entity was not there yet is looked for again when the scene's entities change)
		if (m_SightsWorld != ctx.World.Gameplay || m_SightsRevision != ctx.World.Gameplay->Revision() || (m_SightsMissing && ctx.World.Entities->Count() != cacheEntities))
		{
			m_SightsMissing = false;
			// the nodes of the scene: listed again only when a system is made or removed (nodes do not move, nor change kind)
			m_Sights.clear();
			m_SightIndex.clear();
			m_ByKind.clear();
			m_SightSystems.clear();
			m_SightCells.clear();
			if (ctx.World.Entities->Count() != cacheEntities) { posCache.clear(); cacheEntities = ctx.World.Entities->Count(); }
			for (const auto& [name, system] : ctx.World.Gameplay->Systems())   // (nothing is made or removed here: no copy of the thousands of names)
			{
				const AbilitySystemComponent* asc = system.get();
				if (!asc) continue;
				std::string kind;
				if (asc->HasTag("Resource.Node"))
				{
					// the kind is the first segment after "Resource.Node." of its tags (in their order, which is the defs' order): read off the
					// sorted tags instead of asking for every kind of node in turn
					static const std::string prefix = "Resource.Node.";
					const auto& tags = asc->Tags().All();
					for (auto it = tags.lower_bound(prefix); it != tags.end() && it->first.compare(0, prefix.size(), prefix) == 0 && kind.empty(); ++it)
					{
						const std::string id = it->first.substr(prefix.size(), it->first.find('.', prefix.size()) - prefix.size());
						if (ctx.Defs.count(id)) kind = id;
					}
				}
				else if (asc->HasTag("Interactive.Well")) kind = "well";
				if (kind.empty()) continue;
				auto cached = posCache.find(name);
				if (cached == posCache.end())
				{
					const EntityId id = ctx.World.Entities->FindByName(name);
					if (id == NullEntity) { m_SightsMissing = true; continue; }
					const glm::vec4 p = ctx.World.Entities->WorldMatrix(id)[3];
					cached = posCache.emplace(name, glm::vec2(p.x, p.z)).first;
				}
				Sight s;
				s.Name = name;
				s.Kind = kind;
				s.Pos = cached->second;
				m_SightIndex[name] = m_Sights.size();
				m_ByKind[kind].push_back(m_Sights.size());
				m_SightCells[cellOf(s.Pos)].push_back(m_Sights.size());
				m_Sights.push_back(std::move(s));
				m_SightSystems.push_back(asc);
			}
			m_NodeSights = m_Sights.size();
			m_SightsWorld = ctx.World.Gameplay;
			m_SightsRevision = ctx.World.Gameplay->Revision();
			m_SightSet.clear();   // (what the next revisions compare against)
			for (const auto* list : { &ctx.World.Gameplay->WithTag("Resource.Node"), &ctx.World.Gameplay->WithTag("Interactive.Well") })
				for (const GameplayWorld::Tagged& t : *list) m_SightSet.emplace_back(t.System, *t.Name);
			occluders = true;
		}
		else
		{
			// the members of the last refresh go (they are filed again below)
			for (size_t i = m_NodeSights; i < m_Sights.size(); ++i) m_SightIndex.erase(m_Sights[i].Name);
			m_Sights.resize(m_NodeSights);
		}
		// what is left in each node; the occluders change only when a tree or a rock is used up or grows back
		for (size_t i = 0; i < m_NodeSights; ++i)
		{
			Sight& s = m_Sights[i];
			const int amount = s.Kind == "well" ? static_cast<int>(m_SightSystems[i]->Attribute("Water")) : ResourceSystem::Amount(*m_SightSystems[i]);
			if ((s.Kind == "tree" || s.Kind == "rock") && (amount > 0) != (s.Amount > 0)) occluders = true;
			s.Amount = amount;
		}
		if (occluders)
		{
			m_Occluders.clear();
			for (size_t i = 0; i < m_NodeSights; ++i)
				if ((m_Sights[i].Kind == "tree" || m_Sights[i].Kind == "rock") && m_Sights[i].Amount > 0) m_Occluders.push_back({ m_Sights[i].Name, m_Sights[i].Pos, m_Sights[i].Kind == "tree" ? 0.6f : 0.9f });
			bool same = m_Occluders.size() == m_OccBuilt.size();
			for (size_t i = 0; same && i < m_Occluders.size(); ++i) same = m_Occluders[i].Id == m_OccBuilt[i].Id;
			if (!same) { m_OccGrid.Build(m_Occluders); m_OccBuilt = m_Occluders; }   // trees and rocks stay where they are: only felled ones change the set
		}
		m_AgentCells.clear();
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead || !m.Body) continue;
			Sight s;
			s.Name = m.Name;
			s.Kind = "agent";
			s.Pos = ctx.Do.Where(m);
			m_SightIndex[m.Name] = m_Sights.size();
			m_AgentCells[cellOf(s.Pos)].push_back(m_Sights.size());
			m_Sights.push_back(std::move(s));
		}
	}

	// Turns the head (it follows the way it walks, and scans all round when it stands still) and sees what is in view.
	void ClanPerception::Look(const TribeContext& ctx, TribeMember& m)
	{
		AgentMind& mind = m.Mind;
		const glm::vec2 pos = ctx.Do.Where(m);
		if (!mind.HasLast)
		{
			mind.LastPos = pos;
			mind.HasLast = true;
			mind.ScanAngle = std::atan2(mind.Facing.y, mind.Facing.x);
		}
		const glm::vec2 moved = pos - mind.LastPos;
		if (glm::length(moved) > 0.2f)
		{
			mind.Facing = glm::normalize(moved);
			mind.ScanAngle = std::atan2(mind.Facing.y, mind.Facing.x);
		}
		else
		{
			mind.ScanAngle += 1.0f;
			if (mind.ScanAngle > kPi) mind.ScanAngle -= 2.0f * kPi;
			mind.Facing = { std::cos(mind.ScanAngle), std::sin(mind.ScanAngle) };
		}
		mind.LastPos = pos;

		mind.Visible.clear();
		const float reach = std::max(ctx.Config.Vision.Range, ctx.Config.Vision.NearRange);
		const int cx0 = static_cast<int>(std::floor((pos.x - reach) / kSightCell)), cx1 = static_cast<int>(std::floor((pos.x + reach) / kSightCell));
		const int cz0 = static_cast<int>(std::floor((pos.y - reach) / kSightCell)), cz1 = static_cast<int>(std::floor((pos.y + reach) / kSightCell));
		for (int cx = cx0; cx <= cx1; ++cx)
			for (int cz = cz0; cz <= cz1; ++cz)
		{
			const long long key = (static_cast<long long>(cx) << 32) ^ static_cast<long long>(static_cast<unsigned>(cz));
			for (const auto* cells : { &m_SightCells, &m_AgentCells })
		{
			const auto cell = cells->find(key);
			if (cell == cells->end()) continue;
			for (const size_t index : cell->second)
		{
			const Sight& s = m_Sights[index];
			if (s.Kind == "agent" && s.Name == m.Name) continue;
			if (!CanSeeIn(ctx.Config.Vision, pos, mind.Facing, s.Pos, m_OccGrid, s.Name)) continue;
			if (!mind.Memory.Refresh(s.Name, s.Pos, s.Amount, ctx.Time)) mind.Memory.Observe({ s.Name, s.Kind, s.Pos, s.Amount, ctx.Time, false });
			if (mind.Visible.size() < 12) mind.Visible.push_back(s.Name);
		}
		}
		}
		// what it remembers here and is no longer there (felled, taken)
		std::vector<std::string> gone;
		for (const auto& [name, e] : mind.Memory.All())
			if (e.Kind != "agent" && InCone(ctx.Config.Vision, pos, mind.Facing, e.Pos) && m_SightIndex.find(name) == m_SightIndex.end()) gone.push_back(name);
		for (const std::string& name : gone) mind.Memory.Forget(name);
		for (const std::string& name : gone) if (m.Gone.size() < 64) m.Gone.push_back(name);   // H12: the clan forgets them too when it tells it at the camp
		if (ctx.Time - mind.ExpiredAt >= 10.0) { mind.Memory.Expire(ctx.Time, ctx.Config.Memory); mind.ExpiredAt = ctx.Time; }
	}

	void ClanPerception::Listen(TribeContext& ctx, TribeMember& m)
	{
		AgentMind& mind = m.Mind;
		if (mind.HeardSeq > m_Sounds.LastSeq()) mind.HeardSeq = m_Sounds.LastSeq();   // the bus started over (a loaded game)
		const std::vector<SoundEvent> heard = m_Sounds.Heard(m.Name, ctx.Do.Where(m), ctx.Config.Community.Hearing, mind.HeardSeq);
		mind.Heard.clear();
		AbilitySystemComponent* asc = ctx.World.Gameplay->Find(m.Name);
		for (const SoundEvent& e : heard)
		{
			mind.HeardSeq = std::max(mind.HeardSeq, e.Seq);
			if (e.Kind == "chop" && !e.Subject.empty()) mind.Memory.Observe({ e.Subject, "tree", e.Pos, -1, e.Time, true });
			else if (e.Kind == "steps" || e.Kind == "scream") mind.Memory.Observe({ e.Source, "agent", e.Pos, -1, e.Time, true });
			if (e.Kind == "scream" && asc) SatisfyNeed(*asc, NeedName::Safety, -35.0f);
			if (mind.Heard.size() < 6) mind.Heard.push_back(e.Kind + " from " + e.Source);
		}
	}

	// At the camp the members tell the clan what they know and learn what the others told.
	void ClanPerception::Share(TribeContext& ctx, TribeMember& m)
	{
		if (glm::distance(ctx.Do.Where(m), ctx.Config.Economy.Camp) > ctx.Config.Community.NearCampRadius) return;
		ctx.SenseDo->Tell(ctx.Knowledge.Share(m.Name));   // what it has found out (H11): a few names, cheap on every visit
		if (ctx.Time - m.Mind.SharedAt < static_cast<double>(ctx.Config.Community.ShareSeconds)) return;   // (merging whole memories is not cheap: not on every visit)
		m.Mind.SharedAt = ctx.Time;
		for (const std::string& name : m.Gone) ctx.ClanMemory.Forget(name);   // what it found gone (an older sighting the clan kept would send others there again)
		m.Gone.clear();
		ctx.ClanMemory.Merge(m.Mind.Memory);
		m.Mind.Memory.Merge(ctx.ClanMemory);
		ctx.SenseDo->ShareAtlas(m);   // H12: the ground it saw joins the clan's map
	}

	// What the member remembers, in one pass: for each kind the nearest place worth going to (trusted, not claimed by another) and whether it knows any at all.
	std::map<std::string, ClanPerception::Nearest> ClanPerception::Scan(const TribeContext& ctx, const TribeMember& m) const
	{
		std::map<std::string, Nearest> out;
		const glm::vec2 from = ctx.Do.Where(m);
		const WorkReach::Area* reach = ctx.Reach ? &ctx.Reach->Now(ctx) : nullptr;   // O5: a resource node outside the work reach is not there for the work
		for (const auto& [name, e] : m.Mind.Memory.All())   // in name order: ties keep the first
		{
			if (e.Kind == "agent") continue;
			Nearest& n = out[e.Kind];
			// (O5: known, but out of the ring; a well or the water is no work. UNI-3: the ring + GatherBeyond, a gathering trip; one farther is not
			// "heard" either, so a member short of it looks for nearer ones instead of resting)
			if (reach && !reach->Within(e.Pos, reach->GatherBeyond) && ctx.Defs.count(e.Kind)) continue;
			n.Any = true;
			const float d = glm::distance(from, e.Pos);
			if (d >= n.Distance) continue;
			if (SpatialMemory::Confidence(e, ctx.Time, ctx.Config.Memory) <= 0.0f) continue;
			if (e.Amount == 0)   // seen empty: not worth the walk before it can have grown back a few units (never, if it does not grow back)
				if (const auto def = ctx.Defs.find(e.Kind); def != ctx.Defs.end())
				{
					if (def->second.RegenSeconds <= 0.0f) continue;
					const double back = static_cast<double>(def->second.RegenSeconds) * std::min(def->second.Capacity, 3) / std::max(1, def->second.Regen);
					if (ctx.Time - e.Seen < back) continue;
				}
			if (ctx.Claims.HeldByOther(name, m.Name)) continue;
			if (const auto away = m.Unreachable.find(name); away != m.Unreachable.end() && away->second.first > ctx.Time) continue;   // it failed to get there a moment ago
			n.Distance = d;
			n.Name = name;
		}
		return out;
	}

}
