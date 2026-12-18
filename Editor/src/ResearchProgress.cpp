// T382 (documentation/01_diseno/HOGARES_Y_SABER.md B8, the director 2026-11-20: "I do not understand what moves it on"): the block "What moves it
// on" of a technology being learnt, in the Knowledge tab (under the queue's current one) and in the tree's card. Who is on it now and at which
// seat ("Ana at lore stone 1"), or nobody and why; the share of the bar by origin (tries with their number, using its material, watching, lessons,
// other clans, and what came before the record) as a stacked bar whose parts add up to its percentage; with no research seat standing, "it goes
// at half pace" and the way to raise one (`director hand place <building>`, the order of the build menu); and one line with the ways.
// The data is GB/Game/ResearchSeats.h's Explain (read only); ResearchProgressOf puts it in the player's words and `colony research why <tech>`
// prints the same lines (the scripts check them). The button only queues commands.
#include "EditorApp.h"
#include "GameTheme.h"
#include "GB/Game/ResearchPace.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/TechStatus.h"
#include "GB/Game/ResearchQueue.h"
#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <string>
#include <vector>

namespace GB::Editor
{
	namespace
	{
		namespace T = GameTheme;

		// the ink of each origin in the bar (each one also has its icon and its word: the colour is never the only sign)
		ImU32 PartInk(int kind)
		{
			switch (kind)
			{
			case 0: return T::Ochre;                    // tries
			case 1: return T::Good;                     // use
			case 2: return T::News;                     // watching
			case 3: return T::Bone;                     // lessons
			case 4: return T::Faded(T::News, 0.6f);     // other clans and talk
			default: return T::BoneDim;                 // before the record
			}
		}
	}

