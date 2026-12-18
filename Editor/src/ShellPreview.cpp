// D55: the new game's map before the game (ShellPreview.h). Two jobs on threads over copies of the form's WorldDesc: the picture at 257 samples
// and, for a start with a terrain graph, the settlement sites at the preset's own resolution, with the search for a playable seed. The picture is
// painted with the colony map's palette (MapColours.h) and kept as an editor texture.
// T463: a start without graph sites is one job: the whole world generated (WorldGenerator::GenerateData, CPU only), its picture, and the
// player's camp of OpenStartOf.
#include "ShellPreview.h"
#include "GameTheme.h"
#include "Lang.h"
#include "MapColours.h"
#include "GB/Gameplay/SiteChoice.h"
#include "GB/Log.h"
#include "GB/Renderer/Texture.h"
#include "GB/World/Graph/TerrainGraph.h"
#include "GB/World/Settle.h"
#include "GB/World/Water/WaterField.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

namespace GB::Editor
{
	namespace
	{
		namespace T = GameTheme;
		constexpr auto kSettle = std::chrono::milliseconds(150);   // the form still this long before a start is evaluated (a seed being typed)

		// the biome a graph's "biome" field holds at a point: its nearest sample (biome ids do not interpolate), as the world reads it
		Biome NearestBiome(const TgField& field, float x, float z)
		{
			const float last = static_cast<float>(field.N - 1);
			const glm::vec2 lo = field.Min();
			const uint32_t i = static_cast<uint32_t>(std::clamp(std::floor((x - lo.x) / field.Spacing() + 0.5f), 0.0f, last));
			const uint32_t j = static_cast<uint32_t>(std::clamp(std::floor((z - lo.y) / field.Spacing() + 0.5f), 0.0f, last));
			return static_cast<Biome>(std::clamp(static_cast<int>(std::lround(field.At(i, j))), 0, static_cast<int>(Biome::Dunes)));
		}

		std::string Metres(float m)
		{
			char s[32];
			std::snprintf(s, sizeof s, "%.0f", static_cast<double>(m));
			return s;
		}

