// T448 + T449 (playtest 2026-12-18, notes 4, 7 and 22): the clan's inventory on the colony's screen (ColonyInventory.h).
//   The data: ClanInventoryOf reads where the clan's things lie. Tribe::Store is the one total; ClanStores' ledger says how much of it lies in
//   each store building and workshop, the rest lies by the fire; the stockpiles of the fields hold their own; the bags of the living are apart.
//   The view: the Stock tab's second view ([What it has] | [Goals]). A head with how full the stores are, the filters (kind, search, order,
//   bags, the place picked), then a grid of big icons with the count on each: its tooltip says where it lies, its limit and its goal, and after a
//   moment the encyclopedia's summary; a click on the icon opens its entry, a click on its goal opens a popup that queues `game stock keep`.
//   The ground: a left click on the camp's pile or a stockpile (no entity: TribeVisuals draws them) runs `colony inventory place <it>`.
// The UI decides nothing: every button queues a `colony inventory ...` or `game stock ...` command, which the scripts use as well.
#include "EditorApp.h"
#include "ColonyInventory.h"
#include "GameTheme.h"
#include "SceneEditor.h"
#include "GB/Game/ClanStores.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/StoreLayout.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <imgui.h>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GB::Editor
{
	namespace T = GameTheme;

	// ------------------------------------------------------------------ the data
	const InventoryPlace* ClanInventory::Place(const std::string& key) const
	{
		for (const InventoryPlace& p : Places) if (p.Key == key) return &p;
		return nullptr;
	}

	const InventoryRow* ClanInventory::Row(const std::string& item) const
	{
		for (const InventoryRow& r : Rows) if (r.Item == item) return &r;
		return nullptr;
	}

	std::string InventoryKindOf(const ItemDef* def)
	{
		if (!def) return "other";
		auto has = [&](const char* prefix) { for (const std::string& tag : def->Tags) if (tag.rfind(prefix, 0) == 0) return true; return false; };
		if (has("Item.Food")) return "food";
		if (has("Item.Clothing") || has("Item.Gear")) return "clothing";
		if (has("Item.Tool") || has("Item.Weapon") || has("Item.Trap") || has("Item.Container") || has("Item.Transport") || has("Item.Ammo")) return "tools";
		if (has("Item.Resource")) return "materials";
		// (no tag of those: the data's category says it)
		if (def->Category == "food") return "food";
		if (def->Category == "tool" || def->Category == "weapon") return "tools";
		if (def->Category == "resource" || def->Category == "material") return "materials";
		return "other";
	}

	glm::vec2 CampPileAt(const Tribe& t)
	{
		// the heap of what lies by the fire: TribeVisuals.cpp draws it at the camp + kStore (0, -2.4); keep both the same
		return t.Config.Economy.Camp + glm::vec2(0.0f, -2.4f);
	}

	ClanInventory ClanInventoryOf(const Tribe& t)
	{
		ClanInventory out;
		const ItemLibrary* items = t.Items();
		std::map<std::string, InventoryRow> rows;
		auto row = [&](const std::string& id) -> InventoryRow&
		{
			InventoryRow& r = rows[id];
			if (r.Item.empty())
			{
				r.Item = id;
				r.Kind = InventoryKindOf(items ? items->Find(id) : nullptr);
				r.Cap = t.StoreCap(id);
			}
			return r;
		};
		// the store buildings (their room and where they stand) and the places of the ledger: a building, a workshop's input or output
		const std::vector<StoreLayout::Place> buildings = StoreLayout::Buildings(t);
		std::map<std::string, glm::vec2> sites;
		for (const Tribe::SettlementSite& s : t.SettlementSites()) sites[s.Name] = s.Pos;
		std::map<std::string, int> inLedger;   // item -> units the ledger places
		auto place = [&](const std::string& key) -> InventoryPlace&
		{
			for (InventoryPlace& p : out.Places) if (p.Key == key) return p;
			InventoryPlace p;
			p.Key = key;
			out.Places.push_back(p);
			return out.Places.back();
		};
		InventoryPlace& camp = place("camp");
		camp.Kind = "camp";
		camp.Pos = CampPileAt(t);
		for (const StoreLayout::Place& b : buildings)
		{
			InventoryPlace& p = place(b.Name);
			p.Kind = "store";
			p.Name = b.Name;
			p.Pos = b.Pos;
			p.Room = b.Room + b.FoodRoom;
			out.Room += p.Room;
		}
		for (const auto& [key, held] : t.Stores().Ledger())
		{
			const size_t hash = key.find('#');
			InventoryPlace& p = place(key);
			if (p.Kind.empty())
			{
				p.Name = key.substr(0, hash);
				p.Kind = hash == std::string::npos ? "store" : key.compare(hash, std::string::npos, "#in") == 0 ? "input" : "output";
				if (const auto s = sites.find(p.Name); s != sites.end()) p.Pos = s->second;
			}
			for (const auto& [id, n] : held)
			{
				if (n <= 0) continue;
				InventoryRow& r = row(id);
				r.At[key] += n;
				r.Stored += n;
				p.Units += n;
				inLedger[id] += n;
				if (p.Kind == "store") out.RoomUsed += n;
			}
		}
		// what the ledger does not place lies by the fire (the total less the ledger: never below 0, ClanStores' invariant)
		for (const ItemSlot& s : t.Store().Stacks())
		{
			if (s.Count <= 0) continue;
			row(s.Id);
		}
		for (auto& [id, r] : rows)
		{
			const int byFire = std::max(0, t.Store().Count(id) - inLedger[id]);
			if (byFire <= 0) continue;
			r.At["camp"] += byFire;
			r.Stored += byFire;
			camp.Units += byFire;
		}
		// the stockpiles of the fields
		for (const Stockpile& s : t.Economy().Stockpiles)
		{
			InventoryPlace& p = place("pile:" + s.Name);
			p.Kind = "pile";
			p.Name = s.Name;
			p.Pos = s.Pos;
			for (const ItemSlot& it : s.Store.Stacks())
			{
				if (it.Count <= 0) continue;
				InventoryRow& r = row(it.Id);
				r.At[p.Key] += it.Count;
				r.Stored += it.Count;
				p.Units += it.Count;
			}
		}
		// the bags of the living
		for (const TribeMember& m : t.Members())
		{
			if (m.Dead || !m.Body) continue;
			const Inventory& bag = m.Body->Bag();
			if (bag.Stacks().empty()) continue;
			InventoryPlace& p = place("bag:" + m.Name);
			p.Kind = "bag";
			p.Name = m.Name;
			for (const ItemSlot& it : bag.Stacks())
			{
				if (it.Count <= 0) continue;
				InventoryRow& r = row(it.Id);
				r.At[p.Key] += it.Count;
				r.Carried += it.Count;
				p.Units += it.Count;
			}
		}
		// the goals of single things (a goal of a kind, "Item.Food.Preserved", has no cell: the Goals view keeps it)
		for (const auto& [what, n] : t.Goals().All())
			if (what.rfind("Item.", 0) != 0 && items && items->Find(what)) row(what).Goal = n;
		for (auto& [id, r] : rows)
		{
			out.Stored += r.Stored;
			out.Carried += r.Carried;
			out.Rows.push_back(std::move(r));
		}
		out.Slots = t.Store().Slots();
		out.SlotsUsed = t.Store().UsedSlots();
		return out;
	}

	namespace
	{
		// lower case, the capitals of Latin-1 in UTF-8 too ("Ámbar" -> "ámbar"), for the search
		std::string Lower(std::string s)
		{
			for (size_t i = 0; i < s.size(); ++i)
			{
				const unsigned char c = static_cast<unsigned char>(s[i]);
				if (c >= 'A' && c <= 'Z') s[i] = static_cast<char>(c + 32);
				else if (c == 0xC3 && i + 1 < s.size())
				{
					const unsigned char d = static_cast<unsigned char>(s[i + 1]);
					if (d >= 0x80 && d <= 0x9E && d != 0x97) s[i + 1] = static_cast<char>(d + 0x20);
					++i;
				}
			}
			return s;
		}

		// a text cut to a width with "..." (the font has no ellipsis sign)
		std::string Fit(const std::string& s, float width)
		{
			if (ImGui::CalcTextSize(s.c_str()).x <= width) return s;
			std::string cut = s;
			while (!cut.empty() && ImGui::CalcTextSize((cut + "...").c_str()).x > width)
			{
				cut.pop_back();
				while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) cut.pop_back();   // (a whole UTF-8 character)
				if (!cut.empty() && static_cast<unsigned char>(cut.back()) >= 0xC0) cut.pop_back();
			}
			return cut + "...";
		}

		const char* KindIcon(const std::string& kind)
		{
			if (kind == "food") return "berry";
			if (kind == "materials") return "log";
			if (kind == "tools") return "stone_axe";
			if (kind == "clothing") return "clothing";
			if (kind == "other") return "collect";
			return "deposit";
		}

		const char* KindLabel(const std::string& kind)
		{
			if (kind == "food") return "Food";
			if (kind == "materials") return "Materials";
			if (kind == "tools") return "Tools";
			if (kind == "clothing") return "Clothing";
			if (kind == "other") return "Others";
			return "All";
		}

		// the units of a row the view counts: at a place, or in the stores (and the bags when asked)
		int Shown(const InventoryRow& r, const std::string& place, bool bags)
		{
			if (!place.empty()) { const auto it = r.At.find(place); return it != r.At.end() ? it->second : 0; }
			return r.Stored + (bags ? r.Carried : 0);
		}
	}

	// ------------------------------------------------------------------ the toggle in the Stock tab's title
	float EditorApp::InventoryToggleWidth() const
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		return ImGui::CalcTextSize(m_Lang.Text("Inventory").c_str()).x + ImGui::CalcTextSize(m_Lang.Text("Goals").c_str()).x + 4.0f * style.FramePadding.x + style.ItemSpacing.x;
	}

	void EditorApp::DrawInventoryToggle()
	{
		const Lang& L = m_Lang;
		auto button = [&](const char* id, const std::string& label, bool on, const std::string& command, const std::string& tip)
		{
			{
				std::optional<GameTheme::PrimaryScope> lit;
				if (on) lit.emplace();
				if (ImGui::Button((label + "###" + id).c_str()) && !on) m_UiCommands.push_back(command);
			}
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip.c_str());
		};
		button("invhas", L.Text("Inventory"), m_Inventory.On, "colony inventory on", L.Text("Everything the clan has: in its stores, its piles and, if you want, its bags"));
		ImGui::SameLine();
		button("invgoals", L.Text("Goals"), !m_Inventory.On, "colony inventory goals", L.Text("How many of each thing the clan keeps: when it has fewer, it gets the rest"));
	}

	// ------------------------------------------------------------------ the view
	void EditorApp::DrawColonyInventory(const Tribe& t, float width, float maxH)
	{
		const Lang& L = m_Lang;
		ColonyInventoryState& v = m_Inventory;
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		const ImGuiStyle& style = ImGui::GetStyle();
		const float panelW = std::min(width, 900.0f), lh = ImGui::GetTextLineHeight();
		const float top = ImGui::GetCursorPosY();
		ColonyTabTitle(L.Text("Stock"), L.Text("Everything the clan has and where it lies. A click on a picture opens it in the encyclopedia; a click on its goal says how many the clan keeps.") + "\n"
			+ L.Text("A click on the pile by the fire or on a store shows only what lies there."), panelW, [this]() { DrawInventoryToggle(); }, InventoryToggleWidth());
		const ClanInventory inv = ClanInventoryOf(t);
		if (!v.Place.empty() && !inv.Place(v.Place)) v.Place.clear();   // (the store is gone)
		ImDrawList* dl = ImGui::GetWindowDrawList();

		// ---- the head: how full the stores are
		auto meter = [&](const char* icon, const std::string& label, int used, int total, const std::string& tip)
		{
			const ImVec2 at = ImGui::GetCursorScreenPos();
			const std::string value = total > 0 ? L.Text("{0} of {1}", used, total) : std::to_string(used);
			const float labelW = ImGui::CalcTextSize(label.c_str()).x, valueW = ImGui::CalcTextSize(value.c_str()).x, barW = total > 0 ? 90.0f : 0.0f;
			const float wAll = lh + 4.0f + labelW + 8.0f + barW + (barW > 0.0f ? 6.0f : 0.0f) + valueW;
			ImGui::Dummy(ImVec2(wAll, lh + 4.0f));
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip.c_str());
			IconAt(dl, icon, at.x, at.y + 2.0f, lh);
			float x = at.x + lh + 4.0f;
			dl->AddText(ImVec2(x, at.y + 2.0f), T::BoneDim, label.c_str());
			x += labelW + 8.0f;
			if (barW > 0.0f)
			{
				const float f = std::clamp(static_cast<float>(used) / static_cast<float>(total), 0.0f, 1.0f);
				const float by = at.y + 2.0f + (lh - 8.0f) * 0.5f;
				dl->AddRectFilled(ImVec2(x, by), ImVec2(x + barW, by + 8.0f), T::Hide, 2.0f);
				if (f > 0.0f) dl->AddRectFilled(ImVec2(x, by), ImVec2(x + barW * f, by + 8.0f), f >= 0.9f ? T::Warn : T::Ochre, 2.0f);
				dl->AddRect(ImVec2(x, by), ImVec2(x + barW, by + 8.0f), T::HideLine, 2.0f);
				x += barW + 6.0f;
			}
			dl->AddText(ImVec2(x, at.y + 2.0f), T::Bone, value.c_str());
		};
		int atLimit = 0;
		for (const InventoryRow& r : inv.Rows) atLimit += r.Cap > 0 && r.Stored >= r.Cap ? 1 : 0;
		meter("deposit", L.Text("In the stores"), inv.Stored, 0,
			L.Text("Things the clan keeps in its stores: {0}, of {1} kinds. Each kind keeps up to its limit; past it nobody gathers more of it.", inv.Stored, inv.SlotsUsed));
		if (atLimit > 0)
		{
			ImGui::SameLine(0.0f, 8.0f);
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Warn), "%s", L.Text(atLimit == 1 ? "1 at its limit" : "{0} at their limit", atLimit).c_str());
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Nobody gathers more of what is at its limit: a store building gives it more room").c_str());
		}
		if (inv.Room > 0)
		{
			ImGui::SameLine(0.0f, 18.0f);
			meter("haul", L.Text("Store buildings"), inv.RoomUsed, inv.Room, L.Text("Things in the store buildings: {0} of the {1} they take. The rest lies by the fire.", inv.RoomUsed, inv.Room));
		}
		ImGui::SameLine(0.0f, 18.0f);
		meter("gather", L.Text("In the bags"), inv.Carried, 0, L.Text("What the people carry now: {0} things. They leave it in the store when they come back.", inv.Carried));

		// ---- the filters: the kind (with how many of each), the search, the order, the bags, the place picked
		std::map<std::string, int> perKind;
		for (const InventoryRow& r : inv.Rows)
			if (Shown(r, v.Place, v.Bags) > 0 || r.Goal > 0) { ++perKind[r.Kind]; ++perKind["all"]; }
		for (const char* kind : kInventoryKinds)
		{
			if (std::string(kind) != "all") ImGui::SameLine(0.0f, 4.0f);
			const bool on = v.Filter == kind;
			const std::string label = L.Text(KindLabel(kind)) + " " + std::to_string(perKind[kind]);
			if (IconLabelButton(std::string("invk") + kind, KindIcon(kind), label, on, perKind[kind] == 0 && !on) && !on) run(std::string("colony inventory filter ") + kind);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", std::string(kind) == "all" ? L.Text("Every kind of thing").c_str() : L.Text("Only: {0}", L.Text(KindLabel(kind))).c_str());
		}
		{
			ImGui::SetNextItemWidth(150.0f);
			if (ImGui::InputTextWithHint("###invsearch", L.Text("Search...").c_str(), v.SearchBuf, sizeof v.SearchBuf)) v.Search = v.SearchBuf;
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Only the things whose name holds these letters").c_str());
			ImGui::SameLine();
			if (ImGui::Button(((v.ByName ? L.Text("By name") : L.Text("Most first")) + "###invsort").c_str())) run(v.ByName ? "colony inventory sort count" : "colony inventory sort name");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Order: the most first, or by name").c_str());
			ImGui::SameLine();
			bool bags = v.Bags;
			if (ImGui::Checkbox((L.Text("Count the bags") + "###invbags").c_str(), &bags)) run(bags ? "colony inventory bags on" : "colony inventory bags off");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Add what the people carry now to what lies in the stores").c_str());
			if (const InventoryPlace* p = v.Place.empty() ? nullptr : inv.Place(v.Place))
			{
				ImGui::SameLine(0.0f, 14.0f);
				const std::string where = p->Kind == "camp" ? L.Text("by the fire") : Lang::Cap(L.Entity(p->Name));
				if (IconLabelButton("invplace", "state.cannot", L.Text("Only at: {0}", where), true)) run("colony inventory place off");
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", L.Text("Show the whole clan again").c_str());
			}
		}

		// ---- the rows shown, in their order
		const std::string search = Lower(v.Search);
		auto label = [&](const std::string& id) { return GoalLabel(t, id); };
		std::vector<const InventoryRow*> shown;
		for (const InventoryRow& r : inv.Rows)
		{
			const int n = Shown(r, v.Place, v.Bags);
			if (n <= 0 && (r.Goal <= 0 || !v.Place.empty())) continue;
			if (v.Filter != "all" && r.Kind != v.Filter) continue;
			if (!search.empty() && Lower(label(r.Item)).find(search) == std::string::npos && Lower(r.Item).find(search) == std::string::npos) continue;
			shown.push_back(&r);
		}
		std::sort(shown.begin(), shown.end(), [&](const InventoryRow* a, const InventoryRow* b)
		{
			const int na = Shown(*a, v.Place, v.Bags), nb = Shown(*b, v.Place, v.Bags);
			if (!v.ByName && na != nb) return na > nb;
			return label(a->Item) < label(b->Item);
		});

		// ---- the grid
		const float cellW = 88.0f, cellH = 112.0f, iconS = 48.0f, gap = 6.0f;
		const int perRow = std::max(1, static_cast<int>((panelW - style.ScrollbarSize + gap) / (cellW + gap)));
		const int rowsN = (static_cast<int>(shown.size()) + perRow - 1) / perRow;
		const float used = ImGui::GetCursorPosY() - top;
		const float gridH = std::clamp(static_cast<float>(std::max(rowsN, 1)) * (cellH + gap) + 4.0f, cellH + 10.0f, std::max(maxH - used - 2.0f * style.WindowPadding.y, cellH + 10.0f));
		if (shown.empty())
		{
			ImGui::Spacing();
			ImGui::TextDisabled("%s", inv.Rows.empty() ? L.Text("The clan has nothing yet: what its people gather goes to the pile by the fire").c_str()
				: !v.Place.empty() ? L.Text("Nothing lies there").c_str() : L.Text("Nothing matches the filter").c_str());
			return;
		}
		ImGui::BeginChild("invgrid", ImVec2(panelW, gridH), ImGuiChildFlags_None);
		dl = ImGui::GetWindowDrawList();
		const std::set<std::string>& known = CodexKnown(t);
		if (!m_Codex.Index.Built) CodexBuild();
		const WorkKeepDefaults& keep = t.Config.Work.Categories.Keep;
		ImFont* font = ImGui::GetFont();
		const float bigSize = ImGui::GetFontSize() * 1.35f;
		auto placeName = [&](const std::string& key)
		{
			const InventoryPlace* p = inv.Place(key);
			if (!p || p->Kind == "camp") return L.Text("By the fire");
			if (p->Kind == "bag") return L.Text("{0}'s bag", p->Name);
			const std::string name = Lang::Cap(L.Entity(p->Name));
			if (p->Kind == "input") return L.Text("{0}: what it will work", name);
			if (p->Kind == "output") return L.Text("{0}: what it made", name);
			return name;
		};
		for (size_t i = 0; i < shown.size(); ++i)
		{
			const InventoryRow& r = *shown[i];
			if (i % static_cast<size_t>(perRow) != 0) ImGui::SameLine(0.0f, gap);
			ImGui::PushID(r.Item.c_str());
			const ImVec2 at = ImGui::GetCursorScreenPos();
			const int n = Shown(r, v.Place, v.Bags);
			const std::string name = label(r.Item);
			const std::string key = "item:" + r.Item;
			const bool knownEntry = known.count(key) && m_Codex.Index.Find(key);
			const bool held = v.Hover == r.Item;
			const bool cellHover = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(at, ImVec2(at.x + cellW, at.y + cellH));
			const bool short_ = r.Goal > 0 && r.Stored + r.Carried < r.Goal;
			// the cell
			dl->AddRectFilled(at, ImVec2(at.x + cellW, at.y + cellH), cellHover || held ? T::HideHover : T::HideRaised, T::Radius);
			dl->AddRect(at, ImVec2(at.x + cellW, at.y + cellH), short_ ? T::Warn : T::HideLine, T::Radius, 0, short_ ? 1.5f : 1.0f);
			// its picture (a click opens its entry) and the count on it
			const float ix = at.x + (cellW - iconS) * 0.5f, iy = at.y + 6.0f;
			ImGui::SetCursorScreenPos(ImVec2(ix, iy));
			ImGui::InvisibleButton("icon", ImVec2(iconS, iconS));
			if (knownEntry) CodexLinkItem(key, "inventory", false);
			if (!IconAt(dl, r.Item, ix, iy, iconS, n > 0 ? 0xFFFFFFFF : IM_COL32(255, 255, 255, 110)))
			{
				dl->AddRect(ImVec2(ix + 4.0f, iy + 4.0f), ImVec2(ix + iconS - 4.0f, iy + iconS - 4.0f), T::BoneDim, 4.0f);
				const std::string first = name.substr(0, std::min<size_t>(name.size(), static_cast<unsigned char>(name[0]) >= 0xC0 ? 2 : 1));
				const ImVec2 fs = font->CalcTextSizeA(bigSize, FLT_MAX, 0.0f, first.c_str());
				dl->AddText(font, bigSize, ImVec2(ix + (iconS - fs.x) * 0.5f, iy + (iconS - fs.y) * 0.5f), T::BoneDim, first.c_str());
			}
			{
				const std::string count = std::to_string(n);
				const ImVec2 cs = font->CalcTextSizeA(bigSize, FLT_MAX, 0.0f, count.c_str());
				const ImVec2 cp(at.x + cellW - cs.x - 6.0f, iy + iconS - cs.y + 4.0f);
				for (int dx = -1; dx <= 1; ++dx)
					for (int dy = -1; dy <= 1; ++dy)
						if (dx || dy) dl->AddText(font, bigSize, ImVec2(cp.x + static_cast<float>(dx), cp.y + static_cast<float>(dy)), T::Outline, count.c_str());
				dl->AddText(font, bigSize, cp, n > 0 ? T::Bone : T::BoneDim, count.c_str());
			}
			// its name
			const std::string shortName = Fit(name, cellW - 8.0f);
			const float ny = iy + iconS + 4.0f;
			dl->AddText(ImVec2(at.x + (cellW - ImGui::CalcTextSize(shortName.c_str()).x) * 0.5f, ny), T::Bone, shortName.c_str());
			// how near the store is to its limit (past it nobody gathers more): the fill is what the stores hold of it
			const float barY = ny + lh + 4.0f, bx0 = at.x + 8.0f, bx1 = at.x + cellW - 8.0f;
			const float fill = r.Cap > 0 ? std::clamp(static_cast<float>(r.Stored) / static_cast<float>(r.Cap), 0.0f, 1.0f) : 0.0f;
			dl->AddRectFilled(ImVec2(bx0, barY), ImVec2(bx1, barY + 5.0f), T::Hide, 2.0f);
			if (fill > 0.0f) dl->AddRectFilled(ImVec2(bx0, barY), ImVec2(bx0 + (bx1 - bx0) * fill, barY + 5.0f), fill >= 1.0f ? T::Warn : T::Ochre, 2.0f);
			dl->AddRect(ImVec2(bx0, barY), ImVec2(bx1, barY + 5.0f), T::HideLine, 2.0f);
			// its goal: a chip that opens the popup ("+ goal" without one)
			const float chipH = lh + 6.0f, chipY = at.y + cellH - chipH - 5.0f;
			ImGui::SetCursorScreenPos(ImVec2(at.x + 6.0f, chipY));
			const bool openGoal = ImGui::InvisibleButton("goal", ImVec2(cellW - 12.0f, chipH)) || (v.OpenGoal && v.GoalOf == r.Item);
			const bool goalHover = ImGui::IsItemHovered();
			if (openGoal)
			{
				v.OpenGoal = false;
				v.GoalOf = r.Item;
				v.GoalEdit = r.Goal > 0 ? r.Goal : std::max(keep.Default, 1);
				ImGui::OpenPopup("goalpop");
			}
			{
				const std::string chip = r.Goal > 0 ? L.Text("goal {0}", r.Goal) : "+ " + L.Text("goal");
				const ImU32 ink = r.Goal > 0 ? (short_ ? T::Warn : T::Ochre) : T::BoneDim;
				dl->AddRectFilled(ImVec2(at.x + 6.0f, chipY), ImVec2(at.x + cellW - 6.0f, chipY + chipH), goalHover ? T::HideActive : T::Hide, 3.0f);
				dl->AddRect(ImVec2(at.x + 6.0f, chipY), ImVec2(at.x + cellW - 6.0f, chipY + chipH), r.Goal > 0 ? ink : T::HideLine, 3.0f);
				const std::string fitted = Fit(chip, cellW - 16.0f);
				dl->AddText(ImVec2(at.x + (cellW - ImGui::CalcTextSize(fitted.c_str()).x) * 0.5f, chipY + 3.0f), ink, fitted.c_str());
			}
			if (goalHover)
				ImGui::SetTooltip("%s", (r.Goal > 0 ? L.Text("The clan keeps {0} {1}: when it has fewer, it gets the rest. A click changes it.", r.Goal, name)
					: L.Text("No goal: a click says how many {0} the clan keeps", name)).c_str());
			ImGui::SetNextWindowPos(ImVec2(at.x, at.y + cellH + 2.0f), ImGuiCond_Appearing);   // (under its cell, not where the mouse was)
			if (ImGui::BeginPopup("goalpop"))
			{
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", name.c_str());
				ImGui::TextDisabled("%s", L.Text("It has {0}; how many does the clan keep?", r.Stored + r.Carried).c_str());
				ImGui::SetNextItemWidth(120.0f);
				ImGui::InputInt("###goaln", &v.GoalEdit, keep.Step, keep.Step * 10);
				v.GoalEdit = std::clamp(v.GoalEdit, 1, std::min(keep.Most, StockGoals::kMost));
				if (IconLabelButton("goalset", "deposit", L.Text("Keep {0}", v.GoalEdit), true)) { run("colony inventory goal " + r.Item + " " + std::to_string(v.GoalEdit)); ImGui::CloseCurrentPopup(); }
				if (r.Goal > 0)
				{
					ImGui::SameLine();
					if (IconLabelButton("goaloff", "state.cannot", L.Text("Stop keeping it"), false)) { run("colony inventory goal " + r.Item + " off"); ImGui::CloseCurrentPopup(); }
				}
				ImGui::EndPopup();
			}
			// the whole cell, for the layout; its tooltip: where it lies, its limit, its goal and, after a moment, its entry
			ImGui::SetCursorScreenPos(at);
			ImGui::Dummy(ImVec2(cellW, cellH));
			if (cellHover && v.Resting != r.Item) { v.Resting = r.Item; v.RestSince = ImGui::GetTime(); }
			const bool rested = cellHover && ImGui::GetTime() - v.RestSince >= static_cast<double>(style.HoverDelayNormal) + 0.3;
			if ((cellHover && !goalHover) || held)
			{
				if (held) ImGui::SetNextWindowPos(ImVec2(at.x + cellW + 4.0f, at.y), ImGuiCond_Always);
				ImGui::SetNextWindowBgAlpha(1.0f);   // (over the grid: the cells must not show through its words)
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", name.c_str());
				ImGui::SameLine();
				ImGui::TextDisabled("%s", L.Text(KindLabel(r.Kind)).c_str());
				ImGui::TextUnformatted((r.Carried > 0 ? L.Text("{0} in the stores, {1} in the bags", r.Stored, r.Carried) : L.Text("{0} in the stores", r.Stored)).c_str());
				std::vector<std::pair<int, std::string>> where;
				for (const auto& [placeKey, units] : r.At) where.push_back({ units, placeKey });
				std::sort(where.begin(), where.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
				for (const auto& [units, placeKey] : where)
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(placeKey == v.Place ? T::Ochre : T::BoneDim), "  %s: %d", placeName(placeKey).c_str(), units);
				if (r.Cap > 0)
					ImGui::TextUnformatted((r.Stored >= r.Cap ? L.Text("Limit {0}: reached, nobody gathers more of it", r.Cap)
						: L.Text("Limit {0}: the clan gathers {1} more before it stops", r.Cap, r.Cap - r.Stored)).c_str());
				if (r.Goal > 0) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(short_ ? T::Warn : T::Good), "%s", L.Text("Goal: keep {0} (it has {1})", r.Goal, r.Stored + r.Carried).c_str());
				else ImGui::TextDisabled("%s", L.Text("No goal for it").c_str());
				// the encyclopedia's summary once the mouse rests on it (at once when a script holds it)
				if (knownEntry && (held || rested))
				{
					const CodexPage page = CodexPageOf(key, L, &known, &t);
					if (!page.Desc.empty())
					{
						ImGui::Separator();
						ImGui::TextUnformatted(page.Desc.c_str());
					}
					ImGui::TextDisabled("%s", L.Text("A click on the picture opens it in the encyclopedia").c_str());
				}
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
			ImGui::PopID();
		}
		v.OpenGoal = false;   // (`colony inventory popup` of a thing not in the grid opens nothing later)
		ImGui::EndChild();
	}

	// ------------------------------------------------------------------ the ground
	bool EditorApp::PickColonyStore(const Ray& ray, std::string& place, float* hitAt)
	{
		const Tribe* t = ColonyTribe();
		if (!t || !m_World.IsBuilt()) return false;
		const Terrain& ground = m_World.GetTerrain();
		const glm::vec3 d = glm::normalize(ray.Dir);
		float best = 1e30f;
		// a heap: rows of three kinds round its centre (TribeVisuals' heap), a box a little wider than it and a man's knee high
		auto test = [&](const glm::vec2& c, int kinds, const std::string& key)
		{
			const int rows = std::max(1, (kinds + 2) / 3);
			const float y = ground.GetHeight(c.x, c.y);
			const glm::vec3 lo(c.x - 1.7f, y - 0.3f, c.y - 0.6f - 0.5f * static_cast<float>(rows)), hi(c.x + 1.7f, y + 1.2f, c.y + 0.6f + 0.5f * static_cast<float>(rows));
			float t0 = 0.0f, t1 = 1e30f;
			for (int i = 0; i < 3; ++i)
			{
				if (std::abs(d[i]) < 1e-7f) { if (ray.Origin[i] < lo[i] || ray.Origin[i] > hi[i]) return; continue; }
				float a = (lo[i] - ray.Origin[i]) / d[i], b = (hi[i] - ray.Origin[i]) / d[i];
				if (a > b) std::swap(a, b);
				t0 = std::max(t0, a);
				t1 = std::min(t1, b);
				if (t0 > t1) return;
			}
			if (t0 < best) { best = t0; place = key; }
		};
		const StoreLayout layout = StoreLayout::Of(*t);
		if (layout.AtCampUnits() > 0) test(CampPileAt(*t), static_cast<int>(layout.AtCamp().size()), "camp");
		for (const Stockpile& s : t->Economy().Stockpiles)
			if (!s.Store.Stacks().empty()) test(s.Pos, static_cast<int>(s.Store.Stacks().size()), "pile:" + s.Name);
		if (best >= 1e29f) return false;
		if (hitAt) *hitAt = best;
		return true;
	}

	void EditorApp::DrawInventoryWorld(float ox, float oy, float w, float h)
	{
		if (!m_Inventory.On || m_Inventory.Place.empty()) return;
		const Tribe* t = ColonyTribe();
		if (!t) return;
		const ClanInventory inv = ClanInventoryOf(*t);
		const InventoryPlace* p = inv.Place(m_Inventory.Place);
		if (!p || p->Kind == "bag") return;
		const std::string where = p->Kind == "camp" ? m_Lang.Text("By the fire") : Lang::Cap(m_Lang.Entity(p->Name));
		DrawReachRing(ImGui::GetWindowDrawList(), ox, oy, w, h, p->Pos, p->Kind == "camp" || p->Kind == "pile" ? 2.2f : 4.0f, T::Ochre, where, false, true);
	}

	// ------------------------------------------------------------------ `colony inventory ...`
	CommandResult EditorApp::InventoryCommand(const std::vector<std::string>& a)
	{
		const char* usage = "colony inventory [on|off|goals|status] | filter all|food|materials|tools|clothing|other | search [<text>] | sort count|name | bags on|off "
			"| place camp|<building>|pile:<name>|off | click camp|<place> | look <place> | hover <item>|off | goal <item> <n>|off | popup <item>";
		ColonyInventoryState& v = m_Inventory;
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		auto rest = [&](size_t from)
		{
			std::string s;
			for (size_t i = from; i < a.size(); ++i) s += (s.empty() ? "" : " ") + a[i];
			return s;
		};
		auto open = [&]() -> bool
		{
			if (m_Colony.Tab != "stock" && !Execute("colony tab stock").Ok) return false;
			v.On = true;
			return true;
		};
		const std::string sub = a.size() > 1 ? a[1] : "status";
		if (sub == "on") { if (!open()) return { false, "the Stock tab cannot open now" }; return { true, "inventory on" }; }
		if (sub == "off")
		{
			v.On = false;
			v.Place.clear();
			if (m_Colony.Tab == "stock") m_Colony.Tab.clear();
			return { true, "inventory off" };
		}
		if (sub == "goals") { v.On = false; v.Place.clear(); return { true, "the Stock tab shows its goals" }; }
		if (sub == "filter" && a.size() == 3)
		{
			if (std::find_if(std::begin(kInventoryKinds), std::end(kInventoryKinds), [&](const char* k) { return a[2] == k; }) == std::end(kInventoryKinds)) return { false, usage };
			v.Filter = a[2];
			return { true, "inventory filter " + v.Filter };
		}
		if (sub == "search")
		{
			v.Search = rest(2);
			const size_t n = std::min(v.Search.size(), sizeof v.SearchBuf - 1);
			v.Search.copy(v.SearchBuf, n);
			v.SearchBuf[n] = '\0';
			v.Search = v.SearchBuf;
			return { true, v.Search.empty() ? std::string("inventory search cleared") : "inventory search '" + v.Search + "'" };
		}
		if (sub == "sort" && a.size() == 3 && (a[2] == "count" || a[2] == "name")) { v.ByName = a[2] == "name"; return { true, "inventory sorted by " + a[2] }; }
		if (sub == "bags" && a.size() == 3 && (a[2] == "on" || a[2] == "off")) { v.Bags = a[2] == "on"; return { true, std::string("inventory bags ") + (v.Bags ? "counted" : "apart") }; }
		const ClanInventory inv = ClanInventoryOf(*t);
		// a place: "camp", a building's name ("_" for its spaces), "pile:<name>" or "off"
		auto placeKey = [&](std::string name) -> std::string
		{
			for (char& c : name) if (c == '_') c = ' ';
			if (inv.Place(name)) return name;
			if (inv.Place("pile:" + name)) return "pile:" + name;
			return {};
		};
		if (sub == "place" && a.size() >= 3)
		{
			if (a[2] == "off" || a[2] == "all") { v.Place.clear(); return { true, "inventory of the whole clan" }; }
			const std::string key = placeKey(rest(2));
			if (key.empty()) return { false, "no store called " + rest(2) + " in the clan" };
			if (!open()) return { false, "the Stock tab cannot open now" };
			v.Place = key;
			return { true, "inventory at " + key + ": " + std::to_string(inv.Place(key)->Units) + " things" };
		}
		if (sub == "click" && a.size() >= 3)   // a left click on the place, as the mouse makes it (the same pick: the pixel of its centre)
		{
			const std::string key = placeKey(rest(2));
			const InventoryPlace* p = key.empty() ? nullptr : inv.Place(key);
			if (!p || !m_World.IsBuilt()) return { false, "no store called " + rest(2) + " in the clan" };
			const glm::vec2 size(static_cast<float>(std::max(m_ViewportW, 1u)), static_cast<float>(std::max(m_ViewportH, 1u)));
			const glm::mat4 viewProj = m_Camera.GetProjection(size.x / size.y) * m_Camera.GetView();
			glm::vec2 px;
			if (!ProjectToScreen(viewProj, glm::vec3(p->Pos.x, m_World.GetTerrain().GetHeight(p->Pos.x, p->Pos.y) + 0.4f, p->Pos.y), size, px)) return { false, key + " is not on the screen" };
			ClickSelect(ScreenRay(m_Camera, px / size, size.x / size.y));
			return { true, "clicked " + key + " at " + std::to_string(static_cast<int>(px.x)) + " " + std::to_string(static_cast<int>(px.y)) + (m_FreeSelected.empty() ? std::string() : "; picked " + m_FreeSelected) };
		}
		if (sub == "look" && a.size() >= 3)   // the camera over a place (the captures)
		{
			const std::string key = placeKey(rest(2));
			const InventoryPlace* p = key.empty() ? nullptr : inv.Place(key);
			if (!p) return { false, "no store called " + rest(2) + " in the clan" };
			OrbitTakeFromGameView();   // (as `colony focus`: the colony's one orbit glides there, near enough to see the heap)
			if (m_CamMode != CamMode::Free) SetCamMode(CamMode::Free);
			OrbitGlideTo(p->Pos, 16.0f);
			return { true, "camera over " + key };
		}
		if (sub == "hover" && a.size() == 3) { v.Hover = a[2] == "off" ? std::string() : a[2]; return { true, v.Hover.empty() ? std::string("no thing held") : "thing " + v.Hover + " held under the mouse" }; }
		if (sub == "popup" && a.size() == 3) { v.GoalOf = a[2]; v.OpenGoal = true; return { true, "the goal of " + a[2] + " opens" }; }
		if (sub == "goal" && a.size() == 4)   // what the popup queues: the Stock goals' own commands
		{
			const CommandResult r = Execute(a[3] == "off" ? "game stock " + a[2] + " off" : "game stock keep " + a[2] + " " + a[3]);
			return { r.Ok, r.Message };
		}
		if (sub != "status") return { false, usage };
		// status: the view's settings, the stores, and each thing shown with where it lies (and a check of the sums against the tribe's)
		std::string s = std::string("inventory ") + (v.On && m_Colony.Tab == "stock" ? "on" : "off") + ", filter " + v.Filter + ", search '" + v.Search + "', sort " + (v.ByName ? "name" : "count")
			+ ", bags " + (v.Bags ? "on" : "off") + ", place " + (v.Place.empty() ? std::string("all") : v.Place);
		s += "; store " + std::to_string(inv.SlotsUsed) + "/" + std::to_string(inv.Slots) + " kinds";
		if (const InventoryPlace* camp = inv.Place("camp"))
		{
			char at[64];
			std::snprintf(at, sizeof at, ", camp pile at %.1f %.1f", static_cast<double>(camp->Pos.x), static_cast<double>(camp->Pos.y));
			s += at;
		}
		if (inv.Room > 0) s += ", buildings " + std::to_string(inv.RoomUsed) + "/" + std::to_string(inv.Room);
		s += ", stored " + std::to_string(inv.Stored) + ", carried " + std::to_string(inv.Carried);
		const std::string search = Lower(v.Search);
		int listed = 0;
		std::string lines;
		bool mismatch = false;
		for (const InventoryRow& r : inv.Rows)
		{
			if (r.Stored != t->Stored(r.Item)) mismatch = true;
			const int n = Shown(r, v.Place, v.Bags);
			if (n <= 0 && (r.Goal <= 0 || !v.Place.empty())) continue;
			if (v.Filter != "all" && r.Kind != v.Filter) continue;
			if (!search.empty() && Lower(GoalLabel(*t, r.Item)).find(search) == std::string::npos && Lower(r.Item).find(search) == std::string::npos) continue;
			++listed;
			std::string at;
			for (const auto& [key, units] : r.At) at += (at.empty() ? "" : ", ") + key + " " + std::to_string(units);
			lines += "\n  " + r.Item + " " + std::to_string(n) + " (" + r.Kind + "; " + at + ") cap " + std::to_string(r.Cap) + (r.Goal > 0 ? " goal " + std::to_string(r.Goal) : std::string());
		}
		s += "; " + std::to_string(listed) + (listed == 1 ? " thing shown" : " things shown") + (mismatch ? "; MISMATCH with Tribe::Stored" : "") + lines;
		return { true, s };
	}
}
