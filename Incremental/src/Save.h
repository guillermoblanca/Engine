#pragma once
#include "Game.h"
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

// La isla que se hace sola: the saved game (save.json), the autosave's bookkeeping, the progress while away and the remembered settings
// (settings.json). CPU only, in IncrementalCore: the app and the test incremental_save share it.
//
// save.json is one JSON object with a version and one block per system ("economy", "tools", "tree", "house", "sites", "hitos", "nodes",
// "posts", "ground", "bots", "chargers", "autos", "day", "stats", "player", "offline", "story", "elders", "clay"). A block that is missing, a key that is unknown or a value of the
// wrong type never stops the load: that block (or that key) keeps the value of a new game, and the load says so in its warnings. Ids that the
// content no longer has (an upgrade node such as cap_sawyer, a tool, a goal, a hito, a post, a bot's trade, a piece of furniture) are skipped and named in the
// warnings. A block this build does not know (a newer build's) is kept as it was and written back.
//
// Around save.json there are copies: .bak1 (the save before the last), .bak2 and .bak3 (20 minutes or more apart). A file that does not parse is
// moved aside to <file>.bad and the newest copy that reads is taken; with none, the game starts new. A new game over one that was played sets
// the old one aside in <file>.before (SetAside), and SwapBefore brings it back. Three games are kept side by side (SlotPath).
//
// A new system adds its block in Save.cpp: a Write<Name> and a Read<Name> function and one line in the Blocks() table (the house's is an
// example). The version goes up only when an existing block changes its meaning; a new block needs no new version.
namespace GB::Incremental
{
	constexpr int kSaveVersion = 2;   // 2: the tree's nodes of many levels have half of them (Perk::Merged)

	// What the app keeps of the player (the game does not know the player's body).
	struct PlayerPose
	{
		bool Valid = false;
		glm::vec3 Position{ 0.0f };   // the feet, world metres
		float Yaw = 0.0f, Pitch = 0.0f;   // radians, the camera's convention
	};

	// The automatons' income measured while playing (for the progress while away): marks of (game clock, BotEarned), one per autosave,
	// the last WindowSeconds kept. Saved in the "offline" block, so a short session still knows the rate of the one before.
	struct IncomeMeter
	{
		static constexpr float WindowSeconds = 600.0f;
		std::vector<std::pair<float, long long>> Marks;
		void Mark(float clock, long long botEarned);
		// coins a second over the window (0 with fewer than 60 s measured)
		double Rate() const;
	};

	struct SaveFile
	{
		int Version = kSaveVersion;
		double SavedAt = 0.0;   // seconds since 1970 (wall clock), when it was written
		PlayerPose Player;
		IncomeMeter Income;
		std::string Map;         // the ground walked by (Explored::Text, HudData.h); "" none
		std::map<std::string, std::string> Unknown;   // blocks of a newer build, as JSON text: written back as they came
	};

	struct LoadResult
	{
		enum class Status { Loaded, Missing, Corrupt } What = Status::Missing;
		SaveFile File;
		std::vector<std::string> Warnings;   // what was skipped or defaulted (the log)
		std::string Error;                   // Corrupt, or read from a copy: why; and where the bad file went
		std::string Copy;                    // Loaded from this copy, because the game itself was damaged ("" from the game itself)
	};

	// The text of save.json for the game as it stands.
	std::string SaveToText(const Game& g, const SaveFile& file);
	// Read a save onto a game already started on its content (Game::Start): the blocks over the new game, the ids checked against the content.
	// A text that does not parse leaves the game as it was and returns Corrupt.
	LoadResult LoadFromText(Game& g, const std::string& text);

	// The same state in its parts, for another copy of the game that is being played (Coop.h): the blocks of the save that are of the game, and
	// "live": what a save lets go (who is here, how the train moves, what the miners have in hand). By name, each its JSON text.
	std::map<std::string, std::string> ShareBlocks(const Game& g);
	// Onto a game just started (Game::Start, or a copy of one). False: it is not a game.
	bool LoadShared(Game& g, const std::map<std::string, std::string>& blocks, std::vector<std::string>* warnings = nullptr);

	// Write atomically: <path>.tmp, forced to the disk (a power cut leaves the old file or the new one, never an empty one), then renamed over
	// <path> (the folder is made if missing). False and the reason on failure.
	bool WriteFileAtomic(const std::string& path, const std::string& text, std::string* error = nullptr);
	// The save's text onto <path>, what was there going down its copies first. Touches no game: the app calls it from another thread.
	bool WriteSave(const std::string& path, const std::string& text, std::string* error = nullptr);
	bool SaveToFile(const std::string& path, const Game& g, const SaveFile& file, std::string* error = nullptr);   // both at once
	// Missing: no file (a new game). A file that does not parse is renamed to <path>.bad (replacing an older one) and the newest copy that reads
	// is loaded instead (Copy names it); Corrupt: none did, and the game is left new.
	LoadResult LoadFromFile(const std::string& path, Game& g);

