#pragma once
#include "Controls.h"
#include "Save.h"
#include <string>
#include <vector>

// The options panel (from the start menu and from the pause): what each tab holds, what a row says and what changing it does to the settings.
// CPU only: MenuView draws the rows, the app puts the settings to work.
namespace GB::Incremental
{
	enum class OptionTab { Sound, Controls, Graphics, Interface };
	constexpr int kOptionTabs = 4;
	const char* OptionTabName(OptionTab tab);   // "Sound"...: English, as every label here
	OptionTab ParseOptionTab(const std::string& name);

	struct OptionRow
	{
		enum class Kind { Slider, Choice, Key, Press };
		std::string Id, Label;
		Kind What = Kind::Choice;
		std::string Value;        // what it says now
		bool Word = false;        // ... in words, to be translated; else a number
		float Share = 0.0f;       // of a slider, 0..1
		GB::Key On = GB::Key::Space;   // of a key
		std::string Note;         // what it is for, at the foot while the row is chosen
		int Line = 0, Column = 0; // the keys go two in a line
	};
	std::vector<OptionRow> OptionRows(OptionTab tab, const Settings& s, const KeyMap& keys);

	// A step to one side or the other; the choices go round. False: the row does not change so.
	bool NudgeOption(Settings& s, const std::string& id, int step);
	bool SlideOption(Settings& s, const std::string& id, float share);
	void ResetOptions(Settings& s, OptionTab tab);   // the tab's own; the slot, the climbing and the rest stay

	// The picture as a whole: "low", "medium", "high" (what the game brings), "ultra", or "custom" when its parts were chosen one by one.
	std::string PictureOf(const Settings& s);
	void SetPicture(Settings& s, const std::string& name);

	// The row that is `down` lines and `across` columns from another: it stays inside, and going past an end comes in at the other.
	int StepRow(const std::vector<OptionRow>& rows, int from, int down, int across);
}