	EditorApp::ResearchProgressView EditorApp::ResearchProgressOf(const Tribe& t, const TechStatus& status, const std::string& tech) const
	{
		const Lang& L = m_Lang;
		ResearchProgressView v;
		const ResearchSeats::Explanation x = ResearchSeats::Explain(t, tech);
		if (x.What != ResearchSeats::Explanation::State::Learning) return v;
		v.Shown = true;
		auto seatName = [&](const std::string& seat) { return seat.empty() ? L.Text("the camp") : L.Entity(seat); };
		auto pace = [&]() { return std::fabs(x.Without - 0.5f) < 0.01f ? L.Text("it goes at half pace") : L.Text("it goes at {0} %", L.Num(x.Without * 100.0f, 0)); };
		// ---- who is on it now, and where
		bool atCamp = false;
		for (const ResearchSeats::Explanation::Now& n : x.On)
		{
			v.Now += (v.Now.empty() ? "" : ", ") + L.Text("{0} at {1}", n.Member, seatName(n.Seat));
			if (n.Seat.empty()) atCamp = true;
		}
		if (x.On.empty())
		{
			const TechStatus::Entry& e = status.Of(tech);
			std::string why;
			if (e.Why != TechWhy::None) why = TechWhyText(status, tech);
			else if (t.Research().Player() && t.Research().Current(t) != tech) why = L.Text("it waits its turn in the queue");
			else
			{
				bool anyone = false;
				for (const auto& [name, n] : StudyPeople(t)) if (n > 0) anyone = true;
				why = anyone ? L.Text("between one try and the next") : L.Text("nobody has Knowledge in Work");
			}
			v.Now = L.Text("Nobody on it now: {0}", why);
			v.NowIdle = true;
		}
		// ---- the seat: none standing (half pace, and the way to raise one), or someone at the camp all the same (there it goes at half pace)
		if (x.Rule && x.Standing == 0)
		{
			v.Seat = Lang::Cap(L.Text("no research seat: {0}", pace()));
			if (!x.StationBuilding.empty() && m_Buildings.Defs.count(x.StationBuilding))
			{
				const BuildingDef& def = m_Buildings.Defs.at(x.StationBuilding);
				const std::string name = L.Name("building", x.StationBuilding, def.Name);
				v.BuildId = x.StationBuilding;
				v.BuildLabel = L.Text("Build {0}", name);
				v.BuildTip = t.CanBuild(x.StationBuilding) ? L.Text("Choose where {0} goes: research there goes at full pace ({1} seats)", name, x.Seats)
					: L.Text("The clan cannot raise {0} yet", name);
				v.BuildOk = t.CanBuild(x.StationBuilding);
			}
		}
		else if (x.Rule && atCamp) v.Seat = Lang::Cap(L.Text("at the camp {0}", pace()));   // (it sat down there when every seat was taken, or before one stood)
		// ---- the share by origin; the parts are rounded so that what is shown adds up to the bar's percentage
		const ResearchLedger& g = x.Ledger;
		const float logged = g.Trying + g.Using + g.Watching + g.Lessons + g.Other;
		const float before = std::max(0.0f, x.Share - logged);
		struct Raw { int Kind; const char* Icon; std::string Label; float Share; bool Always; };
		const Raw raw[] = {
			{ 0, "experiment", L.Text("tries {0}", g.Tries), g.Trying, true },
			{ 1, "gather", L.Text("use of its material"), g.Using, true },
			{ 2, "explore", L.Text("watching"), g.Watching, true },
			{ 3, "talk", L.Text("lessons"), g.Lessons, true },
			{ 4, "trade", L.Text("other clans and talk"), g.Other, false },
			{ 5, "", L.Text("before"), before, false } };
		const float sum = logged + before;
		v.Total = std::clamp(x.Share, 0.0f, 1.0f);
		const int total = static_cast<int>(std::lround(v.Total * 100.0f));
		std::vector<int> pct;
		int given = 0;
		for (const Raw& r : raw) { const int p = sum > 0.0f ? static_cast<int>(std::floor(r.Share / sum * static_cast<float>(total))) : 0; pct.push_back(p); given += p; }
		while (given < total && sum > 0.0f)   // (the largest remainders get the points left)
		{
			size_t best = 0;
			float bestRest = -1.0f;
			for (size_t i = 0; i < pct.size(); ++i)
			{
				const float rest = raw[i].Share / sum * static_cast<float>(total) - static_cast<float>(pct[i]);
				if (raw[i].Share > 0.0f && rest > bestRest) { bestRest = rest; best = i; }
			}
			++pct[best];
			++given;
		}
		for (size_t i = 0; i < pct.size(); ++i)
		{
			const Raw& r = raw[i];
			if (!r.Always && pct[i] == 0) continue;
			ResearchProgressView::Part part;
			part.Kind = r.Kind;
			part.Icon = r.Icon;
			part.Label = r.Label;
			part.Share = sum > 0.0f ? r.Share / sum * v.Total : 0.0f;
			part.Value = pct[i] > 0 ? "+" + std::to_string(pct[i]) + " %" : r.Kind == 0 ? std::string() : std::string("0");   // (the tries carry their number in the word)
			v.Parts.push_back(part);
		}
		v.TotalText = std::to_string(total) + " %";
		// the record is the one of the furthest on: said when it is not who sits at it now
		if (!x.Lead.empty() && !x.On.empty() && std::none_of(x.On.begin(), x.On.end(), [&](const ResearchSeats::Explanation::Now& n) { return n.Member == x.Lead; }) && sum > 0.0f)
			v.Whose = L.Text("what {0} has, the furthest on", x.Lead);
		v.Ways = L.Text("It moves on when someone sits down to research it; using its material speeds it up");
		// ---- T432 (R5): the pace and each person's part (GB/Game/ResearchPace.h: an estimate from who works on it and its experiment)
		const ResearchPace::Estimate rate = ResearchPace::Of(t, tech);
		if (rate.Paced())
		{
			const double hours = rate.Seconds / std::max(1.0, static_cast<double>(rate.HourSeconds));
			const std::string span = hours < 1.0 ? L.Text("~{0} min", std::max(10, static_cast<int>(std::lround(hours * 6.0)) * 10))
				: hours < 48.0 ? L.Text("~{0} h", static_cast<int>(std::lround(hours))) : L.Text("~{0} days", static_cast<int>(std::lround(hours / 24.0)));
			v.Pace = L.Text("at this pace: {0}", span);
		}
		else v.Pace = L.Text("no pace yet: nobody has tried it");
		for (const ResearchPace::Person& p : rate.People)
		{
			const int share = static_cast<int>(std::lround(p.Share * 100.0f));
			v.People.push_back(p.Tries == 1 ? L.Text("{0}: 1 try, +{1} %", p.Member, share) : L.Text("{0}: {1} tries, +{2} %", p.Member, p.Tries, share));
		}
		return v;
	}

