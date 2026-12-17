// T425: the forest sows itself (see ForestSeeding.h).
#include "GB/Game/ForestSeeding.h"
#include "GB/Game/Clans.h"
#include "GB/Game/Earthworks.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Ecology.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Core/Seed.h"
#include "GB/Scene/Entity.h"
#include "GB/World/Biome.h"
#include "GB/World/Terrain.h"
#include "GB/World/TreeLibrary.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>

namespace GB
{
	namespace
	{
		constexpr float kCell = 8.0f;   // the nodes' grid
		constexpr float kPi = 3.14159265358979f;

		int64_t CellKey(int i, int j) { return (static_cast<int64_t>(i) << 32) ^ static_cast<int64_t>(static_cast<uint32_t>(j)); }
		int CellOf(float v) { return static_cast<int>(std::floor(v / kCell)); }
		double Unit(uint64_t h) { return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0); }   // [0, 1)

		// the node a seed grows into first that says where it may stand (a seedling has no spawn: its young tree has)
		const ResourceSpawnDef* GroundRulesOf(const ResourceNodeDef& seed, const std::map<std::string, ResourceNodeDef>& nodes)
		{
			const ResourceNodeDef* d = &seed;
			for (int k = 0; k < 4 && d; ++k)
			{
				if (!d->Spawn.Biomes.empty()) return &d->Spawn;
				const auto it = d->GrowsInto.empty() ? nodes.end() : nodes.find(d->GrowsInto);
				d = it == nodes.end() ? nullptr : &it->second;
			}
			return nullptr;
		}

	}

	float ForestSeeding::GrowthDaysPerYear()
	{
		const float days = DefaultSeasonSeconds() / DefaultDaySeconds();
		float sum = 0.0f;
		for (const Season s : { Season::Spring, Season::Summer, Season::Autumn, Season::Winter }) sum += SeasonClock::GrowthRate(s) * days;
		return sum;
	}

	bool ForestSeeding::Position(EntityWorld& entities, const std::string& name, glm::vec2& at)
	{
		if (const auto it = m_Where.find(name); it != m_Where.end()) { at = it->second; return true; }
		const EntityId id = entities.FindByName(name);
		if (id == NullEntity) return false;
		const glm::vec4 p = entities.WorldMatrix(id)[3];
		at = { p.x, p.z };
		m_Where[name] = at;
		return true;
	}

	void ForestSeeding::Refresh(EntityWorld& entities, GameplayWorld& gameplay, bool force)
	{
		if (m_GridWorld == &gameplay && (m_GridRevision == gameplay.Revision() || (!force && m_Now - m_GridAt < kRefresh && m_Now >= m_GridAt))) return;
		m_Grid.clear();
		for (const GameplayWorld::Tagged& node : gameplay.WithTag("Resource.Node"))
		{
			glm::vec2 at;
			if (!Position(entities, *node.Name, at)) continue;
			m_Grid[CellKey(CellOf(at.x), CellOf(at.y))].push_back({ at, &m_Where.find(*node.Name)->first });
		}
		m_GridWorld = &gameplay;
		m_GridRevision = gameplay.Revision();
		m_GridAt = m_Now;
		++m_Stats.GridsMade;
	}

	const std::vector<ForestSeeding::Seeder>& ForestSeeding::Seeders(GameplayWorld& gameplay, const Host& host, bool force)
	{
		if (m_SeedersWorld == &gameplay && (m_SeedersRevision == gameplay.Revision() || (!force && m_Now - m_SeedersAt < kRefresh && m_Now >= m_SeedersAt))) return m_Seeders;
		m_Seeders.clear();
		// the node types that sow, and their kind tags (asked once per node: a node's kind never changes)
		std::vector<std::pair<std::string, const ResourceNodeDef*>> sowers;
		if (host.Nodes)
			for (const auto& [id, def] : *host.Nodes)
				if (!def.SeedNode.empty()) sowers.push_back({ "Resource.Node." + id, &def });
		for (const GameplayWorld::Tagged& node : gameplay.WithTag("Resource.Node"))
		{
			auto& known = m_DefOf[node.System];   // (a system gone leaves its entry: the name tells a new one at its address)
			if (known.first != *node.Name)
			{
				known = { *node.Name, nullptr };
				for (const auto& [tag, d] : sowers)
					if (node.System->HasTag(tag)) { known.second = d; break; }
			}
			if (known.second) m_Seeders.push_back({ *node.Name, known.second });
		}
		m_SeedersWorld = &gameplay;
		m_SeedersRevision = gameplay.Revision();
		m_SeedersAt = m_Now;
		m_Stats.Trees = static_cast<int>(m_Seeders.size());
		++m_Stats.ListsMade;
		return m_Seeders;
	}

	void ForestSeeding::Props(const Host& host)
	{
		// the grid of the world's own trees and rocks (in the way of a seed), made again only for another world
		const GeneratedWorld* world = host.World;
		const void* key = world ? static_cast<const void*>(world->Trees.data()) : nullptr;
		const size_t size = world ? world->Trees.size() : 0;
		if (key == m_SceneryKey && size == m_ScenerySize) return;
		m_Props.clear();
		m_SceneryKey = key;
		m_ScenerySize = size;
		if (!world) return;
		for (size_t i = 0; i < world->Trees.size(); ++i)
		{
			const glm::vec3& p = world->Trees[i].Position;
			m_Props[CellKey(CellOf(p.x), CellOf(p.z))].push_back(static_cast<int>(i));
		}
		for (size_t i = 0; i < world->Rocks.size(); ++i)
		{
			const glm::vec3& p = world->Rocks[i].Position;
			m_Props[CellKey(CellOf(p.x), CellOf(p.z))].push_back(-1 - static_cast<int>(i));
		}
	}

	bool ForestSeeding::Parent(EntityWorld& entities, GameplayWorld& gameplay, const Seeder& tree, glm::vec2& at, int& variant, std::string& name)
	{
		variant = -1;
		const AbilitySystemComponent* system = gameplay.Find(tree.Name);
		if (!system || ResourceSystem::Amount(*system) <= 0) return false;   // (felled since the list was made, or to the end: a stump soon)
		name = tree.Name;
		if (!Position(entities, name, at)) return false;
		if (const Entity* e = entities.Find(entities.FindByName(name)))
			for (const EntityId child : e->Children)
				if (const Entity* part = entities.Find(child); part && part->Prop && part->Prop->Kind == PropKind::Tree) variant = part->Prop->Variant;
		return true;
	}

	uint64_t ForestSeeding::RollOf(const Seeder& tree, std::string_view what, uint64_t n) const
	{
		return DeriveSeed(Fnv1a64(tree.Name), what, n);
	}

	namespace
	{
		// a point inside a closed polygon (even-odd; Earthworks keeps its own private)
		bool InsideOutline(const std::vector<glm::vec2>& poly, glm::vec2 p)
		{
			bool in = false;
			for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
				if ((poly[i].y > p.y) != (poly[j].y > p.y) && p.x < (poly[j].x - poly[i].x) * (p.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x)
					in = !in;
			return in;
		}
	}

	void ForestSeeding::Taken(EntityWorld& entities, GameplayWorld& gameplay, const Host& host)
	{
		if (m_TakenRead) return;
		m_TakenRead = true;
		m_Taken.clear();
		static const std::map<std::string, BuildingDef> kNone;
		// the buildings and sites of the scene (WorldGround without clans: those only), then every clan's fields, each named for the reason
		m_Taken = WorldGround(entities, gameplay, host.Buildings ? *host.Buildings : kNone, nullptr, nullptr);
		for (GroundRect& r : m_Taken) r.What = "a building";
		std::vector<const Tribe*> tribes;
		if (host.Clans)
			for (const auto& c : host.Clans->All()) if (c && c->Folk) tribes.push_back(c->Folk);
		if (host.Alone && std::find(tribes.begin(), tribes.end(), host.Alone) == tribes.end()) tribes.push_back(host.Alone);
		for (const Tribe* t : tribes)
			for (const Field& f : t->Economy().Fields)
			{
				const size_t from = m_Taken.size();
				FieldGrounds(f, m_Taken);
				for (size_t i = from; i < m_Taken.size(); ++i) m_Taken[i].What = "a field";
			}
	}

	std::string ForestSeeding::Why(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, const glm::vec2& at, float spacing, const ResourceNodeDef& seed, const std::string& ignore)
	{
		const GeneratedWorld* world = host.World;
		if (!world || !world->TerrainRef || !host.Nodes) return "no world";
		const Terrain& t = *world->TerrainRef;
		// the ground first (cheap): on the map, dry, a biome and a slope the grown node may stand on
		const glm::vec2 lo = t.GetHeightmap().GetMin(), hi = t.GetHeightmap().GetMax();
		if (at.x < lo.x + 2.0f || at.y < lo.y + 2.0f || at.x > hi.x - 2.0f || at.y > hi.y - 2.0f) return "the edge of the map";
		if (t.GetWaterLevelAt(at.x, at.y) > t.GetHeight(at.x, at.y) - 0.2f) return "the water";
		if (const ResourceSpawnDef* rules = GroundRulesOf(seed, *host.Nodes))
		{
			const std::string biome = BiomeName(world->BiomeAt(at.x, at.y));
			if (std::find(rules->Biomes.begin(), rules->Biomes.end(), biome) == rules->Biomes.end()) return "the biome";
			const glm::vec3 n = t.GetHeightmap().GetNormal(at.x, at.y);
			if (glm::degrees(std::acos(glm::clamp(n.y, -1.0f, 1.0f))) > rules->MaxSlope) return "the slope";
		}
		// the clans' camps, paths, buildings, sites and fields
		std::vector<const Tribe*> tribes;
		if (host.Clans)
			for (const auto& c : host.Clans->All()) if (c && c->Folk) tribes.push_back(c->Folk);
		if (host.Alone && std::find(tribes.begin(), tribes.end(), host.Alone) == tribes.end()) tribes.push_back(host.Alone);
		for (const Tribe* tribe : tribes)
		{
			if (glm::distance(tribe->Config.Economy.Camp, at) < kCampClear) return "a camp";
			if (tribe->Trails().Ready() && tribe->Trails().TierAt(at, tribe->Config.Trails) != TrailTier::None) return "a path";
			// the works the player marked and has not finished (level, clear, forest: a seedling there would stand in their way)
			for (const auto& [name, zone] : tribe->Works().All())
				if (!zone.Done && zone.Outline.size() >= 3 && InsideOutline(zone.Outline, at)) return "a work";
		}
		Taken(entities, gameplay, host);
		const GroundRect want{ at, glm::vec2(0.75f), 0.0f, "a seedling" };
		for (const GroundRect& r : m_Taken)
			if (GroundOverlaps(want, r)) return r.What;
		// the world's own trails (the generator's "path" mask, when its graph made one; on the tread, as StartSites reads it)
		if (world->PathField.N > 1 && world->PathField.Sample(at.x, at.y) > 0.5f) return "a path";
		// any resource node within the spacing (a tree, a stump, a young tree, a bush...)
		Refresh(entities, gameplay, m_ForceRefresh);
		for (int j = CellOf(at.y - spacing); j <= CellOf(at.y + spacing); ++j)
			for (int i = CellOf(at.x - spacing); i <= CellOf(at.x + spacing); ++i)
				if (const auto it = m_Grid.find(CellKey(i, j)); it != m_Grid.end())
					for (const auto& [p, name] : it->second)
						if (glm::distance(p, at) < spacing && *name != ignore) return "a node";
		// the world's own trees and rocks (a rock by its size too)
		Props(host);
		for (int j = CellOf(at.y - spacing - 2.0f); j <= CellOf(at.y + spacing + 2.0f); ++j)
			for (int i = CellOf(at.x - spacing - 2.0f); i <= CellOf(at.x + spacing + 2.0f); ++i)
				if (const auto it = m_Props.find(CellKey(i, j)); it != m_Props.end())
					for (const int k : it->second)
					{
						const bool tree = k >= 0;
						const size_t index = tree ? static_cast<size_t>(k) : static_cast<size_t>(-1 - k);
						const glm::vec3& p = tree ? world->Trees[index].Position : world->Rocks[index].Position;
						const float reach = spacing + (tree ? 0.0f : std::min(2.0f, 0.5f * world->Rocks[index].Scale));
						if (glm::distance(glm::vec2(p.x, p.z), at) >= reach) continue;
						const std::string name = (tree ? "Tree " : "Rock ") + std::to_string(index + 1);
						if (!host.Stands || host.Stands(name)) return tree ? "a tree of the world" : "a rock of the world";
					}
		return {};
	}

	bool ForestSeeding::Drop(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, const Seeder& tree, uint64_t roll)
	{
		if (!host.Nodes || !host.World || !host.World->TerrainRef) return false;
		const ResourceNodeDef& def = *tree.Def;
		const auto seedIt = host.Nodes->find(def.SeedNode);
		if (seedIt == host.Nodes->end()) return false;
		const ResourceNodeDef& seed = seedIt->second;
		glm::vec2 from;
		int variant = -1;
		std::string parent;
		if (!Parent(entities, gameplay, tree, from, variant, parent)) return false;
		++m_Stats.Rolls;
		// where it falls: anywhere on the ring between the spacing and the radius, as much on each square metre of it
		const float s = def.SeedSpacing, r = def.SeedRadius;
		const float angle = 2.0f * kPi * static_cast<float>(Unit(DeriveSeed(roll, "angle")));
		const float dist = std::sqrt(s * s + static_cast<float>(Unit(DeriveSeed(roll, "far"))) * (r * r - s * s));
		const glm::vec2 at = from + dist * glm::vec2(std::cos(angle), std::sin(angle));
		if (const std::string why = Why(entities, gameplay, host, at, s, seed); !why.empty()) { ++m_Stats.Refused[why]; return false; }
		ResourceSpot spot;
		spot.Node = seed.Id;
		spot.Position = glm::vec3(at.x, host.World->TerrainRef->GetHeight(at.x, at.y), at.y);
		spot.Yaw = 360.0f * static_cast<float>(Unit(DeriveSeed(roll, "yaw")));
		spot.Scale = 0.4f + 0.2f * static_cast<float>(Unit(DeriveSeed(roll, "size")));   // (as a seedling planted by hand: Earthworks)
		spot.Variant = variant;
		if (m_Next <= 0)   // the first number free: after a load the sown nodes are in the scene already
		{
			m_Next = 1;
			const std::string prefix = kPrefix;
			for (const std::string& n : gameplay.Names())
				if (n.rfind(prefix, 0) == 0)
					if (const size_t space = n.rfind(' '); space != std::string::npos) m_Next = std::max(m_Next, std::atoi(n.c_str() + space + 1) + 1);
		}
		const bool gridCurrent = m_GridWorld == &gameplay && m_GridRevision == gameplay.Revision();   // (it is put in the grid anyway: a grid made before still holds the rest)
		EntityId made = NullEntity;
		for (int k = 0; k < 64 && made == NullEntity; ++k) made = BuildNodeAt(entities, spot, seed, m_Next++, kPrefix);
		Entity* e = entities.Find(made);
		if (!e || !e->Gameplay) return false;
		if (!seed.GrowsInto.empty()) ResourceSystem::Plant(*e, variant);   // (it grows as one planted: a young tree, then a tree of the parent's kind)
		AbilitySystemComponent* a = gameplay.Create(e->Name);
		a->FromComponent(*e->Gameplay);
		// the grid knows it at once (the next seed of this call is not to fall on it, and the grid is not made again for it)
		m_Where[e->Name] = at;
		if (m_GridWorld == &gameplay)
		{
			m_Grid[CellKey(CellOf(at.x), CellOf(at.y))].push_back({ at, &m_Where.find(e->Name)->first });
			if (gridCurrent) m_GridRevision = gameplay.Revision();
		}
		++m_Stats.Sown;
		char line[256];
		std::snprintf(line, sizeof line, "%s at %.1f %.1f by %s", e->Name.c_str(), static_cast<double>(at.x), static_cast<double>(at.y), parent.c_str());
		m_Last.push_back(line);
		if (m_Last.size() > kKept) m_Last.erase(m_Last.begin());
		return true;
	}

	int ForestSeeding::Update(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, double clock, float rate)
	{
		const auto t0 = std::chrono::steady_clock::now();
		++m_Stats.Calls;
		const long long made0 = m_Stats.ListsMade + m_Stats.GridsMade;
		m_TakenRead = false;
		m_Now = clock;
		m_ForceRefresh = false;
		int made = 0;
		const double daySeconds = static_cast<double>(DefaultDaySeconds());
		const long long day = static_cast<long long>(std::floor(clock / daySeconds));
		const double part = clock / daySeconds - static_cast<double>(day);
		const std::vector<Seeder>& trees = Seeders(gameplay, host, false);   // (not asked again in the call: a seedling made does not change it under the loop)
		const size_t n = trees.size();
		const size_t target = std::min(n, static_cast<size_t>(static_cast<double>(n) * part));
		m_Cursor = std::min(m_Cursor, n);
		// the slots passed since the last call: this day's from the cursor, and the rest of the day before when the day turned (a longer jump, a
		// load or the first call only sets the cursor: its days are not sown)
		auto visit = [&](size_t from, size_t to, long long d)
		{
			for (size_t i = from; i < to; ++i)
			{
				++m_Stats.Visits;
				const Seeder& tree = trees[i];
				const float chance = tree.Def->SeedPerDay * rate;
				if (chance <= 0.0f) continue;
				const uint64_t roll = RollOf(tree, "sow", static_cast<uint64_t>(d));
				if (Unit(roll) >= static_cast<double>(chance)) continue;
				made += Drop(entities, gameplay, host, tree, roll) ? 1 : 0;
			}
		};
		if (m_Day >= 0 && day == m_Day) visit(m_Cursor, target, day);
		else if (m_Day >= 0 && day == m_Day + 1) { visit(m_Cursor, n, m_Day); visit(0, target, day); }
		m_Day = day;
		m_Cursor = target;
		const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
		m_Stats.Microseconds += us;
		m_Stats.MostMicroseconds = std::max(m_Stats.MostMicroseconds, us);
		if (m_Stats.ListsMade + m_Stats.GridsMade == made0)
		{
			++m_Stats.SteadyCalls;
			m_Stats.SteadyMicroseconds += us;
			m_Stats.MostSteady = std::max(m_Stats.MostSteady, us);
		}
		return made;
	}

	int ForestSeeding::Sow(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, float growth)
	{
		m_TakenRead = false;
		if (!(growth > 0.0f)) return 0;
		m_ForceRefresh = true;   // (a big step at once: the grid and the list as the scene is now)
		const double days = static_cast<double>(growth) / static_cast<double>(DefaultDaySeconds());
		const std::vector<Seeder>& trees = Seeders(gameplay, host, true);
		const uint64_t call = ++m_Bulk;
		int made = 0;
		for (const Seeder& tree : trees)
		{
			++m_Stats.Visits;
			const double expected = static_cast<double>(tree.Def->SeedPerDay) * days;
			const uint64_t h = RollOf(tree, "bulk", call);
			const int count = static_cast<int>(std::floor(expected)) + (Unit(h) < expected - std::floor(expected) ? 1 : 0);
			for (int k = 0; k < count; ++k) made += Drop(entities, gameplay, host, tree, DeriveSeed(h, "seed", static_cast<uint64_t>(k + 1))) ? 1 : 0;
		}
		return made;
	}

	ForestSeeding::Outlook ForestSeeding::Expect(EntityWorld& entities, GameplayWorld& gameplay, const Host& host, const glm::vec2& centre, float radius)
	{
		Outlook out;
		out.GrowthDays = GrowthDaysPerYear();
		// the part of a tree's ring (spacing..radius) inside the circle: 64 points spread evenly over the ring's area
		auto inside = [&](const glm::vec2& at, const ResourceNodeDef& def)
		{
			const float s = def.SeedSpacing, r = def.SeedRadius;
			if (glm::distance(at, centre) > radius + r) return 0.0f;
			int in = 0;
			constexpr int kSamples = 64;
			for (int k = 0; k < kSamples; ++k)
			{
				const float u = (static_cast<float>(k % 8) + 0.5f) / 8.0f, v = (static_cast<float>(k / 8) + 0.5f) / 8.0f;
				const float d = std::sqrt(s * s + v * (r * r - s * s));
				const glm::vec2 p = at + d * glm::vec2(std::cos(2.0f * kPi * u), std::sin(2.0f * kPi * u));
				in += glm::distance(p, centre) <= radius ? 1 : 0;
			}
			return static_cast<float>(in) / static_cast<float>(kSamples);
		};
		m_ForceRefresh = true;
		for (const Seeder& tree : Seeders(gameplay, host, true))
		{
			glm::vec2 at;
			int variant = -1;
			std::string name;
			if (!Parent(entities, gameplay, tree, at, variant, name)) continue;
			const float f = inside(at, *tree.Def);
			if (f <= 0.0f) continue;
			++out.Trees;
			out.SeedsPerYear += tree.Def->SeedPerDay * out.GrowthDays * f;
		}
		return out;
	}
}
