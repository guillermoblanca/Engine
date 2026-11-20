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
#include "EditorApp.h"
#include "GameTheme.h"
#include "SceneEditor.h"
#include "GB/Game/HouseModules.h"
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
		const Lang& L = m_Lang;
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
		if (p.Id == "station") return { "make", L.Text("workshop: {0}", L.Name("station", p.What, p.What)) };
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
		if (list.empty()) return false;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float lh = ImGui::GetTextLineHeight(), side = lh + 2.0f, gap = 12.0f;
		const float left = ImGui::GetCursorScreenPos().x;
		ImGui::BeginGroup();
		float x = left;
		bool first = true;
		for (const Provision& p : list)
		{
			const GiveLine g = GiveLineOf(p, added);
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
			dl->AddText(ImVec2(at.x + side + 4.0f, at.y + 1.0f), added ? T::Good : T::Bone, g.Text.c_str());
			x += w;
		}
		ImGui::EndGroup();
		if (!tip.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip.c_str());
		return true;
	}

	EditorApp::Post EditorApp::PostOf(const Tribe& t, const TribeMember& m) const
	{
		Post post;
		if (m.Dead) return post;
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