	// the block, `width` wide: who and where (an icon and a line), the stacked bar with its percentage, the origins in two columns (a swatch of the
	// bar's colour, an icon, the word and its share), the warning of the seat with [Build ...] and the line of the ways. `act`: the button is offered
	// (the player's clan); `closeTree`: the command that closes the tree first (the ghost must not be hidden under it), "" = none; `title`: drawn
	// in ochre before who and where, on its line (the tree's card, short of room), "" = none
	void EditorApp::DrawResearchProgress(const Tribe& t, const TechStatus& status, const std::string& tech, float width, bool act, const std::string& closeTree,
		const std::string& title)
	{
		const ResearchProgressView v = ResearchProgressOf(t, status, tech);
		if (!v.Shown) return;
		const Lang& L = m_Lang;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float lineH = ImGui::GetTextLineHeight();
		auto fit = [&](std::string s, float w)
		{
			if (ImGui::CalcTextSize(s.c_str()).x <= w) return s;
			while (!s.empty() && ImGui::CalcTextSize((s + "..").c_str()).x > w)
			{
				s.pop_back();
				while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
				if (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0xC0) s.pop_back();
			}
			return s + "..";
		};
		ImGui::PushID(("progress" + tech).c_str());
		// ---- who and where (after the title, when there is one)
		{
			const ImVec2 a = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(width, lineH + 2.0f));
			float tx = a.x;
			if (!title.empty())
			{
				dl->AddText(ImVec2(tx, a.y + 1.0f), T::Ochre, title.c_str());
				tx += ImGui::CalcTextSize(title.c_str()).x + 14.0f;
			}
			if (IconAt(dl, "experiment", tx, a.y, lineH + 2.0f, v.NowIdle ? IM_COL32(255, 255, 255, 110) : 0xFFFFFFFF)) tx += lineH + 8.0f;
			const std::string line = fit(Lang::Cap(v.Now), a.x + width - tx);
			dl->AddText(ImVec2(tx, a.y + 1.0f), v.NowIdle ? T::BoneDim : T::Bone, line.c_str());
			if (ImGui::IsItemHovered() && line != Lang::Cap(v.Now)) ImGui::SetTooltip("%s", Lang::Cap(v.Now).c_str());
		}
		// ---- the bar: each origin a part of it, the percentage at its right
		{
			const float pw = ImGui::CalcTextSize("100 %").x;
			const ImVec2 a = ImGui::GetCursorScreenPos();
			const float barW = width - pw - 8.0f, barH = 10.0f;
			ImGui::Dummy(ImVec2(width, barH + 4.0f));
			const bool hov = ImGui::IsItemHovered();
			const float y = a.y + 2.0f;
			dl->AddRectFilled(ImVec2(a.x, y), ImVec2(a.x + barW, y + barH), T::Hide, 2.0f);
			float x = a.x;
			for (const ResearchProgressView::Part& p : v.Parts)
			{
				if (p.Share <= 0.0f) continue;
				const float w = barW * std::clamp(p.Share, 0.0f, 1.0f);
				dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + barH), PartInk(p.Kind));
				if (x > a.x) dl->AddLine(ImVec2(x, y), ImVec2(x, y + barH), T::Ink, 1.0f);   // (the seam between two parts)
				x += w;
			}
			dl->AddRect(ImVec2(a.x, y), ImVec2(a.x + barW, y + barH), T::HideLine, 2.0f);
			dl->AddText(ImVec2(a.x + width - ImGui::CalcTextSize(v.TotalText.c_str()).x, a.y + barH * 0.5f + 2.0f - lineH * 0.5f), T::Bone, v.TotalText.c_str());
			if (hov)
			{
				std::string tip = L.Text("The bar is {0}: what each way gave", v.TotalText);
				if (!v.Whose.empty()) tip += " (" + v.Whose + ")";
				for (const ResearchProgressView::Part& p : v.Parts) tip += "\n" + Lang::Cap(p.Label) + ": " + p.Value;
				ImGui::SetTooltip("%s", tip.c_str());
			}
		}
		// ---- T432 (R5): the pace, under the bar
		if (!v.Pace.empty())
		{
			const ImVec2 a = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(width, lineH + 2.0f));
			float tx = a.x;
			if (IconAt(dl, "time", tx, a.y, lineH + 2.0f, 0xFFFFFFFF)) tx += lineH + 6.0f;
			dl->AddText(ImVec2(tx, a.y + 1.0f), T::Ochre, fit(Lang::Cap(v.Pace), a.x + width - tx).c_str());
		}
		// ---- the origins, in two columns
		{
			const float colW = std::floor((width - 8.0f) * 0.5f);
			for (size_t i = 0; i < v.Parts.size(); ++i)
			{
				const ResearchProgressView::Part& p = v.Parts[i];
				if (i % 2 == 1) ImGui::SameLine(0.0f, 8.0f);
				const ImVec2 a = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(colW, lineH + 2.0f));
				const bool none = p.Share <= 0.0f;
				dl->AddRectFilled(ImVec2(a.x, a.y + 4.0f), ImVec2(a.x + 4.0f, a.y + lineH - 2.0f), none ? T::HideLine : PartInk(p.Kind));
				float tx = a.x + 8.0f;
				if (!p.Icon.empty() && IconAt(dl, p.Icon, tx, a.y, lineH + 2.0f, none ? IM_COL32(255, 255, 255, 110) : 0xFFFFFFFF)) tx += lineH + 6.0f;
				const float vw = ImGui::CalcTextSize(p.Value.c_str()).x;
				dl->AddText(ImVec2(tx, a.y + 1.0f), none ? T::BoneDim : T::Bone, fit(Lang::Cap(p.Label), a.x + colW - vw - 8.0f - tx).c_str());
				dl->AddText(ImVec2(a.x + colW - vw, a.y + 1.0f), none ? T::BoneDim : T::Bone, p.Value.c_str());
			}
		}
		if (!v.Whose.empty()) ImGui::TextDisabled("%s", fit(Lang::Cap(v.Whose), width).c_str());
		// ---- T432 (R5): each person's part (each one works it out on its own: the furthest on is the bar)
		if (!v.People.empty())
		{
			std::string line;
			for (const std::string& p : v.People) line += (line.empty() ? "" : "  \xC2\xB7  ") + p;
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
			ImGui::TextUnformatted(line.c_str());
			ImGui::PopTextWrapPos();
		}
		// ---- the seat
		if (!v.Seat.empty())
		{
			const bool button = act && !v.BuildId.empty();
			const std::string warn = "! " + v.Seat;
			const ImGuiStyle& style = ImGui::GetStyle();
			const float buttonW = button ? ImGui::CalcTextSize(v.BuildLabel.c_str()).x + 2.0f * style.FramePadding.x + ImGui::GetFontSize() + 8.0f : 0.0f;
			const bool oneLine = button && ImGui::CalcTextSize(warn.c_str()).x + 10.0f + buttonW <= width;   // (the warning and its way on one line when they fit)
			if (oneLine) ImGui::AlignTextToFramePadding();
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Warn), "%s", warn.c_str());
			ImGui::PopTextWrapPos();
			if (button)
			{
				if (oneLine) ImGui::SameLine(0.0f, 10.0f);
				ImGui::BeginDisabled(!v.BuildOk);
				if (IconLabelButton("buildseat", "build", v.BuildLabel, false))
				{
					if (!closeTree.empty()) m_UiCommands.push_back(closeTree);
					m_UiCommands.push_back("director hand place " + v.BuildId);
				}
				ImGui::EndDisabled();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", v.BuildTip.c_str());
			}
		}
		// ---- the ways
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
		ImGui::TextDisabled("%s", v.Ways.c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopID();
	}

	// `colony research why <tech>`: the block's lines as the player reads them (what the tab and the card draw)
	CommandResult EditorApp::ResearchUiCommand(const std::vector<std::string>& a)
	{
		if (a.size() != 3 || a[1] != "why") return { false, "usage: colony research why <tech>" };
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		const TechStatus status = TechStatusOf(*t);
		const ResearchProgressView v = ResearchProgressOf(*t, status, a[2]);
		if (!v.Shown) return { true, a[2] + ": not being learnt (" + ResearchSeats::Why(*t, a[2]) + ")" };
		std::string s = Lang::Cap(v.Now) + "\n" + v.TotalText + ":";
		for (size_t i = 0; i < v.Parts.size(); ++i) s += (i ? ", " : " ") + v.Parts[i].Label + (v.Parts[i].Value.empty() ? std::string() : " " + v.Parts[i].Value);
		if (!v.Whose.empty()) s += "\n" + Lang::Cap(v.Whose);
		if (!v.Pace.empty()) s += "\n" + Lang::Cap(v.Pace);   // T432 (R5)
		for (const std::string& p : v.People) s += "\n" + p;
		if (!v.Seat.empty()) s += "\n! " + v.Seat;
		if (!v.BuildId.empty()) s += "\n[" + v.BuildLabel + "] -> director hand place " + v.BuildId + (v.BuildOk ? std::string() : " (off: " + v.BuildTip + ")");
		return { true, s + "\n" + v.Ways };
	}
}
