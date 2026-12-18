// The colony's guide (ColonyGuide.h): the map at the bottom left, the markers of the resources the clan knows over the world, the places
// worth settling and the tutorial's card. What it reads is the clan's own knowledge (its memory and the ground it has seen), never more:
// the map shows what the clan could tell a newcomer. The UI decides nothing: the clicks queue `colony map ...`, `colony tutorial ...` and
// `colony settle ...`, which the scripts use as well.
//   colony map [status] | on | off | fold | big [on|off] | zoom <metres>|in|out|all | look <x> <z> | show <wood|food|stone|fiber|water|other|moves|sites|markers|all|none> [on|off] | sites
//   colony tutorial [status] | on | off | next | back | reset | step <n>
#include "EditorApp.h"
#include "GameTheme.h"
#include "MapColours.h"
#include "SceneEditor.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/WorkPosts.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/Routes.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/World/Biome.h"
#include "GB/World/Regions.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <sstream>

namespace GB::Editor
{
	namespace
	{
		namespace T = GameTheme;

		// The ground the clan has seen: its map (Atlas.Seen) and what a member had in view and has not told at the camp yet (Atlas.Pending), as
		// SurveySite counts it (UNI-3b): the fog lifts where a member walks, before it walks back.
		std::vector<uint8_t> SeenGround(const Tribe& t)
		{
			const ClanAtlas& atlas = t.Exploration().Atlas;
			std::vector<uint8_t> seen = atlas.Seen;
			if (seen.empty()) return seen;
			for (const auto& [who, cells] : atlas.Pending)
				for (const auto& [cell, when] : cells)
					if (cell >= 0 && cell < static_cast<int>(seen.size())) seen[static_cast<size_t>(cell)] = 1;
			return seen;
		}
		using Json = nlohmann::json;

		ImU32 Rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

		// the colour of each layer on the map and round its markers
		ImU32 LayerColour(int layer)
		{
			static const ImU32 kColours[kGuideLayers] = {
				Rgb(166, 112, 62),    // wood
				Rgb(222, 86, 86),     // food
				Rgb(186, 186, 192),   // stone
				Rgb(200, 212, 96),    // fibre
				Rgb(96, 168, 236),    // water
				Rgb(196, 128, 220),   // the rest (clay, salt, ores...)
			};
			return layer >= 0 && layer < kGuideLayers ? kColours[layer] : T::Bone;
		}

		const char* LayerLabel(int layer)
		{
			static const char* kLabels[kGuideLayers] = { "Wood", "Food", "Stone", "Fibre", "Water", "Other" };
			return layer >= 0 && layer < kGuideLayers ? kLabels[layer] : "";
		}

		// what a layer holds, in a sentence ("where your clan knows there is wood")
		const char* LayerWhat(int layer)
		{
			static const char* kWhat[kGuideLayers] = { "wood", "food", "stone", "fibre and reeds", "water", "clay, salt, ores and the rest" };
			return layer >= 0 && layer < kGuideLayers ? kWhat[layer] : "";
		}

		int LayerNamed(const std::string& id)
		{
			for (int i = 0; i < kGuideLayers; ++i) if (id == kGuideLayerIds[i]) return i;
			if (id == "fibre") return static_cast<int>(GuideLayer::Fiber);
			return -1;
		}

		std::string Coord(float v)
		{
			char s[32];
			std::snprintf(s, sizeof s, "%.1f", static_cast<double>(v));
			std::string out = s;
			if (out.size() > 2 && out.compare(out.size() - 2, 2, ".0") == 0) out.resize(out.size() - 2);
			return out == "-0" ? "0" : out;
		}

		ImU32 Darker(ImU32 c, float k)
		{
			auto ch = [&](int shift) { return static_cast<int>(static_cast<float>((c >> shift) & 0xFF) * k); };
			return IM_COL32(ch(IM_COL32_R_SHIFT), ch(IM_COL32_G_SHIFT), ch(IM_COL32_B_SHIFT), 255);
		}

		bool IsWood(const std::string& item) { return item == "wood" || item == "log" || item == "branch"; }
		bool IsStone(const std::string& item) { return item == "stone" || item == "flint" || item == "granite"; }

