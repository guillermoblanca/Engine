// The works on the ground (GB/Game/Earthworks.h) in the editor: the host that changes the terrain for the clans, the samples it changed for the
// save, and the command `game works ...` (Gameplay/EditorEarthworks.h).
#include "EditorApp.h"
#include "EditorEarthworks.h"
#include "GB/Game/Tribe.h"
#include "GB/World/Biome.h"
#include "GB/World/WorldGen.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <nlohmann/json.hpp>

namespace GB::Editor
{
	using Json = nlohmann::json;

	GroundHost EditorApp::SceneGround()
	{
		GroundHost host;
		host.Shape = [this](const glm::vec2& lo, const glm::vec2& hi, const std::function<float(float, float, float)>& shape) -> float
		{
			if (!m_World.IsBuilt()) return 0.0f;
			Terrain& terrain = m_World.GetTerrain();
			Heightmap& hm = terrain.GetEditableHeightmap();
			if (m_TerrainEdits.Build != m_World.BuildCount()) { m_TerrainEdits = TerrainEditLog{}; m_TerrainEdits.Build = m_World.BuildCount(); }   // (a new world: its own ground)
			const int n = static_cast<int>(hm.GetResolution());
			const float sp = hm.GetSpacing();
			const glm::vec2 mn = hm.GetMin();
			const int i0 = std::max(0, static_cast<int>(std::ceil((lo.x - mn.x) / sp))), i1 = std::min(n - 1, static_cast<int>(std::floor((hi.x - mn.x) / sp)));
			const int j0 = std::max(0, static_cast<int>(std::ceil((lo.y - mn.y) / sp))), j1 = std::min(n - 1, static_cast<int>(std::floor((hi.y - mn.y) / sp)));
			double moved = 0.0;
			bool any = false;
			for (int j = j0; j <= j1; ++j)
				for (int i = i0; i <= i1; ++i)
				{
					float& h = hm.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
					const glm::vec2 p = hm.SamplePosition(static_cast<uint32_t>(i), static_cast<uint32_t>(j));
					const float now = shape(p.x, p.y, h);
					if (!(std::abs(now - h) > 1e-5f)) continue;
					m_TerrainEdits.Original.try_emplace(static_cast<uint32_t>(j * n + i), h);
					moved += std::abs(now - h) * sp * sp;
					h = now;
					any = true;
				}
			if (!any) return 0.0f;
			terrain.RefreshMesh(i0, j0, i1, j1);   // (the mesh, its normals and the normal map; TerrainGpu uploads them)
			const glm::vec2 a = lo - glm::vec2(1.0f), b = hi + glm::vec2(1.0f);
			if (m_Actors.Navigation().Ready()) m_Actors.Navigation().UpdateRegion(a, b);
			m_World.RegrowGrassAreas({ glm::vec4(a.x, a.y, b.x, b.y) });
			return static_cast<float>(moved);
		};
		host.Water = [this](float x, float z)
		{
			if (!m_World.IsBuilt()) return -1e9f;
			const Terrain& t = m_World.GetTerrain();
			return t.GetWaterLevelAt(x, z);
		};
		host.Biome = [this](float x, float z) { return m_World.IsBuilt() ? std::string(BiomeName(m_World.World().BiomeAt(x, z))) : std::string(); };   // D114 (SeedForage)
		return host;
	}

	std::string EditorApp::TerrainEditsJson()
	{
		if (!m_World.IsBuilt() || m_TerrainEdits.Build != m_World.BuildCount() || m_TerrainEdits.Original.empty()) return std::string();
		const Heightmap& hm = m_World.GetTerrain().GetHeightmap();
		Json samples = Json::array();
		const uint32_t n = hm.GetResolution();
		for (const auto& [index, original] : m_TerrainEdits.Original)
		{
			const float now = hm.At(index % n, index / n);
			if (now != original) samples.push_back(Json::array({ index, now }));
		}
		if (samples.empty()) return std::string();
		return Json{ { "resolution", n }, { "samples", samples } }.dump();
	}

