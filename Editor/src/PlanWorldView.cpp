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
		m_VillageLayouts = std::move(villages);
		m_VillageMeshes.clear();
		if (!m_Plan) return;
		auto ground = [&](glm::vec2 w, bool* wet = nullptr)
		{
			uint8_t water = 0;
			const float h = ChunkGroundAt(*m_Plan, m_Chunks, w, &water);
			if (wet) *wet = water != 0;
			return h;
		};
		for (size_t index = 0; index < m_VillageLayouts.size(); ++index)
		{
			const VillageLayout& v = m_VillageLayouts[index];
			if (!v.Settled) continue;
			VillageMesh vm;
			vm.Centre = v.Centre;
			vm.Cleared = v.Cleared;
			vm.Extent = std::max(v.Cleared + 0.6f * v.Cleared + 40.0f, v.Hamlet + 12.0f);
			vm.Layout = index;
			MeshData walls, roofs, wood, fields[4];
			// (each mesh in metres from the village's centre at the plan's height 0: drawn moved there)
			auto local = [&](glm::vec2 w, float y) { return glm::vec3(w.x - v.Centre.x, y, w.y - v.Centre.y); };
			// a round hut a family: wattle and daub walls under a thatch cone, sunk a little into the ground (level on a slope)
			const MeshData wall = ProcMesh::Cylinder(2.8f, 2.7f, 1.7f, 12, false), roof = ProcMesh::Cylinder(3.6f, 0.0f, 2.9f, 12, true);
			for (const glm::vec2& hut : v.Huts)
			{
				if (InPlay(hut)) continue;
				const float h = std::min({ ground(hut), ground(hut + glm::vec2(2.5f, 0.0f)), ground(hut - glm::vec2(2.5f, 0.0f)), ground(hut + glm::vec2(0.0f, 2.5f)), ground(hut - glm::vec2(0.0f, 2.5f)) });
				const float yaw = 6.2831853f * VillageUnit(static_cast<uint64_t>(v.Band), static_cast<uint64_t>(hut.x * 3.0f + hut.y * 7.0f));
				walls.Append(wall, PlaceAt(local(hut, h - 0.25f), yaw));
				roofs.Append(roof, PlaceAt(local(hut, h + 1.3f), yaw));
			}
			// the granary in the middle on its posts (bigger with pottery), a kiln's dome beside it, a furnace's stack
			if (v.Granary > 0.0f && !InPlay(v.Centre))
			{
				const float h = ground(v.Centre), side = 0.9f * v.Granary;
				for (int k = 0; k < 4; ++k)
					wood.Append(ProcMesh::Box({ 0.3f, 1.4f, 0.3f }), PlaceAt(local(v.Centre + glm::vec2(k % 2 ? 0.4f : -0.4f, k < 2 ? 0.4f : -0.4f) * side, h + 0.4f)));
				walls.Append(ProcMesh::Box({ side, 2.0f, side }), PlaceAt(local(v.Centre, h + 2.0f)));
				roofs.Append(ProcMesh::Cylinder(0.85f * side, 0.0f, 1.8f, 4, true), PlaceAt(local(v.Centre, h + 3.0f), 0.785398f));
				const glm::vec2 east = v.Centre + glm::vec2(side + 4.0f, 0.0f), west = v.Centre - glm::vec2(side + 4.0f, 0.0f);
				if (v.Kiln) walls.Append(ProcMesh::Blob({ 1.4f, 1.1f, 1.4f }, 1, 0.08f, 7u, -0.2f), PlaceAt(local(east, ground(east))));
				if (v.Furnace) walls.Append(ProcMesh::Cylinder(0.9f, 0.5f, 2.4f, 8, true), PlaceAt(local(west, ground(west) - 0.2f)));
			}
			// the palisade once it has fought: a post every metre and a bit round the hamlet, none in the water, gaps for the gates
			if (v.Palisade)
			{
				const float r = v.Hamlet + 8.0f;
				const int posts = static_cast<int>(6.2831853f * r / 1.1f);
				const MeshData post = ProcMesh::Cylinder(0.16f, 0.1f, 2.6f, 5, true);
				for (int k = 0; k < posts; ++k)
				{
					const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(posts);
					const glm::vec2 p = v.Centre + glm::vec2(std::cos(a), std::sin(a)) * r;
					bool wet = false;
					const float h = ground(p, &wet);
					if (wet || InPlay(p) || k % 37 < 2) continue;
					wood.Append(post, PlaceAt(local(p, h - 0.4f)));
				}
			}
			// the fields: each plot a sheet laid on the ground (5 x 5 samples), in its crop's colour
			for (const VillagePlot& f : v.Plots)
			{
				vm.Extent = std::max(vm.Extent, glm::length(f.Centre - v.Centre) + 1.42f * f.Half);
				if (InPlay(f.Centre)) continue;
				MeshData& m = fields[std::clamp(f.Crop, 0, 3)];
				const uint32_t first = static_cast<uint32_t>(m.Vertices.size());
				constexpr int kN = 5;
				auto sample = [&](int i, int j) { return f.Centre + (glm::vec2(static_cast<float>(i), static_cast<float>(j)) / static_cast<float>(kN - 1) * 2.0f - 1.0f) * f.Half; };
				float hs[kN][kN];
				for (int j = 0; j < kN; ++j)
					for (int i = 0; i < kN; ++i) hs[j][i] = ground(sample(i, j));
				const float step = 2.0f * f.Half / static_cast<float>(kN - 1);
				for (int j = 0; j < kN; ++j)
					for (int i = 0; i < kN; ++i)
					{
						const int i0 = std::max(i - 1, 0), i1 = std::min(i + 1, kN - 1), j0 = std::max(j - 1, 0), j1 = std::min(j + 1, kN - 1);
						const float dx = (hs[j][i1] - hs[j][i0]) / (step * static_cast<float>(i1 - i0)), dz = (hs[j1][i] - hs[j0][i]) / (step * static_cast<float>(j1 - j0));
						const glm::vec2 w = sample(i, j);
						Vertex vert{};
						vert.Position = local(w, hs[j][i] + 0.12f);
						vert.Normal = glm::normalize(glm::vec3(-dx, 1.0f, -dz));
						vert.UV = { w.x * 0.25f, w.y * 0.25f };
						m.Vertices.push_back(vert);
					}
				for (int j = 0; j + 1 < kN; ++j)
					for (int i = 0; i + 1 < kN; ++i)
					{
						const uint32_t a = first + static_cast<uint32_t>(j * kN + i), b = a + 1, c = a + kN, d = c + 1;
						m.Indices.insert(m.Indices.end(), { a, c, b, b, c, d });
					}
			}
			for (MeshData& m : fields) if (!m.Empty()) m.ComputeTangents();
			vm.Walls = UploadMesh(walls);
			vm.Roofs = UploadMesh(roofs);
			vm.Wood = UploadMesh(wood);
			for (int k = 0; k < 4; ++k) vm.Fields[k] = UploadMesh(fields[k]);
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
			for (const VillagePlot& f : m_VillageLayouts[vm.Layout].Plots)   // (none on a field)
				if (std::abs(world.x - f.Centre.x) < f.Half + 3.0f && std::abs(world.y - f.Centre.y) < f.Half + 3.0f) return true;
		}
		return false;
	}

	void PlanWorldView::AddVillages(Scene& scene, glm::vec2 eye)
	{
		m_PeopleDrawn = 0;
		if (m_VillageMeshes.empty() || !m_Plan) return;
		if (!m_Sphere) m_Sphere = std::make_unique<Mesh>(Mesh::CreateSphere(0.5f, 12, 6));
		if (!m_Cube) m_Cube = std::make_unique<Mesh>(Mesh::CreateCube(1.0f));
		static const glm::vec3 kCrops[4] = { { 0.24f, 0.18f, 0.07f }, { 0.26f, 0.22f, 0.12f }, { 0.11f, 0.15f, 0.05f }, { 0.15f, 0.1f, 0.06f } };   // (grain, barley, pulses, fallow: as dark as the ground round them)
		static const glm::vec3 kCloth[5] = { { 0.26f, 0.18f, 0.1f }, { 0.32f, 0.27f, 0.18f }, { 0.2f, 0.16f, 0.11f }, { 0.3f, 0.14f, 0.08f }, { 0.22f, 0.22f, 0.16f } };   // (undyed wool, linen, ochre: the light makes them twice as bright)
		for (const VillageMesh& vm : m_VillageMeshes)
		{
			const glm::vec3 at = ToLocal(vm.Centre);
			const float d = glm::distance(glm::vec2(at.x, at.z), eye);
			if (d > VillageReach + vm.Extent) continue;
			auto draw = [&](const Mesh* mesh, const glm::vec3& albedo, float roughness)
			{
				if (!mesh) return;
				RenderObject o;
				o.MeshPtr = mesh;
				o.Transform = glm::translate(glm::mat4(1.0f), at);
				o.BoundingRadius = vm.Extent + 10.0f;
				o.MaxDistance = VillageReach + vm.Extent;
				o.Mat.Albedo = albedo;
				o.Mat.Roughness = roughness;
				scene.Objects.push_back(std::move(o));
			};
			draw(vm.Walls.get(), { 0.3f, 0.23f, 0.16f }, 0.95f);   // (daub)
			draw(vm.Roofs.get(), { 0.3f, 0.24f, 0.12f }, 0.9f);   // (thatch)
			draw(vm.Wood.get(), { 0.16f, 0.11f, 0.07f }, 0.85f);
			for (int k = 0; k < 4; ++k) draw(vm.Fields[k].get(), kCrops[k], 0.95f);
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
