#pragma once
// The clan's senses: the sights of the scene (the nodes, the wells and the members, filed by place), what each member sees and hears, what it
// tells the clan at the camp, the clan's map of its home ground, a member's scan of its memory, why it does not go for a kind of node, and how
// much of an item the clan can get round its camp.
//
// T10 K7: out of Tribe (it was the tribe's "the senses" of Tribe.cpp), a component on the TribeContext (TribeContext.h). It owns the sights,
// the occluders, the sound bus and the searches that found nothing; the clan's memory (ClanMemory) and the cache of entity positions stay in
// the tribe (the cache is shared with the rest of it: Refresh and KnowHome get it as arguments). It keeps no reference to the tribe.
#include "GB/AI/Perception.h"
#include "GB/Game/TribeContext.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GB
{
	class AbilitySystemComponent;

	class ClanPerception
	{
	public:
		using Sight = TribeSight;
		using Nearest = TribeNearest;
		using ProductivityCell = TribeProductivityCell;

		const std::vector<Sight>& Sights() const { return m_Sights; }
		const std::vector<Occluder>& Occluders() const { return m_Occluders; }
		const OccluderGrid& OccGrid() const { return m_OccGrid; }
		SoundBus& Sounds() { return m_Sounds; }
		const SoundBus& Sounds() const { return m_Sounds; }
		// F2: the searches that found nothing, by item (the tribe's Finish writes them, Decide and WildSeeds read them)
		std::map<std::string, std::pair<int, double>>& Searches() { return m_Searches; }
		const std::map<std::string, std::pair<int, double>>& Searches() const { return m_Searches; }
		double SightsTime() const { return m_SightsTime; }   // when the sights were last refreshed (saved by the tribe under "sights")
		void SetSightsTime(double time) { m_SightsTime = time; }
		void ListNodesAgain() { m_SightsWorld = nullptr; }   // the nodes' sights are listed again at the next refresh (a new world, a node moved)
		void Clear();   // what Tribe::Clear resets of the senses

		// The sights of the scene again (posCache, cacheEntities: the tribe's cache of entity positions and the entity count it was made at).
		void Refresh(const TribeContext& ctx, std::map<std::string, glm::vec2>& posCache, size_t& cacheEntities);
		void Look(const TribeContext& ctx, TribeMember& m);
		void Listen(TribeContext& ctx, TribeMember& m);
		void Share(TribeContext& ctx, TribeMember& m);
		void KnowHome(TribeContext& ctx, float dt, std::map<std::string, glm::vec2>& posCache, size_t& cacheEntities);
		std::map<std::string, Nearest> Scan(const TribeContext& ctx, const TribeMember& m) const;
		std::string WhyNot(const TribeContext& ctx, const TribeMember& m, const std::string& kind) const;
		std::vector<ProductivityCell> ProductivityMap(const TribeContext& ctx, const std::string& item, float cell, float radius, float reach) const;

	private:
		double m_SightsTime = -1e9;
		std::map<std::string, std::vector<size_t>> m_ByKind;   // the sights by kind of node
		// F2: the searches that found nothing, by item: how many in a row and until when it does not look for it again (120 s, doubling, up to an hour)
		std::map<std::string, std::pair<int, double>> m_Searches;
		float m_HomeTimer = 0.0f;   // KnowHome: when the clan's map of its home ground is refreshed again
		bool m_HomeKnown = false;   // ... and whether the founders were told it

		SoundBus m_Sounds;
		std::vector<Sight> m_Sights;
		std::map<std::string, size_t> m_SightIndex;
		std::vector<Occluder> m_Occluders;
		OccluderGrid m_OccGrid;
		std::unordered_map<long long, std::vector<size_t>> m_SightCells;   // the sights filed by place, so a look only visits what is near: the nodes ...
		std::unordered_map<long long, std::vector<size_t>> m_AgentCells;   // ... and the members (filed again at every refresh)
		// The nodes' part of the sights (their names, kinds, places and cells) is listed again only when the scene's systems change; a refresh
		// reads their amounts and files the members (the first m_NodeSights of m_Sights are the nodes, m_SightSystems their systems).
		std::vector<const AbilitySystemComponent*> m_SightSystems;
		size_t m_NodeSights = 0;
		uint64_t m_SightsRevision = 0;
		const GameplayWorld* m_SightsWorld = nullptr;
		bool m_SightsMissing = false;
		std::vector<std::pair<const AbilitySystemComponent*, std::string>> m_SightSet;   // the nodes and wells the sights were listed from
		std::vector<Occluder> m_OccBuilt;   // what the grid was built from
	};
}
