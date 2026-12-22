// T88: the player's own settings, a file of its own laid over assets/data/player.json. player.json (versioned, written by hand) gives the
// defaults and the game never writes it; what the player chooses (today the graphics preset, controls.game.quality) goes to the user's file,
// by default <save dir>/settings.json (`saves/`, ignored by git, like saves/game.gbsave; GB_SAVE_DIR moves both), or `--settings=<path>`.
// The file has player.json's shape ({ "controls": { "game": { "quality": "high" } } }), so later it can also carry keys ("controls.keys") or
// the "input" section PlayerMode reads (PlayerMode.cpp) without a new format. No ImGui, no window: GBEditorTests covers it.
#pragma once
#include "GB/Game/PlayerMember.h"
#include <cstdint>
#include <map>
#include <string>
#include <utility>

namespace GB::Editor
{
	struct UserSettingsLoad
	{
		bool Found = false;          // the file is there
		std::string Error;           // why it was ignored ("" = applied or absent)
		std::string Quality;         // its controls.game.quality ("" = it says none)
	};

	// Lays the file's "controls" over `controls` (LoadControls: only what it says changes). An absent file changes nothing; a broken one (not
	// JSON, an unknown key, a wrong type) changes nothing and says why.
	UserSettingsLoad ApplyUserSettings(const std::string& path, ControlRules& controls);

	// Keeps `level` as controls.game.quality in the file: every other key of it stays, the folder is made if missing, and the result must load
	// through LoadControls before it replaces the file. A file that is there but broken is not overwritten (it may be the player's own edit).
	// Returns why it could not, or "".
	std::string SaveUserQuality(const std::string& path, const std::string& level);

	// QoL 2026-12-18 (T453): where the player dragged the colony's panels, the file's top-level "panels" ({ "<panel>": [x, y] }, the top left as a
	// share of the screen: it holds at another resolution). Top level, not under "controls": LoadControls refuses a key it does not know there and
	// would drop the whole file. Load gives what it can read (nothing for an absent or broken file); Save keeps every other key, removes "panels"
	// when the map is empty, never overwrites a broken file, and writes beside the file and moves it over. Returns why it could not, or "".
	std::map<std::string, std::pair<float, float>> LoadUserPanels(const std::string& path);
	std::string SaveUserPanels(const std::string& path, const std::map<std::string, std::pair<float, float>>& panels);

	// The size of the procedural textures the player chose (`textures size`), the file's top-level "textures" ({ "size": 1024 }; a power of two,
	// 16..4096). 0: it says none, or nothing that is a size: the graphics preset decides. Save with 0 takes it out; the rest as SaveUserPanels.
	uint32_t LoadUserTextureSize(const std::string& path);
	std::string SaveUserTextureSize(const std::string& path, uint32_t size);
}
