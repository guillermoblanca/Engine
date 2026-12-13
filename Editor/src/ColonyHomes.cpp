// T370/T371 (documentation/01_diseno/HOGARES_Y_SABER.md, D90 B1 and B2): what a building gives, and where each person lives and works.
//   - "Gives": the block of a building's sheet (and of each row of "Add a module", and the growing of a house) with what it gives as an atlas icon
//     and a number, read from its generic provisions (GB/Game/BuildingProvisions.h): a building new to the data shows it with no code. A house
//     gives its own (as its size has it) and its standing modules'; a module or a bigger size, what it adds.
//   - A person's home and post, and who lives in a house; [see] and a click on a name only queue `colony focus <thing>` (the camera there and a
//     ring round the building for a few seconds) and `colony select <person>`.
// The commands (answers in English, headless):
//   game home <person>                     its house and its post ("-" none)
//   game residents <house>                 who lives in it
//   game gives <building|id> [add <module> | size <S|M|L>]   what it gives; with add or size, what that adds to it
//   colony route [<person> [on|off] | off]  P3-U2: its last legs (Routes, T372) drawn on the ground; the sheet's "Show route" queues it
// T381: a technology's "Improves" (its `modifiers`) drawn as the "Gives" of a building (TechImproves, DrawGiveLines).
#include "EditorApp.h"
#include "GB/Game/ResearchSeats.h"
#include "GameTheme.h"
#include "SceneEditor.h"
#include "GB/Game/HouseModules.h"
#include "GB/Game/Routes.h"
#include "GB/Game/Workshops.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/quaternion.hpp>
#include <imgui.h>
#include <string>
#include <vector>

namespace GB::Editor
{
	namespace
	{
		namespace T = GameTheme;

		std::string Spaced(std::string s)
		{
			for (char& c : s) if (c == '_') c = ' ';
			return s;
		}

		// the decimals a value needs (4, 0.5, 0.45)
		int Decimals(float v)
		{
			if (std::fabs(v - std::round(v)) < 1e-3f) return 0;
			if (std::fabs(v * 10.0f - std::round(v * 10.0f)) < 1e-3f) return 1;
			return 2;
		}
	}

	EditorApp::GiveLine EditorApp::GiveLineOf(const Provision& p, bool added) const
	{
		return GiveLineOf(p, added, m_Lang);
	}

	// (T413: the encyclopedia's `colony codex status` asks for it in the code's English)
	EditorApp::GiveLine EditorApp::GiveLineOf(const Provision& p, bool added, const Lang& L) const
	{
		const std::string sign = added && p.Id != "keep" ? "+" : "";
		const std::string n = sign + L.Num(p.Value, Decimals(p.Value));
		const std::string reach = L.Num(std::round(p.Reach), 0);
		auto building = [&](const std::string& id) { const auto d = m_Buildings.Defs.find(id); return L.Name("building", id, d != m_Buildings.Defs.end() ? d->second.Name : id); };
		if (p.Id == "beds") return { "sleep", L.Text("{0} beds", n) };
		if (p.Id == "rest") return { "rest", L.Text("rest {0} while asleep", n) };
		if (p.Id == "warmth") return { "warm", L.Text("warmth {0} at night", n) };
		if (p.Id == "warmthNear") return { "warm", L.Text("warmth {0} within {1} m", n, reach) };
		if (p.Id == "foodCap") return { "smoked_meat", L.Text("{0} of each food in the store", n) };
		if (p.Id == "storeCap") return { "basket_wicker", L.Text("{0} of each thing in the store", n) };
		if (p.Id == "keep") return { "tech.food_storage", L.Text("keeps food: it goes off x{0}", L.Num(p.Value, Decimals(p.Value))) };
		if (p.Id == "store") return { "deposit", L.Text("a store for the clan's things") };
		if (p.Id == "station")   // T389: a workshop's station (its workers) or a station anyone uses (the hearth, the drying rack)
			return { "make", p.Workers > 0 ? L.Text("workshop: {0}", L.Name("station", p.What, p.What)) : L.Text("station: {0}", L.Name("station", p.What, p.What)) };
		if (p.Id == "dining") return { "eat", L.Text("the family eats at home") };   // T372 (GB/Game/HomeMeals.h)
		if (p.Id == "defense") return { "fight", L.Text("defence {0}", n) };
		if (p.Id == "healing") return { "care", L.Text("wounds heal x{0} within {1} m", L.Num(1.0f + p.Value, 1), reach) };
		if (p.Id == "culture") return { "talk", L.Text("company {0} within {1} m", n, reach) };
		if (p.Id == "trade") return { "trade", L.Text("trade {0}", n) };
		if (p.Id == "well") return { "water", L.Text("a well: water for the clan") };
		if (p.Id == "provides") return { "rite", L.Text("{0} here x{1}", Lang::Cap(L.Name("need", p.What, p.What)), L.Num(p.Value, Decimals(p.Value))) };
		if (p.Id == "supersedes") return { "build", L.Text("replaces {0}", building(p.What)) };
		return { "build", p.Id };   // (a provision this list does not know yet: its id, never hidden)
	}

