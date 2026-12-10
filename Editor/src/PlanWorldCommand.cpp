// `planworld`: a large world's plan walked in 3D, a map of whole chunks played in it (PlanWorldView.h; step 2 of docs/SIGUIENTES_PASOS.md).
#include "EditorApp.h"
#include <imgui.h>
#include <cstdio>
#include <filesystem>
#include "GB/Log.h"
#include <algorithm>
#include <cstdlib>

namespace GB::Editor
{
	CommandResult EditorApp::PlayPlanSite(glm::vec2 at, int chunks)
	{
		const PlaySite site = PlaySiteAt(m_PlanView.Plan(), m_PlanView.Chunks(), at, chunks);
		uint32_t ci = 0, cj = 0;
		if (!m_PlanView.Plan().CellOf(site.Site.x, site.Site.y, ci, cj)) return { false, "that place is outside the plan" };
		m_World.NoSurroundings = true;   // (the chunks stand round the map: no backdrop, no sea's horizon)
		m_World.ThinReach = m_PlanView.ThinReach;   // (its trees fade out as the chunks' do)
		m_World.SparseReach = m_PlanView.SparseReach;
		m_World.TreeReach = m_PlanView.TreeReach;
		m_PendingPlay = std::make_unique<PlaySite>(site);
		char line[160];
		std::snprintf(line, sizeof line, "generate plan %.0f %.0f %u %.0f %.0f", static_cast<double>(site.Site.x), static_cast<double>(site.Site.y), m_PlanView.Seed(),
			static_cast<double>(m_PlanView.Km()), static_cast<double>(site.Size));
		const CommandResult r = m_Commands.Execute(line);
		if (!r.Ok) { m_PendingPlay.reset(); return r; }
		char text[200];
		std::snprintf(text, sizeof text, "playing on %d x %d chunks round %.0f %.0f (%.0f m): ", site.Chunks, site.Chunks, static_cast<double>(site.Site.x), static_cast<double>(site.Site.y),
			static_cast<double>(site.Size));
		return { true, text + r.Message };
	}

	void EditorApp::ReopenPlanView(uint32_t seed, float km, glm::vec2 site, float size)
	{
		if (!m_PlanView.IsOpen() || m_PlanView.Seed() != seed || m_PlanView.Km() != km)
			if (const std::string error = m_PlanView.Open(m_AssetRoot, seed, km, m_Scene); !error.empty()) { GB_CLIENT_WARN("plan world: {}", error); return; }
		m_PlanView.SetPlay(PlaySiteAt(m_PlanView.Plan(), m_PlanView.Chunks(), site, std::max(1, static_cast<int>(std::lround(size / m_PlanView.Chunks().Size)))));
		m_World.NoSurroundings = true;
		m_World.TreeReach = m_PlanView.TreeReach;
		m_World.ThinReach = m_PlanView.ThinReach;
		m_World.SparseReach = m_PlanView.SparseReach;
		m_Camera.FarPlane = 6000.0f;
	}

	CommandResult EditorApp::StartPlanGame(int members, int clans, const std::vector<std::string>& know, float foodDays, bool settled, const glm::vec2* camp)
	{
		if (!m_World.IsBuilt()) return { false, "no map to play on yet" };
		const GameSetup& setup = m_Controls.Game;
		std::string model = setup.Model;
		if (PlayerMode::IsFbx(model))
		{
			namespace fs = std::filesystem;
			std::error_code ec;
			const fs::path asGiven(model), beside = fs::path(m_AssetRoot) / ".." / model;
			// (kept as given, relative: the actors find it beside the assets too, and a save holds no absolute path, which on Windows is in the
			// ANSI code page and would not go into the save's JSON with an accent in a folder's name)
			if (!fs::exists(asGiven, ec) && !fs::exists(beside, ec)) model = setup.Fallback;
		}
		CommandResult r = Execute("resources world " + std::to_string(setup.Resources));
		if (!r.Ok) return r;
		// (with a camp given: the origin 8 m north of it, as `tribe build <model> <x z> <workers>` puts its camp)
		const std::string where = camp ? std::to_string(camp->x) + " " + std::to_string(camp->y - 8.0f) + " " : std::string();
		r = Execute("tribe build \"" + model + "\" " + where + std::to_string(members));
		if (!r.Ok && model != setup.Fallback)   // (a character that does not load: the fallback's)
		{
			model = setup.Fallback;
			r = Execute("tribe build \"" + model + "\" " + where + std::to_string(members));
		}
		if (!r.Ok) return r;
		// a band of the nomad phase becomes the clan: what it learned on the way, the food it carries, and its village chosen for good
		std::string learnt;
		for (const std::string& id : know) if (m_Tribe.Knowledge().GrantClan(id).empty()) learnt += (learnt.empty() ? "" : ", ") + id;
		if (foodDays > 0.0f && m_Items.Find("nuts"))
			m_Tribe.Store().Add(m_Items, "nuts", std::clamp(static_cast<int>(std::lround(static_cast<float>(members) * foodDays * 0.5f)), 1, 120));
		if (settled)
			if (const std::string why = m_Tribe.SettleAt(m_Tribe.Config.Economy.Camp); !why.empty()) GB_CLIENT_WARN("the clan is not settled: {}", why);
		static const char* const kNames[] = { "Blue", "Red", "Green", "Gold", "Ash" };
		for (int i = 1; i < clans; ++i) Execute(std::string("clan new ") + kNames[i - 1] + " " + std::to_string(members) + " \"" + model + "\"");
		r = Execute("play here");
		if (r.Ok && !learnt.empty()) r.Message += "; the clan knows " + learnt;
		return r;
	}