	constexpr int kSaveCopies = 3;
	constexpr double kCopySeconds = 20.0 * 60.0;   // at least this between .bak2 and the next one
	std::string CopyPath(const std::string& path, int copy);   // 1 .. kSaveCopies, the newest first
	std::string BeforePath(const std::string& path);

	constexpr int kSaveSlots = 3;
	std::string SlotPath(const std::string& path, int slot);   // 1: the path itself; 2, 3: save2.json, save3.json beside it

	// What a list of games says of one, read without starting it.
	struct SaveInfo
	{
		bool Exists = false, Reads = false;
		int Day = 1, Works = 0;
		long long Coins = 0;
		double Played = 0.0, SavedAt = 0.0;   // seconds of play; when it was written
	};
	SaveInfo PeekSave(const std::string& path);

	// A new game is about to take <path>: the one there goes to <path>.before and its copies are dropped (they would bring the wrong game
	// back). One hardly played (less than kWorthSeconds) does not push out a game already set aside: it is dropped.
	constexpr double kWorthSeconds = 300.0;
	void SetAside(const std::string& path);
	// The game set aside comes back to <path> and the one there is set aside in its place. False: none set aside, or it could not be moved.
	bool SwapBefore(const std::string& path);

	// Where the player's files go: %APPDATA%/GB/incremental on Windows ($XDG_DATA_HOME or ~/.local/share/GB/incremental elsewhere); if that
	// cannot be found, the folder the program runs in.
	std::string UserDataDir();
	std::string DefaultSavePath();       // UserDataDir()/save.json
	std::string DefaultSettingsPath();   // UserDataDir()/settings.json
	double WallClockNow();               // seconds since 1970

	// The progress while away (economy.json offline: maxHours, rate): the automatons go on earning at `rate` of the income measured while
	// playing (IncomeMeter), for at most maxHours; nothing else moves (no pine regrows, no work advances: the island waits). Applied once
	// at the load; the coins go into the stock and count as the automatons' (BotEarned, CoinsEarned) and as sold on their own (SoldAlone),
	// but not into the night's pot (Game::Earn is not used: the night pays for time played). The income marks move up by the
	// same coins, so what was earned away never counts as income measured while playing (the next absence is not paid on it).
	struct AwaySummary
	{
		double AwaySeconds = 0.0;   // wall time since the save (0 if the clock went back)
		double CountedSeconds = 0.0;   // min(away, maxHours)
		long long Coins = 0;
	};
	AwaySummary ApplyAway(Game& g, SaveFile& file, double nowSeconds);

	// settings.json: what the player chose, kept between games (and kept over a new game). Keys this build does not know are kept as they
	// were, so a newer or another branch's setting is not lost.
	struct Settings
	{
		float Shake = 1.0f;          // the camera shake (T in the pause): 1, 0.5, 0
		float Volume = 1.0f;         // the master volume (V in the pause): 1, 0.75, 0.5, 0.25, 0
		std::string GrassQuality;    // "" not chosen (the grass's own default)
		float UiScale = 1.0f;        // the HUD's size (U in the pause): x its own, 0.7 .. 1.4
		std::string Hud = "mixed";   // H: "mixed" (the panes flat, what is in the island in space), "hologram" (all in space), "flat"
		bool HudLag = true;          // L: they lag behind the head when it turns
		// the options panel (Options.h)
		float Effects = 1.0f, Ambience = 1.0f, Interface = 1.0f;   // the volumes under the master one
		float Mouse = 1.0f;          // how fast the view turns: x its own, 0.2 .. 3
		bool InvertY = false;
		std::map<std::string, std::string> Keys;   // the keys moved from their place (Controls.h): action -> key name
		int Samples = 4;             // of each pixel: 1, 2, 4, 8
		int ShadowSize = 4096;       // of a shadow map's side: 1024, 2048, 4096
		bool LanternShadows = true, SkyShade = true, SunShafts = true, Relief = true;
		float RenderScale = 1.0f;    // the island is drawn at this share of the window and stretched: 0.5 .. 1
		float Fov = 60.0f;           // degrees from top to bottom, 50 .. 85
		bool VSync = true, Fullscreen = false;
		bool Telemetry = false;      // what each frame costs goes to a folder (Telemetry.h)
		std::string Name;            // how the others see one in a shared game
		int Slot = 1;                // the game played last (SlotPath): the one the next start goes on with
		std::map<std::string, float> Controller;   // the player's controller (step height, jump, slope...): saved as they are set
		std::map<std::string, std::string> Unknown;   // other top-level keys, as JSON text
	};
	Settings LoadSettings(const std::string& path, std::vector<std::string>* warnings = nullptr);
	bool SaveSettings(const std::string& path, const Settings& s, std::string* error = nullptr);
}