	Provisions EditorApp::HouseGives(const Tribe& t, const std::string& name, const BuildingDef& def, std::string* tip) const
	{
		const Lang& L = m_Lang;
		auto building = [&](const std::string& id) { const auto d = m_Buildings.Defs.find(id); return Lang::Cap(L.Name("building", id, d != m_Buildings.Defs.end() ? d->second.Name : id)); };
		auto line = [&](const std::string& who, const Provisions& list)
		{
			if (!tip || list.empty()) return;
			std::string s;
			for (const Provision& p : list) s += (s.empty() ? "" : ", ") + GiveLineOf(p, false).Text;
			*tip += (tip->empty() ? "" : "\n") + who + ": " + s;
		};
		const BuildingDef* sized = t.Modules().Variant(name, &def);   // (a house grown to M gives what M gives)
		std::vector<Provisions> parts{ ProvisionsOf(*sized) };
		line(building(def.Id), parts.front());
		if (def.Yard.Any())
			for (const HouseModules::SlotView& v : t.Modules().Slots(t, name))
				if (!v.Site.empty() && v.Done)
					if (const auto d = m_Buildings.Defs.find(v.Module); d != m_Buildings.Defs.end())
					{
						parts.push_back(ProvisionsOf(d->second));
						line(building(v.Module), parts.back());
					}
		return parts.size() == 1 ? parts.front() : SumProvisions(parts);
	}

	// the lines of a "Gives" block: an icon and its words, flowing in rows inside `width` (added: green, with their "+")
	bool EditorApp::DrawGives(const Provisions& list, bool added, float width, const std::string& tip)
	{
		std::vector<GiveLine> lines;
		for (const Provision& p : list) lines.push_back(GiveLineOf(p, added));
		return DrawGiveLines(lines, added ? T::Good : T::Bone, width, tip);
	}

