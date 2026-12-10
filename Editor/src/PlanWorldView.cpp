// A large world's plan walked in 3D: its chunks round the camera, built on worker threads (see PlanWorldView.h).
#include "PlanWorldView.h"
#include "GB/Log.h"
#include "GB/Visual/ProcMesh.h"
#include "GB/World/Plan/WorldPlanImage.h"
#include "GB/World/Water/WaterPresets.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>

namespace GB::Editor
{
	PlanWorldView::~PlanWorldView()
	{
		for (auto& [k, c] : m_Resident) if (c.Pending.valid()) c.Pending.wait();   // (a build in course reads the plan: it ends first)
	}

	std::string PlanWorldView::Open(const std::string& assetRoot, uint32_t seed, float km, Scene& scene)
	{
		Close(scene);
		auto catalog = std::make_shared<WorldBiomeCatalog>();
		if (const std::string error = LoadWorldBiomesFile(assetRoot + "/data/world/biomes.json", *catalog); !error.empty()) return error;
		WorldPlanDesc pd;
		pd.Seed = seed;
		pd.Size = km * 1000.0f;
		ScalePlanShapes(pd);
		const auto t0 = std::chrono::steady_clock::now();
		m_Plan = std::make_shared<WorldPlan>(BuildWorldPlan(pd, *catalog));
		m_Catalog = std::move(catalog);
		m_Seed = seed;
		m_Km = km;
		m_Play = PlaySite();
		GB_CLIENT_INFO("plan world: seed {} of {} km built in {:.0f} ms ({} chunks a side)", seed, km,
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), ChunksPerSide(*m_Plan, m_Chunks));
		// the sea at the plan's level, under every chunk, following the camera
		m_Sea = std::make_unique<WaterSurface>(12000.0f, 384);
		m_Sea->Params = DefaultWaterLook().Sea;
		return {};
	}

	void PlanWorldView::Close(Scene& scene)
	{
		for (WaterSurface* w : m_Added) scene.Water.erase(std::remove(scene.Water.begin(), scene.Water.end(), w), scene.Water.end());
		m_Added.clear();
		for (auto& [k, c] : m_Resident) if (c.Pending.valid()) c.Pending.wait();
		m_Resident.clear();
		m_Trees.clear();
		m_TreesFar.clear();
		m_TreeIds.clear();
		m_TreesGpu.reset();
		m_Sea.reset();
		m_Map.reset();
		m_RockCache.clear();
		m_NomadVillages.clear();
		m_TestVillages.clear();
		m_VillageLayouts.clear();
		m_VillageMeshes.clear();
		m_Desc.Villages.reset();
		m_PartMs[0] = m_PartMs[1] = m_PartMs[2] = 0.0;
		m_Plan.reset();
		m_Catalog.reset();
		m_TotalMs = 0.0;
		m_Built = 0;
	}

	void PlanWorldView::SetPlay(const PlaySite& site)
	{
		m_Play = site;
		for (auto it = m_Resident.begin(); it != m_Resident.end();)   // (a chunk the map covers now is the map's: dropped)
		{
			if (m_Play.Covers(it->second.Key) && !it->second.Pending.valid()) it = m_Resident.erase(it);
			else ++it;
		}
	}

	float PlanWorldView::Distance(const Chunk& c, glm::vec2 cameraWorld) const
	{
		const glm::vec2 d = glm::max(glm::abs(cameraWorld - c.Centre) - glm::vec2(0.5f * m_Chunks.Size), glm::vec2(0.0f));
		return glm::length(d);
	}

	float PlanWorldView::GroundAt(float x, float z) const
	{
		return m_Plan ? ChunkGroundAt(*m_Plan, m_Chunks, ToWorld({ x, 0.0f, z })) : 0.0f;
	}

	bool PlanWorldView::Drawn(ChunkKey key, int lod) const
	{
		const auto it = m_Resident.find({ key.Packed(), lod });
		return it != m_Resident.end() && it->second.Ready();
	}

	void PlanWorldView::Update(const glm::vec3& camera)
	{
		if (!m_Plan) return;
		const glm::vec2 eye = ToWorld(camera);
		// chunks built before the villages' ground changed: dropped once their build is done (then built again as any other wanted)
		for (auto it = m_Resident.begin(); it != m_Resident.end();)
		{
			Chunk& c = it->second;
			if (c.Stale && c.Pending.valid() && c.Pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) c.Pending.get();
			if (c.Stale && !c.Pending.valid()) it = m_Resident.erase(it);
			else ++it;
		}
		// done builds: uploaded a few a frame (the GPU's part is on this thread)
		int uploads = 0;
		for (auto& [k, c] : m_Resident)
		{
			if (!c.Pending.valid() || c.Pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
			if (uploads >= UploadsPerFrame) break;
			c.World = c.Pending.get();
			Upload(c);
			++uploads;
		}
		// what goes (not while its build runs: it is waited for at the next update): a near one past DropRadius once its far one is up, a far one
		// past FarDrop or once its near one is up, any the map played covers
		for (auto it = m_Resident.begin(); it != m_Resident.end();)
		{
			Chunk& c = it->second;
			const float d = Distance(c, eye);
			const bool go = m_Play.Covers(c.Key) || (c.Lod == 0 ? d > DropRadius && Drawn(c.Key, 1) : d > FarDrop || Drawn(c.Key, 0));
			if (!c.Pending.valid() && go) it = m_Resident.erase(it);
			else ++it;
		}
		// wanted ones start, the nearest first, a few at once: near ones within LoadRadius, far ones within FarRadius (where no near one stands)
		int running = 0;
		for (const auto& [k, c] : m_Resident) running += c.Pending.valid() ? 1 : 0;
		if (running >= Workers) return;
		const int side = ChunksPerSide(*m_Plan, m_Chunks);
		const ChunkKey at = ChunkKeyAt(*m_Plan, m_Chunks, eye);
		const int reach = static_cast<int>(std::ceil(FarRadius / m_Chunks.Size)) + 1;
		struct Want { float D; ChunkKey Key; int Lod; };
		std::vector<Want> want;
		for (int z = at.Z - reach; z <= at.Z + reach; ++z)
			for (int x = at.X - reach; x <= at.X + reach; ++x)
			{
				const ChunkKey key{ x, z };
				if (x < 0 || z < 0 || x >= side || z >= side || m_Play.Covers(key)) continue;
				Chunk probe;
				probe.Centre = ChunkCentre(*m_Plan, m_Chunks, key);
				const float d = Distance(probe, eye);
				const int lod = d <= LoadRadius ? 0 : d <= FarRadius ? 1 : -1;
				if (lod < 0 || m_Resident.count({ key.Packed(), lod })) continue;
				if (lod == 1 && m_Resident.count({ key.Packed(), 0 })) continue;   // (its near one is there or coming)
				want.push_back({ d + (lod == 1 ? 600.0f : 0.0f), key, lod });   // (the near ones first)
			}
		std::sort(want.begin(), want.end(), [](const Want& a, const Want& b) { return a.D != b.D ? a.D < b.D : a.Key.Packed() < b.Key.Packed(); });
		for (const Want& w : want)
		{
			if (running >= Workers) break;
			Chunk& c = m_Resident[{ w.Key.Packed(), w.Lod }];
			c.Key = w.Key;
			c.Lod = w.Lod;
			c.Centre = ChunkCentre(*m_Plan, m_Chunks, w.Key);
			std::shared_ptr<const WorldPlan> plan = m_Plan;
			std::shared_ptr<const WorldBiomeCatalog> catalog = m_Catalog;
			const ChunkDesc chunks = m_Chunks;
			PlanWorldDesc desc = m_Desc;
			if (w.Lod == 1) { desc.Resolution = FarResolution; desc.TreeShare = 0.0f; desc.MeshDetail = 0.0f; desc.SurfaceMap = FarSurfaceMap; }
			const ChunkKey key = w.Key;
			c.Pending = std::async(std::launch::async, [plan, catalog, chunks, key, desc]()
			{
				auto world = std::make_unique<GeneratedWorld>(BuildPlanChunkWorld(*plan, *catalog, chunks, key, desc));
				if (world->TerrainPtr && !world->TerrainPtr->HasRenderData()) world->TerrainPtr->PrepareRenderData();   // (the CPU half of the upload, here)
				return world;
			});
			++running;
		}
	}

	void PlanWorldView::Upload(Chunk& c)
	{
		const auto t0 = std::chrono::steady_clock::now();
		GeneratedWorld& w = *c.World;
		c.Ground = std::move(w.TerrainPtr);
		if (!c.Ground) return;
		c.Gpu = std::make_unique<TerrainGpu>(*c.Ground);
		const auto t1 = std::chrono::steady_clock::now();
		const glm::vec3 off = ToLocal(c.Centre);
		// its water: the lakes (not the sea: one sea runs under every chunk) and the rivers, moved to where the chunk stands
		const WaterLook look = DefaultWaterLook();
		for (const LakeBody* lake : c.Ground->Water().Lakes())
			if (!lake->Sea)
				if (auto s = MakeLakeSurface(*lake, look)) { s->Position += off; c.Water.push_back(std::move(s)); }
		if (auto r = MakeRiverSurface(c.Ground->Water(), look)) { r->Position += off; c.Water.push_back(std::move(r)); }
		for (auto& r : MakeMoreRiverSurfaces(c.Ground->Water(), look)) { r->Position += off; c.Water.push_back(std::move(r)); }
		const auto t2 = std::chrono::steady_clock::now();
		// its rocks (near chunks only: a far one draws none), each recipe made once for every chunk that has it
		if (c.Lod == 0)
			for (const RockParams& rp : w.RockRecipes)
			{
				uint64_t key = rp.Seed;
				for (const float v : { rp.Size, rp.Stretch.x, rp.Stretch.y, rp.Stretch.z, rp.Roughness, rp.Frequency, rp.Facets, rp.Strata, rp.Color.r, rp.Color.g, rp.Color.b, rp.Moss, rp.Sand })
				{
					uint32_t bits = 0;
					std::memcpy(&bits, &v, sizeof bits);
					key = (key ^ bits) * 1099511628211ull;
				}
				key = (key ^ static_cast<uint64_t>(rp.Detail)) * 1099511628211ull;
				std::shared_ptr<RockGpu>& made = m_RockCache[key];
				if (!made) made = RocksGpu::Create(rp);
				c.Rocks.push_back(made);
			}
		// the trees: every chunk of the plan has the same recipes (the continent's kit), uploaded once
		if (m_Trees.empty() && !w.TreeRecipes.empty())
		{
			m_TreesGpu = std::make_unique<TreesGpu>();
			for (const TreeParams& tp : w.TreeRecipes)
			{
				m_Trees.push_back(m_TreesGpu->Create(tp));
				TreeParams far = tp;
				far.Detail = 0;
				m_TreesFar.push_back(m_TreesGpu->Create(far));
			}
			m_TreeIds = w.TreeSpeciesIds;
		}
		if (w.TreeSpeciesIds != m_TreeIds)
			GB_CLIENT_WARN("plan world: chunk {} {} has other tree recipes ({}): its trees are not drawn", c.Key.X, c.Key.Z, w.TreeRecipes.size());
		else c.TreeSpots = std::move(w.Trees);
		if (c.Lod == 0 && Species) c.Herds = PlanHerdsFor(w, *Species, c.Key.Packed());   // (its grazing herds, where their habitat is)
		if (c.Lod == 0) c.RockSpots = std::move(w.Rocks);
		c.World.reset();   // (its fields, its plan ground and its undergrowth: hundreds of chunks would hold gigabytes)
		const auto t3 = std::chrono::steady_clock::now();
		auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
		m_PartMs[0] += ms(t0, t1); m_PartMs[1] += ms(t1, t2); m_PartMs[2] += ms(t2, t3);
		c.BuildMs = ms(t0, t3);
		m_TotalMs += c.BuildMs;
		++m_Built;
	}

	void PlanWorldView::AddToScene(Scene& scene, const glm::vec3& camera)
	{
		for (WaterSurface* w : m_Added) scene.Water.erase(std::remove(scene.Water.begin(), scene.Water.end(), w), scene.Water.end());
		m_Added.clear();
		if (!m_Plan) return;
		if (m_Sea)
		{
			m_Sea->Position = { std::round(camera.x / 64.0f) * 64.0f, 0.0f, std::round(camera.z / 64.0f) * 64.0f };
			const float half = 0.5f * m_Play.Size;   // (the map played on draws its own sea)
			m_Sea->Hole = m_Play.Size > 0.0f ? glm::vec4(-half, -half, half, half) : glm::vec4(1.0f, 1.0f, -1.0f, -1.0f);
			scene.Water.push_back(m_Sea.get());
			m_Added.push_back(m_Sea.get());
		}
		const glm::vec2 eye(camera.x, camera.z);
		const double time = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_Start).count();
		m_HerdsDrawn = 0;
		for (const auto& [k, c] : m_Resident)
		{
			if (!c.Ready() || (c.Lod == 1 && Drawn(c.Key, 0))) continue;   // (a far one under its near one: not drawn twice)
			const glm::vec3 off = ToLocal(c.Centre);
			c.Gpu->AddToScene(scene, glm::translate(glm::mat4(1.0f), off));
			for (const auto& s : c.Water) { scene.Water.push_back(s.get()); m_Added.push_back(s.get()); }
			const float near = glm::length(glm::max(glm::abs(eye - glm::vec2(off.x, off.z)) - glm::vec2(0.5f * m_Chunks.Size), glm::vec2(0.0f)));
			// the trees: all of them to TreeReach; past it to ThinReach one in ThinEvery, their far look a little bigger (the wood thins out into
			// the terrain's colours instead of ending at a line)
			const float reach = std::max({ TreeReach, ThinReach, SparseReach });
			std::vector<int> villages;   // the villages whose clearing or fields reach into this chunk
			for (size_t v = 0; v < m_VillageMeshes.size(); ++v)
			{
				const glm::vec2 d = glm::max(glm::abs(m_VillageMeshes[v].Centre - c.Centre) - glm::vec2(0.5f * m_Chunks.Size), glm::vec2(0.0f));
				if (glm::length(d) < m_VillageMeshes[v].Extent) villages.push_back(static_cast<int>(v));
			}
			if (near < reach)
				for (size_t i = 0; i < c.TreeSpots.size(); ++i)
				{
					const TreePlacement& t = c.TreeSpots[i];
					const glm::vec3 p = t.Position + off;
					const float d = glm::distance(glm::vec2(p.x, p.z), eye);
					if (d > reach || t.Variant < 0 || static_cast<size_t>(t.Variant) >= m_Trees.size()) continue;
					const bool thin = d > TreeReach, sparse = d > ThinReach;
					if (sparse && (SparseEvery <= 0 || i % static_cast<size_t>(SparseEvery) != 0)) continue;
					else if (!sparse && thin && (ThinEvery <= 0 || i % static_cast<size_t>(ThinEvery) != 0)) continue;
					if (!villages.empty() && InClearing(c.Centre + glm::vec2(t.Position.x, t.Position.z), static_cast<uint32_t>(i), villages)) continue;
					const float scale = sparse ? 1.35f * t.Scale : thin ? 1.15f * t.Scale : t.Scale;
					(d > 70.0f ? m_TreesFar : m_Trees)[static_cast<size_t>(t.Variant)]->AddToScene(scene, p, t.Yaw, scale, reach);
				}
			if (near < FaunaReach && !c.Herds.empty()) AddHerds(scene, c, off, eye, time);
			if (near < RockReach)
				for (const RockPlacement& r : c.RockSpots)
				{
					const glm::vec3 p = r.Position + off;
					if (glm::distance(glm::vec2(p.x, p.z), eye) > RockReach || r.Variant < 0 || static_cast<size_t>(r.Variant) >= c.Rocks.size()) continue;
					if (!villages.empty() && OnVillageGround(c.Centre + glm::vec2(r.Position.x, r.Position.z), villages)) continue;   // (none in a hamlet, on a field or a track)
					c.Rocks[static_cast<size_t>(r.Variant)]->AddToScene(scene, p, r.Yaw, r.Scale, 0.12f * r.Scale);
				}
		}
		AddVillages(scene, eye);
	}

	// The herds of a near chunk: each animal at its place of the moment (PlanHerdAnimal) on the chunk's ground, with the ecology's own body of
	// its species (Ecology.cpp, EcologySystem::Make: a quadruped's or a rabbit's spheres and boxes).
	void PlanWorldView::AddHerds(Scene& scene, const Chunk& c, const glm::vec3& off, glm::vec2 eye, double time)
	{
		if (!c.Ground || !Species) return;
		if (!m_Sphere) m_Sphere = std::make_unique<Mesh>(Mesh::CreateSphere(0.5f, 12, 6));
		if (!m_Cube) m_Cube = std::make_unique<Mesh>(Mesh::CreateCube(1.0f));
		for (const PlanHerd& h : c.Herds)
		{
			const auto sp = Species->find(h.Species);
			if (sp == Species->end()) continue;
			const bool quadruped = sp->second.Body == "quadruped";
			for (int i = 0; i < h.Count; ++i)
			{
				const PlanAnimal a = PlanHerdAnimal(h, i, time);
				const glm::vec3 p(a.Position.x + off.x, 0.0f, a.Position.y + off.z);
				if (glm::distance(glm::vec2(p.x, p.z), eye) > FaunaReach) continue;
				const glm::mat4 base = glm::rotate(glm::translate(glm::mat4(1.0f), { p.x, c.Ground->GetHeight(a.Position.x, a.Position.y) + off.y, p.z }), a.Yaw, glm::vec3(0, 1, 0));
				const float k = h.Size;
				auto part = [&](const Mesh* mesh, glm::vec3 at, glm::vec3 size, glm::vec3 color)
				{
					RenderObject o;
					o.MeshPtr = mesh;
					o.Transform = base * glm::translate(glm::mat4(1.0f), at * k) * glm::scale(glm::mat4(1.0f), size * k);   // (a unit primitive scaled to the part, as Ecology.cpp's Part)
					o.BoundingRadius = 0.6f * k;
					o.MaxDistance = FaunaReach + 20.0f;
					o.Mat.Albedo = color;
					o.Mat.Roughness = 0.9f;
					scene.Objects.push_back(std::move(o));
				};
				const glm::vec3 fur = h.Color;
				if (quadruped)
				{
					part(m_Sphere.get(), { 0.0f, 0.38f, 0.0f }, { 0.3f, 0.28f, 0.7f }, fur);
					part(m_Sphere.get(), { 0.0f, 0.52f, 0.4f }, { 0.22f, 0.2f, 0.24f }, fur);
					part(m_Sphere.get(), { 0.0f, 0.48f, 0.55f }, { 0.09f, 0.08f, 0.16f }, fur * 0.8f);
					for (int leg = 0; leg < 4; ++leg)
						part(m_Cube.get(), { leg % 2 ? 0.1f : -0.1f, 0.13f, leg < 2 ? 0.22f : -0.22f }, { 0.06f, 0.26f, 0.06f }, fur * 0.5f);
					part(m_Sphere.get(), { 0.0f, 0.4f, -0.45f }, { 0.12f, 0.12f, 0.32f }, { 0.95f, 0.95f, 0.92f });
				}
				else
				{
					part(m_Sphere.get(), { 0.0f, 0.22f, 0.0f }, { 0.3f, 0.26f, 0.45f }, fur);
					part(m_Sphere.get(), { 0.0f, 0.34f, 0.24f }, { 0.2f, 0.18f, 0.2f }, fur);
					part(m_Cube.get(), { -0.05f, 0.52f, 0.22f }, { 0.04f, 0.2f, 0.06f }, fur);
					part(m_Cube.get(), { 0.05f, 0.52f, 0.22f }, { 0.04f, 0.2f, 0.06f }, fur);
				}
				++m_HerdsDrawn;
			}
		}
	}

	std::string PlanWorldView::HerdsNear(glm::vec2 eye, int most) const
	{
		std::vector<std::pair<float, std::string>> found;
		for (const auto& [k, c] : m_Resident)
		{
			if (!c.Ready()) continue;
			const glm::vec3 off = ToLocal(c.Centre);
			for (const PlanHerd& h : c.Herds)
			{
				const glm::vec2 at(h.Home.x + off.x, h.Home.y + off.z);
				char line[128];
				std::snprintf(line, sizeof line, "%s x%d at %.0f %.0f", h.Species.c_str(), h.Count, static_cast<double>(at.x), static_cast<double>(at.y));
				found.emplace_back(glm::distance(at, eye), line);
			}
		}
		std::sort(found.begin(), found.end());
		std::string out;
		for (int i = 0; i < most && i < static_cast<int>(found.size()); ++i) out += (out.empty() ? "" : "\n") + found[static_cast<size_t>(i)].second;
		return out.empty() ? std::string("no herds in the chunks round here") : out;
	}

	const Texture2D* PlanWorldView::MapTexture()
	{
		if (!m_Plan) return nullptr;
		if (!m_Map) m_Map = std::make_unique<Texture2D>(RenderWorldPlan(*m_Plan, *m_Catalog, 1), TextureEncoding::SRGB);
		return m_Map.get();
	}

	glm::vec2 PlanWorldView::MapToWorld(glm::vec2 uv) const
	{
		return m_Plan ? m_Plan->Min + uv * (static_cast<float>(m_Plan->N) * m_Plan->Desc.Cell) : glm::vec2(0.0f);
	}

	glm::vec2 PlanWorldView::WorldToMap(glm::vec2 world) const
	{
		return m_Plan ? (world - m_Plan->Min) / (static_cast<float>(m_Plan->N) * m_Plan->Desc.Cell) : glm::vec2(0.0f);
	}

	std::string PlanWorldView::Status() const
	{
		if (!m_Plan) return "plan world: closed";
		int ready = 0, pending = 0, far = 0;
		size_t trees = 0, herds = 0;
		for (const auto& [k, c] : m_Resident)
		{
			ready += c.Ready() ? 1 : 0;
			far += c.Ready() && c.Lod == 1 ? 1 : 0;
			pending += c.Pending.valid() ? 1 : 0;
			trees += c.TreeSpots.size();
			herds += c.Herds.size();
		}
		char text[512];
		std::snprintf(text, sizeof text, "plan world: seed %u, %.0f km (%d chunks a side); playing at %.0f %.0f (%d x %d chunks of %.0f m); %d chunks drawn (%d far), %d building, %zu trees; %d built, %.0f ms upload each (terrain %.0f, water %.0f, rocks and trees %.0f; %zu rocks made)",
			m_Seed, static_cast<double>(m_Km), ChunksPerSide(*m_Plan, m_Chunks), static_cast<double>(m_Play.Site.x), static_cast<double>(m_Play.Site.y), m_Play.Chunks, m_Play.Chunks,
			static_cast<double>(m_Chunks.Size), ready, far, pending, trees, m_Built, m_Built ? m_TotalMs / m_Built : 0.0,
			m_Built ? m_PartMs[0] / m_Built : 0.0, m_Built ? m_PartMs[1] / m_Built : 0.0, m_Built ? m_PartMs[2] / m_Built : 0.0, m_RockCache.size());
		return std::string(text) + "; " + std::to_string(herds) + " herds (" + std::to_string(m_HerdsDrawn) + " animals drawn); " + std::to_string(m_VillageMeshes.size())
			+ " villages (" + std::to_string(m_PeopleDrawn) + " people drawn)";
	}

	// ---- The villages of the nomad phase round the map played (LayVillage, NomadMap.h) ----

	namespace
	{
		float VillageUnit(uint64_t a, uint64_t b)
		{
			uint64_t x = a * 0x9E3779B97F4A7C15ull ^ (b + 0x632BE59BD9B4E019ull);
			x ^= x >> 31; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 29; x *= 0x94D049BB133111EBull; x ^= x >> 32;
			return static_cast<float>(x >> 40) / static_cast<float>(1ull << 24);
		}

		glm::mat4 PlaceAt(const glm::vec3& p, float yaw = 0.0f)
		{
			return glm::rotate(glm::translate(glm::mat4(1.0f), p), yaw, glm::vec3(0, 1, 0));
		}

		std::unique_ptr<Mesh> UploadMesh(const MeshData& m)
		{
			return m.Empty() ? nullptr : std::make_unique<Mesh>(m.Vertices, m.Indices);
		}
	}

	bool PlanWorldView::InPlay(glm::vec2 world) const
	{
		if (m_Play.Size <= 0.0f) return false;
		const glm::vec2 d = glm::abs(world - m_Play.Site);
		return d.x < 0.5f * m_Play.Size && d.y < 0.5f * m_Play.Size;
	}

	void PlanWorldView::SetVillages(std::vector<VillageLayout> villages)
	{
		m_NomadVillages = std::move(villages);
		LayVillageMeshes();
	}

	void PlanWorldView::SetTestVillages(std::vector<VillageLayout> villages)
	{
		m_TestVillages = std::move(villages);
		LayVillageMeshes();
	}

	void PlanWorldView::LayVillageMeshes()
	{
		m_VillageLayouts = m_NomadVillages;
		m_VillageLayouts.insert(m_VillageLayouts.end(), m_TestVillages.begin(), m_TestVillages.end());
		m_VillageMeshes.clear();
		if (!m_Plan) return;
		auto ground = [&](glm::vec2 w, bool* wet = nullptr)
		{
			uint8_t water = 0;
			const float h = ChunkGroundAt(*m_Plan, m_Chunks, w, &water);
			if (wet) *wet = water != 0;
			return h;
		};
		// what they make of the ground: the chunks they touch are built again with it
		auto marks = std::make_shared<PlanVillageGround>();
		for (const VillageLayout& v : m_VillageLayouts)
		{
			if (!v.Settled) continue;
			marks->Clearings.push_back({ v.Centre, v.Cleared, 0.6f * v.Cleared + 40.0f });
			for (const VillagePlot& f : v.Plots) marks->Fields.push_back(f.Corners);
			for (const auto& path : v.Paths)
				for (size_t k = 1; k < path.size(); ++k) marks->Tracks.push_back({ path[k - 1], path[k], 4.0f });
			for (const glm::vec2& h : v.Huts) marks->Yards.push_back({ h, 7.0f, 0.7f });
			marks->Yards.push_back({ v.Centre, 0.55f * v.Hamlet, 0.45f });
		}
		const PlanVillageGround none;
		const PlanVillageGround& before = m_Desc.Villages ? *m_Desc.Villages : none;
		if (!(before == *marks))
		{
			for (auto& [k, c] : m_Resident)
			{
				const glm::vec2 half(0.5f * m_Chunks.Size);
				if (before.Touches(c.Centre - half, c.Centre + half) || marks->Touches(c.Centre - half, c.Centre + half)) c.Stale = true;
			}
			m_Desc.Villages = marks->Clearings.empty() ? nullptr : std::shared_ptr<const PlanVillageGround>(marks);
		}
		const VisualLibrary* library = Visuals ? &Visuals->Library() : nullptr;
		auto has = [&](const char* id) { return library && library->Buildings.count(id) > 0; };
		for (size_t index = 0; index < m_VillageLayouts.size(); ++index)
		{
			const VillageLayout& v = m_VillageLayouts[index];
			if (!v.Settled) continue;
			VillageMesh vm;
			vm.Centre = v.Centre;
			vm.Cleared = v.Cleared;
			vm.Extent = std::max(v.Cleared + 0.6f * v.Cleared + 40.0f, v.Hamlet + 12.0f);
			vm.Layout = index;
			// (each thing in metres from the village's centre at the plan's height 0: drawn moved there)
			auto local = [&](glm::vec2 w, float y) { return glm::vec3(w.x - v.Centre.x, y, w.y - v.Centre.y); };
			auto level = [&](glm::vec2 p, float r)   // (the lowest ground under a footprint: no floor in the air on a slope)
			{
				return std::min({ ground(p), ground(p + glm::vec2(r, 0.0f)), ground(p - glm::vec2(r, 0.0f)), ground(p + glm::vec2(0.0f, r)), ground(p - glm::vec2(0.0f, r)) });
			};
			auto put = [&](const char* id, glm::vec2 p, float yaw, float r)
			{
				if (!has(id) || InPlay(p)) return;
				vm.Things.emplace_back(id, PlaceAt(local(p, level(p, r) - 0.05f), yaw));
			};
			// the huts, each with its door to the middle, and now and then a rack, a frame or a quern beside it
			static const char* const kYard[] = { "drying_rack", "smoking_rack", "hide_frame", "quern" };
			for (size_t h = 0; h < v.Huts.size(); ++h)
			{
				const glm::vec2 hut = v.Huts[h], toMiddle = v.Centre - hut;
				const float yaw = std::atan2(toMiddle.x, toMiddle.y);
				// (the house of its climate: a hide shelter on the tundra, now and then a longhouse among the taiga's huts)
				const bool tundra = v.Zone == ClimateZone::Tundra, hall = v.Zone == ClimateZone::Taiga && h % 3 == 1;
				put(tundra ? "shelter" : hall ? "longhouse" : "hut", hut, hall ? yaw + 1.5707963f : yaw, hall ? 3.6f : 2.0f);
				const float u = VillageUnit(static_cast<uint64_t>(v.Band) * 977 + 3, h);
				if (u < 0.4f)
				{
					const float side = (u < 0.2f ? 1.0f : -1.0f) * 4.5f;
					const glm::vec2 across = glm::normalize(glm::vec2(toMiddle.y, -toMiddle.x) + glm::vec2(1e-4f, 0.0f));
					put(kYard[static_cast<size_t>(u * 10.0f) % 4], hut + across * side + glm::normalize(toMiddle + glm::vec2(1e-4f, 0.0f)) * 2.0f, yaw, 1.0f);
				}
			}
			// the granary in the middle, the hearth beside it, a kiln and a forge with the skills
			if (v.Granary > 0.0f)
			{
				put("granary", v.Centre, 0.785398f * static_cast<float>(v.Band % 4), 1.5f);
				put("hearth", v.Centre + glm::vec2(5.5f, 3.0f), 0.0f, 1.2f);
				if (v.Kiln) put("kiln", v.Centre + glm::vec2(-1.0f, 9.0f), 0.0f, 1.0f);
				if (v.Furnace) put("forge", v.Centre + glm::vec2(-9.0f, -2.0f), 1.5707963f, 2.0f);
			}
			// the palisade: a section every 4 m along its line (no circle: LayVillage's outline of the huts), none in water, open at the gates
			if (v.Palisade && v.Wall.size() > 2)
			{
				const size_t n = v.Wall.size();
				float carried = 0.0f;
				for (size_t k = 0; k < n; ++k)
				{
					const glm::vec2 a = v.Wall[k], b = v.Wall[(k + 1) % n];
					const float len = glm::length(b - a);
					if (len < 1e-3f) continue;
					const glm::vec2 d = (b - a) / len;
					for (float s = carried; s < len; s += 4.0f)
					{
						const glm::vec2 p = a + d * (s + 2.0f);
						bool gate = false;
						for (const int g : v.Gates) gate = gate || glm::length(p - v.Wall[static_cast<size_t>(g)]) < 4.5f;
						bool wet = false;
						const float h = ground(p, &wet);
						if (gate || wet || InPlay(p) || !has("palisade")) continue;
						vm.Things.emplace_back("palisade", PlaceAt(local(p, h - 0.25f), std::atan2(-d.y, d.x)));
					}
					carried = std::fmod(carried - len, 4.0f);
					if (carried < 0.0f) carried += 4.0f;
				}
			}
			// the fields: each a sheet laid on the ground between its four corners (a vertex every 4 m or so), its texture's furrows along its
			// longer side; grouped by crop and one of three shades (a patchwork, not one colour)
			std::map<std::pair<int, int>, MeshData> sheets;
			for (size_t fi = 0; fi < v.Plots.size(); ++fi)
			{
				const VillagePlot& f = v.Plots[fi];
				for (const glm::vec2& q : f.Corners) vm.Extent = std::max(vm.Extent, glm::length(q - v.Centre) + 4.0f);
				if (InPlay(f.Centre)) continue;
				const int shade = static_cast<int>(VillageUnit(static_cast<uint64_t>(v.Band) * 31 + 7, fi) * 3.0f) % 3;
				MeshData& m = sheets[{ std::clamp(f.Crop, 0, 3), shade }];
				const glm::vec2 c0 = f.Corners[0], c1 = f.Corners[1], c2 = f.Corners[2], c3 = f.Corners[3];
				const float ls = 0.5f * (glm::length(c1 - c0) + glm::length(c2 - c3)), lt = 0.5f * (glm::length(c3 - c0) + glm::length(c2 - c1));
				const int ns = std::clamp(static_cast<int>(ls / 4.0f) + 1, 2, 24), nt = std::clamp(static_cast<int>(lt / 4.0f) + 1, 2, 24);
				const glm::vec2 alongDir = glm::normalize((ls >= lt ? (c1 - c0) : (c3 - c0)) + glm::vec2(1e-4f, 0.0f)), acrossDir(-alongDir.y, alongDir.x);
				const uint32_t first = static_cast<uint32_t>(m.Vertices.size());
				std::vector<glm::vec3> pos(static_cast<size_t>((ns + 1) * (nt + 1)));
				for (int j = 0; j <= nt; ++j)
					for (int i = 0; i <= ns; ++i)
					{
						const float s = static_cast<float>(i) / static_cast<float>(ns), t = static_cast<float>(j) / static_cast<float>(nt);
						const glm::vec2 w = glm::mix(glm::mix(c0, c1, s), glm::mix(c3, c2, s), t);
						// (over the highest ground round it: hummocks between the vertices stay under the sheet)
						const float top = std::max({ ground(w), ground(w + glm::vec2(2.0f, 0.0f)), ground(w - glm::vec2(2.0f, 0.0f)), ground(w + glm::vec2(0.0f, 2.0f)), ground(w - glm::vec2(0.0f, 2.0f)) });
						pos[static_cast<size_t>(j * (ns + 1) + i)] = local(w, top + 0.12f);
					}
				for (int j = 0; j <= nt; ++j)
					for (int i = 0; i <= ns; ++i)
					{
						auto at = [&](int ii, int jj) { return pos[static_cast<size_t>(std::clamp(jj, 0, nt) * (ns + 1) + std::clamp(ii, 0, ns))]; };
						glm::vec3 n = glm::cross(at(i, j + 1) - at(i, j - 1), at(i + 1, j) - at(i - 1, j));
						if (n.y < 0.0f) n = -n;
						Vertex vert{};
						vert.Position = at(i, j);
						vert.Normal = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0, 1, 0);
						const glm::vec2 w(vert.Position.x + v.Centre.x, vert.Position.z + v.Centre.y);
						vert.UV = { glm::dot(w, acrossDir) / 6.0f, glm::dot(w, alongDir) / 6.0f };   // (the furrows of tilled_soil run across v: along the field)
						m.Vertices.push_back(vert);
					}
				for (int j = 0; j < nt; ++j)
					for (int i = 0; i < ns; ++i)
					{
						const uint32_t a = first + static_cast<uint32_t>(j * (ns + 1) + i), b = a + 1, c = a + static_cast<uint32_t>(ns + 1), d = c + 1;
						// (wound so the sheet faces up whichever way round the corners go)
						const glm::vec3 up = glm::cross(m.Vertices[c].Position - m.Vertices[a].Position, m.Vertices[b].Position - m.Vertices[a].Position);
						if (up.y >= 0.0f) m.Indices.insert(m.Indices.end(), { a, c, b, b, c, d });
						else m.Indices.insert(m.Indices.end(), { a, b, c, b, d, c });
					}
			}
			static const float kShade[3] = { 0.86f, 1.0f, 1.12f };
			for (auto& [key, m] : sheets)
			{
				if (m.Empty()) continue;
				m.ComputeTangents();
				vm.Fields.push_back({ UploadMesh(m), key.first, kShade[key.second] });
			}
			m_VillageMeshes.push_back(std::move(vm));
		}
	}

	bool PlanWorldView::InClearing(glm::vec2 world, uint32_t salt, const std::vector<int>& near) const
	{
		for (const int index : near)
		{
			const VillageMesh& vm = m_VillageMeshes[static_cast<size_t>(index)];
			const float d = glm::length(world - vm.Centre);
			const float edge = 0.6f * vm.Cleared + 40.0f;   // (as the photo cuts them, RenderVillage)
			if (d < vm.Cleared) return true;
			if (d < vm.Cleared + edge)
			{
				const float t = (d - vm.Cleared) / edge;
				if (VillageUnit(salt, static_cast<uint64_t>(static_cast<int64_t>(world.x * 5.0f)) ^ static_cast<uint64_t>(static_cast<int64_t>(world.y * 11.0f))) >= t * t * (3.0f - 2.0f * t)) return true;
			}
			if (OnVillageGround(world, { index })) return true;
		}
		return false;
	}

	bool PlanWorldView::OnVillageGround(glm::vec2 world, const std::vector<int>& near) const
	{
		for (const int index : near)
		{
			const VillageMesh& vm = m_VillageMeshes[static_cast<size_t>(index)];
			const VillageLayout& v = m_VillageLayouts[vm.Layout];
			if (glm::length(world - v.Centre) < 1.9f * v.Hamlet + 14.0f) return true;   // (the hamlet: as long as LayVillage's stretch at the most)
			for (const VillagePlot& f : v.Plots)   // (a field)
				if (glm::length(world - f.Centre) < 3.0f * f.Half + 6.0f && f.Inside(world, 3.0f)) return true;
			for (const auto& path : v.Paths)   // (a track)
				for (size_t k = 1; k < path.size(); ++k)
				{
					const glm::vec2 e = path[k] - path[k - 1];
					const float s = std::clamp(glm::dot(world - path[k - 1], e) / std::max(glm::dot(e, e), 1e-4f), 0.0f, 1.0f);
					if (glm::length(world - (path[k - 1] + e * s)) < 4.0f) return true;
				}
		}
		return false;
	}

	namespace
	{
		// What a field looks like on a day of the year (day 0 the first of spring, NomadWorld::Season): dug earth through the winter and the
		// sowing, the green blade, the ripe crop in summer (grain gold, barley pale, pulses green), stubble after the harvest; fallow is weeds.
		const char* FieldMaterial(int crop, int day, glm::vec3& tint)
		{
			const int d = ((day % 365) + 365) % 365;
			tint = glm::vec3(1.0f);
			if (crop == 3) { tint = { 0.5f, 0.56f, 0.4f }; return "grass_dry"; }
			if (d < 35 || d >= 320) { tint = { 0.62f, 0.58f, 0.54f }; return "soil"; }
			if (d < 85) { tint = { 0.78f, 0.74f, 0.68f }; return "soil"; }
			if (d < 150) return "ear_green";
			if (d < 235) return crop == 0 ? "emmer" : crop == 1 ? "barley" : "legume_green";
			if (d < 290) { if (crop == 2) return "legume_dry"; tint = { 0.72f, 0.64f, 0.5f }; return "grass_dry"; }
			tint = { 0.7f, 0.66f, 0.6f };
			return "soil";
		}
	}

	void PlanWorldView::AddVillages(Scene& scene, glm::vec2 eye)
	{
		m_PeopleDrawn = 0;
		if (m_VillageMeshes.empty() || !m_Plan) return;
		if (!m_Sphere) m_Sphere = std::make_unique<Mesh>(Mesh::CreateSphere(0.5f, 12, 6));
		if (!m_Cube) m_Cube = std::make_unique<Mesh>(Mesh::CreateCube(1.0f));
		static const glm::vec3 kCloth[5] = { { 0.26f, 0.18f, 0.1f }, { 0.32f, 0.27f, 0.18f }, { 0.2f, 0.16f, 0.11f }, { 0.3f, 0.14f, 0.08f }, { 0.22f, 0.22f, 0.16f } };   // (undyed wool, linen, ochre: the light makes them twice as bright)
		for (const VillageMesh& vm : m_VillageMeshes)
		{
			const glm::vec3 at = ToLocal(vm.Centre);
			const float d = glm::distance(glm::vec2(at.x, at.z), eye);
			if (d > VillageReach + vm.Extent) continue;
			const glm::mat4 move = glm::translate(glm::mat4(1.0f), at);
			for (const auto& field : vm.Fields)
			{
				if (!field.Sheet) continue;
				glm::vec3 tint;
				const char* material = FieldMaterial(field.Crop, Day, tint);
				RenderObject o;
				o.MeshPtr = field.Sheet.get();
				o.Transform = move;
				o.BoundingRadius = vm.Extent + 10.0f;
				o.MaxDistance = VillageReach + vm.Extent;
				if (Visuals) o.Mat = Visuals->MaterialFor(material);
				else o.Mat.Albedo = glm::vec3(0.3f, 0.25f, 0.15f);
				o.Mat.Albedo *= tint * field.Bright * 0.72f;   // (a sheet seen from afar: the crop's shade between its stalks)
				o.Mat.WindSway = 0.0f;   // (a sheet: no sway)
				o.Mat.Pushable = false;
				scene.Objects.push_back(std::move(o));
			}
			if (Visuals)
				for (const auto& [id, where] : vm.Things)
				{
					const auto b = Visuals->Library().Buildings.find(id);
					if (b == Visuals->Library().Buildings.end() || b->second.Phases.empty()) continue;
					const glm::vec3 p = glm::vec3(where[3]) + at;
					if (glm::distance(glm::vec2(p.x, p.z), eye) > VillageReach) continue;
					Visuals->AddBuilding(id, static_cast<int>(b->second.Phases.size()) - 1, 1.0f, move * where, scene);
				}
			// its people, where VillagerAt has them at this hour
			if (d > PeopleReach + vm.Extent) continue;
			const VillageLayout& v = m_VillageLayouts[vm.Layout];
			const int people = std::min(v.People, 240);
			for (int i = 0; i < people; ++i)
			{
				const Villager p = VillagerAt(v, i, Day, Hour);
				if (!p.Visible || InPlay(p.Position)) continue;
				const glm::vec3 l = ToLocal(p.Position);
				if (glm::distance(glm::vec2(l.x, l.z), eye) > PeopleReach) continue;
				const float k = p.Child ? 0.62f : 1.0f;
				const glm::mat4 base = PlaceAt({ l.x, ChunkGroundAt(*m_Plan, m_Chunks, p.Position), l.z }, p.Yaw);
				const glm::vec3 cloth = kCloth[static_cast<size_t>(VillageUnit(static_cast<uint64_t>(v.Band), static_cast<uint64_t>(i)) * 5.0f) % 5];
				auto part = [&](const Mesh* mesh, glm::vec3 pos, glm::vec3 size, glm::vec3 color)
				{
					RenderObject o;
					o.MeshPtr = mesh;
					o.Transform = base * glm::translate(glm::mat4(1.0f), pos * k) * glm::scale(glm::mat4(1.0f), size * k);
					o.BoundingRadius = 1.0f * k;
					o.MaxDistance = PeopleReach + 20.0f;
					o.Mat.Albedo = color;
					o.Mat.Roughness = 0.9f;
					scene.Objects.push_back(std::move(o));
				};
				part(m_Cube.get(), { 0.0f, 0.95f, 0.0f }, { 0.42f, 0.7f, 0.26f }, cloth);                          // (the tunic)
				part(m_Cube.get(), { -0.1f, 0.32f, 0.0f }, { 0.13f, 0.64f, 0.14f }, { 0.18f, 0.13f, 0.09f });   // (the legs)
				part(m_Cube.get(), { 0.1f, 0.32f, 0.0f }, { 0.13f, 0.64f, 0.14f }, { 0.18f, 0.13f, 0.09f });
				part(m_Sphere.get(), { 0.0f, 1.5f, 0.0f }, { 0.26f, 0.3f, 0.26f }, { 0.34f, 0.22f, 0.15f });     // (the head)
				++m_PeopleDrawn;
			}
		}
	}

	std::string PlanWorldView::VillagesNear(glm::vec2 eye, int most) const
	{
		std::vector<std::pair<float, std::string>> found;
		for (const VillageMesh& vm : m_VillageMeshes)
		{
			const VillageLayout& v = m_VillageLayouts[vm.Layout];
			const glm::vec3 at = ToLocal(v.Centre);
			char line[160];
			std::snprintf(line, sizeof line, "band %d at %.0f %.0f: %zu huts, %zu plots, %d people%s", v.Band, static_cast<double>(at.x), static_cast<double>(at.z),
				v.Huts.size(), v.Plots.size(), v.People, v.Palisade ? ", a palisade" : "");
			found.emplace_back(glm::distance(glm::vec2(at.x, at.z), eye), line);
		}
		std::sort(found.begin(), found.end());
		std::string out;
		for (int i = 0; i < most && i < static_cast<int>(found.size()); ++i) out += (out.empty() ? "" : "\n") + found[static_cast<size_t>(i)].second;
		return out.empty() ? std::string("no villages round here") : out;
	}
}
