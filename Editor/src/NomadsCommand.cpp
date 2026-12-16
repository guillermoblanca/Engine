// `nomads`: the nomad phase in the editor, a band played in full on its village's map and back (step 3 of docs/SIGUIENTES_PASOS.md;
// NomadSession.h).
#include "EditorApp.h"
#include "NomadSession.h"
#include "GB/Game/NomadMap.h"
#include "GB/Gameplay/Techs.h"
#include "GB/Log.h"
#include <algorithm>
#include <imgui.h>
#include <cstdio>
#include <cstdlib>

namespace GB::Editor
{
	namespace
	{
		std::string Joined(const std::vector<std::string>& words, size_t from)
		{
			std::string s;
			for (size_t i = from; i < words.size(); ++i) s += (s.empty() ? "" : " ") + words[i];
			return s;
		}
	}

	CommandResult EditorApp::NomadsCommand(const std::vector<std::string>& a)
	{
		const std::string sub = a.empty() ? "status" : a[0];
		auto number = [&](size_t i, float fallback) { return a.size() > i ? static_cast<float>(std::atof(a[i].c_str())) : fallback; };
		if (sub == "open")
		{
			auto s = std::make_unique<NomadSession>();
			s->Seed = a.size() > 1 ? static_cast<uint32_t>(std::strtoul(a[1].c_str(), nullptr, 10)) : 7u;
			s->Km = std::clamp(number(2, 64.0f), 16.0f, 256.0f);
			s->Catalog = std::make_unique<WorldBiomeCatalog>();
			if (const std::string error = LoadWorldBiomesFile(m_AssetRoot + "/data/world/biomes.json", *s->Catalog); !error.empty()) return { false, error };
			WorldPlanDesc pd;
			pd.Seed = s->Seed;
			pd.Size = s->Km * 1000.0f;
			ScalePlanShapes(pd);
			s->Plan = std::make_unique<WorldPlan>(BuildWorldPlan(pd, *s->Catalog));
			s->Summary = std::make_unique<WorldSummary>(WorldSummary::Build(*s->Plan, *s->Catalog));
			NomadParams params;
			params.Seed = s->Seed;
			params.Bands = std::clamp(static_cast<int>(number(3, 8.0f)), 1, 32);
			params.PlayerBand = 0;
			params.Ages = NomadAgesFrom(DefaultTechs());   // the ages of the material (rules/knowledge.json): the same ladder as the clans'
			s->World = std::make_unique<NomadWorld>(*s->Summary, params);
			m_Nomads = std::move(s);
			m_ShowNomads = true;
			return { true, "nomad phase: seed " + std::to_string(m_Nomads->Seed) + ", " + std::to_string(static_cast<int>(m_Nomads->Km)) + " km, " + std::to_string(params.Bands)
				+ " bands (yours: band 0); nomads days <n> | order <band> <order> | play [band] | back | status\n" + m_Nomads->World->StatusText() };
		}
		if (!m_Nomads) return { false, "no nomad phase: nomads open [seed] [km] [bands]" };
		NomadWorld& world = *m_Nomads->World;
		if (sub == "status") return { true, "day " + std::to_string(world.Day()) + (m_Nomads->Playing >= 0 ? ", band " + std::to_string(m_Nomads->Playing) + " played in full" : std::string()) + "\n" + world.StatusText() };
		if (sub == "map") { m_ShowNomads = a.size() < 2 || a[1] != "off"; return { true, std::string("nomads map ") + (m_ShowNomads ? "shown" : "hidden") }; }
		if (sub == "days")
		{
			const int days = std::clamp(static_cast<int>(number(1, 1.0f)), 1, 365 * 50);
			world.RunDays(days);
			m_Nomads->Dirty = true;
			return { true, "day " + std::to_string(world.Day()) + "\n" + world.StatusText() };
		}
		if (sub == "order")
		{
			if (a.size() < 3) return { false, "usage: nomads order <band> <auto|goto x z|explore x z [radius]|camp|forage|settle [x z]>" };
			BandOrder order;
			std::string error;
			if (!ParseBandOrder(Joined(a, 2), order, &error)) return { false, error };
			const int band = std::atoi(a[1].c_str());
			if (!world.Order(band, order)) return { false, "band " + a[1] + " takes no order (none such, or settled already)" };
			m_Nomads->Dirty = true;
			return { true, "band " + a[1] + ": " + DescribeBandOrder(order) };
		}
		if (sub == "play")
		{
			if (m_Nomads->Playing >= 0) return { false, "band " + std::to_string(m_Nomads->Playing) + " is played already: nomads back first" };
			const int band = a.size() > 1 ? std::atoi(a[1].c_str()) : 0;
			const Band* b = world.Find(band);
			if (!b || !b->Alive() || b->Bandit) return { false, "no such band alive" };
			// it settles where it stands if it has not (the village is where the game is played); a few days for it to make camp for good
			if (b->State != BandState::Settled)
			{
				BandOrder settle;
				settle.Kind = BandOrderKind::Settle;
				world.Order(band, settle);
				for (int d = 0; d < 30 && world.Find(band)->State != BandState::Settled; ++d) world.Step();
				b = world.Find(band);
				if (b->State != BandState::Settled) return { false, "band " + std::to_string(band) + " could not settle where it is" };
			}
			m_Nomads->Settlers = SettlersOf(world, *b, 12);
			world.SetDetailed(band, true);
			m_Nomads->Playing = band;
			m_Nomads->Dirty = true;
			// its village's map: whole chunks of the plan round it, the plan's chunks drawn round them (PlanWorldView)
			if (!m_PlanView.IsOpen() || m_PlanView.Seed() != m_Nomads->Seed || m_PlanView.Km() != m_Nomads->Km)
				if (const std::string error = m_PlanView.Open(m_AssetRoot, m_Nomads->Seed, m_Nomads->Km, m_Scene); !error.empty()) return { false, error };
			m_Camera.FarPlane = 6000.0f;
			// its village as the chunks round would show it (LayVillage): the map is made with its clearing, fields, yards and tracks, the clan's
			// camp in its middle and its nearest fields marked as the clan's own (tilled, sown and drawn with the crops' models as they grow)
			const WorldPlan& plan = m_PlanView.Plan();
			const ChunkDesc chunks = m_PlanView.Chunks();
			const VillageGround dry = [&](glm::vec2 p, float* slope)
			{
				uint8_t water = 0;
				const float h = ChunkGroundAt(plan, chunks, p, &water);
				if (slope) *slope = std::max(std::abs(ChunkGroundAt(plan, chunks, p + glm::vec2(4.0f, 0.0f)) - h), std::abs(ChunkGroundAt(plan, chunks, p + glm::vec2(0.0f, 4.0f)) - h)) / 4.0f;
				return water == 0;
			};
			const std::array<float, kClimateZoneCount> zones = PlanZonesAt(plan, b->Position);
			const VillageLayout village = LayVillage(world, band, dry, 1200.0f, static_cast<ClimateZone>(std::max_element(zones.begin(), zones.end()) - zones.begin()));
			auto marks = std::make_shared<PlanVillageGround>();
			MarkVillageGround(village, *marks);
			MarkRoads(world, plan, b->Position, 800.0f, dry, *marks);
			m_PlayVillageGround = marks;
			const glm::vec2 home = b->Position;
			CommandResult r = PlayPlanSite(home, static_cast<int>(number(2, 1.0f)));
			if (!r.Ok) { m_PlayVillageGround.reset(); world.SetDetailed(band, false); m_Nomads->Playing = -1; return r; }
			FinishWorldBuild();
			const SettlerSeed& seed = m_Nomads->Settlers;
			const glm::vec2 camp = home - m_PlanView.Origin();
			CommandResult game = StartPlanGame(std::max(1, seed.Members), 1, seed.Know, seed.FoodDays, true, &camp);
			if (!game.Ok) return game;
			// (its nearest fields on the map, up to one a few members: the clan's to work)
			std::vector<const VillagePlot*> near;
			for (const VillagePlot& f : village.Plots)
			{
				const glm::vec2 l = f.Centre - m_PlanView.Origin();
				if (std::abs(l.x) < 0.5f * m_PlanView.Play().Size - 20.0f && std::abs(l.y) < 0.5f * m_PlanView.Play().Size - 20.0f) near.push_back(&f);
			}
			std::sort(near.begin(), near.end(), [&](const VillagePlot* x, const VillagePlot* y) { return glm::length(x->Centre - home) < glm::length(y->Centre - home); });
			const int fields = std::min(static_cast<int>(near.size()), std::max(1, seed.Members / 4));
			for (int k = 0; k < fields && village.Plots.size() > 0; ++k) m_Tribe.MarkField(near[static_cast<size_t>(k)]->Centre - m_PlanView.Origin() - glm::vec2(3.0f), 0);
			char text[256];
			std::snprintf(text, sizeof text, "band %d (%s, %.0f people) plays its village at %.0f %.0f: %d members, %.0f days of food; ", band, seed.Name.c_str(),
				static_cast<double>(seed.People), static_cast<double>(b->Position.x), static_cast<double>(b->Position.y), seed.Members, static_cast<double>(seed.FoodDays));
			return { true, text + game.Message };
		}
		if (sub == "back")
		{
			const int band = m_Nomads->Playing;
			if (band < 0) return { false, "no band is played in full (nomads play [band])" };
			// what happened to it: its people (the members stand for them), its food and its fields go back to the nomad world, which lives it again
			int alive = 0;
			for (const TribeMember& m : m_Tribe.Members()) alive += !m.Dead && !m.Player ? 1 : 0;
			const SettlerSeed& seed = m_Nomads->Settlers;
			const float people = seed.Members > 0 ? seed.People * static_cast<float>(alive) / static_cast<float>(seed.Members) : static_cast<float>(alive);
			float fields = 0.0f;
			for (const Field& f : m_Tribe.Economy().Fields) fields += static_cast<float>(f.Plots.size()) * f.Spacing * f.Spacing / 10000.0f;
			const float food = m_Tribe.FoodDays();
			world.SyncDetailed(band, people, food, fields);
			int learnt = 0;   // what the clan learnt in full that the large map models (the skills and the ages of the material: the tree's ids)
			for (const std::string& tech : m_Tribe.Knowledge().Clan()) learnt += world.Know(band, tech, "its clan played in full") ? 1 : 0;
			world.SetDetailed(band, false);
			m_Nomads->Playing = -1;
			m_Nomads->Dirty = true;
			Execute("play off");
			char text[240];
			std::snprintf(text, sizeof text, "band %d is back in the nomad world: %.1f people (%d of %d members alive), %.1f days of food, %.2f ha of fields, %d techniques learnt", band,
				static_cast<double>(people), alive, seed.Members, static_cast<double>(food), static_cast<double>(fields), learnt);
			return { true, text };
		}
		// step 5 of docs/SIGUIENTES_PASOS.md: your band's word to another (NomadWorld::Propose)
		if (sub == "ally" || sub == "peace" || sub == "war")
		{
			if (a.size() < 2) return { false, "usage: nomads " + sub + " <band>" };
			const std::string answer = world.Propose(0, std::atoi(a[1].c_str()), sub);
			if (answer.empty()) return { false, "no such band to speak to" };
			m_Nomads->Dirty = true;
			return { true, answer };
		}
		// a village's rule for growing (NomadWorld::Grow): auto, grow (widen its land, keep its people), split (found daughter villages), hold
		if (sub == "rules")
		{
			VillageGrowth g;
			if (a.size() < 3 || !ParseVillageGrowth(a[2], g)) return { false, "usage: nomads rules <band> <auto|grow|split|hold>" };
			if (!world.SetGrowth(std::atoi(a[1].c_str()), g)) return { false, "no such band alive" };
			m_Nomads->Dirty = true;
			return { true, "band " + a[1] + " grows: " + VillageGrowthName(g) };
		}
		if (sub == "close") { m_Nomads.reset(); m_ShowNomads = false; return { true, "nomad phase closed" }; }
		return { false, "usage: nomads open [seed] [km] [bands] | days <n> | order <band> <order> | play [band] [chunks] | back | ally|peace|war <band> | rules <band> <auto|grow|split|hold> | map [off] | status | close" };
	}