		// the map's picture of a generated world: its baked biomes, shaded by the slope and lifted by the height (as RunMap paints a graph's)
		void PaintWorld(const GeneratedWorld& w, const ResourceGround& ground, Image& picture, glm::vec2& min, float& size)
		{
			min = ground.Min;
			size = std::max(ground.Max.x - ground.Min.x, 1.0f);
			const int n = ShellPreview::MapPixels;
			const float step = size / static_cast<float>(n);
			float low = 1e30f, high = -1e30f;
			std::vector<float> heights(static_cast<size_t>(n) * static_cast<size_t>(n));
			for (int j = 0; j < n; ++j)
				for (int i = 0; i < n; ++i)
				{
					const float y = ground.Height(min.x + step * (static_cast<float>(i) + 0.5f), min.y + step * (static_cast<float>(j) + 0.5f));
					heights[static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)] = y;
					low = std::min(low, y);
					high = std::max(high, y);
				}
			high = std::max(high, low + 1.0f);
			picture.Width = picture.Height = static_cast<uint32_t>(n);
			picture.Pixels.assign(static_cast<size_t>(n) * static_cast<size_t>(n) * 4u, 255);
			auto at = [&](int i, int j) { return heights[static_cast<size_t>(std::clamp(j, 0, n - 1)) * static_cast<size_t>(n) + static_cast<size_t>(std::clamp(i, 0, n - 1))]; };
			for (int j = 0; j < n; ++j)
				for (int i = 0; i < n; ++i)
				{
					const float x = min.x + step * (static_cast<float>(i) + 0.5f), z = min.y + step * (static_cast<float>(j) + 0.5f);
					const Biome b = w.BiomeAt(x, z);
					glm::vec3 c = BiomeColour(b);
					if (b != Biome::Water)
					{
						const float dx = (at(i + 1, j) - at(i - 1, j)) / (2.0f * step), dz = (at(i, j + 1) - at(i, j - 1)) / (2.0f * step);
						c = ShadedGround(c, glm::normalize(glm::vec3(-dx, 1.0f, -dz)), (at(i, j) - low) / (high - low));
					}
					uint8_t* px = &picture.Pixels[(static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)) * 4u];
					px[0] = static_cast<uint8_t>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f);
					px[1] = static_cast<uint8_t>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f);
					px[2] = static_cast<uint8_t>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f);
				}
		}
	}

	OpenStart OpenStartOf(const GeneratedWorld& world, const std::map<std::string, ResourceNodeDef>& nodeDefs, const NatureConfig& nature, const StartViabilityRules& rules)
	{
		OpenStart o;
		const ResourceGround ground = ResourceGroundOf(world);
		o.Nodes = PlanWorldNature(ground, nodeDefs, nature, world.Desc.Seed);
		// what the start asks near (the rules' lists): food first, then branches and stone, and flint a little; the water and flat ground as any camp
		SiteWeights weights;
		for (const std::string& id : rules.Food) weights.Want[id] = 1.5f;
		for (const std::string& id : rules.Wood) weights.Want[id] = 1.0f;
		for (const std::string& id : rules.Stone) weights.Want[id] = 0.8f;
		for (const std::string& id : rules.Flint) weights.Want[id] = 0.5f;
		weights.WaterFar = std::max(weights.WaterFar, rules.WaterSearch);
		const SiteRating best = BestSite(ground, SpotResources(o.Nodes), weights);
		o.Found = best.Ok;
		o.Camp = best.At;
		// measured as a graph's site would be: one site there, the player's camp alone (the other clans choose their places in the game)
		SettlementSite site;
		site.Position = o.Camp;
		site.Radius = 30.0f;
		std::vector<glm::vec2> rocks;
		rocks.reserve(world.Rocks.size());
		for (const RockPlacement& r : world.Rocks) rocks.emplace_back(r.Position.x, r.Position.z);
		const std::vector<StartReach> starts = MeasureStarts({ site }, ground, rocks, o.Nodes, 1, rules);
		if (!starts.empty()) o.Reach = starts.front();
		o.Water = !starts.empty() && o.Reach.Water <= rules.WaterMax;
		StartViabilityRules judged = rules;
		if (!o.Water) judged.WaterMax = 1e30f;   // (the well stands in for it: what else is hard)
		o.Verdict = !o.Found ? "camp 1: " + best.Why : JudgeStarts(starts, 1, 1, judged);
		return o;
	}

	std::string HardSeedText(const std::string& verdict)
	{
		if (verdict.empty()) return {};
		auto has = [&](const char* word) { return verdict.find(word) != std::string::npos; };
		if (has("graph sites") || has("camps on the graph")) return "Hard seed: few places to camp";
		if (has("water")) return "Hard seed: water far from the camp";
		if (has("flint")) return "Hard seed: no flint near";
		if (has("stone")) return "Hard seed: no stone near";
		if (has("food")) return "Hard seed: little food near";
		if (has("branches")) return "Hard seed: no branches near";
		return "Hard seed";
	}

	ShellPreview::ShellPreview() = default;

	ShellPreview::~ShellPreview()
	{
		// (a search stops after the evaluation it is in; the futures of std::async wait for their threads when they go)
		if (m_SitesStop) m_SitesStop->store(true);
	}

	std::string ShellPreview::KeyOf(const WorldDesc& d, int clans)
	{
		std::string world = d.TerrainGraphDefinition ? "graph " + d.TerrainGraphDefinition->Id : std::string("biome ") + WorldTypeName(d.Type);
		if (d.Ground) world += " plan " + std::to_string(d.PlanSeed) + " at " + Metres(d.NoiseOrigin.x) + " " + Metres(d.NoiseOrigin.y);   // (T463: a plan's site)
		return world + " seed " + std::to_string(d.Seed) + " size " + std::to_string(static_cast<int>(d.Size)) + " at " + std::to_string(d.Resolution) + " clans " + std::to_string(clans);
	}

	void ShellPreview::Want(const WorldDesc& full, bool graph, int clans, bool search, bool openCamp)
	{
		const std::string key = KeyOf(full, clans);
		m_Search = search;
		m_OpenCamp = openCamp;   // (the same world either way: only what the map shows changes)   // (the seed staying the same: whether it was drawn may change without anything to evaluate again)
		if (m_Wanted && key == m_Key && graph == m_Graph) return;
		m_Desc = full;
		m_Desc.GraphCache.reset();   // (never the world's memo: these run on their own threads)
		m_Graph = graph;
		m_Clans = clans;
		m_Key = key;
		m_Wanted = true;
		m_Changed = Clock::now();
	}

	void ShellPreview::SetContent(const std::map<std::string, ResourceNodeDef>& nodeDefs, const NatureConfig& nature)
	{
		m_NodeDefs = std::make_shared<const std::map<std::string, ResourceNodeDef>>(nodeDefs);
		m_Nature = nature;
	}

	ShellPreview::SitesOutcome ShellPreview::RunOpen(WorldDesc desc, std::shared_ptr<const std::map<std::string, ResourceNodeDef>> nodeDefs, NatureConfig nature,
		StartViabilityRules rules, std::string key)
	{
		SitesOutcome o;
		o.Open = true;
		o.AskedKey = o.Key = std::move(key);
		o.Asked = o.Seed = desc.Seed;
		o.Tries = 1;
		const auto t0 = Clock::now();
		try
		{
			const GeneratedWorld world = WorldGenerator::GenerateData(desc);
			const ResourceGround ground = ResourceGroundOf(world);
			PaintWorld(world, ground, o.Picture, o.Min, o.Size);
			static const std::map<std::string, ResourceNodeDef> none;
			o.Start = OpenStartOf(world, nodeDefs ? *nodeDefs : none, nature, rules);
			if (o.Start.Found) o.Camps = { o.Start.Camp };   // (no place fits: the game's clans choose theirs, the map marks none)
			o.Verdict = o.Start.Verdict;
			o.Ok = true;
		}
		catch (const std::exception& e) { o.Error = e.what(); }
		o.Seconds = o.Total = std::chrono::duration<double>(Clock::now() - t0).count();
		return o;
	}

	ShellPreview::MapOutcome ShellPreview::RunMap(WorldDesc desc, std::string key)
	{
		MapOutcome o;
		o.Key = std::move(key);
		const auto t0 = Clock::now();
		TgResult result;
		if (!EvaluateWorldGraph(desc, result, o.Error))
		{
			o.Seconds = std::chrono::duration<double>(Clock::now() - t0).count();
			return o;
		}
		const auto height = result.Outputs.find("height");
		if (height == result.Outputs.end() || height->second.N < 2) { o.Error = "the world's graph publishes no height"; return o; }
		const TgField& h = height->second;
		const auto biomeIt = result.Outputs.find("biome");
		const TgField* biome = biomeIt != result.Outputs.end() && biomeIt->second.N > 1 ? &biomeIt->second : nullptr;
		const auto waterIt = result.WaterOutputs.find("water");
		const WaterField* water = waterIt != result.WaterOutputs.end() ? &waterIt->second : nullptr;
		const auto [lowIt, highIt] = std::minmax_element(h.Values.begin(), h.Values.end());
		const float low = *lowIt, high = std::max(*highIt, low + 1.0f);
		o.Min = h.Min();
		o.Size = h.Size;
		const float step = h.Spacing();
		const int n = MapPixels;
		o.Picture.Width = o.Picture.Height = static_cast<uint32_t>(n);
		o.Picture.Pixels.assign(static_cast<size_t>(n) * static_cast<size_t>(n) * 4u, 255);
		// row 0 is the north (the least z), as on the colony's map
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const float x = o.Min.x + o.Size * (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
				const float z = o.Min.y + o.Size * (static_cast<float>(j) + 0.5f) / static_cast<float>(n);
				const float y = h.Sample(x, z);
				Biome b = biome ? NearestBiome(*biome, x, z) : desc.Type == WorldType::Desert ? Biome::Dunes : Biome::Meadow;
				if (water && b != Biome::Water)
				{
					// the lakes a graph filled and its rivers, which a biome field may not know (WorldGen's MoreLakesLeaveGrass says the same)
					const RiverSample r = water->NearestRiverInBand(x, z);
					if (water->LakeLevelAt(x, z) > y || (r.Found && water->InRiverBand(r) && r.Level > y)) b = Biome::Water;
				}
				glm::vec3 c = BiomeColour(b);
				if (b != Biome::Water)
				{
					const float dx = (h.Sample(x + step, z) - h.Sample(x - step, z)) / (2.0f * step), dz = (h.Sample(x, z + step) - h.Sample(x, z - step)) / (2.0f * step);
					c = ShadedGround(c, glm::normalize(glm::vec3(-dx, 1.0f, -dz)), (y - low) / (high - low));
				}
				uint8_t* p = &o.Picture.Pixels[(static_cast<size_t>(j) * static_cast<size_t>(n) + static_cast<size_t>(i)) * 4u];
				p[0] = static_cast<uint8_t>(c.r * 255.0f);
				p[1] = static_cast<uint8_t>(c.g * 255.0f);
				p[2] = static_cast<uint8_t>(c.b * 255.0f);
			}
		o.Ok = true;
		o.Seconds = std::chrono::duration<double>(Clock::now() - t0).count();
		return o;
	}

	ShellPreview::SitesOutcome ShellPreview::RunSites(WorldDesc desc, int clans, bool search, StartViabilityRules rules, std::string key, uint32_t dice,
		std::shared_ptr<std::atomic<bool>> stop)
	{
		SitesOutcome o;
		o.AskedKey = key;
		o.Asked = desc.Seed;
		std::mt19937 roll(dice);
		const auto t0 = Clock::now();
		for (;;)
		{
			const auto t1 = Clock::now();
			TgResult result;
			++o.Tries;
			if (!EvaluateWorldGraph(desc, result, o.Error)) { o.Ok = false; break; }
			o.Sites.clear();
			if (const auto it = result.PathOutputs.find("settlements"); it != result.PathOutputs.end()) DecodeSites(it->second, o.Sites);
			o.Verdict = StartSitesViability(o.Sites, clans, rules);
			o.Seed = desc.Seed;
			o.Ok = true;
			o.Seconds = std::chrono::duration<double>(Clock::now() - t1).count();
			if (o.Verdict.empty() || !search || o.Tries >= SearchTries) break;
			if (stop->load()) { o.Stopped = true; break; }
			o.Refused.emplace_back(desc.Seed, o.Verdict);
			desc.Seed = roll() % 100000u;   // (the menu's seeds: 0-99999)
		}
		o.Camps = GraphStartCamps(o.Sites, clans);
		o.Key = KeyOf(desc, clans);
		o.Total = std::chrono::duration<double>(Clock::now() - t0).count();
		return o;
	}

	std::optional<uint32_t> ShellPreview::Update(bool shown)
	{
		if (!shown && m_SitesJob.valid() && m_SitesStop) m_SitesStop->store(true);
		std::optional<uint32_t> chosen;
		const auto ready = [](const auto& job) { return job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
		if (ready(m_MapJob))
		{
			MapOutcome o = m_MapJob.get();
			if (o.Ok) GB_CLIENT_INFO("shell preview: map of {} in {:.2f} s", o.Key, o.Seconds);
			else GB_CLIENT_WARN("shell preview: no map of {}: {}", o.Key, o.Error);
			m_Map = std::move(o);
		}
		if (ready(m_SitesJob))
		{
			SitesOutcome o = m_SitesJob.get();
			if (!o.Ok) GB_CLIENT_WARN("shell preview: no sites for {}: {}", o.AskedKey, o.Error);
			else
			{
				std::string refused;
				for (const auto& [seed, why] : o.Refused) refused += (refused.empty() ? "" : "; ") + std::to_string(seed) + ": " + why;
				GB_CLIENT_INFO("shell preview: sites of {} in {:.2f} s ({} tries, {:.2f} s in all): {} sites, {}{}", o.Key, o.Seconds, o.Tries, o.Total, o.Sites.size(),
					o.Verdict.empty() ? std::string("playable") : "hard (" + o.Verdict + ")", o.Refused.empty() ? std::string() : "; " + std::to_string(o.Refused.size()) + " seed(s) refused [" + refused + "]");
			}
			// a search stopped before it ended is no answer: asked again if its start is still (or again) the one wanted
			if (o.Stopped)
			{
				if (o.AskedKey == m_Key) m_SitesLaunched.clear();
				GB_CLIENT_INFO("shell preview: the search for {} stopped after {} tries", o.AskedKey, o.Tries);
				return Update(shown);
			}
			// T463: a start without graph sites brings its own picture (painted from the world it generated)
			if (o.Ok && o.Open && o.Picture.IsValid())
			{
				m_Map = MapOutcome{};
				m_Map.Key = KeyOf(m_Desc, 0);
				m_Map.Ok = o.Key == m_Key;
				m_Map.Seconds = o.Seconds;
				m_Map.Picture = std::move(o.Picture);
				m_Map.Min = o.Min;
				m_Map.Size = o.Size;
				o.Picture = Image{};
				if (!m_Map.Ok) m_Map.Key.clear();
			}
			else if (!o.Ok && o.Open && o.AskedKey == m_Key) { m_Map = MapOutcome{}; m_Map.Key = KeyOf(m_Desc, 0); m_Map.Error = o.Error; }
			// the search found another seed for the start still wanted: the form takes it (its map comes next; its sites are these). Off the page
			// the answer is dropped, and asked again when the page is back.
			if (o.Ok && o.AskedKey == m_Key && o.Key != o.AskedKey)
			{
				if (shown) chosen = o.Seed;
				else m_SitesLaunched.clear();
			}
			m_Sites = std::move(o);
		}
		if (!shown) return std::nullopt;
		const std::string mapKey = KeyOf(m_Desc, 0);
		const bool settled = Clock::now() - m_Changed >= kSettle;
		if (m_Wanted && settled && m_Graph && !m_MapJob.valid() && mapKey != m_MapLaunched && !chosen)
		{
			WorldDesc d = m_Desc;
			d.Resolution = MapResolution;
			d.Tiles = 1;
			m_MapLaunched = mapKey;
			m_MapJob = std::async(std::launch::async, &ShellPreview::RunMap, d, mapKey);
		}
		// the sites: at the world's own resolution, for a start with a graph; not again for a start whose search already answered
		const bool answered = m_Sites.Ok && m_Sites.Key == m_Key;
		if (m_Wanted && settled && !m_Graph && !m_SitesJob.valid() && m_Key != m_SitesLaunched && !answered)
		{
			// T463: a start without graph sites: the whole world on one thread (seconds), its picture and the player's camp
			m_SitesLaunched = m_Key;
			m_SitesStop.reset();
			m_SitesJob = std::async(std::launch::async, &ShellPreview::RunOpen, m_Desc, m_NodeDefs, m_Nature, Rules, m_Key);
		}
		else if (m_Wanted && settled && m_Graph && !m_SitesJob.valid() && m_Key != m_SitesLaunched && !answered && !chosen)
		{
			static std::mt19937 dice{ std::random_device{}() };
			m_SitesLaunched = m_Key;
			m_SitesStop = std::make_shared<std::atomic<bool>>(false);
			m_SitesJob = std::async(std::launch::async, &ShellPreview::RunSites, m_Desc, m_Clans, m_Search, Rules, m_Key, static_cast<uint32_t>(dice()), m_SitesStop);
		}
		else if (m_SitesJob.valid() && m_SitesLaunched != m_Key && m_SitesStop) m_SitesStop->store(true);   // (a search for a start no longer wanted)
		if (chosen) m_SitesLaunched = m_Sites.Key;
		// the picture of the map now shown, as a texture (once per map)
		if (m_Map.Ok && m_Map.Key != m_TextureKey && m_Map.Picture.IsValid())
		{
			m_Texture = std::make_unique<Texture2D>(m_Map.Picture, TextureEncoding::Linear);
			m_TextureKey = m_Map.Key;
		}
		return chosen;
	}

	void ShellPreview::Draw(const Lang& L, float side) const
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 at = ImGui::GetCursorScreenPos();
		const ImVec2 end(at.x + side, at.y + side);
		ImGui::Dummy(ImVec2(side, side));
		const bool current = m_Map.Ok && m_Map.Key == KeyOf(m_Desc, 0) && m_Texture && m_TextureKey == m_Map.Key;
		dl->AddRectFilled(at, end, T::Hide);
		if (current) dl->AddImage(static_cast<ImTextureID>(static_cast<intptr_t>(m_Texture->GetID())), at, end);
		else if (m_Map.Ok && m_Texture)   // the last map, dimmed, while the next one is made
		{
			dl->AddImage(static_cast<ImTextureID>(static_cast<intptr_t>(m_Texture->GetID())), at, end);
			dl->AddRectFilled(at, end, T::Shade);
		}
		dl->AddRect(at, end, T::HideLine, 0.0f, 0, 1.5f);
		if (!current)
		{
			const std::string wait = L.Text(m_Map.Key == KeyOf(m_Desc, 0) && !m_Map.Ok && !m_Map.Error.empty() ? "No map" : "Generating map...");
			const ImVec2 size = ImGui::CalcTextSize(wait.c_str());
			dl->AddText(ImVec2(at.x + (side - size.x) * 0.5f, at.y + (side - size.y) * 0.5f), T::Bone, wait.c_str());
			return;
		}
		auto toMap = [&](const glm::vec2& p) { return ImVec2(at.x + (p.x - m_Map.Min.x) / m_Map.Size * side, at.y + (p.y - m_Map.Min.y) / m_Map.Size * side); };
		// the camps, when the sites are those of the start shown: the others first, yours over them
		if (m_Sites.Ok && m_Sites.Key == m_Key && (!m_Sites.Open || m_OpenCamp))
			for (size_t k = m_Sites.Camps.size(); k-- > 0;)
			{
				const ImVec2 p = toMap(m_Sites.Camps[k]);
				if (k == 0)
				{
					dl->AddCircleFilled(p, 7.0f, T::Ochre, 20);
					dl->AddCircle(p, 7.0f, T::Ink, 20, 2.0f);
					dl->AddCircle(p, 11.0f, T::Faded(T::Ochre, 0.8f), 24, 1.5f);
				}
				else
				{
					dl->AddCircleFilled(p, 5.0f, T::BoneDim, 16);
					dl->AddCircle(p, 5.0f, T::Ink, 16, 1.5f);
				}
			}
		// the north and a scale (the map is kilometres across: the bar a round length of about a fifth of it)
		dl->AddText(ImVec2(end.x - 14.0f, at.y + 2.0f), T::Bone, "N");
		const float span = m_Map.Size, metres = span >= 2000.0f ? 500.0f : span >= 800.0f ? 200.0f : 100.0f;
		const float px = metres / span * side;
		const ImVec2 a(at.x + 8.0f, end.y - 10.0f);
		dl->AddLine(ImVec2(a.x - 1.0f, a.y + 1.0f), ImVec2(a.x + px + 1.0f, a.y + 1.0f), T::Ink, 4.0f);
		dl->AddLine(a, ImVec2(a.x + px, a.y), T::Bone, 2.0f);
		const std::string label = L.Text("{0} m", static_cast<int>(metres));
		dl->AddText(ImVec2(a.x + px + 5.0f, a.y - ImGui::GetTextLineHeight() * 0.6f), T::Bone, label.c_str());
	}

	std::pair<std::string, unsigned> ShellPreview::Line(const Lang& L) const
	{
		if (!m_Wanted) return { {}, T::BoneDim };
		const bool mapShown = m_Map.Key == KeyOf(m_Desc, 0);
		if (mapShown && !m_Map.Ok && !m_Map.Error.empty()) return { L.Text("No map: {0}", m_Map.Error), T::Bad };
		if (!m_Graph && !m_OpenCamp) return { L.Text("Camps chosen at the start"), T::BoneDim };
		if (!(m_Sites.Ok && m_Sites.Key == m_Key))
		{
			if (m_Sites.AskedKey == m_Key && !m_Sites.Ok && !m_Sites.Error.empty()) return { L.Text("No camp: {0}", m_Sites.Error), T::Bad };
			return { L.Text("Looking for a camp..."), T::BoneDim };
		}
		if (m_Sites.Open && !m_Sites.Start.Found) return { L.Text("No place to camp: the clans look for one at the start"), T::Ochre };   // (T463)
		if (!m_Sites.Verdict.empty()) return { L.Text(HardSeedText(m_Sites.Verdict)), T::Ochre };
		if (m_Sites.Open && !m_Sites.Start.Water) return { L.Text("No water near the camp: your band starts with a well"), T::Ochre };   // (T463)
		if (m_Sites.Open) return { L.Text("Water {0} m from your camp", static_cast<int>(std::lround(m_Sites.Start.Reach.Water))), T::Good };
		const SettlementSite* home = m_Sites.Camps.empty() ? nullptr : GraphSiteAt(m_Sites.Sites, m_Sites.Camps.front());
		if (home) return { L.Text("Water {0} m from your camp", static_cast<int>(std::lround(home->WaterDistance))), T::Good };
		return { {}, T::BoneDim };
	}

	std::string ShellPreview::Status() const
	{
		if (!m_Wanted) return "shell preview: nothing asked (shell page new)";
		std::string s = "shell preview: " + m_Key + (m_Search ? " (seed drawn)" : " (seed typed)");
		char text[160];
		if (m_Map.Key == KeyOf(m_Desc, 0))
		{
			if (m_Map.Ok) std::snprintf(text, sizeof text, "; map %u: %.2f s", MapResolution, m_Map.Seconds);
			else std::snprintf(text, sizeof text, "; map %u failed: %s", MapResolution, m_Map.Error.c_str());
			s += text;
		}
		else s += m_MapJob.valid() ? "; map: running" : "; map: waiting";
		if (!m_Graph)
		{
			// T463: a start without graph sites: the world generated here and the player's camp of OpenStartOf
			if (m_Sites.Ok && m_Sites.Open && m_Sites.Key == m_Key)
			{
				const StartReach& r = m_Sites.Start.Reach;
				auto m = [](float d) { return d >= 1e8f ? std::string("none") : Metres(d) + " m"; };
				std::snprintf(text, sizeof text, "; world %u: %.2f s, your camp (%.0f, %.0f)", m_Desc.Resolution, m_Sites.Seconds, static_cast<double>(m_Sites.Start.Camp.x), static_cast<double>(m_Sites.Start.Camp.y));
				s += text;
				s += ", water " + m(r.Water) + ", food " + m(r.Food) + " (" + std::to_string(r.FoodNear) + " near), branches " + m(r.Wood) + ", stone " + m(r.Stone) + ", flint " + m(r.Flint);
				s += std::string(m_Sites.Start.Water ? "" : "; no drinkable water within " + Metres(Rules.WaterMax) + " m: a well") + "; verdict " + (m_Sites.Verdict.empty() ? std::string("ok") : m_Sites.Verdict);
			}
			else if (!m_Sites.Ok && m_Sites.Open && m_Sites.AskedKey == m_Key && !m_Sites.Error.empty()) s += "; world failed: " + m_Sites.Error;
			else s += m_SitesJob.valid() ? "; world: running" : "; world: waiting";
			return s;
		}
		if (m_Sites.Ok && (m_Sites.Key == m_Key || m_Sites.AskedKey == m_Key))
		{
			std::snprintf(text, sizeof text, "; sites %u: %.2f s (%d tries, %.2f s in all, %zu refused), %zu sites, camps", m_Desc.Resolution, m_Sites.Seconds, m_Sites.Tries, m_Sites.Total,
				m_Sites.Refused.size(), m_Sites.Sites.size());
			s += text;
			for (const glm::vec2& c : m_Sites.Camps) s += " (" + Metres(c.x) + ", " + Metres(c.y) + ")";
			if (const SettlementSite* home = m_Sites.Camps.empty() ? nullptr : GraphSiteAt(m_Sites.Sites, m_Sites.Camps.front())) s += ", water " + Metres(home->WaterDistance) + " m";
			s += "; verdict " + (m_Sites.Verdict.empty() ? std::string("ok") : m_Sites.Verdict);
			if (m_Sites.Key != m_Key) s += "; seed " + std::to_string(m_Sites.Seed) + " chosen";
		}
		else if (!m_Sites.Ok && m_Sites.AskedKey == m_Key && !m_Sites.Error.empty()) s += "; sites failed: " + m_Sites.Error;
		else s += m_SitesJob.valid() ? "; sites: running" : "; sites: waiting";
		return s;
	}
}