	CommandResult EditorApp::PlanWorldCommand(const std::vector<std::string>& a)
	{
		const std::string sub = a.empty() ? "status" : a[0];
		auto number = [&](size_t i, float fallback) { return a.size() > i ? static_cast<float>(std::atof(a[i].c_str())) : fallback; };
		if (sub == "status") return { true, m_PlanView.Status() };
		if (sub == "map") { m_ShowPlanMap = a.size() < 2 || a[1] != "off"; return { true, std::string("plan map ") + (m_ShowPlanMap ? "shown" : "hidden") }; }
		if (sub == "close")
		{
			m_PlanView.Close(m_Scene);
			m_World.NoSurroundings = false;
			m_World.TreeReach = 340.0f;
			m_World.ThinReach = m_World.SparseReach = 0.0f;
			m_Camera.FarPlane = 1500.0f;
			return { true, "plan world closed (the next world has its backdrop again)" };
		}
		if (sub == "open")
		{
			const uint32_t seed = a.size() > 1 ? static_cast<uint32_t>(std::strtoul(a[1].c_str(), nullptr, 10)) : 7u;
			const float km = std::clamp(number(2, 64.0f), 8.0f, 256.0f);
			if (const std::string error = m_PlanView.Open(m_AssetRoot, seed, km, m_Scene); !error.empty()) return { false, error };
			m_Camera.FarPlane = 6000.0f;   // (the far chunks go to 4.5 km; the depth is reversed floats: no loss near)
			m_ShowPlanMap = true;
			// where to play: the point given, else the plan's middle (its land nearest it)
			glm::vec2 at = a.size() > 4 ? glm::vec2(number(3, 0.0f), number(4, 0.0f)) : glm::vec2(0.0f);
			if (a.size() <= 4)
			{
				const WorldPlan& plan = m_PlanView.Plan();
				float best = 1e30f;
				for (uint32_t j = 0; j < plan.N; ++j)
					for (uint32_t i = 0; i < plan.N; ++i)
					{
						const size_t k = plan.Index(i, j);
						if (plan.Water[k] != static_cast<uint8_t>(WorldWater::None) || plan.Height[k] < 5.0f) continue;
						const glm::vec2 c = plan.CellCentre(i, j);
						const float d = glm::length(c);
						if (d < best) { best = d; at = c; }
					}
			}
			return PlayPlanSite(at, static_cast<int>(number(5, 1.0f)));
		}
		if (sub == "ring")   // the far chunks' ring: its radius (<= the near one's: none) and their samples a side
		{
			m_PlanView.FarRadius = std::max(number(1, m_PlanView.FarRadius), 0.0f);
			m_PlanView.FarDrop = m_PlanView.FarRadius + 700.0f;
			if (a.size() > 2) m_PlanView.FarResolution = static_cast<uint32_t>(std::clamp(number(2, 33.0f), 17.0f, 257.0f));
			if (a.size() > 3) m_PlanView.FarSurfaceMap = static_cast<uint32_t>(std::clamp(number(3, 64.0f), 16.0f, 1024.0f));
			return { true, "far chunks to " + std::to_string(static_cast<int>(m_PlanView.FarRadius)) + " m, " + std::to_string(m_PlanView.FarResolution) + " samples a side, maps of " +
				std::to_string(m_PlanView.FarSurfaceMap) + " texels" };
		}
		if (sub == "village")   // a test village of the given numbers at a point (editor coordinates), laid out as the nomads' are; "clear" drops them
		{
			if (a.size() > 1 && a[1] == "clear") { m_PlanView.SetTestVillages({}); return { true, "test villages cleared" }; }
			if (a.size() < 3) return { false, "usage: planworld village <x z> [people] [years] [fields ha] [fought 0|1] [pottery 0|1] | village clear" };
			const WorldPlan& plan = m_PlanView.Plan();
			const ChunkDesc chunks = m_PlanView.Chunks();
			const VillageGround dry = [&](glm::vec2 p, float* slope)
			{
				uint8_t water = 0;
				const float h = ChunkGroundAt(plan, chunks, p, &water);
				if (slope) *slope = std::max(std::abs(ChunkGroundAt(plan, chunks, p + glm::vec2(4.0f, 0.0f)) - h), std::abs(ChunkGroundAt(plan, chunks, p + glm::vec2(0.0f, 4.0f)) - h)) / 4.0f;
				return water == 0;
			};
			VillageSpec spec;
			spec.Band = 1000 + static_cast<int>(m_PlanView.TestVillages().size());
			spec.Centre = m_PlanView.ToWorld({ number(1, 0.0f), 0.0f, number(2, 0.0f) });
			spec.People = std::max(1.0f, number(3, 30.0f));
			spec.Years = std::max(0.0f, number(4, 20.0f));
			const std::array<float, kClimateZoneCount> zones = PlanZonesAt(plan, spec.Centre);
			spec.Zone = static_cast<ClimateZone>(std::max_element(zones.begin(), zones.end()) - zones.begin());
			spec.Fields = std::max(0.0f, number(5, VillageFieldsFor(spec.Zone, spec.People)));
			spec.Fought = number(6, 1.0f) != 0.0f;
			spec.Pottery = spec.Smelting = number(7, 1.0f) != 0.0f;
			std::vector<VillageLayout> all = m_PlanView.TestVillages();
			all.push_back(LayVillage(spec, dry));
			const VillageLayout& v = all.back();
			char line[200];
			std::snprintf(line, sizeof line, "test village %d at %.0f %.0f (%s): %zu huts, %zu fields, %zu tracks, palisade of %zu points", spec.Band, static_cast<double>(number(1, 0.0f)),
				static_cast<double>(number(2, 0.0f)), ClimateZoneName(spec.Zone), v.Huts.size(), v.Plots.size(), v.Paths.size(), v.Wall.size());
			m_PlanView.Visuals = &m_Visuals.Cache();
			m_PlanView.SetTestVillages(std::move(all));
			return { true, line };
		}
		if (sub == "season")   // the day of the year the villages' fields show (0 the first of spring; the nomad phase sets its own)
		{
			m_PlanView.Day = static_cast<int>(number(1, 0.0f));
			return { true, "the villages' fields on day " + std::to_string(m_PlanView.Day) };
		}
		if (sub == "villages") return { true, m_PlanView.VillagesNear({ m_Camera.Position.x, m_Camera.Position.z }, static_cast<int>(number(1, 5.0f))) };
		if (sub == "herds") return { true, m_PlanView.HerdsNear({ m_Camera.Position.x, m_Camera.Position.z }, static_cast<int>(number(1, 5.0f))) };
		if (sub == "far")
		{
			m_Camera.FarPlane = std::clamp(number(1, m_Camera.FarPlane), 200.0f, 20000.0f);
			return { true, "camera's far plane at " + std::to_string(static_cast<int>(m_Camera.FarPlane)) + " m" };
		}
		if (sub == "reach")
		{
			// planworld reach <all> [thin] [sparse]: every tree to <all> m, one in 3 to [thin], one in 8 to [sparse]
			m_PlanView.TreeReach = std::clamp(number(1, m_PlanView.TreeReach), 0.0f, 1500.0f);
			m_PlanView.ThinReach = std::clamp(number(2, m_PlanView.ThinReach), 0.0f, 3000.0f);
			m_PlanView.SparseReach = std::clamp(number(3, m_PlanView.SparseReach), 0.0f, 3000.0f);
			if (m_World.NoSurroundings)
			{
				m_World.TreeReach = m_PlanView.TreeReach;
				m_World.ThinReach = m_PlanView.ThinReach;
				m_World.SparseReach = m_PlanView.SparseReach;
			}
			return { true, "trees of the chunks drawn: all to " + std::to_string(static_cast<int>(m_PlanView.TreeReach)) + " m, a third to " +
				std::to_string(static_cast<int>(m_PlanView.ThinReach)) + " m, an eighth to " + std::to_string(static_cast<int>(m_PlanView.SparseReach)) + " m" };
		}
		if (!m_PlanView.IsOpen()) return { false, "no plan open: planworld open [seed] [km] [x z]" };
		if (sub == "play")
		{
			if (a.size() < 3) return { false, "usage: planworld play <x> <z> [chunks]" };
			return PlayPlanSite({ number(1, 0.0f), number(2, 0.0f) }, static_cast<int>(number(3, 1.0f)));
		}
		// a game on the map played: its wild resources, a clan (and `clans` - 1 more round it) and you as one of the first (`play here`)
		if (sub == "start")
		{
			FinishWorldBuild();   // (the map of the last `open` or `play` may still be in the oven)
			return StartPlanGame(std::max(1, static_cast<int>(number(1, static_cast<float>(m_Controls.Game.Members)))), std::clamp(static_cast<int>(number(2, 1.0f)), 1, 6), {}, 0.0f, false);
		}
		if (sub == "go")
		{
			if (a.size() < 3) return { false, "usage: planworld go <x> <z> (world metres of the plan)" };
			const glm::vec3 local = m_PlanView.ToLocal({ number(1, 0.0f), number(2, 0.0f) });
			m_Orbit.Target = { local.x, std::max(m_PlanView.GroundAt(local.x, local.z), 0.0f) + 2.0f, local.z };
			char text[160];
			std::snprintf(text, sizeof text, "camera over %.0f %.0f of the plan (%.0f %.0f from the map played)", static_cast<double>(number(1, 0.0f)), static_cast<double>(number(2, 0.0f)),
				static_cast<double>(local.x), static_cast<double>(local.z));
			return { true, text };
		}
		return { false, "usage: planworld open [seed] [km] [x z] [chunks] | play <x z> [chunks] | start [members] [clans] | go <x z> | map [off] | status | reach <m> | ring <m> [samples] | far <m> | herds [n] | villages [n] | village <x z> [people] [years] [ha] [fought] [pottery] | village clear | season <day> | close" };
	}