		// T407: a mission's objective with its numbers ({0}, {1}... -> values; a placeholder with no value stays as it is)
		std::string FillObjective(std::string text, const std::vector<int>& values)
		{
			for (size_t i = 0; i < values.size(); ++i)
			{
				const std::string mark = "{" + std::to_string(i) + "}", value = std::to_string(values[i]);
				for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at + value.size())) text.replace(at, mark.size(), value);
			}
			return text;
		}

		// The objective cut into what it asks ("Find water and food") and its parts ("water 0/1", "food 1/1"): after the first ": ", split at
		// ", ", without the closing full stop. No ": " -> no parts (the whole sentence is the head).
		void SplitObjective(const std::string& text, std::string& head, std::vector<std::string>& parts)
		{
			parts.clear();
			const size_t colon = text.find(": ");
			if (colon == std::string::npos) { head = text; return; }
			head = text.substr(0, colon);
			std::string tail = text.substr(colon + 2);
			while (!tail.empty() && (tail.back() == '.' || tail.back() == ' ')) tail.pop_back();
			for (size_t from = 0;;)
			{
				const size_t comma = tail.find(", ", from);
				parts.push_back(tail.substr(from, comma == std::string::npos ? std::string::npos : comma - from));
				if (comma == std::string::npos) break;
				from = comma + 2;
			}
		}
	}

	// ------------------------------------------------------------------ what a node of the memory is, as a layer
	int EditorApp::GuideLayerOf(const std::string& kind, const Tribe& t) const
	{
		if (kind == "well") return static_cast<int>(GuideLayer::Water);
		const auto def = m_NodeDefs.find(kind);
		if (def == m_NodeDefs.end()) return -1;
		const std::string& item = def->second.Item;
		if (IsWood(item) || def->second.Kind.rfind("Wood", 0) == 0) return static_cast<int>(GuideLayer::Wood);
		if (IsStone(item) || def->second.Kind.rfind("Stone", 0) == 0 || def->second.Kind.rfind("Loose.Stone", 0) == 0) return static_cast<int>(GuideLayer::Stone);
		if (t.IsFood(item)) return static_cast<int>(GuideLayer::Food);
		if (item == "fiber" || item == "reed") return static_cast<int>(GuideLayer::Fiber);
		return static_cast<int>(GuideLayer::Other);
	}

	// ------------------------------------------------------------------ the ground's colours, once per world
	void EditorApp::GuideGround()
	{
		ColonyGuideState& g = m_Guide;
		if (!m_World.IsBuilt()) { g.Ground.clear(); return; }
		if (g.GroundOf == m_World.BuildCount() && !g.Ground.empty()) return;
		const GeneratedWorld& world = m_World.World();
		if (!world.TerrainRef) return;
		const Heightmap& hm = world.TerrainRef->GetHeightmap();
		g.Min = hm.GetMin();
		g.Max = hm.GetMax();
		g.Res = 256;
		g.Ground.assign(static_cast<size_t>(g.Res) * static_cast<size_t>(g.Res), 0);
		const float low = hm.GetMinHeight(), high = std::max(hm.GetMaxHeight(), low + 1.0f);
		for (int j = 0; j < g.Res; ++j)
			for (int i = 0; i < g.Res; ++i)
			{
				const float x = g.Min.x + (g.Max.x - g.Min.x) * (static_cast<float>(i) + 0.5f) / static_cast<float>(g.Res);
				const float z = g.Min.y + (g.Max.y - g.Min.y) * (static_cast<float>(j) + 0.5f) / static_cast<float>(g.Res);
				const Biome b = world.BiomeAt(x, z);
				glm::vec3 c = BiomeColour(b);
				if (b != Biome::Water) c = ShadedGround(c, hm.GetNormal(x, z), (hm.GetHeight(x, z) - low) / (high - low));
				g.Ground[static_cast<size_t>(j) * static_cast<size_t>(g.Res) + static_cast<size_t>(i)] =
					IM_COL32(static_cast<int>(c.r * 255.0f), static_cast<int>(c.g * 255.0f), static_cast<int>(c.b * 255.0f), 255);
			}
		g.GroundOf = m_World.BuildCount();
	}

	// ------------------------------------------------------------------ the places worth settling
	// As Tribe::SiteScore measures a camp (ClanExplore.cpp): for every item the clan's nodes give, the nodes of it the clan knows within the home
	// radius (three or more count in full, the food twice), the water near and the danger of the region; on a grid of the ground the clan has seen.
	// The memory is put in bins first, so the grid of a whole valley is made in a few milliseconds. The best three are checked with SurveySite.
	void EditorApp::GuideSites(const Tribe& t, bool now)
	{
		ColonyGuideState& g = m_Guide;
		const double clock = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
		if (!now && g.SitesTime >= 0.0 && clock - g.SitesTime < 3.0 && clock >= g.SitesTime) return;
		g.SitesTime = clock;
		g.Score.clear();
		g.Picks.clear();
		GuideGround();
		if (g.Ground.empty()) return;
		const MigrationRules& rules = t.Config.Explore.Migration;
		const float radius = std::max(rules.HomeRadius, 10.0f);
		g.Step = std::max(radius * 0.6f, 20.0f);
		g.SitesMin = g.Min;
		g.SitesX = std::max(1, static_cast<int>(std::ceil((g.Max.x - g.Min.x) / g.Step)));
		g.SitesZ = std::max(1, static_cast<int>(std::ceil((g.Max.y - g.Min.y) / g.Step)));
		// the items the clan's nodes give, and their weights (the food weighs most: a clan lives where it can eat)
		std::vector<std::string> items;
		{
			std::set<std::string> all;
			for (const auto& [id, def] : m_NodeDefs) all.insert(def.Item);
			items.assign(all.begin(), all.end());
		}
		std::vector<float> weight(items.size());
		float weights = 0.0f;
		for (size_t i = 0; i < items.size(); ++i) { weight[i] = t.IsFood(items[i]) ? 2.0f : 1.0f; weights += weight[i]; }
		// the memory in bins of the home radius: (position, item index, -1 for a well)
		struct Known { glm::vec2 Pos; int Item; };
		const int bx = std::max(1, static_cast<int>(std::ceil((g.Max.x - g.Min.x) / radius))), bz = std::max(1, static_cast<int>(std::ceil((g.Max.y - g.Min.y) / radius)));
		std::vector<std::vector<Known>> bins(static_cast<size_t>(bx) * static_cast<size_t>(bz));
		auto binOf = [&](glm::vec2 p, int& i, int& j)
		{
			i = std::clamp(static_cast<int>((p.x - g.Min.x) / radius), 0, bx - 1);
			j = std::clamp(static_cast<int>((p.y - g.Min.y) / radius), 0, bz - 1);
		};
		for (const auto& [name, e] : t.ClanMemory().All())
		{
			int item = -2;
			if (e.Kind == "well") item = -1;
			else if (const auto def = m_NodeDefs.find(e.Kind); def != m_NodeDefs.end())
			{
				if (e.Amount == 0 && def->second.RegenSeconds <= 0.0f) continue;   // (spent for good)
				item = static_cast<int>(std::lower_bound(items.begin(), items.end(), def->second.Item) - items.begin());
			}
			if (item == -2) continue;
			int i = 0, j = 0;
			binOf(e.Pos, i, j);
			bins[static_cast<size_t>(j) * static_cast<size_t>(bx) + static_cast<size_t>(i)].push_back({ e.Pos, item });
		}
		const RegionMap* regions = t.Regions();
		const std::vector<uint8_t> seen = SeenGround(t);
		const glm::vec2 camp = t.Config.Economy.Camp;
		const float risk = t.Config.Explore.Expeditions.RiskWeight;
		g.Score.assign(static_cast<size_t>(g.SitesX) * static_cast<size_t>(g.SitesZ), -9.0f);
		g.Best = -1e9f;
		g.Worst = 1e9f;
		std::vector<int> near(items.size());
		for (int pz = 0; pz < g.SitesZ; ++pz)
			for (int px = 0; px < g.SitesX; ++px)
			{
				const glm::vec2 at = g.SitesMin + g.Step * glm::vec2(static_cast<float>(px) + 0.5f, static_cast<float>(pz) + 0.5f);
				bool known = glm::distance(at, camp) <= radius;
				if (!known && regions && !seen.empty())
				{
					const int cell = regions->CellAt(at);
					known = cell >= 0 && cell < static_cast<int>(seen.size()) && seen[static_cast<size_t>(cell)] != 0;
				}
				if (!known) continue;
				const RegionSummary* region = regions ? regions->Find(regions->RegionAt(at)) : nullptr;
				if (region && region->Water) continue;
				std::fill(near.begin(), near.end(), 0);
				bool well = false;
				int ci = 0, cj = 0;
				binOf(at, ci, cj);
				for (int j = std::max(0, cj - 1); j <= std::min(bz - 1, cj + 1); ++j)
					for (int i = std::max(0, ci - 1); i <= std::min(bx - 1, ci + 1); ++i)
						for (const Known& k : bins[static_cast<size_t>(j) * static_cast<size_t>(bx) + static_cast<size_t>(i)])
						{
							if (glm::distance(k.Pos, at) > radius) continue;
							if (k.Item < 0) well = true;
							else ++near[static_cast<size_t>(k.Item)];
						}
				float sum = 0.0f;
				for (size_t i = 0; i < items.size(); ++i) sum += weight[i] * std::min(static_cast<float>(near[i]), 3.0f) / 3.0f;
				float score = weights > 0.0f ? sum / weights : 0.0f;
				if (well || (regions && regions->WaterDistanceAt(at) <= rules.WaterLost)) score += 0.3f;
				if (region) score -= 0.5f * risk * region->Danger;
				g.Score[static_cast<size_t>(pz) * static_cast<size_t>(g.SitesX) + static_cast<size_t>(px)] = score;
				g.Best = std::max(g.Best, score);
				g.Worst = std::min(g.Worst, score);
			}
		if (g.Best < g.Worst) return;   // (nothing known)
		// the best three, at least two home radii apart, each checked as the Home tab checks a place (the clan can reach it, it is not water)
		std::vector<int> order;
		for (int i = 0; i < static_cast<int>(g.Score.size()); ++i) if (g.Score[static_cast<size_t>(i)] > -8.0f) order.push_back(i);
		std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return g.Score[static_cast<size_t>(a)] > g.Score[static_cast<size_t>(b)]; });
		int tries = 0;
		for (const int i : order)
		{
			if (g.Picks.size() >= 3 || tries >= 12) break;
			const glm::vec2 at = g.SitesMin + g.Step * glm::vec2(static_cast<float>(i % g.SitesX) + 0.5f, static_cast<float>(i / g.SitesX) + 0.5f);
			if (std::any_of(g.Picks.begin(), g.Picks.end(), [&](const ColonyGuideState::Pick& p) { return glm::distance(p.At, at) < 2.0f * radius; })) continue;
			++tries;
			const SiteSurvey s = t.SurveySite(at);
			if (!s.Ok) continue;
			ColonyGuideState::Pick p;
			p.At = at;
			p.Score = s.Score;
			p.Water = s.Well ? 0.0f : s.WaterDistance;
			for (const auto& [item, n] : s.Food) p.Food += n;
			for (const auto& [item, n] : s.Other) (IsWood(item) ? p.Wood : IsStone(item) ? p.Stone : p.Others) += n;
			p.Missing = s.Missing;
			g.Picks.push_back(p);
		}
	}

	// ------------------------------------------------------------------ the map, bottom left
	void EditorApp::DrawColonyMap(float ox, float oy, float w, float h, const Tribe& t)
	{
		ColonyGuideState& g = m_Guide;
		g.MapBox = {};
		if (!g.MapOn || !m_World.IsBuilt()) return;
		GuideGround();
		if (g.Ground.empty()) return;
		if (g.Sites) GuideSites(t, false);
		const Lang& L = m_Lang;
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		auto tip = [&](const std::string& text) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", text.c_str()); };
		const bool big = g.Big;
		const bool folded = g.Folded && !big;
		// (the big one fits between the top bar and the hand's bar: its title and layers above it, the best places below)
		const float side = big ? std::clamp(std::min(w * 0.8f, h - (g.Sites ? 350.0f : 280.0f)), 300.0f, 1600.0f) : std::clamp(std::min(w, h) * 0.27f, 180.0f, 270.0f);
		const ImGuiWindowFlags fixed = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollbar;
		if (big) ImGui::SetNextWindowPos(ImVec2(ox + w * 0.5f, oy + 44.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
		else PanelPlace("map", ox + T::Margin, oy + h - T::Margin, 0.0f, 1.0f);   // QoL (T453): the small map goes where it was dragged
		if (ImGui::Begin("Map##colonyguide", nullptr, fixed))
		{
			if (!big) PanelGrip("map");
			// ---- the title: the name, the zoom, the tutorial, the big map and the fold
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text("Map").c_str());
			float buttons = 4.0f * (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x) + ImGui::CalcTextSize(L.Text("Tutorial").c_str()).x + 2.0f * ImGui::GetStyle().FramePadding.x;
			if (!big) buttons += ImGui::CalcTextSize("[ ]").x + 2.0f * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;   // (the big map's button)
			ImGui::SameLine(std::max(ImGui::GetCursorPosX(), side - buttons + ImGui::GetStyle().WindowPadding.x));
			if (ImGui::Button((L.Text("Tutorial") + "###maptutorial").c_str())) run(g.Tutorial ? "colony tutorial off" : "colony tutorial on");
			tip(L.Text("Open or close the guide of the first steps"));
			ImGui::SameLine();
			ImGui::BeginDisabled(folded);
			if (ImGui::Button("-###mapout", ImVec2(ImGui::GetFrameHeight(), 0.0f))) run("colony map zoom out");
			tip(L.Text("See more ground"));
			ImGui::SameLine();
			if (ImGui::Button("+###mapin", ImVec2(ImGui::GetFrameHeight(), 0.0f))) run("colony map zoom in");
			tip(L.Text("See closer"));
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (big)
			{
				if (ImGui::Button("x###mapbig", ImVec2(ImGui::GetFrameHeight(), 0.0f))) run("colony map big off");
				tip(L.Text("Close the big map (M)"));
			}
			else
			{
				if (ImGui::Button("[ ]###mapbig", ImVec2(0.0f, 0.0f))) run("colony map big on");
				tip(L.Text("The big map, to plan (M)"));
				ImGui::SameLine();
				if (ImGui::Button(g.Folded ? "^###mapfold" : "v###mapfold", ImVec2(ImGui::GetFrameHeight(), 0.0f))) run("colony map fold");
				tip(L.Text(g.Folded ? "Show the map" : "Fold the map"));
			}
			// T417: the sources of one item (the encyclopedia's "See the sources on the map"): its name, how many the clan knows, back to its page
			if (!m_Codex.Index.Built) CodexBuild();
			auto givesItem = [&](const std::string& kind)
			{
				if (g.Item.empty()) return false;
				const auto it = m_Codex.Index.NodeItems.find(kind);
				return it != m_Codex.Index.NodeItems.end() && std::find(it->second.begin(), it->second.end(), g.Item) != it->second.end();
			};
			if (!g.Item.empty() && !folded)
			{
				int n = 0;
				for (const auto& [name, e] : t.ClanMemory().All()) if (givesItem(e.Kind) && e.Amount != 0) ++n;
				const ImVec2 ip = ImGui::GetCursorScreenPos();
				const float is = ImGui::GetFrameHeight();
				ImGui::Dummy(ImVec2(is, is));
				IconAt(ImGui::GetWindowDrawList(), g.Item, ip.x, ip.y, is);
				ImGui::SameLine();
				ImGui::AlignTextToFramePadding();
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", (n > 0 ? L.Text("Sources of {0}: {1} known", Lang::Cap(L.Name("item", g.Item)), n)
					: L.Text("No source of {0} known yet: explore", Lang::Cap(L.Name("item", g.Item)))).c_str());
				ImGui::SameLine();
				if (ImGui::SmallButton((L.Text("Encyclopedia") + "###mapcodex").c_str())) { run("colony map big off"); run("colony codex open"); }
				tip(L.Text("Back to its page in the encyclopedia"));
				ImGui::SameLine();
				if (ImGui::SmallButton((L.Text("Hide") + "###mapitemoff").c_str())) run("colony map item off");
				tip(L.Text("Stop marking its sources"));
			}
			if (!folded)
			{
				// ---- the layers: a button each, lit when on
				const float bw = (side - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f;
				auto toggle = [&](const std::string& id, const std::string& label, ImU32 colour, const char* icon, bool on, const std::string& command, const std::string& help)
				{
					ImGui::PushID(id.c_str());
					const ImVec2 at = ImGui::GetCursorScreenPos();
					const float hgt = ImGui::GetFrameHeight();
					if (ImGui::InvisibleButton("b", ImVec2(bw, hgt))) run(command);
					const bool hovered = ImGui::IsItemHovered();
					ImDrawList* wl = ImGui::GetWindowDrawList();
					wl->AddRectFilled(at, ImVec2(at.x + bw, at.y + hgt), on ? T::HideActive : hovered ? T::HideHover : T::HideRaised, 4.0f);
					wl->AddRect(at, ImVec2(at.x + bw, at.y + hgt), on ? colour : T::HideLine, 4.0f, 0, on ? 2.0f : 1.0f);
					const float s = hgt - 6.0f;
					if (!icon || !IconAt(wl, icon, at.x + 4.0f, at.y + 3.0f, s, on ? 0xFFFFFFFF : 0x99FFFFFF)) wl->AddCircleFilled(ImVec2(at.x + 4.0f + s * 0.5f, at.y + hgt * 0.5f), s * 0.35f, colour);
					wl->PushClipRect(at, ImVec2(at.x + bw - 2.0f, at.y + hgt), true);
					wl->AddText(ImVec2(at.x + s + 8.0f, at.y + (hgt - ImGui::GetTextLineHeight()) * 0.5f), on ? T::Bone : T::BoneDim, label.c_str());
					wl->PopClipRect();
					if (hovered) ImGui::SetTooltip("%s", help.c_str());
					ImGui::PopID();
				};
				for (int i = 0; i < kGuideLayers; ++i)
				{
					if (i % 3 != 0) ImGui::SameLine();
					toggle(kGuideLayerIds[i], L.Text(LayerLabel(i)), LayerColour(i), Concept(std::string("layer.") + kGuideLayerIds[i]).Icon.c_str(), g.Show[static_cast<size_t>(i)], std::string("colony map show ") + kGuideLayerIds[i],
						L.Text("Where your clan knows there is {0}: on the map and over the world near the camera", L.Text(LayerWhat(i))));
				}
				toggle("moves", L.Text("People"), T::Ochre, nullptr, g.Moves, "colony map show moves", L.Text("Your people on the map, with a line to where each one is going"));
				ImGui::SameLine();
				toggle("sites", L.Text("Places"), T::Good, nullptr, g.Sites, "colony map show sites",
					L.Text("Where it is good to settle: green has food, water, wood and stone known near it, red little. The best three have a number."));
				ImGui::SameLine();
				toggle("markers", L.Text("In the world"), T::Bone, nullptr, g.Markers, "colony map show markers", L.Text("The resources turned on also drawn over the world, near the camera"));

				// ---- the ground
				const glm::vec2 worldSize = g.Max - g.Min;
				const float whole = std::max(worldSize.x, worldSize.y);
				const float wanted = big ? g.BigSpan : g.Span;
				const float span = wanted > 0.0f ? std::min(wanted, whole) : whole;
				glm::vec2 centre = big ? g.BigCentre : glm::vec2(m_Camera.Target.x, m_Camera.Target.z);
				if (span >= whole) centre = (g.Min + g.Max) * 0.5f;
				else centre = glm::clamp(centre, g.Min + span * 0.5f, g.Max - span * 0.5f);
				const glm::vec2 from = centre - span * 0.5f;
				ImGui::Dummy(ImVec2(0.0f, 2.0f));
				const ImVec2 at = ImGui::GetCursorScreenPos();
				ImGui::InvisibleButton("map", ImVec2(side, side), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
				const bool hovered = ImGui::IsItemHovered();
				ImDrawList* dl = ImGui::GetWindowDrawList();
				auto toMap = [&](glm::vec2 p) { return ImVec2(at.x + (p.x - from.x) / span * side, at.y + (p.y - from.y) / span * side); };
				auto toWorld = [&](ImVec2 s) { return from + glm::vec2((s.x - at.x) / side, (s.y - at.y) / side) * span; };
				auto inside = [&](glm::vec2 p) { return p.x >= from.x && p.y >= from.y && p.x <= from.x + span && p.y <= from.y + span; };
				dl->PushClipRect(at, ImVec2(at.x + side, at.y + side), true);
				dl->AddRectFilled(at, ImVec2(at.x + side, at.y + side), Rgb(18, 14, 10));
				const RegionMap* regions = t.Regions();
				const std::vector<uint8_t> seen = SeenGround(t);
				const bool fog = regions && !seen.empty();
				const glm::vec2 camp = t.Config.Economy.Camp;
				const float home = t.Config.Explore.Migration.HomeRadius;
				auto known = [&](glm::vec2 p)
				{
					if (!fog || glm::distance(p, camp) <= home) return true;
					const int cell = regions->CellAt(p);
					return cell >= 0 && cell < static_cast<int>(seen.size()) && seen[static_cast<size_t>(cell)] != 0;
				};
				const int kCells = big ? 180 : 72;
				const float cell = side / static_cast<float>(kCells);
				const float range = g.Best - g.Worst;
				for (int j = 0; j < kCells; ++j)
					for (int i = 0; i < kCells; ++i)
					{
						const glm::vec2 p = from + span * glm::vec2((static_cast<float>(i) + 0.5f) / kCells, (static_cast<float>(j) + 0.5f) / kCells);
						if (p.x < g.Min.x || p.y < g.Min.y || p.x > g.Max.x || p.y > g.Max.y) continue;
						const int gi = std::clamp(static_cast<int>((p.x - g.Min.x) / worldSize.x * static_cast<float>(g.Res)), 0, g.Res - 1);
						const int gj = std::clamp(static_cast<int>((p.y - g.Min.y) / worldSize.y * static_cast<float>(g.Res)), 0, g.Res - 1);
						ImU32 c = g.Ground[static_cast<size_t>(gj) * static_cast<size_t>(g.Res) + static_cast<size_t>(gi)];
						const bool seenHere = known(p);
						if (!seenHere) c = Darker(c, 0.3f);   // (what the clan has not explored)
						const ImVec2 a(at.x + static_cast<float>(i) * cell, at.y + static_cast<float>(j) * cell);
						dl->AddRectFilled(a, ImVec2(a.x + cell + 0.6f, a.y + cell + 0.6f), c);
						// the places: a tint from red (poor) to green (good) over the known ground
						if (g.Sites && seenHere && !g.Score.empty() && range > 0.0f)
						{
							const int sx = static_cast<int>((p.x - g.SitesMin.x) / g.Step), sz = static_cast<int>((p.y - g.SitesMin.y) / g.Step);
							if (sx >= 0 && sz >= 0 && sx < g.SitesX && sz < g.SitesZ)
							{
								const float v = g.Score[static_cast<size_t>(sz) * static_cast<size_t>(g.SitesX) + static_cast<size_t>(sx)];
								if (v > -8.0f)
								{
									const float k = std::clamp((v - g.Worst) / range, 0.0f, 1.0f);
									const glm::vec3 bad(0.89f, 0.36f, 0.28f), mid(0.93f, 0.72f, 0.28f), good(0.45f, 0.80f, 0.32f);
									const glm::vec3 tint = k < 0.5f ? glm::mix(bad, mid, k * 2.0f) : glm::mix(mid, good, (k - 0.5f) * 2.0f);
									dl->AddRectFilled(a, ImVec2(a.x + cell + 0.6f, a.y + cell + 0.6f),
										IM_COL32(static_cast<int>(tint.r * 255.0f), static_cast<int>(tint.g * 255.0f), static_cast<int>(tint.b * 255.0f), 110));
								}
							}
						}
					}
				const float scale = side / span;   // pixels a metre
				// ---- the clans' camps (those the clan has seen) and the home ground of its own
				for (const auto& c : m_Clans.All())
				{
					if (!c->Folk || c->Folk == &t) continue;
					const glm::vec2 p = c->Folk->Config.Economy.Camp;
					if (!inside(p) || !known(p)) continue;
					const glm::vec3 col = m_Clans.ColorOf(c->Id);
					const ImVec2 s = toMap(p);
					dl->AddRectFilled(ImVec2(s.x - 4.0f, s.y - 4.0f), ImVec2(s.x + 4.0f, s.y + 4.0f), IM_COL32(static_cast<int>(col.r * 255.0f), static_cast<int>(col.g * 255.0f), static_cast<int>(col.b * 255.0f), 255));
					dl->AddRect(ImVec2(s.x - 4.0f, s.y - 4.0f), ImVec2(s.x + 4.0f, s.y + 4.0f), T::Outline);
				}
				if (home * scale > 3.0f) dl->AddCircle(toMap(camp), home * scale, T::Faded(T::Bone, 0.6f), 48, 1.0f);
				// ---- the resources the clan knows, by layer
				if (std::any_of(g.Show.begin(), g.Show.end(), [](bool b) { return b; }))
					for (const auto& [name, e] : t.ClanMemory().All())
					{
						if (!inside(e.Pos)) continue;
						const int layer = GuideLayerOf(e.Kind, t);
						if (layer < 0 || !g.Show[static_cast<size_t>(layer)]) continue;
						const ImVec2 s = toMap(e.Pos);
						const ImU32 c = e.Amount == 0 ? T::Faded(LayerColour(layer), 0.4f) : LayerColour(layer);
						dl->AddCircleFilled(s, layer == static_cast<int>(GuideLayer::Water) ? 3.5f : 2.2f, c);
					}
				// ---- T417: the sources of the item asked for, over every layer: a ring and its icon
				if (!g.Item.empty())
					for (const auto& [name, e] : t.ClanMemory().All())
					{
						if (!inside(e.Pos) || !givesItem(e.Kind)) continue;
						const ImVec2 s = toMap(e.Pos);
						const float alpha = e.Amount == 0 ? 0.45f : 1.0f;
						dl->AddCircleFilled(s, 7.0f, T::Faded(T::Outline, alpha));
						if (!IconAt(dl, g.Item, s.x - 6.0f, s.y - 6.0f, 12.0f, alpha < 1.0f ? 0x77FFFFFF : 0xFFFFFFFF)) dl->AddCircleFilled(s, 3.0f, T::Ochre);
						dl->AddCircle(s, 7.0f, T::Faded(T::Ochre, alpha), 16, 2.0f);
					}
				// ---- the places worth settling: the best three
				if (g.Sites)
					for (size_t i = 0; i < g.Picks.size(); ++i)
					{
						const ColonyGuideState::Pick& p = g.Picks[i];
						const ImVec2 s = toMap(p.At);
						dl->AddCircle(s, std::max(home * scale, 6.0f), T::Good, 32, 2.0f);
						const std::string n = std::to_string(i + 1);
						dl->AddCircleFilled(s, 7.0f, T::Outline);
						dl->AddText(ImVec2(s.x - ImGui::CalcTextSize(n.c_str()).x * 0.5f, s.y - ImGui::GetTextLineHeight() * 0.5f), T::Good, n.c_str());
					}
				// ---- the camp, the people and where they go
				{
					const ImVec2 s = toMap(camp);
					if (!IconAt(dl, Concept("camp").Icon, s.x - 8.0f, s.y - 8.0f, 16.0f)) dl->AddCircleFilled(s, 4.0f, T::Ochre);   // (T417: the camp's icon of icon_concepts.json)
				}
				std::vector<std::pair<ImVec2, std::string>> people;
				if (g.Moves)
				{
					const glm::vec3 col = [&]() { for (const auto& c : m_Clans.All()) if (c->Folk == &t) return m_Clans.ColorOf(c->Id); return glm::vec3(0.9f, 0.7f, 0.3f); }();
					const ImU32 ink = IM_COL32(static_cast<int>(col.r * 255.0f), static_cast<int>(col.g * 255.0f), static_cast<int>(col.b * 255.0f), 255);
					for (const TribeMember& m : t.Members())
					{
						if (m.Dead || !m.Body) continue;
						const glm::vec2 p = t.Position(m);
						const ImVec2 s = toMap(p);
						const std::deque<RouteLeg>& legs = t.RouteLog().Of(m.Name);
						if (!legs.empty() && glm::distance(legs.back().To, p) > 3.0f)
						{
							const ImVec2 to = toMap(legs.back().To);
							dl->AddLine(s, to, T::Faded(T::Bone, 0.75f), 1.5f);
							dl->AddCircle(to, 3.0f, T::Bone, 12, 1.5f);
						}
						const bool picked = m.Name == m_FreeSelected || std::find(m_Colony.Selection.begin(), m_Colony.Selection.end(), m.Name) != m_Colony.Selection.end();
						dl->AddCircleFilled(s, 4.0f, T::Outline);
						dl->AddCircleFilled(s, 3.0f, ink);
						if (picked) dl->AddCircle(s, 6.5f, T::Ochre, 16, 2.0f);
						people.push_back({ s, m.Name });
					}
				}
				// ---- the camera: where it looks and from where
				{
					const ImVec2 s = toMap(glm::vec2(m_Camera.Target.x, m_Camera.Target.z));
					glm::vec2 d(m_Camera.Target.x - m_Camera.Position.x, m_Camera.Target.z - m_Camera.Position.z);
					if (glm::length(d) > 0.01f) d = glm::normalize(d);
					const glm::vec2 n(-d.y, d.x);
					const ImVec2 eye(s.x - d.x * 14.0f, s.y - d.y * 14.0f);
					dl->AddTriangle(eye, ImVec2(s.x + n.x * 9.0f, s.y + n.y * 9.0f), ImVec2(s.x - n.x * 9.0f, s.y - n.y * 9.0f), T::Faded(T::Bone, 0.9f), 1.5f);
				}
				dl->PopClipRect();
				dl->AddRect(at, ImVec2(at.x + side, at.y + side), T::HideLine, 0.0f, 0, 1.5f);
				// ---- north and the scale
				dl->AddText(ImVec2(at.x + side - 14.0f, at.y + 2.0f), T::BoneDim, "N");
				{
					const float metres = big && span >= 3000.0f ? 1000.0f : span >= 1500.0f ? 500.0f : span >= 600.0f ? 200.0f : span >= 300.0f ? 100.0f : 50.0f;
					const float px = metres * scale;
					const ImVec2 a(at.x + 6.0f, at.y + side - 8.0f);
					dl->AddLine(a, ImVec2(a.x + px, a.y), T::Bone, 2.0f);
					const std::string label = L.Text("{0} m", static_cast<int>(metres));
					dl->AddText(ImVec2(a.x + px + 4.0f, a.y - ImGui::GetTextLineHeight() * 0.6f), T::Bone, label.c_str());
				}
				// ---- the big map: dragged to move it, the wheel zooms round the mouse (the camera stays where it is)
				if (big)
				{
					ImGuiIO& io = ImGui::GetIO();
					if (ImGui::IsItemActivated()) g.BigDragged = false;
					if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f))
					{
						g.BigDragged = true;
						g.BigCentre = centre - glm::vec2(io.MouseDelta.x, io.MouseDelta.y) / scale;
					}
					else g.BigCentre = centre;   // (kept inside the world)
					if (hovered && io.MouseWheel != 0.0f)
					{
						const glm::vec2 under = toWorld(io.MousePos);
						const float next = std::clamp(span * (io.MouseWheel > 0.0f ? 0.8f : 1.25f), 120.0f, whole);
						g.BigSpan = next >= whole ? 0.0f : next;
						g.BigCentre = under + (centre - under) * (next / span);   // (the ground under the mouse stays under it)
					}
				}
				// ---- the mouse: a click takes the camera there, a right click looks at the place as a home
				if (hovered)
				{
					const ImVec2 mouse = ImGui::GetIO().MousePos;
					const glm::vec2 p = toWorld(mouse);
					std::string text;
					for (const auto& [s, name] : people)
						if (std::abs(s.x - mouse.x) < 6.0f && std::abs(s.y - mouse.y) < 6.0f) text += (text.empty() ? "" : "\n") + name;
					if (!text.empty()) text += "\n";
					if (!known(p)) text += L.Text("Not explored yet");
					else
					{
						text += L.Text(BiomeName(m_World.World().BiomeAt(p.x, p.y)));
						if (g.Sites && !g.Score.empty() && range > 0.0f)
						{
							const int sx = static_cast<int>((p.x - g.SitesMin.x) / g.Step), sz = static_cast<int>((p.y - g.SitesMin.y) / g.Step);
							if (sx >= 0 && sz >= 0 && sx < g.SitesX && sz < g.SitesZ)
								if (const float v = g.Score[static_cast<size_t>(sz) * static_cast<size_t>(g.SitesX) + static_cast<size_t>(sx)]; v > -8.0f)
									text += "  \xC2\xB7  " + L.Text("worth {0} as a home", L.Num(v, 2));
						}
					}
					text += "\n" + L.Text("Click: the camera there. Right click: look at it as a home");
					ImGui::SetTooltip("%s", text.c_str());
					if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !(big && g.BigDragged)) run("colony map look " + Coord(p.x) + " " + Coord(p.y));
					if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) run("colony settle " + Coord(p.x) + " " + Coord(p.y));
				}
				if (big) ImGui::TextDisabled("%s", L.Text("Drag to move it, wheel to zoom; M or Esc closes it").c_str());
				// ---- the best places, in words
				if (g.Sites)
				{
					if (g.Picks.empty()) ImGui::TextDisabled("%s", L.Text("No good place known yet: explore").c_str());
					for (size_t i = 0; i < g.Picks.size(); ++i)
					{
						const ColonyGuideState::Pick& p = g.Picks[i];
						ImGui::PushID(static_cast<int>(i));
						if (ImGui::SmallButton(std::to_string(i + 1).c_str())) run("colony settle " + Coord(p.At.x) + " " + Coord(p.At.y));
						std::string why = L.Text("Food {0}, wood {1}, stone {2}", p.Food, p.Wood, p.Stone);
						if (p.Water >= 0.0f) why += ", " + L.Text("water at {0} m", static_cast<int>(p.Water));
						std::string lacks;
						for (const std::string& m : p.Missing) lacks += (lacks.empty() ? "" : ", ") + (m == "water" ? L.Text("water") : m == "food" ? L.Text("food") : L.Name("item", m));
						tip(L.Text("Look at it as a home") + (lacks.empty() ? std::string() : "\n" + L.Text("It lacks") + ": " + lacks));
						ImGui::SameLine();
						ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(p.Missing.empty() ? T::Good : T::Warn), "%s", L.Num(p.Score, 2).c_str());
						ImGui::SameLine();
						ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + side - 60.0f);
						ImGui::TextDisabled("%s", why.c_str());
						ImGui::PopTextWrapPos();
						ImGui::PopID();
					}
				}
			}
			if (big) g.MapBox = {};   // (the bar and the tutorial's frame keep to the small one)
			else g.MapBox = { ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, ImGui::GetWindowPos().x + ImGui::GetWindowSize().x, ImGui::GetWindowPos().y + ImGui::GetWindowSize().y };
		}
		ImGui::End();
	}

	// ------------------------------------------------------------------ over the world: the resources near the camera and the best places
	void EditorApp::DrawGuideWorld(float ox, float oy, float w, float h, const Tribe& t)
	{
		ColonyGuideState& g = m_Guide;
		if (!g.MapOn || !m_World.IsBuilt()) return;
		const bool layers = (g.Markers && std::any_of(g.Show.begin(), g.Show.end(), [](bool b) { return b; })) || !g.Item.empty();   // (T417: an item's sources too)
		if (!layers && !g.Sites) return;
		auto givesItem = [&](const std::string& kind)
		{
			if (g.Item.empty()) return false;
			const auto it = m_Codex.Index.NodeItems.find(kind);
			return it != m_Codex.Index.NodeItems.end() && std::find(it->second.begin(), it->second.end(), g.Item) != it->second.end();
		};
		const Lang& L = m_Lang;
		const glm::vec2 size(w, h);
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		const Terrain& ground = m_World.GetTerrain();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		auto screen = [&](glm::vec2 p, float above, ImVec2& s)
		{
			glm::vec2 v;
			if (!ProjectToScreen(viewProj, glm::vec3(p.x, ground.GetHeight(p.x, p.y) + above, p.y), size, v)) return false;
			s = ImVec2(ox + v.x, oy + v.y);
			return true;
		};
		const glm::vec2 focus(m_Camera.Target.x, m_Camera.Target.z);
		if (layers)
		{
			struct Mark { float D; const MemoryEntry* E; int Layer; };
			std::vector<Mark> marks;
			for (const auto& [name, e] : t.ClanMemory().All())
			{
				const float d = glm::distance(e.Pos, focus);
				if (d > g.Reach) continue;
				const int layer = GuideLayerOf(e.Kind, t);
				if (layer < 0 || (!(g.Markers && g.Show[static_cast<size_t>(layer)]) && !givesItem(e.Kind))) continue;
				marks.push_back({ d, &e, layer });
			}
			std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { return a.D > b.D; });   // the far first: the near drawn over them
			if (marks.size() > 300) marks.erase(marks.begin(), marks.end() - 300);
			const ImVec2 mouse = ImGui::GetIO().MousePos;
			const Mark* hover = nullptr;
			for (const Mark& m : marks)
			{
				ImVec2 s;
				if (!screen(m.E->Pos, 1.6f, s)) continue;
				const float alpha = m.E->Amount == 0 ? 0.45f : 1.0f;
				const float r = 10.0f;
				dl->AddCircleFilled(s, r + 1.5f, T::Faded(T::Outline, alpha));
				dl->AddCircleFilled(s, r, T::Faded(T::Hide, alpha));
				dl->AddCircle(s, r, T::Faded(givesItem(m.E->Kind) ? T::Ochre : LayerColour(m.Layer), alpha), 20, givesItem(m.E->Kind) ? 3.0f : 2.0f);
				const auto def = m_NodeDefs.find(m.E->Kind);
				const std::string icon = m.E->Kind == "well" ? std::string("drink") : def != m_NodeDefs.end() ? def->second.Item : std::string();
				if (icon.empty() || !IconAt(dl, icon, s.x - 7.0f, s.y - 7.0f, 14.0f, alpha < 1.0f ? 0x77FFFFFF : 0xFFFFFFFF)) dl->AddCircleFilled(s, 4.0f, LayerColour(m.Layer));
				if (std::abs(mouse.x - s.x) <= r && std::abs(mouse.y - s.y) <= r) hover = &m;
			}
			if (hover && !ImGui::IsAnyItemHovered() && !ImGui::GetIO().WantCaptureMouse)
			{
				const auto def = m_NodeDefs.find(hover->E->Kind);
				std::string text = hover->E->Kind == "well" ? L.Text("A well") : def != m_NodeDefs.end() ? Lang::Cap(L.Name("item", def->second.Item)) : hover->E->Name;
				if (hover->E->Amount == 0) text += "  \xC2\xB7  " + L.Text("empty when last seen");
				else if (hover->E->Amount > 0) text += "  \xC2\xB7  " + L.Text("{0} left when last seen", hover->E->Amount);
				ImGui::SetTooltip("%s", text.c_str());
			}
		}
		if (g.Sites)
		{
			GuideSites(t, false);
			const float radius = t.Config.Explore.Migration.HomeRadius;
			for (size_t i = 0; i < g.Picks.size(); ++i)
			{
				const ColonyGuideState::Pick& p = g.Picks[i];
				std::vector<ImVec2> line;
				auto flush = [&]() { if (line.size() >= 2) dl->AddPolyline(line.data(), static_cast<int>(line.size()), T::Good, 0, 2.5f); line.clear(); };
				for (int k = 0; k <= 64; ++k)
				{
					const float a = 6.2831853f * static_cast<float>(k) / 64.0f;
					ImVec2 s;
					if (screen(p.At + radius * glm::vec2(std::cos(a), std::sin(a)), 0.2f, s)) line.push_back(s);
					else flush();
				}
				flush();
				ImVec2 s;
				if (!screen(p.At, 3.0f, s)) continue;
				const std::string label = L.Text("Place {0}", static_cast<int>(i + 1)) + "  \xC2\xB7  " + L.Text("worth {0} as a home", L.Num(p.Score, 2));
				const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
				T::Card(dl, ImVec2(s.x - ts.x * 0.5f - 8.0f, s.y - ts.y - 10.0f), ImVec2(s.x + ts.x * 0.5f + 8.0f, s.y), T::Good);
				dl->AddText(ImVec2(s.x - ts.x * 0.5f, s.y - ts.y - 5.0f), T::Bone, label.c_str());
			}
		}
	}

	// ------------------------------------------------------------------ the tutorial
	void EditorApp::LoadTutorial()
	{
		ColonyGuideState& g = m_Guide;
		if (g.Loaded) return;
		g.Loaded = true;
		g.Steps.clear();
		const std::string path = m_AssetRoot + "/ui/tutorial.json";
		std::ifstream in(path, std::ios::binary);
		if (!in) { g.LoadError = "no " + path; return; }
		const Json doc = Json::parse(in, nullptr, false);
		if (!doc.is_object() || !doc.contains("steps") || !doc["steps"].is_array()) { g.LoadError = path + " is not a tutorial (an object with \"steps\")"; return; }
		for (const Json& s : doc["steps"])
		{
			if (!s.is_object()) continue;
			ColonyGuideState::TutorialStep step;
			step.Id = s.value("id", std::string());
			step.Title = s.value("title", std::string());
			step.Objective = s.value("objective", std::string());
			step.Text = s.value("text", std::string());
			step.Done = s.value("done", std::string("next"));
			step.Point = s.value("point", std::string());
			step.Why = s.value("why", std::string());
			step.Opens = s.value("opens", std::string());
			step.GoLabel = s.value("goLabel", std::string());
			if (const auto go = s.find("go"); go != s.end())   // T465: one command or a list of them
			{
				if (go->is_string()) step.Go.push_back(go->get<std::string>());
				else if (go->is_array()) for (const Json& c : *go) if (c.is_string()) step.Go.push_back(c.get<std::string>());
			}
			if (!step.Text.empty()) g.Steps.push_back(step);
		}
		if (g.Steps.empty()) g.LoadError = path + " has no steps";
	}

	// Whether the player has done what a step asks. "next" waits for the button.
	bool EditorApp::GuideStepDone(const std::string& done, const Tribe& t) const
	{
		return GuideStepProgress(done, t).Done;
	}

	// T465: what the missions remember between frames: whether someone held a direct order (a mandate goes when it is done) and what the
	// clan knew when this world was first seen (learned:N counts from there). Only remembers; it changes nothing in the game.
	void EditorApp::GuideLatch(const Tribe& t) const
	{
		const ColonyGuideState& g = m_Guide;
		if (g.LatchOf != m_World.BuildCount())
		{
			g.LatchOf = m_World.BuildCount();
			g.OrderSeen = false;
			g.TechBase = static_cast<int>(t.Knowledge().Clan().size());
		}
		if (!t.Colony().Empty()) g.OrderSeen = true;
	}

	// T465 -> T464 (AUTONOMIA_Y_PROGRESION 5, option A): a new game seeds a few stock goals the player may change or drop ("founding.goals" of
	// assets/data/colony.json, written by the simulation's side). A goal with the same thing and number as one of those is still "suggested";
	// once the player changes it, it is its own. Until the data has the block, no goal is suggested.
	bool EditorApp::GoalSuggested(const Tribe& t, const std::string& what, int n) const
	{
		(void)t;
		const ColonyGuideState& g = m_Guide;
		if (!g.SuggestedRead)
		{
			g.SuggestedRead = true;
			std::ifstream in(m_AssetRoot + "/data/colony.json", std::ios::binary);
			const Json doc = in ? Json::parse(in, nullptr, false) : Json();
			const Json* goals = nullptr;
			if (doc.is_object() && doc.contains("founding") && doc["founding"].is_object() && doc["founding"].contains("goals")) goals = &doc["founding"]["goals"];
			// { "<item or tag>": n } or [ { "what": ..., "n": ... } ] (also "item"/"keep"): whichever shape the data takes
			if (goals && goals->is_object())
				for (const auto& [key, value] : goals->items()) { if (value.is_number()) g.Suggested[key] = value.get<int>(); else if (value.is_object()) g.Suggested[key] = value.value("n", value.value("keep", 0)); }
			else if (goals && goals->is_array())
				for (const Json& e : *goals)
					if (e.is_object())
					{
						const std::string key = e.value("what", e.value("item", std::string()));
						if (!key.empty()) g.Suggested[key] = e.value("n", e.value("keep", 0));
					}
		}
		const auto it = g.Suggested.find(what);
		return it != g.Suggested.end() && it->second == n;
	}

	// T407 (ARRANQUE_NOMADA.md D102.3): what a step's "done" asks, how far the clan is and the numbers of its objective. Everything is read from
	// the player's clan as the game keeps it; nothing here decides or changes anything.
	GuideProgress EditorApp::GuideStepProgress(const std::string& done, const Tribe& t) const
	{
		const ColonyGuideState& g = m_Guide;
		GuideProgress p;
		auto single = [&](bool yes)   // a mission of one part: "{0}/1"
		{
			p.Known = true;
			p.Done = yes;
			p.Values = { yes ? 1 : 0 };
			p.Parts = { yes };
			return p;
		};
		int living = 0;
		for (const TribeMember& m : t.Members()) if (!m.Dead) ++living;
		if (done == "next") return p;
		if (done == "camera") return single(g.Begun && glm::distance(m_Camera.Position, g.StartEye) > 6.0f);
		if (done == "map_click") return single(g.Clicked);
		if (done == "markers") return single(std::any_of(g.Show.begin(), g.Show.end(), [](bool b) { return b; }));
		if (done == "select") { const TribeMember* m = m_FreeSelected.empty() ? nullptr : t.FindMember(m_FreeSelected); return single(m && !m->Dead); }
		if (done == "sites") return single(g.Sites || t.Settled());
		if (done == "look_site") return single(m_Colony.Settle.Picked || t.Settled());
		if (done == "settled") return single(t.Settled());
		if (done == "fire") return single(t.HasFire());
		if (done == "site") return single(!t.SettlementSites().empty());
		if (done == "built" || done.rfind("built:", 0) == 0)   // any building finished, or one of an id ("built:workbench")
		{
			// (a site says its building by the def's Name, "Workbench": the id is looked up in the clan's buildings)
			const std::string id = done == "built" ? std::string() : done.substr(6);
			std::string name = id;
			if (const auto* defs = t.Buildings(); defs && !id.empty())
				if (const auto def = defs->find(id); def != defs->end()) name = def->second.Name;
			bool yes = false;
			for (const Tribe::SettlementSite& s : t.SettlementSites()) if (s.State.Done && (id.empty() || s.Building == name)) yes = true;
			return single(yes);
		}
		if (done == "found_water_food")
		{
			// water: a well the clan remembers, or water on the ground it has seen (its atlas: ClanAtlas::Seen and what a member saw and has not told);
			// food: a node of wild food in its memory that was not empty when last seen
			bool water = false, food = false;
			for (const auto& [name, e] : t.ClanMemory().All())
			{
				const int layer = GuideLayerOf(e.Kind, t);
				if (layer == static_cast<int>(GuideLayer::Water)) water = true;
				else if (layer == static_cast<int>(GuideLayer::Food) && e.Amount != 0) food = true;
			}
			if (const RegionMap* regions = t.Regions(); !water && regions && !regions->Empty())
			{
				const float nearWater = regions->Rules().NearWater;
				auto wet = [&](int cell)
				{
					const RegionSummary* r = regions->Find(regions->CellRegion(cell));
					return (r && r->Water) || regions->WaterDistanceAt(regions->CellCenter(cell)) <= nearWater;
				};
				const std::vector<uint8_t> seen = SeenGround(t);
				for (size_t c = 0; c < seen.size() && !water; ++c) if (seen[c] && wet(static_cast<int>(c))) water = true;
				if (seen.empty())   // (no atlas yet: the home round the camp, as the map shows it known)
				{
					std::vector<int> home;
					regions->CellsNear(t.Config.Economy.Camp, t.Config.Explore.Migration.HomeRadius, home);
					for (const int c : home) if (wet(c)) { water = true; break; }
				}
			}
			p.Known = true;
			p.Done = water && food;
			p.Values = { water ? 1 : 0, food ? 1 : 0 };
			p.Parts = { water, food };
			return p;
		}
		if (done == "all_bedded")   // a roof with beds stands and nobody of the living sleeps at the camp (Households::Unbedded)
		{
			bool roof = false;
			for (const Tribe::SettlementSite& s : t.SettlementSites()) if (s.State.Done && s.Beds > 0) roof = true;
			const int bedded = roof ? std::max(0, living - t.Unbedded()) : 0;
			p.Known = true;
			p.Done = roof && living > 0 && bedded >= living;
			p.Values = { bedded, living };
			p.Parts = { p.Done };
			return p;
		}
		std::vector<std::string> foods;
		if (const ItemLibrary* items = t.Items()) for (const std::string& id : items->Ids()) if (t.IsFood(id)) foods.push_back(id);
		if (done == "store_food")   // D104: a store building finished and the clan's food (the whole pantry) for a day of everyone (2 units a head)
		{
			const bool store = ClanStores::Active(t);
			int held = 0;
			for (const std::string& f : foods) held += t.Store().Count(f);
			const int want = 2 * living;
			p.Known = true;
			p.Done = store && living > 0 && held >= want;
			p.Values = { store ? 1 : 0, held, want };
			p.Parts = { store, living > 0 && held >= want };
			return p;
		}
		if (done == "research_queued") return single(!t.Research().Empty());   // a technology queued, or one being studied at its seats (kept for old files)
		// ---- T465 (AUTONOMIA_Y_PROGRESION 6.3): the conditions of the missions that teach the levers
		GuideLatch(t);
		if (done == "order_given") return single(g.OrderSeen || !t.Colony().Empty());   // someone of the clan held a direct order of yours
		if (done.rfind("known:", 0) == 0)   // "known:stone": a node of that layer in the clan's memory (as `colony map known` counts them)
		{
			const int layer = LayerNamed(done.substr(6));
			int n = 0;
			if (layer >= 0) for (const auto& [name, e] : t.ClanMemory().All()) if (GuideLayerOf(e.Kind, t) == layer) ++n;
			return single(n > 0);
		}
		if (done == "stock_goal")   // a goal of the player's own in Stock (a suggested one the game seeded does not count: T464)
		{
			bool yes = false;
			for (const auto& [what, n] : t.Goals().All()) if (!GoalSuggested(t, what, n)) yes = true;
			return single(yes);
		}
		if (done.rfind("posts:", 0) == 0)   // "posts:2": that many living people hold a post (WorkPosts)
		{
			const int want = std::max(1, std::atoi(done.c_str() + 6));
			int n = 0;
			for (const TribeMember& m : t.Members()) if (!m.Dead && !m.Player && !t.WorkTable().Posts().Of(m.Name).empty()) ++n;
			p.Known = true;
			p.Done = n >= want;
			p.Values = { std::min(n, want), want };
			p.Parts = { p.Done };
			return p;
		}
		if (done.rfind("learned:", 0) == 0)   // "learned:1": technologies learnt since this world was first seen (never goes back, as a queue did)
		{
			const int want = std::max(1, std::atoi(done.c_str() + 8));
			const int n = std::max(0, static_cast<int>(t.Knowledge().Clan().size()) - std::max(g.TechBase, 0));
			p.Known = true;
			p.Done = n >= want;
			p.Values = { std::min(n, want), want };
			p.Parts = { p.Done };
			return p;
		}
		if (done.rfind("stock:", 0) == 0)   // "stock:stone_axe:2": the store and the bags hold that many (StockGoals::Have)
		{
			const std::string rest = done.substr(6);
			const size_t colon = rest.rfind(':');
			const std::string item = colon == std::string::npos ? rest : rest.substr(0, colon);
			const int want = colon == std::string::npos ? 1 : std::max(1, std::atoi(rest.c_str() + colon + 1));
			const int n = item.empty() ? 0 : StockGoals::Have(t, item);
			p.Known = true;
			p.Done = n >= want;
			p.Values = { std::min(n, want), want };
			p.Parts = { p.Done };
			return p;
		}
		if (done == "first_home")   // the director's decision 2 (2026-12-18): settling is placing the first family hut, begun or standing
		{
			bool yes = t.Settled();
			if (const auto* defs = t.Buildings())
				for (const Tribe::SettlementSite& s : t.SettlementSites())
					for (const auto& [id, def] : *defs)
						if (def.Settles && s.Building == def.Name) yes = true;
			return single(yes);
		}
		if (done.rfind("post:", 0) == 0)   // T432: someone living holds that post ("post:researcher": WorkPosts)
		{
			const std::string post = done.substr(5);
			bool yes = false;
			for (const TribeMember& m : t.Members()) if (!m.Dead && t.WorkTable().Posts().Of(m.Name) == post) yes = true;
			return single(yes);
		}
		if (done == "winter_ready")
		{
			// food: the meals in hand against what the living eat in economy.winterStock.days; fuel: the store's fuel (items' "fuel")
			// against what the campfire burns in as many days (FireHeat every FireSeconds)
			// (the food as the HUD's days of food measure it, Tribe::FoodDays: what will be eaten before it spoils, store and bags; in plain meals)
			const float days = t.Config.Econ.WinterStock.Days;
			const float rate = static_cast<float>(living) * FoodStock::PerDay(t.Config.Needs);
			const int food = static_cast<int>(t.FoodDays() * rate);
			const int foodWant = static_cast<int>(std::ceil(days * rate));
			int fuel = 0;
			if (const ItemLibrary* items = t.Items())
				for (const std::string& id : items->Ids())
					if (const ItemDef* def = items->Find(id); def && def->Fuel > 0) fuel += def->Fuel * t.Store().Count(id);
			const float burnt = t.Config.Needs.DaySeconds * t.Config.FireHeat / std::max(t.Config.Economy.FireSeconds, 1.0f);
			const int fuelWant = static_cast<int>(std::ceil(days * burnt));
			p.Known = true;
			p.Parts = { food >= foodWant, fuel >= fuelWant };
			p.Done = p.Parts[0] && p.Parts[1];
			p.Values = { food, foodWant, fuel, fuelWant };
			return p;
		}
		return p;   // not known: the Next button passes it
	}

	// T465: the commands of the card's button, with "{member}" (the person selected, else the first of the clan) and "{member_nopost}" (the
	// first one without a post) filled; names with "_" for their spaces, as `colony strip click` reads them
	std::vector<std::string> EditorApp::GuideGoCommands(const ColonyGuideState::TutorialStep& step, const Tribe& t) const
	{
		std::string first, noPost;
		for (const TribeMember& m : t.Members())
		{
			if (m.Dead || m.Player) continue;
			if (first.empty() || m.Name == m_FreeSelected) first = m.Name;
			if (noPost.empty() && t.WorkTable().Posts().Of(m.Name).empty()) noPost = m.Name;
		}
		if (noPost.empty()) noPost = first;
		auto under = [](std::string s) { for (char& c : s) if (c == ' ') c = '_'; return s; };
		std::vector<std::string> out;
		for (std::string c : step.Go)
		{
			for (const auto& [mark, name] : { std::make_pair(std::string("{member_nopost}"), noPost), std::make_pair(std::string("{member}"), first) })
				for (size_t at = c.find(mark); at != std::string::npos; at = c.find(mark)) c.replace(at, mark.size(), under(name));
			if (c.find('{') == std::string::npos) out.push_back(c);   // (a placeholder with nobody to fill it: no command)
		}
		return out;
	}

	// The card "Now" (T465, AUTONOMIA_Y_PROGRESION 6.1): the mission of the tutorial, always on the top left under the urgent card. With the
	// tutorial on it is the whole mission (its help text, Back / Next / Close); with it off, only what to do now, why, what it opens and the
	// button that takes the player there. The steps go on by themselves in both. When the last mission is done and the help is closed, it goes.
	void EditorApp::DrawColonyTutorial(float ox, float oy, float w, float h, const Tribe& t)
	{
		ColonyGuideState& g = m_Guide;
		g.FoldedBottom = 0.0f;
		LoadTutorial();
		if (g.Steps.empty()) return;
		GuideLatch(t);
		const int last = static_cast<int>(g.Steps.size()) - 1;
		g.At = std::clamp(g.At, 0, last);
		if (!g.Begun) { g.StartEye = m_Camera.Position; g.Clicked = false; g.Begun = true; }
		// a step done goes to the next by itself (the last stays until it is closed)
		if (g.At < last && GuideStepDone(g.Steps[static_cast<size_t>(g.At)].Done, t)) { ++g.At; g.Begun = false; }
		const ColonyGuideState::TutorialStep& step = g.Steps[static_cast<size_t>(g.At)];
		const GuideProgress progress = GuideStepProgress(step.Done, t);
		const bool help = g.Tutorial;
		if (!help && g.At == last && progress.Done) return;   // (every mission done: nothing more to say now)
		const Lang& L = m_Lang;
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		const float width = help ? std::clamp(w * 0.26f, 300.0f, 380.0f) : std::clamp(w * 0.2f, 270.0f, 330.0f);
		const float top = std::max(m_Observer.CardBottom, m_Observer.BarBottom) + T::Gap;
		const ImGuiWindowFlags fixed = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollbar;
		PanelPlace("tutorial", ox + T::Margin, std::max(top, oy + T::Margin), 0.0f, 0.0f);   // QoL (T453)
		ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, h * 0.6f));
		// T417: the step's icon, the same as on the map, the bar and the encyclopedia (icon_concepts.json "tutorial.<done>")
		const std::string cid = "tutorial." + step.Done.substr(0, step.Done.find(':'));
		const std::string head = L.Text("Now") + "  \xC2\xB7  " + L.Text("step {0} of {1}", g.At + 1, static_cast<int>(g.Steps.size()));
		if (m_Colony.Tab == "codex")
		{
			// T417: while the encyclopedia is open the card folds to one line: the step, its title and how far it is; it comes back when it closes
			if (ImGui::Begin("Tutorial##colonyguide", nullptr, fixed))
			{
				PanelGrip("tutorial");
				std::string goal;
				std::vector<std::string> parts;
				SplitObjective(FillObjective(L.Text(step.Objective), progress.Values), goal, parts);
				std::string line = head + "  \xC2\xB7  " + L.Text(step.Title);
				for (const std::string& p : parts) line += "  \xC2\xB7  " + p;
				if (parts.empty() && !goal.empty()) line += "  \xC2\xB7  " + goal;
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const float s = ImGui::GetTextLineHeight() + 2.0f;
				DrawConcept(ImGui::GetWindowDrawList(), cid, at.x, at.y, s);
				ImGui::Dummy(ImVec2(s, s));
				ImGui::SameLine(0.0f, 6.0f);
				ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - s - 2.0f * ImGui::GetStyle().WindowPadding.x - 6.0f);
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(progress.Done ? T::Good : T::BoneDim), "%s", line.c_str());
				ImGui::PopTextWrapPos();
				g.FoldedBottom = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
			}
			ImGui::End();
			return;
		}
		if (ImGui::Begin("Tutorial##colonyguide", nullptr, fixed))
		{
			PanelGrip("tutorial");
			ImDrawList* wl = ImGui::GetWindowDrawList();
			const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
			wl->AddRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), help ? T::Ochre : T::Faded(T::Ochre, 0.6f), 4.0f, 0, 2.0f);
			ImGui::TextDisabled("%s", head.c_str());
			{
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const float s = ImGui::GetTextLineHeight() + 2.0f;
				DrawConcept(ImGui::GetWindowDrawList(), cid, at.x, at.y, s);   // (T417: with the title as its word)
				ImGui::Dummy(ImVec2(s, s));
				ImGui::SameLine(0.0f, 6.0f);
			}
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text(step.Title).c_str());
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - 2.0f * ImGui::GetStyle().WindowPadding.x);
			if (!step.Objective.empty())
			{
				// T407: the mission, with its numbers; a mark per part (done: a green tick, else an empty ring) so the colour is not alone
				std::string goal;
				std::vector<std::string> parts;
				SplitObjective(FillObjective(L.Text(step.Objective), progress.Values), goal, parts);
				if (parts.size() != progress.Parts.size()) { goal = FillObjective(L.Text(step.Objective), progress.Values); parts.clear(); }
				CodexText(goal, "tutorial", ImGui::GetColorU32(ImGuiCol_Text));   // T421: the names in the mission open their entry
				ImDrawList* dl = ImGui::GetWindowDrawList();
				const float line = ImGui::GetTextLineHeight();
				for (size_t i = 0; i < parts.size(); ++i)
				{
					const bool yes = progress.Parts[i];
					const ImVec2 at = ImGui::GetCursorScreenPos();
					const ImVec2 c(at.x + line * 0.5f, at.y + line * 0.5f);
					if (yes)
					{
						dl->AddCircleFilled(c, line * 0.42f, T::Good);
						const ImVec2 tick[3] = { ImVec2(c.x - line * 0.22f, c.y), ImVec2(c.x - line * 0.06f, c.y + line * 0.17f), ImVec2(c.x + line * 0.24f, c.y - line * 0.17f) };
						dl->AddPolyline(tick, 3, T::Outline, 0, 2.0f);
					}
					else dl->AddCircle(c, line * 0.38f, T::BoneDim, 16, 1.5f);
					ImGui::Dummy(ImVec2(line, line));
					ImGui::SameLine(0.0f, 4.0f);
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(yes ? T::Good : T::Bone), "%s", parts[i].c_str());
					if (i + 1 < parts.size()) ImGui::SameLine(0.0f, 14.0f);
				}
				ImGui::Spacing();
			}
			if (help) CodexText(L.Text(step.Text), "tutorial", ImGui::GetColorU32(ImGuiCol_Text));   // the whole help, with the tutorial on
			else if (!step.Why.empty()) ImGui::TextDisabled("%s", L.Text(step.Why).c_str());       // its one line of why, with it off
			if (!step.Opens.empty())   // what the mission gives ("Opens: stone axe and pick, lore stone")
			{
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text("Opens:").c_str());
				ImGui::SameLine(0.0f, 4.0f);
				ImGui::TextUnformatted(L.Text(step.Opens).c_str());
			}
			if (help && progress.Known)   // (a "done" the code does not know waits for the Next button: the card does not promise it goes on alone)
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(progress.Done ? T::Good : T::BoneDim), "%s", L.Text(progress.Done ? "Done" : "It goes on by itself when you do it").c_str());
			ImGui::PopTextWrapPos();
			ImGui::Spacing();
			// the button that takes the player to where the mission is done: a Build menu, a tab, the map (it only queues commands)
			const std::vector<std::string> go = progress.Done ? std::vector<std::string>() : GuideGoCommands(step, t);
			if (!go.empty() && !step.GoLabel.empty())
			{
				{
					const T::PrimaryScope primary;
					if (ImGui::Button((L.Text(step.GoLabel) + "###tutgo").c_str())) for (const std::string& c : go) run(c);
				}
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Takes you where this is done").c_str());
				if (help) ImGui::Spacing();
				else ImGui::SameLine();
			}
			if (help)
			{
				ImGui::BeginDisabled(g.At == 0);
				if (ImGui::Button((L.Text("Back") + "###tutback").c_str())) run("colony tutorial back");
				ImGui::EndDisabled();
				ImGui::SameLine();
				const bool atEnd = g.At >= last;
				{
					std::optional<T::PrimaryScope> primary;
					if (go.empty() || step.GoLabel.empty()) primary.emplace();   // (one ochre button a card: the way there goes first)
					if (ImGui::Button((L.Text(atEnd ? "Finish" : "Next") + "###tutnext").c_str())) run(atEnd ? "colony tutorial off" : "colony tutorial next");
				}
				ImGui::SameLine();
				if (ImGui::Button((L.Text("Close the tutorial") + "###tutclose").c_str())) run("colony tutorial off");
			}
			else
			{
				if (ImGui::SmallButton((L.Text("Help") + "###tuthelp").c_str())) run("colony tutorial on");
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Open the tutorial: the whole mission, step by step").c_str());
			}
		}
		ImGui::End();
		// what the step talks about: an ochre frame that breathes round it (only with the help open)
		ColonyGuideState::Box box;
		if (!help) return;
		if (step.Point == "map") box = g.MapBox;
		else if (step.Point == "bar") box = { m_Hand.Box.X0, m_Hand.Box.Y0, m_Hand.Box.X1, m_Hand.Box.Y1 };
		else if (step.Point == "urgent") box = { m_Observer.ClansBox.X0, m_Observer.ClansBox.Y0, m_Observer.ClansBox.X1, m_Observer.ClansBox.Y1 };
		if (box.X1 > box.X0 && box.Y1 > box.Y0)
		{
			const float pulse = 0.55f + 0.45f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f);
			ImDrawList* fg = ImGui::GetForegroundDrawList();
			fg->AddRect(ImVec2(box.X0 - 4.0f, box.Y0 - 4.0f), ImVec2(box.X1 + 4.0f, box.Y1 + 4.0f), T::Faded(T::Ochre, pulse), 6.0f, 0, 3.0f);
		}
	}

	// ------------------------------------------------------------------ `colony map ...` and `colony tutorial ...`
	std::string EditorApp::GuideStatus() const
	{
		const ColonyGuideState& g = m_Guide;
		std::string s = std::string("map ") + (g.MapOn ? "on" : "off") + (g.Folded ? " (folded)" : "") + ", span " + (g.Span > 0.0f ? std::to_string(static_cast<int>(g.Span)) + " m" : std::string("all"));
		std::string layers;
		for (int i = 0; i < kGuideLayers; ++i) if (g.Show[static_cast<size_t>(i)]) layers += std::string(layers.empty() ? "" : " ") + kGuideLayerIds[i];
		s += ", layers " + (layers.empty() ? std::string("none") : layers) + ", moves " + (g.Moves ? "on" : "off") + ", sites " + (g.Sites ? "on" : "off") + ", markers " + (g.Markers ? "on" : "off");
		if (!g.Item.empty()) s += ", item " + g.Item;   // (T417)
		if (g.Big) s += ", big (span " + (g.BigSpan > 0.0f ? std::to_string(static_cast<int>(g.BigSpan)) + " m" : std::string("all")) + ")";
		return s;
	}

	CommandResult EditorApp::GuideCommand(const std::vector<std::string>& a)
	{
		ColonyGuideState& g = m_Guide;
		const Tribe* t = ColonyTribe();
		if (!a.empty() && a[0] == "tutorial")
		{
			LoadTutorial();
			const std::string sub = a.size() > 1 ? a[1] : "status";
			auto describe = [&]()
			{
				if (g.Steps.empty()) return std::string("tutorial: ") + (g.LoadError.empty() ? "no steps" : g.LoadError);
				const ColonyGuideState::TutorialStep& s = g.Steps[static_cast<size_t>(std::clamp(g.At, 0, static_cast<int>(g.Steps.size()) - 1))];
				// T407: the mission's progress as its English objective says it ("(done: all_bedded, 3/4)", "(done: found_water_food, water 0/1,
				// food 1/1)"), then ", yes" once done; a "done" the code does not know says ", unknown"
				std::string state;
				if (t && s.Done != "next")
				{
					const GuideProgress p = GuideStepProgress(s.Done, *t);
					if (!p.Known) state = ", unknown";
					else
					{
						std::string head;
						std::vector<std::string> parts;
						SplitObjective(FillObjective(s.Objective, p.Values), head, parts);
						for (const std::string& part : parts) state += ", " + part;
						if (parts.empty()) state += p.Done ? ", yes" : ", not yet";
						else if (p.Done) state += ", yes";
					}
				}
				return std::string("tutorial ") + (g.Tutorial ? "on" : "off") + ", step " + std::to_string(g.At + 1) + "/" + std::to_string(g.Steps.size()) + " " + s.Id + ": " + s.Title
					+ " (done: " + s.Done + state + ")";
			};
			if (sub == "status") return { true, describe() };
			if (g.Steps.empty()) return { false, describe() };
			const int last = static_cast<int>(g.Steps.size()) - 1;
			if (sub == "on") { g.Tutorial = true; g.Begun = false; }
			else if (sub == "off") g.Tutorial = false;
			else if (sub == "reset") { g.Tutorial = true; g.At = 0; g.Begun = false; }
			else if (sub == "next") { g.At = std::min(g.At + 1, last); g.Begun = false; }
			else if (sub == "back") { g.At = std::max(g.At - 1, 0); g.Begun = false; }
			else if (sub == "step" && a.size() > 2) { g.At = std::clamp(std::atoi(a[2].c_str()) - 1, 0, last); g.Tutorial = true; g.Begun = false; }
			else return { false, "usage: colony tutorial [status|on|off|next|back|reset|step <n>]" };
			return { true, describe() };
		}
		// a[0] == "map"
		const std::string sub = a.size() > 1 ? a[1] : "status";
		if (sub == "status") return { true, GuideStatus() };
		if (sub == "on") { g.MapOn = true; return { true, GuideStatus() }; }
		if (sub == "off") { g.MapOn = false; return { true, GuideStatus() }; }
		if (sub == "fold") { g.Folded = !g.Folded; return { true, GuideStatus() }; }
		if (sub == "big")
		{
			const bool open = a.size() > 2 ? a[2] == "on" : !g.Big;
			if (open && !g.Big) { g.BigCentre = { m_Camera.Target.x, m_Camera.Target.z }; g.BigDragged = false; }   // (it opens over what the camera looks at)
			g.Big = open;
			if (open) g.MapOn = true;
			return { true, GuideStatus() };
		}
		if (sub == "zoom")
		{
			// (the big map's span when it is open, the small one's otherwise)
			float& span = g.Big ? g.BigSpan : g.Span;
			static const float kSpans[] = { 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f };   // (then the whole world, 0)
			if (a.size() < 3) return { false, "usage: colony map zoom <metres>|in|out|all" };
			if (a[2] == "in")   // the step below (the wheel leaves spans between them)
			{
				float to = kSpans[0];
				for (const float k : kSpans) if (span <= 0.0f || k < span - 1.0f) to = k;
				span = to;
			}
			else if (a[2] == "out")
			{
				float to = 0.0f;
				for (auto k = std::rbegin(kSpans); k != std::rend(kSpans); ++k) if (span > 0.0f && *k > span + 1.0f) to = *k;
				span = span <= 0.0f ? 0.0f : to;
			}
			else if (a[2] == "all") span = 0.0f;
			else span = std::max(0.0f, static_cast<float>(std::atof(a[2].c_str())));
			return { true, GuideStatus() };
		}
		if (sub == "look")
		{
			if (a.size() < 4) return { false, "usage: colony map look <x> <z>" };
			g.Clicked = true;
			return ObserverLookAt({ static_cast<float>(std::atof(a[2].c_str())), static_cast<float>(std::atof(a[3].c_str())) });
		}
		if (sub == "show")
		{
			if (a.size() < 3) return { false, "usage: colony map show <wood|food|stone|fiber|water|other|moves|sites|markers|all|none> [on|off]" };
			auto set = [&](bool& flag) { flag = a.size() > 3 ? a[3] == "on" : !flag; };
			if (a[2] == "all" || a[2] == "none") for (bool& b : g.Show) b = a[2] == "all";
			else if (a[2] == "moves") set(g.Moves);
			else if (a[2] == "sites") { set(g.Sites); if (g.Sites) g.SitesTime = -1.0; }
			else if (a[2] == "markers") set(g.Markers);
			else if (const int layer = LayerNamed(a[2]); layer >= 0) set(g.Show[static_cast<size_t>(layer)]);
			else return { false, "no layer '" + a[2] + "' (wood, food, stone, fiber, water, other, moves, sites, markers, all, none)" };
			g.MapOn = true;
			return { true, GuideStatus() };
		}
		if (sub == "item")   // T417: mark the sources of one item the clan knows of, on the map and over the world
		{
			if (a.size() < 3) return { false, "usage: colony map item <item>|off" };
			if (a[2] == "off" || a[2] == "none") { g.Item.clear(); return { true, GuideStatus() }; }
			if (!m_Codex.Index.Built) CodexBuild();
			if (!m_Codex.Index.Find("item:" + a[2])) return { false, "no item '" + a[2] + "'" };
			g.Item = a[2];
			g.MapOn = true;
			int n = 0;
			if (t) for (const auto& [name, e] : t->ClanMemory().All())
				if (const auto it = m_Codex.Index.NodeItems.find(e.Kind); it != m_Codex.Index.NodeItems.end() && e.Amount != 0 && std::find(it->second.begin(), it->second.end(), g.Item) != it->second.end()) ++n;
			return { true, GuideStatus() + "; " + std::to_string(n) + " sources of " + g.Item + " known" };
		}
		if (sub == "sites")
		{
			if (!t) return { false, "no colony: director colony on, and a world with clans" };
			GuideSites(*t, true);
			std::string s = "places worth settling (as the clan scores a camp, of what it knows):";
			if (g.Picks.empty()) s += " none known yet";
			for (size_t i = 0; i < g.Picks.size(); ++i)
			{
				const ColonyGuideState::Pick& p = g.Picks[i];
				char line[160];
				std::snprintf(line, sizeof line, "\n  %d. (%s, %s) worth %.2f: food %d, wood %d, stone %d, other %d, water %s", static_cast<int>(i + 1), Coord(p.At.x).c_str(), Coord(p.At.y).c_str(),
					static_cast<double>(p.Score), p.Food, p.Wood, p.Stone, p.Others, p.Water >= 0.0f ? (std::to_string(static_cast<int>(p.Water)) + " m").c_str() : "unknown");
				s += line;
				if (!p.Missing.empty())
				{
					s += "; lacks";
					for (const std::string& m : p.Missing) s += " " + m;
				}
			}
			return { true, s };
		}
		if (sub == "known")   // how many nodes of each layer the clan knows (the tests)
		{
			if (!t) return { false, "no colony: director colony on, and a world with clans" };
			int n[kGuideLayers] = {};
			for (const auto& [name, e] : t->ClanMemory().All()) if (const int layer = GuideLayerOf(e.Kind, *t); layer >= 0) ++n[layer];
			std::string s = "known:";
			for (int i = 0; i < kGuideLayers; ++i) s += std::string(" ") + kGuideLayerIds[i] + " " + std::to_string(n[i]);
			return { true, s };
		}
		return { false, "usage: colony map [status|on|off|fold|big [on|off]|zoom <m>|in|out|all|look <x> <z>|show <layer> [on|off]|item <item>|off|sites|known]" };
	}
}