	void EditorApp::SyncPlanVillages()
	{
		m_PlanView.Hour = std::fmod(m_Tod.Hours, 24.0f);
		const bool same = m_Nomads && m_PlanView.IsOpen() && m_PlanView.Seed() == m_Nomads->Seed && m_PlanView.Km() == m_Nomads->Km;
		if (!same)
		{
			if (m_PlanView.NomadVillages() > 0) { m_PlanView.SetRoads({}); m_PlanView.SetVillages({}); }
			if (m_Nomads) m_Nomads->VillagesDay = -1;
			return;
		}
		NomadSession& s = *m_Nomads;
		const NomadWorld& world = *s.World;
		const glm::vec2 site = m_PlanView.Origin();
		if (s.VillagesDay == world.Day() && s.VillagesPlaying == s.Playing && s.VillagesSite == site) return;
		s.VillagesDay = world.Day();
		s.VillagesPlaying = s.Playing;
		s.VillagesSite = site;
		// the other villages near the map (the one played is the map itself), laid out as their photos are (LayVillage) on the plan's ground
		const WorldPlan& plan = m_PlanView.Plan();
		const ChunkDesc chunks = m_PlanView.Chunks();
		const VillageGround dry = [&](glm::vec2 p, float* slope)
		{
			uint8_t water = 0;
			const float h = ChunkGroundAt(plan, chunks, p, &water);
			if (slope) *slope = std::max(std::abs(ChunkGroundAt(plan, chunks, p + glm::vec2(4.0f, 0.0f)) - h), std::abs(ChunkGroundAt(plan, chunks, p + glm::vec2(0.0f, 4.0f)) - h)) / 4.0f;
			return water == 0;
		};
		std::vector<VillageLayout> villages;
		for (const Band& b : world.Bands())
			if (b.Alive() && !b.Bandit && b.State == BandState::Settled && glm::distance(b.Position, site) < s.VillagesNear)   // (the one played too: what of it lies past its map)
			{
				const std::array<float, kClimateZoneCount> zones = PlanZonesAt(plan, b.Position);
				villages.push_back(LayVillage(world, b.Id, dry, 1200.0f, static_cast<ClimateZone>(std::max_element(zones.begin(), zones.end()) - zones.begin())));
			}
		m_PlanView.Day = world.Day();
		PlanVillageGround roads;   // (the roads between the villages round the map, worn by their trade)
		MarkRoads(world, plan, site, s.VillagesNear, dry, roads);
		m_PlanView.SetRoads(std::move(roads.Tracks));
		m_PlanView.SetVillages(std::move(villages));
	}