	void EditorApp::RestoreTerrainEdits(const std::string& json)
	{
		if (!m_World.IsBuilt()) return;
		Terrain& terrain = m_World.GetTerrain();
		Heightmap& hm = terrain.GetEditableHeightmap();
		const uint32_t n = hm.GetResolution();
		int i0 = static_cast<int>(n), j0 = static_cast<int>(n), i1 = -1, j1 = -1;
		auto touch = [&](uint32_t index) { const int i = static_cast<int>(index % n), j = static_cast<int>(index / n); i0 = std::min(i0, i); j0 = std::min(j0, j); i1 = std::max(i1, i); j1 = std::max(j1, j); };
		// the world's ground back where this run changed it
		if (m_TerrainEdits.Build == m_World.BuildCount())
			for (const auto& [index, original] : m_TerrainEdits.Original) { hm.At(index % n, index / n) = original; touch(index); }
		m_TerrainEdits = TerrainEditLog{};
		m_TerrainEdits.Build = m_World.BuildCount();
		if (!json.empty())
		{
			const Json j = Json::parse(json, nullptr, false);
			if (j.is_object() && j.value("resolution", 0u) == n && j.contains("samples") && j["samples"].is_array())
				for (const Json& s : j["samples"])
				{
					if (!s.is_array() || s.size() != 2 || !s[0].is_number_unsigned() || !s[1].is_number()) continue;
					const uint32_t index = s[0].get<uint32_t>();
					if (index >= n * n) continue;
					float& h = hm.At(index % n, index / n);
					m_TerrainEdits.Original.try_emplace(index, h);
					h = s[1].get<float>();
					touch(index);
				}
			else GB_CLIENT_WARN("the changed ground of the save could not be read (another world's?): the world's own ground stays");
		}
		if (i1 < 0) return;
		terrain.RefreshMesh(i0, j0, i1, j1);
		const float sp = hm.GetSpacing();
		const glm::vec2 mn = hm.GetMin();
		const glm::vec2 a = mn + glm::vec2(static_cast<float>(i0), static_cast<float>(j0)) * sp - glm::vec2(1.0f), b = mn + glm::vec2(static_cast<float>(i1), static_cast<float>(j1)) * sp + glm::vec2(1.0f);
		if (m_Actors.Navigation().Ready()) m_Actors.Navigation().UpdateRegion(a, b);
		m_World.RegrowGrassAreas({ glm::vec4(a.x, a.y, b.x, b.y) });
	}

	namespace
	{
		bool Number(const std::string& s, float& v)
		{
			char* end = nullptr;
			v = std::strtof(s.c_str(), &end);
			return end && end != s.c_str() && *end == '\0';
		}
	}

	CommandResult EarthworksCommand(Tribe* t, const std::vector<std::string>& a)
	{
		static const char* kUsage = "usage: game works | game works <level|clear|forest> poly <x0> <z0> <x1> <z1> <x2> <z2> ... [height <m>|mean] [edge <m>] [grass] [spacing <m>]"
			" | game works check <level|clear|forest> poly ... | game works <id> [height <m>|remove]";
		if (!t) return { false, "no clan of yours" };
		Earthworks& works = t->Works();
		if (a.empty()) return { true, works.List(*t) };
		const bool check = a[0] == "check";
		const size_t k0 = check ? 1 : 0;
		Earthworks::Kind kind;
		if (a.size() > k0 + 1 && Earthworks::ParseKind(a[k0], kind) && a[k0 + 1] == "poly")
		{
			std::vector<glm::vec2> points;
			size_t i = k0 + 2;
			for (float x = 0.0f, z = 0.0f; i + 1 < a.size() && Number(a[i], x) && Number(a[i + 1], z); i += 2) points.push_back({ x, z });
			float height = 0.0f, edge = 2.0f, spacing = 5.0f;
			bool mean = true, grass = false;
			for (; i < a.size(); ++i)
			{
				if (a[i] == "height" && i + 1 < a.size()) { ++i; if (a[i] == "mean") mean = true; else if (Number(a[i], height)) mean = false; else return { false, kUsage }; }
				else if (a[i] == "edge" && i + 1 < a.size()) { if (!Number(a[++i], edge)) return { false, kUsage }; }
				else if (a[i] == "spacing" && i + 1 < a.size()) { if (!Number(a[++i], spacing)) return { false, kUsage }; }
				else if (a[i] == "grass") grass = true;
				else return { false, kUsage };
			}
			if (points.size() < 3) return { false, kUsage };
			Earthworks::Survey survey;
			if (mean)   // the mean of the ground under it: as much to dig as to fill
			{
				Earthworks::Check(*t, kind, points, 0.0f, edge, spacing, &survey);
				height = std::round(survey.Mean * 10.0f) / 10.0f;
			}
			if (check)
			{
				const Earthworks::Reply r = Earthworks::Check(*t, kind, points, height, edge, spacing, &survey);
				char line[256];
				std::snprintf(line, sizeof line, "%s: %.0f m2, ground %.2f..%.2f m (mean %.2f), height %.2f, %.0f m3 to dig, %.0f m3 to fill, %d to clear, %d saplings", r.Ok ? "ok" : ("refused: " + r.Text).c_str(),
					static_cast<double>(survey.Area), static_cast<double>(survey.Low), static_cast<double>(survey.High), static_cast<double>(survey.Mean), static_cast<double>(height),
					static_cast<double>(survey.Cut), static_cast<double>(survey.Fill), survey.Clear, survey.Saplings);
				return { r.Ok, line };
			}
			const Earthworks::Reply r = works.Mark(*t, kind, points, height, edge, grass, spacing);
			return { r.Ok, r.Text };
		}
		const std::string name = works.Find(a[0]);
		if (name.empty()) return { false, a.size() == 1 ? "the clan has no work " + a[0] : kUsage };
		if (a.size() == 1) return { true, works.Report(*t, name) };
		if (a.size() == 2 && a[1] == "remove") { const Earthworks::Reply r = works.Remove(*t, name); return { r.Ok, r.Text }; }
		if (a.size() == 3 && a[1] == "height")
		{
			float h = 0.0f;
			if (!Number(a[2], h)) return { false, kUsage };
			const Earthworks::Reply r = works.SetHeight(*t, name, h);
			return { r.Ok, r.Text };
		}
		return { false, kUsage };
	}
}
