// T408 (documentation/01_diseno/MODO_COLONIA.md §4.1, decided by the director 2026-12-11): two pieces of the colony's screen.
//   - The strip of people: a fixed column on the right with a card for each living member of the player's clan: what it is doing as an icon in a
//     ring, its name, what it does in a few words, and the icon of its worst trouble (a need in danger, fear, low spirits: MemberTroubles). A
//     click queues `colony strip click <person>` (selected, the camera glides to it: `colony select` + `colony focus`), a double click
//     `colony strip double <person>` (selected and followed: `observer follow`), Shift+click `colony select add`. The selected card is lit. Over
//     ten people the cards take one line each, and the column scrolls when they do not fit. The person's sheet opens on its left (ColonyView.cpp);
//     the column and the sheet are the screen's "book" (m_Observer.BookBox), so the news, the alerts and the bar keep clear of both.
//   - The ring of the work reach (GB/Game/WorkReach.h, O5): the clan's circle round its camp, on the ground, while a house of the clan (a building
//     that settles, or a shelter) is the selection; its sheet says what that house adds ("+4 m of work reach", in its "Gives"). While a house is
//     being placed (ObserverView.cpp, the ghost) the ring of now and the one it would have with it, with their numbers.
// The UI decides nothing: the reach is the game's (Tribe::Reach); what a house adds is WorkReach::Compute with one home less (or more).
// Commands (answers in English, headless):
//   colony strip [on|off|status] | click <person> | double <person>    ("_" for the spaces of a name)
//   colony reach [<building>]                                          the reach of now, and what a building adds to it
#include "EditorApp.h"
#include "GB/Game/PostDuty.h"
#include "GB/Game/WorkPriorities.h"
#include "GameTheme.h"
#include "SceneEditor.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/Economy.h"
#include "GB/Game/WorkReach.h"
#include "GB/Gameplay/Buildings.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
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
		std::string Under(std::string s)
		{
			for (char& c : s) if (c == ' ') c = '_';
			return s;
		}
		std::string Metres(float v)   // (one decimal: the metres and the levels of the status lines)
		{
			char b[32];
			std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v));
			return b;
		}

		// `s` cut to `width` with ".." (whole UTF-8 characters: the font has no ellipsis)
		std::string Fit(std::string s, float width)
		{
			if (ImGui::CalcTextSize(s.c_str()).x <= width) return s;
			while (!s.empty() && ImGui::CalcTextSize((s + "..").c_str()).x > width)
			{
				s.pop_back();
				while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
				if (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0xC0) s.pop_back();
			}
			while (!s.empty() && s.back() == ' ') s.pop_back();
			return s + "..";
		}

		// a trouble in the player's words (the tooltip of its icon)
		std::string TroubleWords(const Lang& L, const std::string& need, float level)
		{
			if (need == "fear") return L.Text("fleeing");
			if (need == "Mood") return L.Text("low spirits ({0})", L.Num(level, 0));
			return L.Text("{0} in danger ({1})", L.Name("need", need, need), L.Num(level, 0));
		}
	}

	// ------------------------------------------------------------------ the strip of people
	std::vector<EditorApp::StripCard> EditorApp::StripCards(const Tribe& t) const
	{
		std::vector<StripCard> out;
		for (const TribeMember& m : t.Members())
		{
			if (m.Dead || m.Player) continue;
			StripCard c;
			c.Name = m.Name;
			c.Job = m.Job;
			c.Detail = m.Detail;
			c.Doing = Lang::Cap(m_Lang.Doing(m.Job, m.Detail));
			c.Post = t.WorkTable().Posts().Of(m.Name);   // T424: its post, under its name when it fits
			if (!c.Post.empty())
			{
				c.PostName = PostName(t, m, c.Post);
				c.PostBar = PostBarText(t, m, c.PostFill, c.PostWaits);   // T431: the bar of its post (a thin line along the card)
				const PostDuty::Bar b = PostDuty::Of(t.Context(), m);
				c.PostLine = (b.Fraction < 0.0f ? std::string("-") : std::to_string(static_cast<int>(std::lround(std::clamp(b.Fraction, 0.0f, 1.0f) * 100.0f))) + "%") + ": "
					+ PostDuty::Text(b) + (b.Working ? std::string("; at work") : b.Why.empty() ? std::string() : "; waits: " + b.Why);
			}
			if (const ColonyOrders::Mandate* order = t.Colony().Of(m.Name))   // T423: an order of yours shows as one ("Order: gather at ...")
			{
				c.Doing = PersonWhy(t, m);
				c.Order = order->Verb + (order->Target.empty() ? std::string() : " " + order->Target);
			}
			c.Troubles = MemberTroubles(t, m);
			c.Selected = m_FreeSelected == m.Name || std::find(m_Colony.Selection.begin(), m_Colony.Selection.end(), m.Name) != m_Colony.Selection.end();
			out.push_back(std::move(c));
		}
		return out;
	}

	void EditorApp::DrawColonyStrip(float ox, float oy, float w, float h, float top, const Tribe& t)
	{
		ColonyUiState& c = m_Colony;
		c.StripBox = {};
		if (!c.Strip) return;
		const std::vector<StripCard> cards = StripCards(t);
		if (cards.empty()) return;
		const Lang& L = m_Lang;
		// ~180 px at 1600 wide; ten people or fewer: two lines a card, more: one line (and a scroll when even those do not fit)
		const float sw = std::clamp(w * 0.1125f, 160.0f, 200.0f);
		const bool compact = cards.size() > 10;
		const float lh = ImGui::GetTextLineHeight();
		const float ch = compact ? lh + 10.0f : 2.0f * lh + 16.0f, gap = 4.0f;
		// above the bar's zone at the bottom (ObserverView.cpp, DrawHandBar: the bar narrows when the book reaches down there)
		const float maxH = std::max(oy + h - 90.0f - T::Gap - top, 2.0f * ch);
		ImGui::SetNextWindowPos(ImVec2(ox + w - T::Margin, top), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
		ImGui::SetNextWindowSizeConstraints(ImVec2(sw, 0.0f), ImVec2(sw, maxH));
		const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking;
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(T::Gap, T::Gap));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(T::Gap, gap));
		if (ImGui::Begin("Strip##colony", nullptr, flags))
		{
			ImDrawList* dl = ImGui::GetWindowDrawList();
			const float cw = sw - 2.0f * T::Gap - (ImGui::GetScrollMaxY() > 0.0f ? ImGui::GetStyle().ScrollbarSize : 0.0f);
			for (const StripCard& card : cards)
			{
				ImGui::PushID(card.Name.c_str());
				const ImVec2 at = ImGui::GetCursorScreenPos();
				ImGui::InvisibleButton("card", ImVec2(cw, ch));
				const bool hovered = ImGui::IsItemHovered();
				if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) m_UiCommands.push_back("colony strip double " + Under(card.Name));
				else if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
					m_UiCommands.push_back(ImGui::GetIO().KeyShift ? "colony select add " + card.Name : "colony strip click " + Under(card.Name));
				// the card: the hide, lit when selected (an ochre edge and a raised hide: not the colour alone), warmer under the mouse
				const ImVec2 end(at.x + cw, at.y + ch);
				dl->AddRectFilled(at, end, card.Selected ? T::HideActive : hovered ? T::HideHover : T::HideRaised, T::Radius);
				dl->AddRect(at, end, card.Selected ? T::Ochre : T::HideLine, T::Radius, 0, card.Selected ? 2.0f : 1.0f);
				if (card.Selected) dl->AddRectFilled(at, ImVec2(at.x + 4.0f, end.y), T::Ochre, T::Radius, ImDrawFlags_RoundCornersLeft);
				// what it is doing, as an icon in a ring
				const TribeMember* m = t.FindMember(card.Name);
				const float ring = ch - 8.0f, rx = at.x + 8.0f, ry = at.y + 4.0f;
				dl->AddCircleFilled(ImVec2(rx + ring * 0.5f, ry + ring * 0.5f), ring * 0.5f, T::Hide, 20);
				dl->AddCircle(ImVec2(rx + ring * 0.5f, ry + ring * 0.5f), ring * 0.5f, card.Selected ? T::Ochre : T::HideLine, 20, 1.5f);
				const float inset = ring * 0.18f;
				if (!m || !IconAt(dl, MemberTaskIcon(*m), rx + inset, ry + inset, ring - 2.0f * inset))
					dl->AddCircle(ImVec2(rx + ring * 0.5f, ry + ring * 0.5f), ring * 0.22f, T::BoneDim, 12, 1.5f);
				// the worst trouble on the right in a red ring, as the sheet draws a need in danger; "+n" when there are more
				const float side = compact ? lh : lh + 4.0f;
				float textRight = end.x - 6.0f;
				if (!card.Troubles.empty())
				{
					const Trouble& worst = card.Troubles.front();
					const ImU32 ink = T::Bad;
					const float tx = end.x - 6.0f - side, ty = at.y + (compact ? (ch - side) * 0.5f : 5.0f);
					dl->AddCircleFilled(ImVec2(tx + side * 0.5f, ty + side * 0.5f), side * 0.5f + 2.0f, T::Outline, 16);
					dl->AddCircle(ImVec2(tx + side * 0.5f, ty + side * 0.5f), side * 0.5f + 2.0f, ink, 16, 1.5f);
					if (!IconAt(dl, worst.Icon, tx, ty, side))
						dl->AddTriangle(ImVec2(tx + side * 0.5f, ty + 2.0f), ImVec2(tx + side - 2.0f, ty + side - 2.0f), ImVec2(tx + 2.0f, ty + side - 2.0f), ink, 1.5f);
					textRight = tx - 4.0f;
					if (card.Troubles.size() > 1)
					{
						const std::string more = "+" + std::to_string(card.Troubles.size() - 1);
						const float mw = ImGui::CalcTextSize(more.c_str()).x;
						dl->AddText(ImVec2(compact ? tx - mw - 4.0f : end.x - 6.0f - side * 0.5f - mw * 0.5f, compact ? at.y + (ch - lh) * 0.5f : ty + side + 3.0f), ink, more.c_str());
						if (compact) textRight = tx - mw - 8.0f;
					}
				}
				// the name, and what it does under it (one line: the name only; the rest in the tooltip)
				const float tx0 = rx + ring + 6.0f;
				const float nameW = std::max(textRight - tx0, 20.0f);
				dl->AddText(ImVec2(tx0, compact ? at.y + (ch - lh) * 0.5f : at.y + 5.0f), card.Selected ? T::OchreHover : T::Bone, Fit(card.Name, nameW).c_str());
				if (!card.PostName.empty())   // T424: the post after the name, dim, when there is room for it
				{
					const float used = ImGui::CalcTextSize(card.Name.c_str()).x + 6.0f;
					const std::string post = "\xC2\xB7 " + card.PostName;
					if (used + ImGui::CalcTextSize(post.c_str()).x <= nameW)
						dl->AddText(ImVec2(tx0 + used, compact ? at.y + (ch - lh) * 0.5f : at.y + 5.0f), T::Ochre, post.c_str());
				}
				if (!compact)
				{
					const float doingRight = card.Troubles.size() > 1 ? end.x - 6.0f - side - 4.0f : end.x - 6.0f;
					dl->AddText(ImVec2(tx0, at.y + 5.0f + lh + 3.0f), card.Order.empty() ? T::BoneDim : T::Ochre, Fit(card.Doing, std::max(doingRight - tx0, 20.0f)).c_str());
				}
				if (!card.Post.empty())   // T431: the bar of its post, a thin line along the bottom of the card (grey while it waits)
				{
					const float y = end.y - 4.0f, x0 = tx0, x1 = end.x - 6.0f;
					dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y + 2.0f), T::Hide);
					if (!card.PostWaits && card.PostFill > 0.0f) dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + (x1 - x0) * std::min(card.PostFill, 1.0f), y + 2.0f), T::Ochre);
					else if (card.PostWaits) dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y + 2.0f), T::Faded(T::BoneDim, 0.5f));
				}
				if (hovered)
				{
					std::string tip = card.Name;
					if (m) tip += " \xC2\xB7 " + RoleName(t, *m);
					if (!card.PostName.empty()) tip += "\n" + L.Text("Post: {0}", card.PostName) + (card.PostBar.empty() ? std::string() : " \xC2\xB7 " + card.PostBar);
					tip += "\n" + card.Doing;
					for (const Trouble& x : card.Troubles) tip += "\n" + Lang::Cap(TroubleWords(L, x.Need, x.Level));
					tip += "\n\n" + L.Text("Click: the camera to it and select it. Double click: follow it. Shift+click: add it to the selection");
					ImGui::SetTooltip("%s", tip.c_str());
				}
				ImGui::PopID();
			}
			const ImVec2 p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
			c.StripBox = { p.x, p.y, p.x + s.x, p.y + s.y };
		}
		ImGui::End();
		ImGui::PopStyleVar(2);
	}

	CommandResult EditorApp::StripCommand(const std::vector<std::string>& a)
	{
		ColonyUiState& c = m_Colony;
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		const char* usage = "usage: colony strip [on|off|status] | click <person> | double <person>";
		const std::string sub = a.size() > 1 ? a[1] : "status";
		if (sub == "on" || sub == "off") { c.Strip = sub == "on"; return { true, std::string("strip ") + sub }; }
		if (sub == "status")
		{
			const std::vector<StripCard> cards = StripCards(*t);
			std::string s = std::string("strip ") + (c.Strip ? "on" : "off") + ", " + std::to_string(cards.size()) + (cards.size() == 1 ? " card" : " cards")
				+ (cards.size() > 10 ? " (one line each)" : "");
			for (const StripCard& k : cards)
			{
				std::string troubles;
				for (const Trouble& x : k.Troubles) troubles += (troubles.empty() ? "" : ",") + x.Need + " " + Metres(x.Level);
				s += "\n  " + k.Name + ": " + k.Job + (k.Detail.empty() ? std::string() : " " + k.Detail) + "; trouble " + (troubles.empty() ? std::string("none") : troubles)
					+ (k.Selected ? "; selected" : "") + (k.Order.empty() ? std::string() : "; order " + k.Order + " (" + k.Doing + ")") + (k.Post.empty() ? std::string() : "; post " + k.Post + " (" + k.PostLine + ")");   // (T431: its bar)
			}
			return { true, s };
		}
		if ((sub == "click" || sub == "double") && a.size() > 2)
		{
			std::string name;
			for (size_t i = 2; i < a.size(); ++i) name += (name.empty() ? "" : " ") + a[i];
			name = Spaced(name);
			const TribeMember* m = t->FindMember(name);
			if (!m || m->Dead || m->Player) return { false, name + " is nobody living of your clan" };
			const CommandResult picked = ColonyCommand({ "select", name });
			if (!picked.Ok) return picked;
			// a click: the camera glides to it (the orbit, keeping its heading and tilt); a double click: the orbit follows it
			const CommandResult moved = sub == "click" ? ColonyCommand({ "focus", Under(name) }) : ObserverCommand({ "follow", name });
			return { moved.Ok, picked.Message + "; " + moved.Message };
		}
		return { false, usage };
	}

	// ------------------------------------------------------------------ the work reach
	EditorApp::ReachGain EditorApp::HouseReachGain(const Tribe& t, const std::string& name, const BuildingDef& def) const
	{
		ReachGain g;
		g.Settles = def.Settles;
		const WorkReach::Area& a = t.Reach().Now(t.Context());
		const ReachRules& r = t.Config.Econ.Reach;
		if (!a.On) { g.Why = "the rules have no work reach"; return g; }
		if (!def.Settles) { g.Why = "it does not settle the clan: only the hut's line and the family houses widen the reach"; return g; }
		bool done = false;
		for (const Tribe::SettlementSite& s : t.SettlementSites()) if (s.Name == name) done = s.State.Done;
		const Tribe::Household* home = t.HouseholdAt(name);
		g.Counts = done && home && !home->Members.empty();
		if (g.Counts)
			g.Metres = a.Radius - WorkReach::Compute(r, a.Centre, a.Settled, a.Homes - 1, a.PathCells, a.Quality).Radius;
		else
		{
			// what it would add once it stands with a family in it (the first one that stands settles the clan)
			g.Metres = WorkReach::Compute(r, a.Centre, true, a.Homes + 1, a.PathCells, a.Quality).Radius - a.Radius;
			g.Why = !done ? "it adds it once it stands and a family lives in it" : "it adds it once a family lives in it";
		}
		g.Metres = std::max(0.0f, g.Metres);
		if (g.Counts && g.Metres < 0.05f) g.Why = "the clan has as many homes as widen the reach (" + std::to_string(r.HomesMax) + "), or the reach is at its most";
		return g;
	}

	float EditorApp::ReachWith(const Tribe& t, const BuildingDef& def) const
	{
		const WorkReach::Area& a = t.Reach().Now(t.Context());
		if (!a.On || !def.Settles) return a.Radius;
		return WorkReach::Compute(t.Config.Econ.Reach, a.Centre, true, a.Homes + 1, a.PathCells, a.Quality).Radius;
	}

	// a circle on the ground: cut where it leaves the view (a ring of 50 m round a camera 30 m away is partly behind it), its number on a card where it
	// crosses the middle of the view (`upper`: the far crossing, so two rings' cards do not meet)
	void EditorApp::DrawReachRing(ImDrawList* dl, float ox, float oy, float w, float h, const glm::vec2& centre, float radius, unsigned int colour, const std::string& label, bool dashed, bool upper)
	{
		if (radius <= 0.0f || !m_World.IsBuilt()) return;
		const Terrain& ground = m_World.GetTerrain();
		const glm::vec2 size(w, h);
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		constexpr int kPoints = 120;
		std::vector<ImVec2> run;
		bool haveLabel = false;
		ImVec2 labelAt(0.0f, 0.0f);
		float labelKey = 0.0f;
		auto flush = [&]()
		{
			if (run.size() >= 2)
			{
				dl->AddPolyline(run.data(), static_cast<int>(run.size()), T::Outline, ImDrawFlags_None, 4.5f);
				dl->AddPolyline(run.data(), static_cast<int>(run.size()), colour, ImDrawFlags_None, 2.5f);
			}
			run.clear();
		};
		for (int i = 0; i <= kPoints; ++i)
		{
			const float an = 6.2831853f * static_cast<float>(i) / static_cast<float>(kPoints);
			const float x = centre.x + radius * std::cos(an), z = centre.y + radius * std::sin(an);
			glm::vec2 s;
			if (!ProjectToScreen(viewProj, glm::vec3(x, ground.GetHeight(x, z) + 0.2f, z), size, s) || s.x < -w || s.x > 2.0f * w || s.y < -h || s.y > 2.0f * h) { flush(); continue; }
			const ImVec2 p(ox + s.x, oy + s.y);
			// dashed: every other stretch of three points left out
			if (dashed && (i / 3) % 2 == 1) { run.push_back(p); flush(); }
			else run.push_back(p);
			// the label where the ring crosses the middle of the view (clear of the side panels), the lower or the upper crossing; never under the bar
			if (s.y > 80.0f && s.y < h - 130.0f)
			{
				const float dx = std::fabs(s.x - w * 0.45f), key = dx < 60.0f ? 0.0f : dx;
				const bool better = !haveLabel || key < labelKey || (key == labelKey && (upper ? p.y < labelAt.y : p.y > labelAt.y));
				if (better) { haveLabel = true; labelAt = p; labelKey = key; }
			}
		}
		flush();
		if (haveLabel && !label.empty())
		{
			const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
			const ImVec2 min(labelAt.x - ts.x * 0.5f - T::Pad, labelAt.y - ts.y - T::Pad - 6.0f), max(labelAt.x + ts.x * 0.5f + T::Pad, labelAt.y - 6.0f);
			dl->AddRectFilled(min, max, T::HidePanel, T::Radius);
			T::Card(dl, min, max, colour);
			dl->AddText(ImVec2(min.x + T::Pad + 2.0f, min.y + T::Pad * 0.5f), T::Bone, label.c_str());
			dl->AddTriangleFilled(ImVec2(labelAt.x - 5.0f, max.y), ImVec2(labelAt.x + 5.0f, max.y), labelAt, colour);
		}
	}

	void EditorApp::DrawReachOfSelected(float ox, float oy, float w, float h)
	{
		const Tribe* t = ColonyTribe();
		if (!t || m_FreeSelected.empty()) return;
		const AbilitySystemComponent* asc = m_Gameplay.Find(m_FreeSelected);
		const BuildingDef* def = asc ? BuildingOf(*asc, m_Buildings.Defs) : nullptr;
		if (!def || !(def->Settles || def->Shelter > 0)) return;
		bool own = false;
		for (const Tribe::SettlementSite& s : t->SettlementSites()) own = own || s.Name == m_FreeSelected;
		if (!own) return;
		const WorkReach::Area& a = t->Reach().Now(t->Context());
		if (!a.On) return;
		DrawReachRing(ImGui::GetWindowDrawList(), ox, oy, w, h, a.Centre, a.Radius, T::Ochre, m_Lang.Text("Work reach {0} m", m_Lang.Num(a.Radius, 0)), false, false);
	}

	CommandResult EditorApp::ReachUiCommand(const std::vector<std::string>& a)
	{
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		const WorkReach::Area& r = t->Reach().Now(t->Context());
		if (!r.On) return { true, "no work reach in the rules" };
		std::string s = "reach " + Metres(r.Radius) + " m round " + Metres(r.Centre.x) + " " + Metres(r.Centre.y) + " (" + (r.Settled ? "settled " : "camp ") + Metres(r.Base)
			+ ", homes " + std::to_string(r.Homes) + " = " + Metres(r.HomesMetres) + ", paths " + Metres(r.PathMetres) + ", quality " + Metres(r.QualityMetres) + ")";
		if (a.size() < 2) return { true, s };
		std::string name;
		for (size_t i = 1; i < a.size(); ++i) name += (name.empty() ? "" : " ") + a[i];
		name = Spaced(name);
		const AbilitySystemComponent* asc = m_Gameplay.Find(name);
		const BuildingDef* def = asc ? BuildingOf(*asc, m_Buildings.Defs) : nullptr;
		if (!def)
		{
			// a kind of building (the ghost): what one more of it would make the reach
			const auto d = m_Buildings.Defs.find(name);
			if (d == m_Buildings.Defs.end()) return { false, "no building called " + name };
			return { true, s + "; one more " + name + ": " + Metres(ReachWith(*t, d->second)) + " m" };
		}
		const ReachGain g = HouseReachGain(*t, name, *def);
		return { true, s + "; " + name + ": +" + Metres(g.Metres) + " m" + (g.Counts ? " (counts)" : " (does not count yet)") + (g.Why.empty() ? std::string() : ": " + g.Why) };
	}
}