	void EditorApp::DrawNomadsWindow()
	{
		if (!m_Nomads) return;
		NomadSession& s = *m_Nomads;
		if (s.Dirty || !s.Map)
		{
			const Image im = RenderNomadMap(*s.Plan, *s.Catalog, *s.World, -1, 1, false, 2);
			s.Map = std::make_unique<Texture2D>(im, TextureEncoding::SRGB);
			s.MapWidth = static_cast<int>(im.Width);
			s.MapHeight = static_cast<int>(im.Height);
			s.Dirty = false;
		}
		ImGui::SetNextWindowSize(ImVec2(480.0f, 640.0f), ImGuiCond_FirstUseEver);
		if (!ImGui::Begin("Nomads", &m_ShowNomads)) { ImGui::End(); return; }
		const float side = std::max(64.0f, std::min(ImGui::GetContentRegionAvail().x, 420.0f));
		const ImVec2 at = ImGui::GetCursorScreenPos();
		const float h = side * static_cast<float>(s.MapHeight) / static_cast<float>(std::max(1, s.MapWidth));
		ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(s.Map->GetID())), ImVec2(side, h));
		const float size = static_cast<float>(s.Plan->N) * s.Plan->Desc.Cell;
		if (ImGui::IsItemHovered())
		{
			const ImVec2 mouse = ImGui::GetMousePos();
			const glm::vec2 world = s.Plan->Min + glm::vec2((mouse.x - at.x) / side, (mouse.y - at.y) / h) * size;
			ImGui::SetTooltip("%.0f, %.0f\nclick: your band goes there", static_cast<double>(world.x), static_cast<double>(world.y));
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			{
				char line[96];
				std::snprintf(line, sizeof line, "nomads order 0 goto %.0f %.0f", static_cast<double>(world.x), static_cast<double>(world.y));
				m_Commands.Execute(line);
			}
		}
		ImGui::Text("Day %d (year %.1f)%s", s.World->Day(), static_cast<double>(s.World->Years()), s.Playing >= 0 ? "  - a band is played in full" : "");
		for (const auto& [label, days] : { std::pair<const char*, int>{ "+1 day", 1 }, { "+30 days", 30 }, { "+1 year", 365 } })
		{
			ImGui::SameLine();
			if (ImGui::Button(label)) m_Commands.Execute("nomads days " + std::to_string(days));
		}
		if (s.Playing >= 0 && ImGui::Button("Back to the nomad world")) m_Commands.Execute("nomads back");
		// your village's rule for growing
		if (const Band* mine = s.World->Find(0); mine && mine->Alive() && mine->State == BandState::Settled)
		{
			ImGui::Text("Your village grows: %s (life %.2f, %.0f%% specialists)", VillageGrowthName(mine->Growth), static_cast<double>(mine->Quality), static_cast<double>(100.0f * mine->Specialists));
			for (const char* rule : { "auto", "grow", "split", "hold" })
			{
				ImGui::SameLine();
				if (ImGui::SmallButton(rule)) m_Commands.Execute(std::string("nomads rules 0 ") + rule);
			}
		}
		if (ImGui::BeginTable("bands", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0.0f, 200.0f)))
		{
			for (const Band& b : s.World->Bands())
			{
				if (!b.Alive()) continue;
				ImGui::TableNextRow();
				ImGui::TableNextColumn(); ImGui::Text("%d %s%s", b.Id, b.Name.c_str(), b.Player ? " (yours)" : b.Bandit ? " (bandits)" : "");
				ImGui::TableNextColumn(); ImGui::Text("%.0f people", static_cast<double>(b.Population));
				ImGui::TableNextColumn();
				if (b.State == BandState::Settled)   // the village: its land, how good life is, its specialists (NomadWorld::Grow)
				{
					ImGui::Text("village, %.1f km", static_cast<double>(s.World->VillageRadius(b) * 0.001f));
					if (ImGui::IsItemHovered())
						ImGui::SetTooltip("life %.2f, %.0f%% specialists, rule: %s", static_cast<double>(b.Quality), static_cast<double>(100.0f * b.Specialists), VillageGrowthName(b.Growth));
				}
				else ImGui::TextUnformatted(BandStateName(b.State));
				ImGui::TableNextColumn();
				ImGui::PushID(b.Id);
				if (s.Playing < 0 && !b.Bandit && ImGui::SmallButton("Play")) m_Commands.Execute("nomads play " + std::to_string(b.Id));
				// your band's word to this one (step 5): where you stand with it and the three choices
				ImGui::TableNextColumn();
				if (b.Id != 0)
				{
					const float r = s.World->Relation(0, b.Id);
					ImGui::Text("%s %+.1f", s.World->AtWar(0, b.Id) ? "war" : s.World->Allied(0, b.Id) ? "ally" : "", static_cast<double>(r));
					for (const char* word : { "ally", "peace", "war" })
					{
						ImGui::SameLine();
						if (ImGui::SmallButton(word)) m_Commands.Execute(std::string("nomads ") + word + " " + std::to_string(b.Id));
					}
				}
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		ImGui::End();
	}
}
