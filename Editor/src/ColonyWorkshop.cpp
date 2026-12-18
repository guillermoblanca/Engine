// TL9 (documentation/01_diseno/TALLERES.md section 5, T356): the workshop's block of a building's sheet on the right (option A, p1 of T342), the
// worker's picker, the person's "Change post..." (the same picker the other way round: the clan's workshops) and `colony workshop ...`, the UI
// state those lists open with (a script opens them as a click does, for the captures). The UI decides nothing: every control queues a
// `game workshop <building> ...` (GB/Game/Workshops.h, Command) or the `colony workshop ...` that runs it; a slider queues when it is let go.
// The lists are cards inside the sheet driven by state here (as the yard's list of modules, ColonyYard.cpp), never ImGui popups: a script opens
// them and shot_ui sees them.
#include "EditorApp.h"
#include "GameTheme.h"
#include "GB/Game/RecipeChoices.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Gameplay/Techs.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/WorkCategories.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/Workshops.h"
#include "GB/Game/ClanStores.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <imgui.h>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GB::Editor
{
	namespace
	{
		namespace T = GameTheme;
		std::string s_PickFor;    // the workshop whose list of workers is open ("" none): UI state only
		std::string s_AddFor;     // the workshop whose list of recipes to order is open
		std::string s_PostFor;    // the person whose list of workshops ("Change post...") is open
		std::string s_SeatFor;    // T412: the research station whose list of people is open
		std::string s_DragKey;    // the order whose number is being dragged ("<building>#<i>") and the number it shows meanwhile
		int s_DragValue = 0;
		constexpr int kNewKeep = 5;   // a new order keeps this many (as the station's "Keep some", ColonyYard.cpp) when the clan has no goal of it

		// T389: a new keep takes the clan's stock goal of the product when there is one (the Stock tab's), else kNewKeep: it never overwrites it
		int NewKeep(const Tribe& t, const std::string& item)
		{
			const auto g = t.Goals().All().find(item);
			return g != t.Goals().All().end() && g->second > 0 ? g->second : kNewKeep;
		}

		// T389: the why of a stopped workshop as `Workshops::Next` gives it, made the reason the player reads first: of "skips a (w1), b (w2)" the
		// first one's (the order on top)
		std::string FirstWhy(const std::string& why)
		{
			if (why.rfind("skips ", 0) != 0) return why;
			const size_t open = why.find(" (");
			const size_t close = open == std::string::npos ? std::string::npos : why.find(')', open);
			return close == std::string::npos ? why : why.substr(open + 2, close - open - 2);
		}
		constexpr const char* kNoOrders = "no orders: add a recipe";
		bool LacksItem(const std::string& why, std::string& item)
		{
			if (why.rfind("lacks ", 0) != 0 || why.size() <= 6) return false;
			item = why.substr(6);
			return true;
		}

		std::string Under(std::string s)
		{
			for (char& c : s) if (c == ' ') c = '_';
			return s;
		}
		std::string Spaced(std::string s)
		{
			for (char& c : s) if (c == '_') c = ' ';
			return s;
		}

		// The atlas has no workshop icons yet (TALLERES 5.4 asks for them): the nearest ones it has
		constexpr const char* kWorkshopIcon = "make";

		const char* ModeWord(Workshops::Mode m)
		{
			switch (m)
			{
			case Workshops::Mode::Keep: return "keep";
			case Workshops::Mode::Count: return "count";
			case Workshops::Mode::Forever: return "forever";
			case Workshops::Mode::Pause: return "pause";
			default: return "auto";
			}
		}
		// the mode a click on the mode's button goes to (TALLERES 5.1: auto, keep, make N, forever, paused, auto)
		Workshops::Mode NextMode(Workshops::Mode m)
		{
			switch (m)
			{
			case Workshops::Mode::Auto: return Workshops::Mode::Keep;
			case Workshops::Mode::Keep: return Workshops::Mode::Count;
			case Workshops::Mode::Count: return Workshops::Mode::Forever;
			case Workshops::Mode::Forever: return Workshops::Mode::Pause;
			default: return Workshops::Mode::Auto;
			}
		}
	}

	// The reason an order is skipped (Workshops::Orders, English with ids inside) in the player's words: a closed set, read by its form
	std::string EditorApp::WorkshopWhy(const std::string& why) const
	{
		const Lang& L = m_Lang;
		auto itemName = [&](const std::string& id) { const ItemDef* d = m_Items.Find(id); return L.Name("item", id, d && !d->Name.empty() ? d->Name : std::string()); };
		if (why == "paused") return L.Text("on pause");
		if (why == "done") return L.Text("all made");
		if (why == "lacks its inputs") return L.Text("it lacks materials");
		if (std::string item; LacksItem(why, item)) return L.Text("short of {0}", itemName(item));   // T389: the first input it lacks
		if (why == "the clan wants none now") return L.Text("the clan wants none now");
		if (why == "not made here now") return L.Text("not made here now");
		if (why == kNoOrders) return L.Text("no orders: add a recipe");   // T389
		if (why == "the clan wants nothing it makes") return L.Text("the clan wants nothing it makes");
		if (why.rfind("skips ", 0) == 0) return FirstWhy(why) != why ? WorkshopWhy(FirstWhy(why)) : L.Text("no order can be made now");   // T389: the top one's
		if (why.rfind("has ", 0) == 0)
			if (const size_t of = why.find(" of "); of != std::string::npos)
				return L.Text("it has {0} of {1}", std::atoi(why.substr(4, of - 4).c_str()), std::atoi(why.substr(of + 4).c_str()));
		if (why.rfind("no room for ", 0) == 0) return L.Text("no room for {0}", itemName(why.substr(12)));
		if (why.rfind("after ", 0) == 0)
		{
			const Recipe* r = m_Recipes.Find(why.substr(6));
			return L.Text("after {0}", itemName(r ? r->Output : why.substr(6)));
		}
		return L.Line(why);
	}

	void EditorApp::DrawWorkshopSheet(const std::string& name, const BuildingDef& def, float width)
	{
		const Tribe* own = ColonyTribe();
		Workshops::Site site;
		if (!own || !Workshops::Find(*own, name, site)) return;
		const Tribe& t = *own;
		const Workshops& shops = t.Shops();
		const Workshops::Shop* shop = shops.Of(name);
		const Lang& L = m_Lang;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImGuiStyle& style = ImGui::GetStyle();
		const float lh = ImGui::GetTextLineHeight();
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		auto itemName = [&](const std::string& id) { const ItemDef* d = m_Items.Find(id); return L.Name("item", id, d && !d->Name.empty() ? d->Name : std::string()); };
		const std::string under = Under(name);
		const float left = ImGui::GetCursorScreenPos().x;
		// T379: the window's real right edge (a tall sheet grows a scrollbar that eats its width)
		width = std::max(60.0f, std::min(width, ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - left));
		const float right = left + width;
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
		auto title = [&](const std::string& text, const std::string& note, ImU32 noteInk)
		{
			ImGui::Dummy(ImVec2(1.0f, 4.0f));
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", text.c_str());
			if (!note.empty())
			{
				const float nw = ImGui::CalcTextSize(note.c_str()).x;
				dl->AddText(ImVec2(std::max(ImGui::GetItemRectMax().x + 8.0f, right - nw), at.y), noteInk, note.c_str());
			}
			dl->AddLine(ImVec2(at.x, at.y + lh + 2.0f), ImVec2(right, at.y + lh + 2.0f), T::Faded(T::Ochre, 0.45f), 1.0f);
			ImGui::Dummy(ImVec2(1.0f, 3.0f));
		};
		auto lineIcon = [&](const std::string& id)
		{
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(lh + 2.0f, lh));
			if (!IconAt(dl, id, at.x, at.y - 1.0f, lh + 2.0f)) dl->AddRect(at, ImVec2(at.x + lh, at.y + lh), T::BoneDim, 2.0f);
			ImGui::SameLine(0.0f, 6.0f);
		};
		// a word on the draw list, cut at `edge`; true when it was cut
		auto clipped = [&](ImVec2 at, ImU32 ink, const std::string& text, float edge)
		{
			const ImVec4 clip(at.x, at.y, edge, at.y + lh + 2.0f);
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), at, ink, text.c_str(), nullptr, 0.0f, &clip);
			return ImGui::CalcTextSize(text.c_str()).x > edge - at.x;
		};
		auto bar = [&](ImVec2 at, float w, float h, float v, ImU32 ink)
		{
			dl->AddRectFilled(at, ImVec2(at.x + w, at.y + h), T::Hide, 2.0f);
			if (v > 0.0f) dl->AddRectFilled(at, ImVec2(at.x + w * std::clamp(v, 0.0f, 1.0f), at.y + h), ink, 2.0f);
			dl->AddRect(at, ImVec2(at.x + w, at.y + h), T::HideLine, 2.0f);
		};

		// the living workers, in the order they were assigned
		std::vector<const TribeMember*> workers;
		if (shop)
			for (const std::string& w : shop->Workers)
				if (const TribeMember* m = t.FindMember(w); m && !m->Dead) workers.push_back(m);
		const int places = def.Workshop.Workers;
		const bool active = shops.Active(t, name);
		std::string idleWhy;
		const std::string next = active ? shops.Next(t, name, &idleWhy) : std::string();

		// ================= the head of the block: "Workshop" and its state
		{
			std::string state;
			ImU32 ink = T::BoneDim;
			if (!active) state = L.Text("nobody works it");
			else if (next.empty()) { state = L.Text("stopped"); ink = T::Warn; }
			else { state = L.Text("at work"); ink = T::Good; }
			title(L.Text("Workshop"), state, ink);
		}
		// stopped: a band with why
		if (active && next.empty())
		{
			const ImVec2 at = ImGui::GetCursorScreenPos();
			// T389: what the player can do ("No orders: add a recipe") or the first thing it lacks, with that item's icon
			const std::string first = FirstWhy(idleWhy);
			std::string lacking;
			const bool lacks = LacksItem(first, lacking);
			const std::string text = idleWhy == kNoOrders ? Lang::Cap(L.Text("no orders: add a recipe")) : L.Text("Stopped: {0}", WorkshopWhy(idleWhy));
			const float tw = width - lh - 14.0f;
			const float th = ImGui::CalcTextSize(text.c_str(), nullptr, false, tw).y;
			dl->AddRectFilled(at, ImVec2(right, at.y + th + 6.0f), T::Faded(T::Warn, 0.16f), 3.0f);
			dl->AddRectFilled(at, ImVec2(at.x + 3.0f, at.y + th + 6.0f), T::Warn, 1.0f);
			if (!lacks || !IconAt(dl, lacking, at.x + 6.0f, at.y + 3.0f, lh)) IconAt(dl, "state.cannot", at.x + 6.0f, at.y + 3.0f, lh);
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(at.x + lh + 10.0f, at.y + 3.0f), T::Warn, text.c_str(), nullptr, tw);
			ImGui::Dummy(ImVec2(width, th + 8.0f));
		}

		// ================= the workers
		lineIcon(kWorkshopIcon);
		ImGui::TextDisabled("%s", L.Text("Workers").c_str());
		ImGui::SameLine();
		ImGui::TextUnformatted(L.Text("{0} of {1}", static_cast<int>(workers.size()), places).c_str());
		const std::string family = t.SkillFamilyOf("craft");
		auto aptitude = [&](const TribeMember& m) { return family.empty() ? 0 : static_cast<int>(std::lround(t.SkillOf(m, family))); };
		const std::string removeText = L.Text("Remove");
		const float removeW = ImGui::CalcTextSize(removeText.c_str()).x + 2.0f * style.FramePadding.x;
		for (const TribeMember* m : workers)
		{
			ImGui::PushID(m->Name.c_str());
			const ImVec2 at = ImGui::GetCursorScreenPos();
			const float edge = right - removeW - 8.0f;
			const ImVec2 ns = ImGui::CalcTextSize(m->Name.c_str());
			// the name: a link to its sheet (selected and the camera to it)
			ImGui::SetCursorScreenPos(ImVec2(at.x + lh + 8.0f, at.y));
			if (ImGui::InvisibleButton("who", ImVec2(std::max(1.0f, std::min(ns.x, edge - at.x - lh - 8.0f)), lh + 2.0f))) { run("colony select " + Under(m->Name)); run("colony focus " + Under(m->Name)); }
			const bool hovered = ImGui::IsItemHovered();
			if (hovered) ImGui::SetTooltip("%s", (L.Text("Select {0}; the camera goes to {0}", m->Name) + "\n" + L.Text("Crafting aptitude {0} of 100", aptitude(*m))).c_str());
			const bool nameCut = clipped(ImVec2(at.x + lh + 8.0f, at.y), hovered ? T::OchreHover : T::Good, m->Name, edge);
			if (!nameCut)
				clipped(ImVec2(at.x + lh + 8.0f + ns.x, at.y), T::BoneDim, ", " + RoleName(t, *m) + " \xC2\xB7 " + L.Text("aptitude {0}", aptitude(*m)), edge);
			ImGui::SetCursorScreenPos(ImVec2(right - removeW, at.y - 1.0f));
			if (ImGui::SmallButton((removeText + "###rm").c_str())) run("game workshop " + under + " unassign " + Under(m->Name));
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("{0} no longer works here: back to its table of work", m->Name).c_str());
			ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + lh + 4.0f));
			ImGui::Dummy(ImVec2(0.0f, 0.0f));
			ImGui::PopID();
		}
		if (workers.empty())
		{
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lh + 8.0f);
			ImGui::TextDisabled("%s", (shop && !shop->Orders.empty() ? L.Text("nobody assigned: anyone works its orders") : L.Text("nobody assigned: anyone makes its recipes when the clan asks")).c_str());
		}
		// [Assign...]: the list of the clan's people (one place and someone in it: the one picked takes it)
		{
			const bool open = s_PickFor == name;
			if (IconLabelButton("wsassign", kWorkshopIcon, open ? L.Text("Close the list") : L.Text("Assign..."), open)) run("colony workshop " + under + (open ? " off" : " assign"));
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", L.Text("Who works here: the work of its workshop goes before its table of work").c_str());
			if (open)
			{
				const ImVec2 top = ImGui::GetCursorScreenPos();
				ImDrawListSplitter split;   // (its own splitter: the sheet's cards split the window's draw list too)
				split.Split(dl, 3);   // 0 the card, 1 the lit row, 2 the rows
				split.SetCurrentChannel(dl, 2);
				ImGui::Dummy(ImVec2(1.0f, 3.0f));
				// the people: the best at crafting first
				std::vector<const TribeMember*> people;
				for (const TribeMember& m : t.Members()) if (!m.Dead && !m.Player) people.push_back(&m);
				std::stable_sort(people.begin(), people.end(), [&](const TribeMember* a, const TribeMember* b) { return aptitude(*a) > aptitude(*b); });
				const WorkPriorities& table = t.WorkTable();
				const std::vector<const Recipe*> recipes = Workshops::RecipesOf(t, def);
				const float x0 = top.x + 8.0f, x1 = right - 8.0f;
				for (const TribeMember* m : people)
				{
					ImGui::PushID(m->Name.c_str());
					const ImVec2 row = ImGui::GetCursorScreenPos();
					const bool here = std::find(workers.begin(), workers.end(), m) != workers.end();
					const std::string elsewhere = here ? std::string() : shops.WorkplaceOf(t, m->Name);
					// its category of these recipes at "-" in its own table (as `game workshop ... assign` says it: TA-2)
					std::set<std::string> off;
					for (const Recipe* r : recipes)
					{
						const std::string job = WorkPriorities::JobOf(t, m, "make", r->Id);
						if (!job.empty() && table.Of(m->Name) && table.Number(t, m->Name, job) == WorkPriorities::kOff)
							if (const WorkCategoryDef* c = t.Config.Work.Categories.CategoryOfJob(job)) off.insert(c->Id);
					}
					std::string warn;
					for (const std::string& c : off) warn += (warn.empty() ? "" : "\n") + L.Text("{0} has {1} at \xC2\xAB-\xC2\xBB and works in its workshop all the same", m->Name, WorkLabel(c));
					const float warnH = warn.empty() ? 0.0f : ImGui::CalcTextSize(warn.c_str(), nullptr, false, x1 - x0).y + 2.0f;
					const float rowH = 2.0f * lh + 6.0f + warnH;
					ImGui::SetCursorScreenPos(row);
					const bool pressed = ImGui::InvisibleButton("pick", ImVec2(std::max(1.0f, right - row.x), rowH));
					const bool hovered = ImGui::IsItemHovered();
					if (pressed && !here) run("colony workshop " + under + " pick " + Under(m->Name));
					if (hovered || here)
					{
						split.SetCurrentChannel(dl, 1);
						dl->AddRectFilled(ImVec2(top.x + 2.0f, row.y), ImVec2(right - 2.0f, row.y + rowH), here ? T::Faded(T::Ochre, 0.18f) : T::HideHover, 3.0f);
						split.SetCurrentChannel(dl, 2);
					}
					if (hovered)
					{
						std::string tip = here ? L.Text("{0} already works here", m->Name)
							: static_cast<int>(workers.size()) >= places && !workers.empty() ? L.Text("{0} works here instead of {1}", m->Name, workers.front()->Name)
							: L.Text("{0} works here", m->Name);
						if (!elsewhere.empty()) tip += "\n" + L.Text("It leaves {0}", Lang::Cap(L.Entity(elsewhere)));
						ImGui::SetTooltip("%s", tip.c_str());
					}
					// line 1: the name and its trade; how far it is on the right
					const Actor* actor = m_Actors.Find(m->Name);
					std::string far;
					if (actor) far = L.Text("{0} m away", static_cast<int>(std::lround(glm::distance(glm::vec2(actor->GetPosition().x, actor->GetPosition().z), site.Pos))));
					const float fw = ImGui::CalcTextSize(far.c_str()).x;
					dl->AddText(ImVec2(x1 - fw, row.y + 2.0f), T::BoneDim, far.c_str());
					const ImVec2 ns = ImGui::CalcTextSize(m->Name.c_str());
					clipped(ImVec2(x0, row.y + 2.0f), here ? T::Ochre : hovered ? T::OchreHover : T::Bone, m->Name, x1 - fw - 6.0f);
					clipped(ImVec2(x0 + ns.x, row.y + 2.0f), T::BoneDim, ", " + RoleName(t, *m), x1 - fw - 6.0f);
					// line 2: its crafting aptitude as a bar and its number, its number in its table, and where it works now
					const float y2 = row.y + lh + 4.0f;
					float px = x0;
					IconAt(dl, kWorkshopIcon, px, y2 - 1.0f, lh + 2.0f);
					px += lh + 6.0f;
					bar(ImVec2(px, y2 + 4.0f), 40.0f, lh - 7.0f, static_cast<float>(aptitude(*m)) / 100.0f, T::Ochre);
					px += 46.0f;
					const std::string apt = std::to_string(aptitude(*m));
					dl->AddText(ImVec2(px, y2), T::Bone, apt.c_str());
					px += ImGui::CalcTextSize("100").x + 10.0f;
					std::string number = "?";
					if (!recipes.empty())
						if (const std::string job = WorkPriorities::JobOf(t, m, "make", recipes.front()->Id); !job.empty())
							if (const int n = table.Number(t, m->Name, job); n >= 0) number = WorkPriorities::Text(n);
					const std::string tableText = L.Text("table {0}", number);
					dl->AddText(ImVec2(px, y2), off.empty() ? T::BoneDim : T::Warn, tableText.c_str());
					px += ImGui::CalcTextSize(tableText.c_str()).x + 10.0f;
					const std::string where = here ? L.Text("works here") : elsewhere.empty() ? std::string() : L.Text("at {0}", Lang::Cap(L.Entity(elsewhere)));
					if (!where.empty()) clipped(ImVec2(px, y2), here ? T::Ochre : T::BoneDim, where, x1);
					// the warning of the "-" (TA-2): the workshop goes first all the same
					if (!warn.empty())
						dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(x0, y2 + lh + 3.0f), T::Warn, warn.c_str(), nullptr, x1 - x0);
					ImGui::SetCursorScreenPos(ImVec2(row.x, row.y + rowH + 2.0f));
					ImGui::Dummy(ImVec2(0.0f, 0.0f));
					ImGui::PopID();
				}
				ImGui::Dummy(ImVec2(1.0f, 2.0f));
				const ImVec2 end(right, ImGui::GetCursorScreenPos().y);
				split.SetCurrentChannel(dl, 0);
				dl->AddRectFilled(top, end, T::HideRaised, T::Radius);
				dl->AddRect(top, end, T::Faded(T::Ochre, 0.5f), T::Radius);
				split.Merge(dl);
			}
		}
		// others may help (TA-3: off by default)
		{
			bool others = shop && shop->Others;
			if (ImGui::Checkbox((L.Text("Others may help") + "###wsothers").c_str(), &others)) run("game workshop " + under + " others " + (others ? "on" : "off"));
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", L.Text("Off: only its workers make its recipes while it has any. On: anyone of the clan may help").c_str());
		}

		// ================= its input and its output: icons with their numbers, and how full
		auto place = [&](const char* id, const std::string& icon, const std::string& label, const std::string& key, int cap, const std::string& tip)
		{
			const auto held = t.Stores().Ledger().find(key);
			int units = 0;
			if (held != t.Stores().Ledger().end()) for (const auto& [item, n] : held->second) units += n;
			ImGui::PushID(id);
			const ImVec2 at = ImGui::GetCursorScreenPos();
			lineIcon(icon);
			ImGui::TextDisabled("%s", label.c_str());
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip.c_str());
			const std::string count = std::to_string(units) + "/" + std::to_string(cap);
			const float cw = ImGui::CalcTextSize(count.c_str()).x;
			dl->AddText(ImVec2(right - cw, at.y), units >= cap && cap > 0 ? T::Warn : T::Bone, count.c_str());
			// the tiles, from the label's column to the count
			float px = at.x + lh + 96.0f;
			const float side = lh + 4.0f;
			bool any = false;
			if (held != t.Stores().Ledger().end())
				for (const auto& [item, n] : held->second)
				{
					if (n <= 0) continue;
					const std::string num = std::to_string(n);
					const float tw = side + 4.0f + ImGui::CalcTextSize(num.c_str()).x + 6.0f;
					if (px + tw > right - cw - 6.0f) break;
					any = true;
					const ImVec2 p(px, at.y - 2.0f);
					dl->AddRectFilled(p, ImVec2(p.x + tw, p.y + side), T::HideRaised, 3.0f);
					dl->AddRect(p, ImVec2(p.x + tw, p.y + side), T::HideLine, 3.0f);
					if (!IconAt(dl, item, p.x + 2.0f, p.y + 2.0f, side - 4.0f)) dl->AddRect(ImVec2(p.x + 2.0f, p.y + 2.0f), ImVec2(p.x + side - 2.0f, p.y + side - 2.0f), T::BoneDim, 2.0f);
					dl->AddText(ImVec2(p.x + side + 4.0f, at.y), T::Bone, num.c_str());
					if (ImGui::IsMouseHoveringRect(p, ImVec2(p.x + tw, p.y + side))) ImGui::SetTooltip("%s", (Lang::Cap(itemName(item)) + " x" + num).c_str());
					px += tw + 4.0f;
				}
			if (!any) dl->AddText(ImVec2(px, at.y), T::BoneDim, L.Text("empty").c_str());
			ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + side + 2.0f));
			ImGui::Dummy(ImVec2(0.0f, 0.0f));
			ImGui::PopID();
		};
		place("in", "haul", L.Text("Input"), Workshops::In(name), def.Workshop.Input, L.Text("What its worker brought for its batches: kept for them"));
		place("out", "deposit", L.Text("Output"), Workshops::Out(name), def.Workshop.Output, L.Text("What it made: the clan takes it from here, or carries it to the store"));

		// ================= the batch under way, with its bar
		{
			const ImVec2 at = ImGui::GetCursorScreenPos();
			const Recipe* r = shop && !shop->Recipe.empty() ? m_Recipes.Find(shop->Recipe) : nullptr;
			lineIcon(r ? r->Output : std::string(kWorkshopIcon));
			ImGui::TextDisabled("%s", L.Text("Batch").c_str());
			const float vx = at.x + lh + 96.0f;
			if (!r) dl->AddText(ImVec2(vx, at.y), T::BoneDim, L.Text("none under way").c_str());
			else
			{
				const float total = !workers.empty() ? Workshops::BatchSeconds(t, *workers.front(), *r, &def) : 0.0f;
				const float v = total > 0.0f ? std::clamp(shop->Done / total, 0.0f, 1.0f) : 0.0f;
				const std::string pct = L.Num(v * 100.0f, 0) + " %";
				const float pw = ImGui::CalcTextSize(pct.c_str()).x;
				const std::string product = Lang::Cap(itemName(r->Output));
				const float nameEdge = std::min(right - pw - 70.0f, vx + ImGui::CalcTextSize(product.c_str()).x);
				clipped(ImVec2(vx, at.y), T::Bone, product, nameEdge);
				const float bx = nameEdge + 6.0f, bw = std::max(20.0f, right - pw - 6.0f - bx);
				bar(ImVec2(bx, at.y + 3.0f), bw, lh - 5.0f, v, T::Ochre);
				dl->AddText(ImVec2(right - pw, at.y), T::Bone, pct.c_str());
				if (ImGui::IsMouseHoveringRect(at, ImVec2(right, at.y + lh + 2.0f)))
					ImGui::SetTooltip("%s", (product + "\n" + L.Text("{0} of {1} s of work", static_cast<int>(shop->Done), static_cast<int>(total))
						+ (shop->Done > 0.0f && v < 1.0f ? "\n" + L.Text("A batch left half made goes on where it was") : std::string())).c_str());
			}
			ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + lh + 6.0f));
			ImGui::Dummy(ImVec2(0.0f, 0.0f));
		}

		// ================= the orders: each one its product, its mode and number, up, down, remove, and why it is skipped
		const std::vector<Workshops::OrderState> orders = shops.Orders(t, name);
		title(L.Text("Orders"), orders.empty() ? std::string() : std::to_string(orders.size()), T::BoneDim);
		if (orders.empty()) ImGui::TextDisabled("%s", L.Text("No orders: the clan asks it for what its plan needs (auto)").c_str());
		const float sq = lh + 4.0f;
		auto square = [&](const char* id, int shape, bool enabled, const std::string& tip, float x, float y)
		{
			// 0 up, 1 down, 2 remove: a small square button with its mark drawn (the font has no arrows)
			ImGui::SetCursorScreenPos(ImVec2(x, y));
			const bool pressed = ImGui::InvisibleButton(id, ImVec2(sq, sq));
			const bool hovered = ImGui::IsItemHovered();
			dl->AddRectFilled(ImVec2(x, y), ImVec2(x + sq, y + sq), hovered && enabled ? T::HideHover : T::Hide, 3.0f);
			dl->AddRect(ImVec2(x, y), ImVec2(x + sq, y + sq), T::HideLine, 3.0f);
			const ImU32 ink = enabled ? (hovered ? T::OchreHover : T::Bone) : T::Faded(T::BoneDim, 0.45f);
			const ImVec2 c(x + sq * 0.5f, y + sq * 0.5f);
			const float s = sq * 0.24f;
			if (shape == 0) dl->AddTriangleFilled(ImVec2(c.x, c.y - s), ImVec2(c.x - s, c.y + s * 0.7f), ImVec2(c.x + s, c.y + s * 0.7f), ink);
			else if (shape == 1) dl->AddTriangleFilled(ImVec2(c.x - s, c.y - s * 0.7f), ImVec2(c.x + s, c.y - s * 0.7f), ImVec2(c.x, c.y + s), ink);
			else { dl->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), ink, 2.0f); dl->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), ink, 2.0f); }
			if (hovered) ImGui::SetTooltip("%s", tip.c_str());
			return pressed && enabled;
		};
		for (size_t i = 0; i < orders.size(); ++i)
		{
			const Workshops::Order& o = orders[i].What;
			const std::string& why = orders[i].Why;
			const int index = static_cast<int>(i) + 1;
			const std::string prefix = "game workshop " + under + " order ";
			const Recipe* r = m_Recipes.Find(o.Recipe);
			const std::string product = Lang::Cap(itemName(r ? r->Output : o.Recipe));
			// the number it shows: a keep's is the clan's goal of its product when there is one (TA-4), as `game workshop` says it
			int n = o.N;
			if (o.Kind == Workshops::Mode::Keep && r)
				if (const auto g = t.Goals().All().find(r->Output); g != t.Goals().All().end()) n = g->second;
			ImGui::PushID(static_cast<int>(i));
			const ImVec2 at = ImGui::GetCursorScreenPos();
			if (i > 0) dl->AddLine(ImVec2(at.x, at.y - 2.0f), ImVec2(right, at.y - 2.0f), T::Faded(T::HideLine, 0.5f), 1.0f);
			const float side = 2.0f * lh + 4.0f;
			const bool paused = o.Kind == Workshops::Mode::Pause;
			if (!IconAt(dl, r ? r->Output : std::string(), at.x, at.y + 2.0f, side, paused ? 0x70FFFFFFu : 0xFFFFFFFFu))
				dl->AddRect(ImVec2(at.x, at.y + 2.0f), ImVec2(at.x + side, at.y + 2.0f + side), T::BoneDim, 3.0f);
			const float tx = at.x + side + 6.0f;
			// line 1: its number in the list and its product; up, down and remove on the right
			const float bx = right - 3.0f * sq - 8.0f;
			const std::string head = std::to_string(index) + ". " + product;
			// T427: a tool's order says how much better it is than the weakest one its users carry (ColonyNumbers.h)
			const ItemDef* made = r ? m_Items.Find(r->Output) : nullptr;
			const std::string gain = made && !ToolFamilyOf(*made).empty() ? ToolGainForClan(L, NumbersOf(&t), *made, TradeBags(t, ToolFamilyOf(*made)), &t.Store()) : std::string();
			if ((clipped(ImVec2(tx, at.y + 1.0f), paused ? T::BoneDim : T::Bone, head, bx - 6.0f) || !gain.empty()) && ImGui::IsMouseHoveringRect(ImVec2(tx, at.y), ImVec2(bx, at.y + lh)))
				ImGui::SetTooltip("%s", (product + (gain.empty() ? std::string() : "\n" + gain)).c_str());
			if (square("up", 0, i > 0, L.Text("Sooner: before the order above"), bx, at.y)) run(prefix + "move " + std::to_string(index) + " up");
			if (square("down", 1, i + 1 < orders.size(), L.Text("Later: after the order below"), bx + sq + 4.0f, at.y)) run(prefix + "move " + std::to_string(index) + " down");
			if (square("rm", 2, true, L.Text("Remove the order"), bx + 2.0f * (sq + 4.0f), at.y)) run(prefix + "remove " + std::to_string(index));
			// line 2: the mode (a click goes to the next one) and, for keep and make N, its number on a slider (queued when let go)
			const float y2 = at.y + sq + 3.0f;
			std::string mode;
			switch (o.Kind)
			{
			case Workshops::Mode::Keep: mode = L.Text("keep {0}", n); break;
			case Workshops::Mode::Count: mode = L.Text("make {0}", n); break;
			case Workshops::Mode::Forever: mode = L.Text("always"); break;
			case Workshops::Mode::Pause: mode = L.Text("on pause"); break;
			default: mode = L.Text("auto"); break;
			}
			const std::string modeTip = L.Text("auto: when the clan's plan asks for it") + "\n" + L.Text("keep N: until the clan has N") + "\n" + L.Text("make N: N more, then the order goes")
				+ "\n" + L.Text("always: while there is room for what it makes") + "\n" + L.Text("on pause: never, until you change it") + "\n" + L.Text("Click: the next mode");
			const float mw = std::max(ImGui::CalcTextSize(L.Text("keep {0}", 999).c_str()).x, ImGui::CalcTextSize(L.Text("on pause").c_str()).x) + 2.0f * style.FramePadding.x;
			ImGui::SetCursorScreenPos(ImVec2(tx, y2));
			{
				std::optional<T::PrimaryScope> lit;
				if (!paused && o.Kind != Workshops::Mode::Auto) lit.emplace();
				if (ImGui::Button((mode + "###mode").c_str(), ImVec2(mw, 0.0f)))
				{
					const Workshops::Mode to = NextMode(o.Kind);
					const bool numbered = to == Workshops::Mode::Keep || to == Workshops::Mode::Count;
					run(prefix + "mode " + std::to_string(index) + " " + ModeWord(to) + (numbered ? " " + std::to_string(n > 0 ? n : r ? NewKeep(t, r->Output) : kNewKeep) : std::string()));
				}
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", modeTip.c_str());
			if (o.Kind == Workshops::Mode::Keep || o.Kind == Workshops::Mode::Count)
			{
				const std::string key = name + "#" + std::to_string(index);
				int v = s_DragKey == key ? s_DragValue : std::max(1, n);
				const int most = std::max(20, n);
				ImGui::SameLine(0.0f, 6.0f);
				ImGui::SetNextItemWidth(std::max(40.0f, std::min(110.0f, right - ImGui::GetCursorScreenPos().x)));
				ImGui::SliderInt("###n", &v, 1, most, "%d", ImGuiSliderFlags_AlwaysClamp);
				if (ImGui::IsItemActive()) { s_DragKey = key; s_DragValue = v; }
				if (ImGui::IsItemDeactivated() && s_DragKey == key)
				{
					if (v != n) run(prefix + "mode " + std::to_string(index) + " " + ModeWord(o.Kind) + " " + std::to_string(v));
					s_DragKey.clear();
				}
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", (o.Kind == Workshops::Mode::Keep ? L.Text("How many the clan keeps: the same goal as in the Stock tab") : L.Text("How many more it makes")).c_str());
			}
			// line 3: how it stands: made now, after another, or why it is skipped
			{
				const float y3 = y2 + ImGui::GetFrameHeight() + 3.0f;
				std::string text, icon;
				ImU32 ink = T::BoneDim;
				if (why.empty()) { text = next == o.Recipe ? L.Text("being made") : L.Text("it would make it now"); icon = kWorkshopIcon; ink = T::Good; }
				else if (why == "paused") { text = L.Text("not made until you change its mode"); icon = "state.waiting"; }
				else if (why.rfind("has ", 0) == 0 || why == "done") { text = WorkshopWhy(why); icon = "state.full"; ink = T::Good; }
				else if (why.rfind("after ", 0) == 0 || why == "the clan wants none now") { text = WorkshopWhy(why); icon = "state.waiting"; }
				else if (std::string item; LacksItem(why, item)) { text = WorkshopWhy(why); icon = item; ink = T::Warn; }   // T389: the input it lacks, its icon
				else { text = WorkshopWhy(why); icon = "state.cannot"; ink = T::Warn; }
				if (!IconAt(dl, icon, tx, y3, lh)) IconAt(dl, "state.cannot", tx, y3, lh);
				if (clipped(ImVec2(tx + lh + 4.0f, y3), ink, text, right) && ImGui::IsMouseHoveringRect(ImVec2(tx, y3), ImVec2(right, y3 + lh))) ImGui::SetTooltip("%s", text.c_str());
				ImGui::SetCursorScreenPos(ImVec2(at.x, std::max(y3 + lh + 6.0f, at.y + side + 6.0f)));
				ImGui::Dummy(ImVec2(0.0f, 0.0f));
			}
			ImGui::PopID();
		}
		// [+ Add a recipe]: the recipes made here as a grid of their products (what is listed already is not offered again)
		{
			const bool open = s_AddFor == name;
			if (IconLabelButton("wsadd", "build", open ? L.Text("Close the list") : L.Text("Add a recipe"), open)) run("colony workshop " + under + (open ? " off" : " add"));
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("A new order for this workshop: it keeps the clan's stock goal of it (or {0}) until you change it", kNewKeep).c_str());
			if (open)
			{
				const ImVec2 top = ImGui::GetCursorScreenPos();
				const std::vector<const Recipe*> recipes = Workshops::RecipesOf(t, def);
				int unknown = 0;
				for (const std::string& id : m_Recipes.Ids())
					if (const Recipe* r = m_Recipes.Find(id))
					{
						const bool here = (!def.Station.empty() && r->Station == def.Station) || std::find(def.Workshop.Recipes.begin(), def.Workshop.Recipes.end(), id) != def.Workshop.Recipes.end();
						if (here && !RecipeChoices::Known(t, *r)) ++unknown;
					}
				const float side = lh + 16.0f, gap = 4.0f, x0 = top.x + 6.0f;
				const int fit = std::max(1, static_cast<int>((right - x0 - 6.0f + gap) / (side + gap)));
				int col = 0, rows = 0, shown = 0;
				for (const Recipe* r : recipes)
				{
					const bool listed = std::any_of(orders.begin(), orders.end(), [&](const Workshops::OrderState& s) { return s.What.Recipe == r->Id; });
					if (listed) continue;
					const ImVec2 p(x0 + static_cast<float>(col) * (side + gap), top.y + 6.0f + static_cast<float>(rows) * (side + gap));
					ImGui::SetCursorScreenPos(p);
					ImGui::PushID(r->Id.c_str());
					const bool pressed = ImGui::InvisibleButton("recipe", ImVec2(side, side));
					const bool hovered = ImGui::IsItemHovered();
					dl->AddRectFilled(p, ImVec2(p.x + side, p.y + side), hovered ? T::HideHover : T::Hide, 4.0f);
					dl->AddRect(p, ImVec2(p.x + side, p.y + side), hovered ? T::Ochre : T::HideLine, 4.0f);
					if (!IconAt(dl, r->Output, p.x + 3.0f, p.y + 3.0f, side - 6.0f)) dl->AddRect(ImVec2(p.x + 4.0f, p.y + 4.0f), ImVec2(p.x + side - 4.0f, p.y + side - 4.0f), T::BoneDim, 2.0f);
					if (pressed) run("colony workshop " + under + " order " + r->Id);
					if (hovered)
					{
						std::string inputs;
						for (const auto& [item, k] : r->Inputs) inputs += (inputs.empty() ? "" : ", ") + std::to_string(k) + " " + itemName(item);
						ImGui::SetTooltip("%s", (Lang::Cap(itemName(r->Output)) + " x" + std::to_string(std::max(1, r->OutputCount)) + "\n" + L.Text("It takes {0}", inputs.empty() ? L.Text("nothing") : inputs)
							+ "\n" + L.Text("Click: a new order, keep {0}", NewKeep(t, r->Output))).c_str());
					}
					ImGui::PopID();
					++shown;
					if (++col >= fit) { col = 0; ++rows; }
				}
				float y = top.y + 6.0f + static_cast<float>(rows + (col > 0 ? 1 : 0)) * (side + gap);
				ImGui::SetCursorScreenPos(ImVec2(x0, y));
				if (shown == 0) { ImGui::TextDisabled("%s", L.Text("Every recipe it knows here has an order").c_str()); }
				if (unknown > 0) ImGui::TextDisabled("%s", L.Text("{0} more to discover", unknown).c_str());
				ImGui::Dummy(ImVec2(1.0f, 2.0f));
				const ImVec2 end(right, ImGui::GetCursorScreenPos().y);
				dl->AddRect(top, end, T::Faded(T::Ochre, 0.5f), T::Radius);
				ImGui::SetCursorScreenPos(ImVec2(top.x, end.y + 2.0f));
				ImGui::Dummy(ImVec2(0.0f, 0.0f));
			}
		}
		ImGui::PopTextWrapPos();
	}

	// The person's "Change post...": the clan's workshops, each with its workers; a click assigns it there (`colony workshop <b> pick <person>`),
	// "No fixed post" takes it out of the one it has
	void EditorApp::DrawPostPicker(const Tribe& t, const TribeMember& m, float width)
	{
		if (ColonyTribe() != &t || m.Dead || m.Player) return;
		const Lang& L = m_Lang;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float lh = ImGui::GetTextLineHeight();
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		std::vector<Workshops::Site> sites;
		for (const Tribe::SettlementSite& s : t.SettlementSites())
			if (Workshops::Site w; s.State.Done && Workshops::Find(t, s.Name, w)) sites.push_back(w);
		const std::string shopNow = t.Shops().WorkplaceOf(t, m.Name);
		// T412: the clan's research stations too (a seat is a post as a workshop is: one or the other)
		std::vector<std::string> stations;
		for (const Tribe::SettlementSite& s : t.SettlementSites())
			if (s.State.Done && ResearchSeats::Places(t.Context(), s.Name) > 0) stations.push_back(s.Name);
		const std::string seatNow = ResearchSeats::PostOf(t, m.Name);
		const std::string current = shopNow.empty() ? seatNow : shopNow;
		const bool open = s_PostFor == m.Name;
		ImGui::BeginDisabled(sites.empty() && stations.empty());
		if (ImGui::SmallButton(((open ? L.Text("Close the list") : L.Text("Change post...")) + "###workpost").c_str())) run("colony workshop post " + Under(m.Name));   // (not "###post": the sheet's post combo has it, T446)
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", (sites.empty() && stations.empty() ? L.Text("The clan has no workshop yet") : L.Text("The workshop where {0} works first, before its table of work", m.Name)).c_str());
		if (!open || (sites.empty() && stations.empty())) return;
		const float left = ImGui::GetCursorScreenPos().x;
		width = std::max(60.0f, std::min(width, ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - left));
		const float right = left + width;
		const ImVec2 top = ImGui::GetCursorScreenPos();
		ImDrawListSplitter split;
		split.Split(dl, 2);
		split.SetCurrentChannel(dl, 1);
		ImGui::Dummy(ImVec2(1.0f, 3.0f));
		auto rowOf = [&](const char* id, const std::string& text, const std::string& note, bool here, bool enabled, const std::string& command, const std::string& tip)
		{
			ImGui::PushID(id);
			const ImVec2 row = ImGui::GetCursorScreenPos();
			const bool pressed = ImGui::InvisibleButton("row", ImVec2(std::max(1.0f, right - row.x), lh + 6.0f));
			const bool hovered = ImGui::IsItemHovered();
			if (hovered || here)
			{
				split.SetCurrentChannel(dl, 0);
				dl->AddRectFilled(ImVec2(top.x + 2.0f, row.y), ImVec2(right - 2.0f, row.y + lh + 6.0f), here ? T::Faded(T::Ochre, 0.18f) : T::HideHover, 3.0f);
				split.SetCurrentChannel(dl, 1);
			}
			IconAt(dl, kWorkshopIcon, row.x + 6.0f, row.y + 2.0f, lh + 2.0f, enabled ? 0xFFFFFFFFu : 0x70FFFFFFu);
			const float nw = ImGui::CalcTextSize(note.c_str()).x;
			dl->AddText(ImVec2(right - 8.0f - nw, row.y + 3.0f), T::BoneDim, note.c_str());
			const ImVec4 clip(row.x, row.y, right - 14.0f - nw, row.y + lh + 6.0f);
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(row.x + lh + 14.0f, row.y + 3.0f), here ? T::Ochre : !enabled ? T::BoneDim : hovered ? T::OchreHover : T::Bone, text.c_str(), nullptr, 0.0f, &clip);
			if (pressed && enabled && !here) run(command);
			if (hovered && !tip.empty()) ImGui::SetTooltip("%s", tip.c_str());
			ImGui::PopID();
		};
		for (const Workshops::Site& s : sites)
		{
			const Workshops::Shop* shop = t.Shops().Of(s.Name);
			std::string names;
			int count = 0;
			if (shop)
				for (const std::string& w : shop->Workers)
					if (const TribeMember* x = t.FindMember(w); x && !x->Dead) { names += (names.empty() ? "" : ", ") + w; ++count; }
			const bool here = s.Name == current;
			const bool full = count >= s.Def->Workshop.Workers && !here;
			const std::string note = L.Text("{0} of {1}", count, s.Def->Workshop.Workers);
			std::string tip = here ? L.Text("{0} works here now", m.Name) : full && s.Def->Workshop.Workers == 1 ? L.Text("{0} works here instead of {1}", m.Name, names) : L.Text("{0} works here", m.Name);
			if (!names.empty()) tip += "\n" + L.Text("Workers: {0}", names);
			rowOf(s.Name.c_str(), Lang::Cap(L.Entity(s.Name)), note, here, !full || s.Def->Workshop.Workers == 1, "colony workshop " + Under(s.Name) + " pick " + Under(m.Name),
				full && s.Def->Workshop.Workers > 1 ? L.Text("It has no free place") : tip);
		}
		for (const std::string& b : stations)   // T412
		{
			const std::vector<std::string> seats = ResearchSeats::Assigned(t, b);
			const int count = static_cast<int>(std::count_if(seats.begin(), seats.end(), [](const std::string& w) { return !w.empty(); }));
			const bool here = b == seatNow;
			const bool full = count >= static_cast<int>(seats.size()) && !here;
			rowOf(("seat:" + b).c_str(), Lang::Cap(L.Entity(b)), L.Text("{0} of {1} seats", count, static_cast<int>(seats.size())), here, !full, "colony seat " + Under(b) + " pick " + Under(m.Name),
				full ? L.Text("Every seat is taken: remove someone first") : here ? L.Text("{0} already has a seat here", m.Name) : L.Text("{0} researches here", m.Name));
		}
		if (!current.empty())
			rowOf("none", L.Text("No fixed post"), std::string(), false, true, (shopNow.empty() ? "colony seat " : "colony workshop ") + Under(current) + " drop " + Under(m.Name),
				L.Text("{0} leaves {1} and works wherever the clan needs it", m.Name, Lang::Cap(L.Entity(current))));
		ImGui::Dummy(ImVec2(1.0f, 2.0f));
		const ImVec2 end(right, ImGui::GetCursorScreenPos().y);
		split.SetCurrentChannel(dl, 0);
		dl->AddRectFilled(top, end, T::HideRaised, T::Radius);
		dl->AddRect(top, end, T::Faded(T::Ochre, 0.5f), T::Radius);
		split.Merge(dl);
	}

	// `colony workshop ...`: the lists of a workshop's sheet and of a person's "Change post...", as their clicks open them (the captures and the
	// tests), and their clicks: `pick` and `drop` run `game workshop <b> assign|unassign <p>`, `order` runs `game workshop <b> order add <r> keep 5`.
	CommandResult EditorApp::WorkshopUiCommand(const std::vector<std::string>& a)
	{
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		auto state = [&]()
		{
			return std::string("workers list ") + (s_PickFor.empty() ? "closed" : "of " + s_PickFor) + "; recipes list " + (s_AddFor.empty() ? "closed" : "of " + s_AddFor)
				+ "; posts list " + (s_PostFor.empty() ? "closed" : "of " + s_PostFor);
		};
		const char* usage = "usage: colony workshop [<building> assign|add|off | <building> pick|drop <person> | <building> order <recipe> | post <person>]";
		if (a.size() < 2) return { true, state() };
		if (a[1] == "post")
		{
			if (a.size() != 3) return { false, usage };
			const std::string person = Spaced(a[2]);
			const TribeMember* m = t->FindMember(person);
			if (!m || m->Dead || m->Player) return { false, person + " is nobody living of your clan" };
			s_PostFor = s_PostFor == person ? std::string() : person;
			return { true, state() };
		}
		size_t k = 1;
		while (k < a.size() && a[k] != "assign" && a[k] != "add" && a[k] != "off" && a[k] != "pick" && a[k] != "drop" && a[k] != "order") ++k;
		if (k == a.size()) return { false, usage };
		std::string building;
		for (size_t i = 1; i < k; ++i) building += (building.empty() ? "" : " ") + Spaced(a[i]);
		Workshops::Site site;
		if (!Workshops::Find(*t, building, site)) return { false, building + " is not a finished workshop of your clan" };
		const std::string& verb = a[k];
		const std::string rest = k + 1 < a.size() ? Spaced(a[k + 1]) : std::string();
		const std::string under = Under(building);
		if (verb == "assign") { s_PickFor = s_PickFor == building ? std::string() : building; s_AddFor.clear(); return { true, state() }; }
		if (verb == "add") { s_AddFor = building; s_PickFor.clear(); return { true, state() }; }   // (T389: opens it; its button sends "off" when open)
		if (verb == "off") { if (s_PickFor == building) s_PickFor.clear(); if (s_AddFor == building) s_AddFor.clear(); return { true, state() }; }
		if (rest.empty() || k + 2 != a.size()) return { false, usage };
		if (verb == "pick")
		{
			// one place taken by someone else: the one picked takes it (the list says so)
			std::string text;
			if (const Workshops::Shop* shop = t->Shops().Of(building); shop && site.Def->Workshop.Workers == 1)
				for (const std::string& w : shop->Workers)
					if (w != rest) { const CommandResult r = Execute("game workshop " + under + " unassign " + Under(w)); text += r.Message + "; "; }
			const CommandResult r = Execute("game workshop " + under + " assign " + Under(rest));
			if (r.Ok) { s_PickFor.clear(); s_PostFor.clear(); }
			// T389: a worker at a workshop nothing is asked of would stand idle: the sheet opens its list of recipes so the player orders one
			// (the answer stays the command's: `colony workshop` says the list is open)
			if (r.Ok)
				if (const Workshops::Shop* shop = t->Shops().Of(building); !shop || shop->Orders.empty())
					if (std::string why; t->Shops().Next(*t, building, &why).empty() && why == kNoOrders) s_AddFor = building;
			return { r.Ok, text + r.Message };
		}
		if (verb == "drop")
		{
			const CommandResult r = Execute("game workshop " + under + " unassign " + Under(rest));
			if (r.Ok) s_PostFor.clear();
			return r;
		}
		// order <recipe>: keep the clan's stock goal of its product when there is one (T389), else kNewKeep
		const Recipe* recipe = m_Recipes.Find(a[k + 1]);
		const CommandResult r = Execute("game workshop " + under + " order add " + a[k + 1] + " keep " + std::to_string(recipe ? NewKeep(*t, recipe->Output) : kNewKeep));
		if (r.Ok) s_AddFor.clear();
		return r;
	}

	// ------------------------------------------------------------------ T412: the seats of a research station
	// What a posted person does about its seat (ResearchSeats::DutyOf), in the player's words
	std::string EditorApp::ResearchDutyText(const Tribe& t, const TribeMember& m) const
	{
		const Lang& L = m_Lang;
		const ResearchSeats::Duty d = ResearchSeats::DutyOf(t, m);
		const TechTree* tree = t.Knowledge().Techs();
		const TechDef* def = tree && !d.Tech.empty() ? tree->Find(d.Tech) : nullptr;
		const std::string tech = d.Tech.empty() ? std::string() : L.Name("tech", d.Tech, def ? def->Name : d.Tech);
		switch (d.What)
		{
		case ResearchSeats::Duty::State::Working: return L.Text("works out {0}", tech);
		case ResearchSeats::Duty::State::Going: return L.Text("goes to its seat to work out {0}", tech);
		case ResearchSeats::Duty::State::EmptyQueue: return L.Text("nothing in the research queue");
		case ResearchSeats::Duty::State::Critical: return L.Text("a critical need first");
		case ResearchSeats::Duty::State::Waiting: return L.Text("between one try and the next at {0}", tech);
		case ResearchSeats::Duty::State::Lacks: return L.Text("lacks what {0} needs to be tried", tech);
		case ResearchSeats::Duty::State::Cannot: return L.Text("cannot work out {0} alone", tech);
		default: return {};
		}
	}

	// "Working here" of a research station of the player's clan: each seat with its person (a link, what it does, "Remove") or "free", and
	// "Assign..." with the clan's people (a click queues `colony seat <b> pick <person>`, which runs `game research seat <b> assign <person>`)
	void EditorApp::DrawResearchSeats(const std::string& name, float width)
	{
		const Tribe* own = ColonyTribe();
		if (!own) return;
		const Tribe& t = *own;
		const std::vector<std::string> seats = ResearchSeats::Assigned(t, name);
		if (seats.empty()) return;
		const Lang& L = m_Lang;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImGuiStyle& style = ImGui::GetStyle();
		const float lh = ImGui::GetTextLineHeight();
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		const std::string under = Under(name);
		const float left = ImGui::GetCursorScreenPos().x;
		width = std::max(60.0f, std::min(width, ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - left));
		const float right = left + width;
		int taken = 0;
		for (const std::string& w : seats) if (!w.empty()) ++taken;
		// the head: "Working here  1 of 2 seats"
		{
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(lh + 2.0f, lh));
			if (!IconAt(dl, "experiment", at.x, at.y - 1.0f, lh + 2.0f)) dl->AddRect(at, ImVec2(at.x + lh, at.y + lh), T::BoneDim, 2.0f);
			ImGui::SameLine(0.0f, 6.0f);
			ImGui::TextDisabled("%s", L.Text("Working here").c_str());
			ImGui::SameLine();
			ImGui::TextUnformatted(L.Text("{0} of {1} seats", taken, static_cast<int>(seats.size())).c_str());
		}
		const std::string removeText = L.Text("Remove");
		const float removeW = ImGui::CalcTextSize(removeText.c_str()).x + 2.0f * style.FramePadding.x;
		for (size_t i = 0; i < seats.size(); ++i)
		{
			ImGui::PushID(static_cast<int>(i));
			const ImVec2 at = ImGui::GetCursorScreenPos();
			const float x0 = at.x + lh + 8.0f;
			const std::string label = L.Text("Seat {0}", static_cast<int>(i) + 1) + ": ";
			dl->AddText(ImVec2(x0, at.y), T::BoneDim, label.c_str());
			const float nx = x0 + ImGui::CalcTextSize(label.c_str()).x;
			const TribeMember* m = seats[i].empty() ? nullptr : t.FindMember(seats[i]);
			if (!m)
			{
				dl->AddText(ImVec2(nx, at.y), T::BoneDim, L.Text("free").c_str());
				ImGui::Dummy(ImVec2(width, lh + 2.0f));
				ImGui::PopID();
				continue;
			}
			const float edge = right - removeW - 8.0f;
			const ImVec2 ns = ImGui::CalcTextSize(m->Name.c_str());
			ImGui::SetCursorScreenPos(ImVec2(nx, at.y));
			if (ImGui::InvisibleButton("who", ImVec2(std::max(1.0f, std::min(ns.x, edge - nx)), lh + 2.0f))) { run("colony select " + Under(m->Name)); run("colony focus " + Under(m->Name)); }
			const bool hovered = ImGui::IsItemHovered();
			const std::string duty = ResearchDutyText(t, *m);
			if (hovered) ImGui::SetTooltip("%s", (L.Text("Select {0}; the camera goes to {0}", m->Name) + "\n" + Lang::Cap(duty)).c_str());
			const ImVec4 clip(nx, at.y, edge, at.y + lh + 2.0f);
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(nx, at.y), hovered ? T::OchreHover : T::Good, m->Name.c_str(), nullptr, 0.0f, &clip);
			ImGui::SetCursorScreenPos(ImVec2(right - removeW, at.y - 1.0f));
			if (ImGui::SmallButton((removeText + "###rm").c_str())) run("game research seat " + under + " unassign " + Under(m->Name));
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("{0} leaves the seat: back to its table of work", m->Name).c_str());
			// the second line: what it does about the seat ("nothing in the research queue", "works out Basketry"...)
			ImGui::SetCursorScreenPos(ImVec2(nx, at.y + lh + 2.0f));
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(20.0f, right - nx));
			ImGui::TextDisabled("%s", Lang::Cap(duty).c_str());
			ImGui::PopTextWrapPos();
			ImGui::SetCursorScreenPos(ImVec2(at.x, ImGui::GetCursorScreenPos().y + 2.0f));
			ImGui::Dummy(ImVec2(0.0f, 0.0f));
			ImGui::PopID();
		}
		// [Assign...]: the clan's people; a click seats the one picked at the first free seat (it leaves its workshop or other seat)
		const bool open = s_SeatFor == name;
		ImGui::BeginDisabled(!open && taken >= static_cast<int>(seats.size()));
		if (IconLabelButton("seatassign", "experiment", open ? L.Text("Close the list") : L.Text("Assign..."), open)) run("colony seat " + under + (open ? " off" : " assign"));
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", (taken >= static_cast<int>(seats.size()) ? L.Text("Every seat is taken: remove someone first")
				: L.Text("Who researches here: what the clan's research queue holds, before its table of work")).c_str());
		if (!open) return;
		const ImVec2 top = ImGui::GetCursorScreenPos();
		ImDrawListSplitter split;
		split.Split(dl, 3);   // 0 the card, 1 the lit row, 2 the rows
		split.SetCurrentChannel(dl, 2);
		ImGui::Dummy(ImVec2(1.0f, 3.0f));
		std::vector<const TribeMember*> people;
		for (const TribeMember& m : t.Members()) if (!m.Dead && !m.Player) people.push_back(&m);
		// the readiest for ideas first (its intellect: what it can work out alone, ClanKnowledge::CanInvent)
		auto wits = [&](const TribeMember& m) { return static_cast<int>(std::lround(100.0f * t.Knowledge().Intellect(m.Name))); };
		std::stable_sort(people.begin(), people.end(), [&](const TribeMember* a, const TribeMember* b) { return wits(*a) > wits(*b); });
		const bool full = taken >= static_cast<int>(seats.size());
		const float x0 = top.x + 8.0f, x1 = right - 8.0f;
		for (const TribeMember* m : people)
		{
			ImGui::PushID(m->Name.c_str());
			const ImVec2 row = ImGui::GetCursorScreenPos();
			const bool here = std::find(seats.begin(), seats.end(), m->Name) != seats.end();
			std::string elsewhere = t.Shops().WorkplaceOf(t, m->Name);
			if (elsewhere.empty() && !here) elsewhere = ResearchSeats::PostOf(t, m->Name);
			const float rowH = lh + 6.0f;
			const bool pressed = ImGui::InvisibleButton("pick", ImVec2(std::max(1.0f, right - row.x), rowH));
			const bool hovered = ImGui::IsItemHovered();
			if (pressed && !here && !full) run("colony seat " + under + " pick " + Under(m->Name));
			if (hovered || here)
			{
				split.SetCurrentChannel(dl, 1);
				dl->AddRectFilled(ImVec2(top.x + 2.0f, row.y), ImVec2(right - 2.0f, row.y + rowH), here ? T::Faded(T::Ochre, 0.18f) : T::HideHover, 3.0f);
				split.SetCurrentChannel(dl, 2);
			}
			if (hovered)
			{
				std::string tip = here ? L.Text("{0} already has a seat here", m->Name) : full ? L.Text("Every seat is taken: remove someone first") : L.Text("{0} researches here", m->Name);
				if (!elsewhere.empty() && !here && !full) tip += "\n" + L.Text("It leaves {0}", Lang::Cap(L.Entity(elsewhere)));
				ImGui::SetTooltip("%s", tip.c_str());
			}
			const std::string note = elsewhere.empty() ? L.Text("wits {0}", wits(*m)) : L.Text("wits {0}", wits(*m)) + " \xC2\xB7 " + Lang::Cap(L.Entity(elsewhere));
			const float fw = ImGui::CalcTextSize(note.c_str()).x;
			dl->AddText(ImVec2(x1 - fw, row.y + 3.0f), T::BoneDim, note.c_str());
			const ImVec4 clip(x0, row.y, x1 - fw - 6.0f, row.y + rowH);
			const std::string who = m->Name + ", " + RoleName(t, *m);
			dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(x0, row.y + 3.0f), here ? T::Ochre : full ? T::BoneDim : hovered ? T::OchreHover : T::Bone, who.c_str(), nullptr, 0.0f, &clip);
			ImGui::PopID();
		}
		ImGui::Dummy(ImVec2(1.0f, 2.0f));
		const ImVec2 end(right, ImGui::GetCursorScreenPos().y);
		split.SetCurrentChannel(dl, 0);
		dl->AddRectFilled(top, end, T::HideRaised, T::Radius);
		dl->AddRect(top, end, T::Faded(T::Ochre, 0.5f), T::Radius);
		split.Merge(dl);
	}

	// `colony seat [<building> assign|off | <building> pick|drop <person>]`: the list of a research station's sheet as its click opens it (the
	// captures), and its clicks: `pick` and `drop` run `game research seat <b> assign|unassign <p>`
	CommandResult EditorApp::ResearchSeatUiCommand(const std::vector<std::string>& a)
	{
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		auto state = [&]() { return std::string("seats list ") + (s_SeatFor.empty() ? "closed" : "of " + s_SeatFor); };
		const char* usage = "usage: colony seat [<building> assign|off | <building> pick|drop <person>]";
		if (a.size() < 2) return { true, state() };
		size_t k = 1;
		while (k < a.size() && a[k] != "assign" && a[k] != "off" && a[k] != "pick" && a[k] != "drop") ++k;
		if (k == a.size()) return { false, usage };
		std::string building;
		for (size_t i = 1; i < k; ++i) building += (building.empty() ? "" : " ") + Spaced(a[i]);
		if (ResearchSeats::Places(t->Context(), building) == 0) return { false, building + " is not a standing research station of your clan" };
		const std::string& verb = a[k];
		const std::string under = Under(building);
		if (verb == "assign") { s_SeatFor = s_SeatFor == building ? std::string() : building; return { true, state() }; }
		if (verb == "off") { if (s_SeatFor == building) s_SeatFor.clear(); return { true, state() }; }
		if (k + 2 != a.size()) return { false, usage };
		const std::string person = Under(Spaced(a[k + 1]));
		const CommandResult r = Execute("game research seat " + under + (verb == "pick" ? " assign " : " unassign ") + person);
		if (r.Ok) { s_SeatFor.clear(); s_PostFor.clear(); }
		return r;
	}
}