	void EditorApp::DrawPlanWorldMap()
	{
		const Texture2D* map = m_PlanView.MapTexture();
		if (!map) return;
		ImGui::SetNextWindowSize(ImVec2(460.0f, 560.0f), ImGuiCond_FirstUseEver);
		if (!ImGui::Begin("Plan map", &m_ShowPlanMap)) { ImGui::End(); return; }
		const float side = std::max(64.0f, std::min(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - 70.0f));
		const ImVec2 at = ImGui::GetCursorScreenPos();
		ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(map->GetID())), ImVec2(side, side));
		auto toScreen = [&](glm::vec2 world) { const glm::vec2 uv = m_PlanView.WorldToMap(world); return ImVec2(at.x + uv.x * side, at.y + uv.y * side); };
		ImDrawList* draw = ImGui::GetWindowDrawList();
		// the map played (its chunks), the chunks drawn round it (the far ring), the camera and the point picked
		const PlaySite& play = m_PlanView.Play();
		if (play.Size > 0.0f)
		{
			const glm::vec2 half(0.5f * play.Size);
			draw->AddRect(toScreen(play.Site - half), toScreen(play.Site + half), IM_COL32(255, 230, 60, 255), 0.0f, 0, 2.0f);
		}
		const glm::vec2 eye = m_PlanView.ToWorld(m_Camera.Position);
		draw->AddCircle(toScreen(eye), std::max(3.0f, m_PlanView.FarRadius / (static_cast<float>(m_PlanView.Plan().N) * m_PlanView.Plan().Desc.Cell) * side), IM_COL32(255, 255, 255, 90));
		draw->AddCircleFilled(toScreen(eye), 4.0f, IM_COL32(255, 60, 40, 255));
		if (m_PlanMapPicked) draw->AddCircle(toScreen(m_PlanMapPick), 6.0f, IM_COL32(80, 200, 255, 255), 0, 2.0f);
		if (ImGui::IsItemHovered())
		{
			const ImVec2 mouse = ImGui::GetMousePos();
			const glm::vec2 world = m_PlanView.MapToWorld({ (mouse.x - at.x) / side, (mouse.y - at.y) / side });
			ImGui::SetTooltip("%.0f, %.0f\nclick: the camera there", static_cast<double>(world.x), static_cast<double>(world.y));
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			{
				m_PlanMapPick = world;
				m_PlanMapPicked = true;
				char line[96];
				std::snprintf(line, sizeof line, "planworld go %.0f %.0f", static_cast<double>(world.x), static_cast<double>(world.y));
				m_Commands.Execute(line);
			}
		}
		ImGui::Text("camera %.0f, %.0f", static_cast<double>(eye.x), static_cast<double>(eye.y));
		if (m_PlanMapPicked)
		{
			ImGui::SameLine();
			char label[96];
			std::snprintf(label, sizeof label, "Play at %.0f, %.0f", static_cast<double>(m_PlanMapPick.x), static_cast<double>(m_PlanMapPick.y));
			if (ImGui::Button(label))
			{
				char line[96];
				std::snprintf(line, sizeof line, "planworld play %.0f %.0f", static_cast<double>(m_PlanMapPick.x), static_cast<double>(m_PlanMapPick.y));
				m_Commands.Execute(line);
			}
		}
		ImGui::TextWrapped("%s", m_PlanView.Status().c_str());
		ImGui::End();
	}
}