	// T381: the same rows for any list of icon + words (a building's "Gives", a technology's "Improves")
	bool EditorApp::DrawGiveLines(const std::vector<GiveLine>& lines, unsigned int ink, float width, const std::string& tip)
	{
		if (lines.empty()) return false;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float lh = ImGui::GetTextLineHeight(), side = lh + 2.0f, gap = 12.0f;
		const float left = ImGui::GetCursorScreenPos().x;
		ImGui::BeginGroup();
		float x = left;
		bool first = true;
		for (const GiveLine& g : lines)
		{
			const float w = side + 4.0f + ImGui::CalcTextSize(g.Text.c_str()).x;
			if (!first)
			{
				if (x + gap + w <= left + width) { ImGui::SameLine(0.0f, gap); x += gap; }
				else x = left;
			}
			first = false;
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(w, lh + 2.0f));
			if (!IconAt(dl, g.Icon, at.x, at.y, side)) dl->AddRect(at, ImVec2(at.x + lh, at.y + lh), T::BoneDim, 2.0f);
			dl->AddText(ImVec2(at.x + side + 4.0f, at.y + 1.0f), ink, g.Text.c_str());
			x += w;
		}
		ImGui::EndGroup();
		if (!tip.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip.c_str());
		return true;
	}

	// T381 (D90 B8): what a technology improves, from its `modifiers` (GB/Game/TechModifiers.h): one line per key with its factor, so a technology
	// new to the data shows it with no code (a key this list does not know yet shows its id and factor, never hidden)
	std::vector<EditorApp::GiveLine> EditorApp::TechImproves(const TechDef& def) const
	{
		return TechImproves(def.Modifiers, m_Lang);
	}

	std::vector<EditorApp::GiveLine> EditorApp::TechImproves(const std::map<std::string, float>& modifiers, const Lang& L) const
	{
		std::vector<GiveLine> out;
		for (const auto& [key, f] : modifiers)
		{
			const std::string n = L.Num(f, Decimals(f));
			if (key == "hunt") out.push_back({ "hunt", L.Text("meat per kill x{0}", n) });
			else if (key == "heal") out.push_back({ "care", L.Text("healing x{0}", n) });
			else if (key == "grief") out.push_back({ "rite", L.Text("grief x{0}", n) });
			else if (key == "mood") out.push_back({ "state.happy", L.Text("mood x{0}", n) });
			else if (key == "night") out.push_back({ "sleep", L.Text("work at night x{0}", n) });
			else if (key == "spoil") out.push_back({ "tech.food_storage", L.Text("food goes off x{0}", n) });
			else if (key == "carry") out.push_back({ "haul", L.Text("load per trip x{0}", n) });
			else out.push_back({ "build", key + " x" + n });
		}
		return out;
	}

	EditorApp::Post EditorApp::PostOf(const Tribe& t, const TribeMember& m) const
	{
		Post post;
		if (m.Dead) return post;
		if (std::string shop = t.Shops().WorkplaceOf(t, m.Name); !shop.empty()) { post.Building = std::move(shop); return post; }   // TL3: the workshop it is assigned to
		if (std::string seat = ResearchSeats::PostOf(t, m.Name); !seat.empty()) { post.Building = std::move(seat); post.Research = true; return post; }   // T412: its research seat
		const std::vector<Tribe::SettlementSite> sites = t.SettlementSites();
		if (m.Job == "make")
			if (const Recipe* r = m_Recipes.Find(m.Detail); r && !r->Station.empty())
			{
				// the same building Tribe::StationSpot sends it to: the first standing one with that station; else the camp's
				for (const Tribe::SettlementSite& s : sites) if (s.State.Done && s.Station == r->Station) { post.Building = s.Name; return post; }
				post.Station = r->Station;
				return post;
			}
		if (m.Job == "build" || m.Job == "deliver")
			for (const Tribe::SettlementSite& s : sites) if (s.Name == m.Detail) { post.Building = s.Name; return post; }
		return post;
	}

	void EditorApp::DrawColonyFlash(float ox, float oy, float w, float h)
	{
		ColonyUiState& c = m_Colony;
		if (c.Flash.empty()) return;
		const double now = ImGui::GetTime();
		if (now >= c.FlashUntil) { c.Flash.clear(); return; }
		const GB::Entity* e = m_SceneEditor.World().Find(m_SceneEditor.World().FindByName(c.Flash));
		const AbilitySystemComponent* asc = e ? m_Gameplay.Find(c.Flash) : nullptr;
		const BuildingDef* def = asc ? BuildingOf(*asc, m_Buildings.Defs) : nullptr;
		if (!def) return;
		// its footprint and half a metre more, as the selection's ring (DrawArea), pulsing
		const glm::mat3 turn = glm::mat3_cast(glm::quat(glm::radians(e->Transform.Rotation)));
		const glm::vec3 at = e->Transform.Position + glm::vec3(0.0f, 0.1f, 0.0f);
		const float x = 0.5f * def->Footprint.x + 0.5f, z = 0.5f * def->Footprint.y + 0.5f;
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		std::vector<ImVec2> points;
		for (const glm::vec2 corner : { glm::vec2(-x, -z), glm::vec2(x, -z), glm::vec2(x, z), glm::vec2(-x, z) })
		{
			glm::vec2 s;
			if (!ProjectToScreen(viewProj, at + turn * glm::vec3(corner.x, 0.0f, corner.y), glm::vec2(w, h), s)) return;
			points.push_back(ImVec2(ox + s.x, oy + s.y));
		}
		const float pulse = 0.55f + 0.45f * static_cast<float>(std::cos((c.FlashUntil - now) * 6.0));
		ImDrawList* dl = ImGui::GetWindowDrawList();
		dl->AddConvexPolyFilled(points.data(), 4, T::Faded(T::Ochre, 0.12f * pulse));
		dl->AddPolyline(points.data(), 4, T::Outline, ImDrawFlags_Closed, 7.0f);
		dl->AddPolyline(points.data(), 4, T::Faded(T::OchreHover, 0.4f + 0.6f * pulse), ImDrawFlags_Closed, 3.5f);
	}

	// ------------------------------------------------------------------ P3-U2 (D90 B2, N7): a person's route on the ground
	std::string EditorApp::RoutePlace(const std::string& place) const
	{
		const Lang& L = m_Lang;
		if (place == "the camp") return Lang::Cap(L.Text("the camp"));
		if (place == "open ground") return Lang::Cap(L.Text("open ground"));
		return Lang::Cap(L.Entity(place));
	}

	CommandResult EditorApp::RouteCommand(const std::vector<std::string>& a)
	{
		ColonyUiState& c = m_Colony;
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		const char* usage = "usage: colony route [<person> [on|off] | off]";
		if (a.size() < 2) return { true, c.Route.empty() ? std::string("no route shown") : "route of " + c.Route + " shown" };
		if (a[1] == "off" && a.size() == 2) { c.Route.clear(); return { true, "no route shown" }; }
		if (a.size() > 3) return { false, usage };
		std::string name = a[1];
		for (char& ch : name) if (ch == '_') ch = ' ';
		const TribeMember* m = t->FindMember(name);
		if (!m || m->Dead || m->Player) return { false, name + " is nobody living of your clan" };
		bool on = c.Route != m->Name;   // (no on|off: a toggle, as the sheet's button)
		if (a.size() == 3)
		{
			if (a[2] != "on" && a[2] != "off") return { false, usage };
			on = a[2] == "on";
		}
		if (!on)
		{
			if (c.Route == m->Name) c.Route.clear();
			return { true, "route of " + m->Name + " hidden" };
		}
		// the route is drawn for the person whose sheet is open: it is selected as a click would (another selection puts it off)
		if (m_FreeSelected != m->Name)
		{
			std::string under = m->Name;
			for (char& ch : under) if (ch == ' ') ch = '_';
			const CommandResult picked = ColonyCommand({ "select", under });
			if (!picked.Ok) return picked;
		}
		c.Route = m->Name;
		const Routes::Path path = t->RouteLog().PathOf(m->Name);
		if (path.Points.size() < 2) return { true, "route of " + m->Name + " shown: no legs yet" };
		std::string places;
		for (size_t i = 1; i < path.Labels.size(); ++i) places += (places.empty() ? "" : ", ") + path.Labels[i];
		const size_t legs = path.Points.size() - 1;
		return { true, "route of " + m->Name + " shown: " + std::to_string(legs) + (legs == 1 ? " leg" : " legs") + ", oldest first, to " + places };
	}

	// the last legs of the person of `colony route` on the ground: a line per leg (cut every metre so it lies on the slope), paler the older it
	// is, an arrow halfway that says which way it went, a dot and the place's name at each stop; the leg it is on now in ochre and thicker
	void EditorApp::DrawColonyRoute(float ox, float oy, float w, float h)
	{
		ColonyUiState& c = m_Colony;
		if (c.Route.empty()) return;
		const Tribe* t = ColonyTribe();
		const TribeMember* m = t ? t->FindMember(c.Route) : nullptr;
		if (!m || m->Dead) { c.Route.clear(); return; }
		const Routes::Path path = t->RouteLog().PathOf(m->Name);
		if (path.Points.size() < 2) return;
		const glm::vec2 size(w, h);
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		const bool built = m_World.IsBuilt();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		auto screen = [&](glm::vec2 g, ImVec2& s)
		{
			const float y = built ? m_World.GetTerrain().GetHeight(g.x, g.y) + 0.15f : 0.15f;
			glm::vec2 v;
			if (!ProjectToScreen(viewProj, glm::vec3(g.x, y, g.y), size, v)) return false;
			s = ImVec2(ox + v.x, oy + v.y);
			return true;
		};
		const size_t legs = path.Points.size() - 1;
		auto fade = [&](size_t leg) { return leg + 1 == legs ? 1.0f : 0.3f + 0.5f * (legs > 2 ? static_cast<float>(leg) / static_cast<float>(legs - 2) : 1.0f); };
		// ---- the legs, oldest first (the current one last, on top)
		for (size_t i = 0; i < legs; ++i)
		{
			const bool now = i + 1 == legs;
			const float alpha = fade(i);
			const ImU32 ink = now ? T::Ochre : T::Faded(T::Bone, alpha);
			const float thick = now ? 4.0f : 2.0f;
			const glm::vec2 a = path.Points[i], b = path.Points[i + 1];
			const int steps = std::clamp(static_cast<int>(std::ceil(glm::distance(a, b))), 1, 128);
			std::vector<ImVec2> line;
			line.reserve(static_cast<size_t>(steps) + 1);
			for (int k = 0; k <= steps; ++k)
			{
				ImVec2 s;
				if (!screen(glm::mix(a, b, static_cast<float>(k) / static_cast<float>(steps)), s)) { line.clear(); break; }
				line.push_back(s);
			}
			if (line.size() < 2) continue;
			dl->AddPolyline(line.data(), static_cast<int>(line.size()), T::Faded(T::Outline, std::min(1.0f, alpha + 0.2f)), 0, thick + 2.5f);
			dl->AddPolyline(line.data(), static_cast<int>(line.size()), ink, 0, thick);
			// the arrow, halfway along the leg as the screen draws it
			ImVec2 p0, p1;
			if (!screen(glm::mix(a, b, 0.5f), p0) || !screen(glm::mix(a, b, 0.56f), p1)) continue;
			glm::vec2 d(p1.x - p0.x, p1.y - p0.y);
			if (glm::length(d) < 0.01f) continue;
			d = glm::normalize(d);
			const glm::vec2 n(-d.y, d.x);
			const float s = now ? 9.0f : 6.5f;
			const ImVec2 tip(p0.x + d.x * s, p0.y + d.y * s), l(p0.x - d.x * s * 0.7f + n.x * s * 0.8f, p0.y - d.y * s * 0.7f + n.y * s * 0.8f),
				r(p0.x - d.x * s * 0.7f - n.x * s * 0.8f, p0.y - d.y * s * 0.7f - n.y * s * 0.8f);
			dl->AddTriangleFilled(tip, l, r, ink);
			dl->AddTriangle(tip, l, r, T::Outline, 1.5f);
		}
		// ---- the stops: where it set out from (a ring) and each place it went to (a dot)
		ImVec2 s;
		if (screen(path.Points.front(), s))
		{
			dl->AddCircleFilled(s, 5.0f, T::Outline);
			dl->AddCircle(s, 4.0f, T::Faded(T::Bone, fade(0)), 0, 2.0f);
		}
		for (size_t i = 1; i < path.Points.size(); ++i)
			if (screen(path.Points[i], s))
			{
				const bool now = i == legs;
				dl->AddCircleFilled(s, now ? 6.0f : 4.5f, T::Outline);
				dl->AddCircleFilled(s, now ? 4.5f : 3.0f, now ? T::Ochre : T::Faded(T::Bone, fade(i - 1)));
			}
		// ---- the names of the places, once each (at its latest visit), on a small card beside the stop; they never overlap each other
		std::vector<std::pair<ImVec2, ImVec2>> placed;
		const float lh = ImGui::GetTextLineHeight();
		for (size_t i = path.Points.size(); i-- > 1;)
		{
			const std::string& label = path.Labels[i];
			if (label.empty()) continue;
			bool seen = false;
			for (size_t j = i + 1; j < path.Labels.size(); ++j) if (path.Labels[j] == label) seen = true;
			if (seen || !screen(path.Points[i], s)) continue;
			const bool now = i == legs;
			const std::string text = RoutePlace(label);
			const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
			ImVec2 min(s.x + 9.0f, s.y - lh - 8.0f);
			min.x = std::clamp(min.x, ox + 4.0f, std::max(ox + 4.0f, ox + w - ts.x - 2.0f * T::Pad - 4.0f));
			for (int tries = 0; tries < 8; ++tries)
			{
				bool hit = false;
				for (const auto& [a0, a1] : placed)
					if (min.x < a1.x && min.x + ts.x + 2.0f * T::Pad > a0.x && min.y < a1.y && min.y + ts.y + T::Pad > a0.y) { hit = true; min.y = a1.y + 2.0f; }
				if (!hit) break;
			}
			min.y = std::clamp(min.y, oy + 4.0f, std::max(oy + 4.0f, oy + h - ts.y - T::Pad - 4.0f));
			const ImVec2 max(min.x + ts.x + 2.0f * T::Pad, min.y + ts.y + T::Pad);
			placed.push_back({ min, max });
			dl->AddRectFilled(min, max, T::HidePanel, T::Radius);
			T::Card(dl, min, max, now ? T::Ochre : T::HideLine);
			dl->AddText(ImVec2(min.x + T::Pad, min.y + T::Pad * 0.5f), now ? T::Bone : T::Faded(T::Bone, std::max(0.75f, fade(i - 1))), text.c_str());
		}
	}

	CommandResult EditorApp::HomeCommand(const std::string& sub, const std::vector<std::string>& a)
	{
		const Clan* c = m_Clans.Find(HandClan());
		if (!c || !c->Folk) return { false, "no clan of yours" };
		const Tribe& t = *c->Folk;
		if (sub == "home")
		{
			if (a.size() != 1) return { false, "usage: game home <person>" };
			const TribeMember* m = t.FindMember(a[0]);
			if (!m || m->Dead) return { false, a[0] + " is nobody living of your clan" };
			const Tribe::Household* h = t.HouseholdOf(m->Name);
			std::string s = m->Name + ": home ";
			s += h && !h->Home.empty() ? h->Home + " (the " + h->Id + " family)" : std::string("none");
			const Post post = PostOf(t, *m);
			s += "; post ";
			if (!post.Building.empty()) s += post.Building + " (now)";
			else if (!post.Station.empty()) s += "the camp's " + post.Station + " (now)";
			else if (const auto last = m_Colony.LastPost.find(m->Name); last != m_Colony.LastPost.end()) s += last->second + " (last seen)";
			else s += "-";
			return { true, s };
		}
		if (sub == "residents")
		{
			if (a.size() != 1) return { false, "usage: game residents <house>" };
			const std::string house = Spaced(a[0]);
			const AbilitySystemComponent* asc = m_Gameplay.Find(house);
			const BuildingDef* def = asc ? BuildingOf(*asc, m_Buildings.Defs) : nullptr;
			if (!def) return { false, "no building called " + house };
			const Tribe::Household* h = t.HouseholdAt(house);
			const int beds = t.Modules().Variant(house, def)->Shelter;
			if (!h || h->Members.empty()) return { true, "nobody lives in " + house + " (" + std::to_string(beds) + " beds)" };
			std::string names;
			for (const std::string& n : h->Members) names += (names.empty() ? "" : ", ") + n;
			return { true, house + ": " + names + " (the " + h->Id + " family; " + std::to_string(h->Members.size()) + " of " + std::to_string(beds) + " beds)" };
		}
		// gives
		const char* usage = "usage: game gives <building|id> [add <module> | size <S|M|L>]";
		if (a.empty() || (a.size() != 1 && a.size() != 3)) return { false, usage };
		const std::string name = Spaced(a[0]);
		const BuildingDef* def = nullptr;
		bool placed = false;
		if (const auto it = m_Buildings.Defs.find(a[0]); it != m_Buildings.Defs.end()) def = &it->second;
		else if (const AbilitySystemComponent* asc = m_Gameplay.Find(name)) { def = BuildingOf(*asc, m_Buildings.Defs); placed = def != nullptr; }
		if (!def) return { false, "no building or building id called " + name };
		const Provisions now = placed ? HouseGives(t, name, *def, nullptr) : ProvisionsOf(*def);
		if (a.size() == 1) return { true, name + " gives: " + ProvisionsText(now) };
		if (a[1] == "add")
		{
			const auto module = m_Buildings.Defs.find(a[2]);
			if (module == m_Buildings.Defs.end()) return { false, "no building id " + a[2] };
			return { true, a[2] + " adds to " + name + ": " + ProvisionsText(AddedProvisions(now, SumProvisions({ now, ProvisionsOf(module->second) })), true) };
		}
		if (a[1] == "size")
		{
			BuildingDef to;
			if (!SizedBuilding(m_Buildings.Defs, DefaultYardRules(), def->Id, a[2], to))
			{
				// a placed house names its line by its own id; a longhouse (the hut's L) by the line it is a size of
				bool found = false;
				for (const auto& [host, sizes] : DefaultYardRules().Sizes)
					for (const YardSize& z : sizes) if (!found && z.Building == def->Id) found = SizedBuilding(m_Buildings.Defs, DefaultYardRules(), host, a[2], to);
				if (!found) return { false, def->Id + " has no size " + a[2] };
			}
			const Provisions own = ProvisionsOf(placed ? *t.Modules().Variant(name, def) : *def);
			return { true, "size " + a[2] + " adds to " + name + ": " + ProvisionsText(AddedProvisions(own, ProvisionsOf(to)), true) };
		}
		return { false, usage };
	}
}
