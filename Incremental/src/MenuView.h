#pragma once
#include "HoloUi.h"
#include "Options.h"
#include <functional>
#include <string>
#include <vector>

// What the menus have in common, over HoloUi: a column of buttons (the start menu, the pause, a question) and the options panel, with the mouse
// and with the arrows and Enter. It keeps which one is chosen; the app says what each one does. Drawn between HoloUi's Begin and End.
namespace GB::Incremental
{
	struct MenuItem
	{
		std::string Id, Text;
		std::string Note;       // a second line, small ("" none)
		std::string* Field = nullptr;   // what is written on it, after Text; the keys go to it while it is the one chosen
		size_t Most = 24;               // letters of the field
		bool Capitals = false;
	};

	class MenuView
	{
	public:
		using Words = std::function<std::string(const std::string&)>;
		using KeyWords = std::function<std::string(GB::Key)>;

		MenuKeys Keys;
		OptionTab Tab = OptionTab::Sound;
		std::string Waiting;    // the action whose new key is awaited ("" none)

		void Open() { m_At = 0; Waiting.clear(); Keys.Swallow(); }   // a menu has just come up: its first item
		void Choose(int at) { m_At = at; }
		int At() const { return m_At; }

		// A column of buttons from `at` down. Its height; the id of the one taken, or "".
		static float Height(const std::vector<MenuItem>& items, float s);
		std::string Column(ImDrawList* dl, ImVec2 at, float wide, float s, const std::vector<MenuItem>& items);
		static void Paste(const MenuItem& item);   // the clipboard onto its field
		// The arrows over `count` items drawn by others: which is chosen, and whether it was taken.
		int Walk(int count, bool& taken);

		// The options, in the middle of a w x h screen. True: a setting of `s` changed (an action's key is awaited in Waiting, and bound by the
		// app). `back`: it was closed.
		bool Options(HoloUi& holo, ImDrawList* dl, float w, float h, float s, Settings& settings, const KeyMap& keys, const Words& words, const KeyWords& keyWords, bool& back);

	private:
		int m_At = 0;
		std::string m_Dragging;                 // the slider the mouse holds
		bool m_MouseMoved = false;
		ImVec2 m_MouseWas{ -1.0f, -1.0f };
		void Write(const MenuItem& item);
		bool Over(ImVec2 a, ImVec2 b) const;
		void SeeMouse();                        // the pointer chooses only when it moves: the arrows are not fought by a still mouse
	};
}
