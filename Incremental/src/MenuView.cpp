#include "MenuView.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace GB::Incremental
{
	namespace
	{
		constexpr ImU32 kFace = Holo::Colour(10, 48, 66, 230), kFaceOn = Holo::Colour(24, 92, 116, 240);
		void Button(ImDrawList* dl, ImVec2 a, ImVec2 b, bool on, float s)
		{
			dl->AddRectFilled(a, b, on ? kFaceOn : kFace, 6.0f * s);
			dl->AddRect(a, b, Holo::Fade(on ? Holo::Amber : Holo::Cyan, on ? 0.95f : 0.35f), 6.0f * s, 0, (on ? 1.8f : 1.2f) * s);
		}
		void Arrow(ImDrawList* dl, ImVec2 c, float r, float way, ImU32 colour) { dl->AddTriangleFilled({ c.x + way * r, c.y }, { c.x - way * 0.6f * r, c.y - r }, { c.x - way * 0.6f * r, c.y + r }, colour); }
	}

	bool MenuView::Over(ImVec2 a, ImVec2 b) const
	{
		const ImVec2 m = ImGui::GetIO().MousePos;
		return m.x >= a.x && m.x <= b.x && m.y >= a.y && m.y <= b.y;
	}

	void MenuView::SeeMouse()
	{
		const ImVec2 m = ImGui::GetIO().MousePos;
		m_MouseMoved = ImGui::IsMousePosValid(&m) && (std::fabs(m.x - m_MouseWas.x) + std::fabs(m.y - m_MouseWas.y) > 0.5f || ImGui::IsMouseClicked(ImGuiMouseButton_Left));
		m_MouseWas = m;
	}

	int MenuView::Walk(int count, bool& taken)
	{
		m_At = std::clamp(m_At, 0, std::max(count - 1, 0));
		if (const int step = Keys.Down(); step != 0 && count > 0) m_At = (m_At + step + count) % count;
		taken = Keys.Accept();
		return m_At;
	}

	float MenuView::Height(const std::vector<MenuItem>& items, float s)
	{
		const float line = ImGui::GetTextLineHeight();
		float h = 0.0f;
		for (const MenuItem& i : items) h += line + (i.Note.empty() ? 16.0f : 20.0f) * s + (i.Note.empty() ? 0.0f : 0.85f * line) + 9.0f * s;
		return h;
	}

	std::string MenuView::Column(ImDrawList* dl, ImVec2 at, float wide, float s, const std::vector<MenuItem>& items)
	{
		SeeMouse();
		const float line = ImGui::GetTextLineHeight(), small = 0.85f * ImGui::GetFontSize();
		bool taken = false;
		Walk(static_cast<int>(items.size()), taken);
		std::string out = taken && !items.empty() ? items[static_cast<size_t>(m_At)].Id : "";
		if (!items.empty()) Write(items[static_cast<size_t>(m_At)]);
		float y = at.y;
		for (int i = 0; i < static_cast<int>(items.size()); ++i)
		{
			const MenuItem& item = items[static_cast<size_t>(i)];
			const float tall = Height({ item }, s) - 9.0f * s;
			const ImVec2 a(at.x, y), b(at.x + wide, y + tall);
			const bool over = Over(a, b);
			if (over && m_MouseMoved) m_At = i;
			Button(dl, a, b, m_At == i, s);
			dl->AddText({ a.x + 16.0f * s, a.y + (item.Note.empty() ? 8.0f : 7.0f) * s }, m_At == i ? Holo::Text : Holo::Fade(Holo::Text, 0.88f), item.Text.c_str());
			if (item.Field)
			{
				const float tx = a.x + 28.0f * s + ImGui::CalcTextSize(item.Text.c_str()).x;
				const std::string shown = *item.Field + (m_At == i && std::fmod(ImGui::GetTime(), 1.0) < 0.55 ? "_" : "");
				dl->AddText({ tx, a.y + (item.Note.empty() ? 8.0f : 7.0f) * s }, Holo::Amber, shown.c_str());
			}
			if (!item.Note.empty()) dl->AddText(ImGui::GetFont(), small, { a.x + 16.0f * s, a.y + 11.0f * s + line }, Holo::Dim, item.Note.c_str());
			if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) out = item.Id;
			y += tall + 9.0f * s;
		}
		return out;
	}

	// What was typed since the last frame, onto the chosen field: the letters the game's type has (Latin-1); Ctrl+V pastes over it.
	void MenuView::Write(const MenuItem& item)
	{
		if (!item.Field) return;
		const ImGuiIO& io = ImGui::GetIO();
		std::string& text = *item.Field;
		const auto length = [&] { return static_cast<size_t>(std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; })); };
		const auto add = [&](unsigned c)
		{
			if (c < 0x20 || (c >= 0x7f && c < 0xa0) || c > 0xff || length() >= item.Most) return;
			if (item.Capitals && c >= 'a' && c <= 'z') c -= 32;
			if (c < 0x80) text += static_cast<char>(c);
			else { text += static_cast<char>(0xC0 | (c >> 6)); text += static_cast<char>(0x80 | (c & 0x3f)); }
		};
		if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false))
		{
			Paste(item);
			return;
		}
		if (!io.KeyCtrl) for (const ImWchar c : io.InputQueueCharacters) add(static_cast<unsigned>(c));
		if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !text.empty())
		{
			while (text.size() > 1 && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();
			text.pop_back();
		}
	}

	void MenuView::Paste(const MenuItem& item)
	{
		const char* pasted = ImGui::GetClipboardText();
		if (!pasted || !item.Field) return;
		item.Field->clear();
		for (const char* p = pasted; *p && item.Field->size() < item.Most; ++p) if (*p >= 0x20 && *p < 0x7f) *item.Field += item.Capitals ? static_cast<char>(std::toupper(*p)) : *p;
	}

	bool MenuView::Options(HoloUi& holo, ImDrawList* dl, float w, float h, float s, Settings& settings, const KeyMap& keys, const Words& words, const KeyWords& keyWords, bool& back)
	{
		SeeMouse();
		back = false;
		bool changed = false;
		const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left), held = ImGui::IsMouseDown(ImGuiMouseButton_Left);
		const float line = ImGui::GetTextLineHeight(), size = ImGui::GetFontSize(), small = 0.85f * size;
		const float wide = std::min(620.0f * s, w - 60.0f * s), x = 0.5f * (w - wide);

		// every tab as tall as the longest, so the panel does not jump from one to another
		int lines = 0;
		for (int t = 0; t < kOptionTabs; ++t) lines = std::max(lines, OptionRows(static_cast<OptionTab>(t), settings, keys).back().Line + 1);
		const float head = 2.0f * line + 36.0f * s, foot = small + 20.0f * s;
		const float row = std::min(29.0f * s, (h - head - foot - 24.0f * s) / static_cast<float>(lines)), tall = head + row * static_cast<float>(lines) + foot;
		const float top = 0.5f * (h - tall);
		holo.Glass(dl, { x - 22.0f * s, top - 8.0f * s }, { x + wide + 22.0f * s, top + tall + 4.0f * s });
		holo.Lift(18.0f);
		dl->AddText({ x, top + 4.0f * s }, Holo::Text, words("Options").c_str());

		// the tabs
		OptionTab next = Tab;
		if (Waiting.empty() && Keys.NextTab()) next = static_cast<OptionTab>((static_cast<int>(Tab) + 1) % kOptionTabs);
		const float each = wide / static_cast<float>(kOptionTabs), ty = top + line + 14.0f * s;
		for (int t = 0; t < kOptionTabs; ++t)
		{
			const ImVec2 a(x + each * static_cast<float>(t) + 2.0f * s, ty), b(a.x + each - 4.0f * s, ty + line + 10.0f * s);
			const bool on = static_cast<OptionTab>(t) == Tab, over = Over(a, b);
			dl->AddRectFilled(a, b, on || over ? kFaceOn : kFace, 5.0f * s);
			if (on) dl->AddLine({ a.x + 4.0f * s, b.y }, { b.x - 4.0f * s, b.y }, Holo::Amber, 2.0f * s);
			const std::string name = words(OptionTabName(static_cast<OptionTab>(t)));
			dl->AddText({ 0.5f * (a.x + b.x - ImGui::CalcTextSize(name.c_str()).x), a.y + 5.0f * s }, on ? Holo::Amber : Holo::Text, name.c_str());
			if (over && click) next = static_cast<OptionTab>(t);
		}
		if (next != Tab) { Tab = next; m_At = 0; Waiting.clear(); m_Dragging.clear(); }

		const std::vector<OptionRow> rows = OptionRows(Tab, settings, keys);
		m_At = std::clamp(m_At, 0, static_cast<int>(rows.size()) - 1);
		int across = 0;
		bool accept = false;
		if (Waiting.empty())
		{
			if (const int d = Keys.Down(); d != 0) m_At = StepRow(rows, m_At, d, 0);
			across = Keys.Across();
			accept = Keys.Accept();
			if (const OptionRow& on = rows[static_cast<size_t>(m_At)]; across != 0 && (on.What == OptionRow::Kind::Key || on.What == OptionRow::Kind::Press))
			{
				m_At = StepRow(rows, m_At, 0, across);
				across = 0;
			}
		}
		if (!held) m_Dragging.clear();

		const float y0 = top + head, value = x + 0.47f * wide, half = 0.5f * (wide - 14.0f * s);
		for (int i = 0; i < static_cast<int>(rows.size()); ++i)
		{
			const OptionRow& r = rows[static_cast<size_t>(i)];
			const bool two = r.What == OptionRow::Kind::Key || r.What == OptionRow::Kind::Press;
			// (Back and the defaults stay at the foot of the panel whatever the tab)
			const float y = y0 + row * static_cast<float>(r.What == OptionRow::Kind::Press ? lines - 1 : r.Line), left = two ? x + static_cast<float>(r.Column) * (half + 14.0f * s) : x;
			const ImVec2 a(left - 6.0f * s, y + 1.0f * s), b(left + (two ? half : wide) + 6.0f * s, y + row - 1.0f * s);
			const bool over = m_Dragging.empty() && Waiting.empty() && Over(a, b);
			if (over && m_MouseMoved) m_At = i;
			const bool on = m_At == i;
			const float text = y + 0.5f * (row - line);
			if (r.What == OptionRow::Kind::Press)
			{
				Button(dl, a, b, on, s);
				const std::string name = words(r.Label);
				dl->AddText({ 0.5f * (a.x + b.x - ImGui::CalcTextSize(name.c_str()).x), text }, Holo::Text, name.c_str());
				if ((over && click) || (on && accept))
				{
					if (r.Id == "back") back = true;
					else { ResetOptions(settings, Tab); changed = true; }
				}
				continue;
			}
			if (on) dl->AddRectFilled(a, b, Holo::Colour(24, 92, 116, 150), 4.0f * s);
			dl->AddText({ left, text }, on ? Holo::Text : Holo::Fade(Holo::Text, 0.85f), words(r.Label).c_str());
			if (r.What == OptionRow::Kind::Key)
			{
				const bool waits = "key:" + Waiting == r.Id;
				const std::string key = waits ? words("press a key") : keyWords(r.On);
				const float kw = ImGui::CalcTextSize(key.c_str()).x;
				const ImVec2 ka(b.x - kw - 24.0f * s, a.y + 1.5f * s), kb(b.x - 4.0f * s, b.y - 1.5f * s);
				dl->AddRectFilled(ka, kb, kFace, 4.0f * s);
				dl->AddRect(ka, kb, Holo::Fade(waits ? Holo::Amber : Holo::Cyan, waits ? 1.0f : 0.5f), 4.0f * s);
				dl->AddText({ ka.x + 10.0f * s, text }, waits ? Holo::Amber : Holo::Text, key.c_str());
				if (Waiting.empty() && ((over && click) || (on && accept))) { Waiting = r.Id.substr(4); Keys.Swallow(); }
				continue;
			}
			int step = on ? across : 0;
			if (r.What == OptionRow::Kind::Slider)
			{
				const float bx = value, bw = x + wide - 62.0f * s - bx, cy = y + 0.5f * row;
				dl->AddRectFilled({ bx, cy - 2.0f * s }, { bx + bw, cy + 2.0f * s }, Holo::Fade(Holo::Cyan, 0.25f), 2.0f * s);
				dl->AddRectFilled({ bx, cy - 2.0f * s }, { bx + bw * r.Share, cy + 2.0f * s }, Holo::Cyan, 2.0f * s);
				dl->AddCircleFilled({ bx + bw * r.Share, cy }, (on ? 7.0f : 5.5f) * s, on ? Holo::Amber : Holo::Cyan, 20);
				if (over && click && Over({ bx - 10.0f * s, a.y }, { bx + bw + 10.0f * s, b.y })) m_Dragging = r.Id;
				if (m_Dragging == r.Id)
				{
					m_At = i;
					SlideOption(settings, r.Id, (ImGui::GetIO().MousePos.x - bx) / std::max(bw, 1.0f));
					for (const OptionRow& now : OptionRows(Tab, settings, keys)) changed |= now.Id == r.Id && now.Value != r.Value;
				}
				dl->AddText({ x + wide - ImGui::CalcTextSize(r.Value.c_str()).x, text }, Holo::Text, r.Value.c_str());
			}
			else
			{
				const std::string name = r.Word ? words(r.Value) : r.Value;
				const float cy = y + 0.5f * row, mid = 0.5f * (value + x + wide);
				dl->AddText({ mid - 0.5f * ImGui::CalcTextSize(name.c_str()).x, text }, Holo::Text, name.c_str());
				Arrow(dl, { value + 4.0f * s, cy }, 5.0f * s, -1.0f, on ? Holo::Amber : Holo::Fade(Holo::Cyan, 0.6f));
				Arrow(dl, { x + wide - 5.0f * s, cy }, 5.0f * s, 1.0f, on ? Holo::Amber : Holo::Fade(Holo::Cyan, 0.6f));
				if (on && accept) step = 1;
				if (over && click) step = ImGui::GetIO().MousePos.x < value + 0.25f * (x + wide - value) && ImGui::GetIO().MousePos.x > value - 12.0f * s ? -1 : 1;
			}
			if (step != 0) changed |= NudgeOption(settings, r.Id, step);
		}

		const std::string& note = rows[static_cast<size_t>(m_At)].Note;
		const std::string said = !Waiting.empty() ? words("Press the new key; Esc leaves it as it was") : note.empty() ? words("Arrows: choose and change - Tab: next page - Esc: back") : words(note);
		dl->AddText(ImGui::GetFont(), small, { x, top + tall - small - 6.0f * s }, Waiting.empty() ? Holo::Dim : Holo::Amber, said.c_str());
		return changed;
	}
}
