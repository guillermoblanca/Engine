// The hidden story (Incremental/src/Story.*, assets/data/incremental/story.json): it reads and names only what exists, every line has its
// Spanish; the mural says its line once and only it, the marks say theirs only after the mural and once; the first automaton counts only when
// it is bought now (not in a game loaded with it); what changes in the village changes with the player away; the story touches nothing of the
// game but Game::Told, which is saved; a save from before it loads; the choice at the lighthouse waits for the end, is free and can be undone. And the ruins: the descent opens with the forest's hito in the look, and
// its light is only there. CPU only.
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Look.h"
#include "Save.h"
#include "Story.h"
#include "GB/Visual/VisualDefs.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace GB::Incremental;

namespace
{
	int s_Failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { ++s_Failures; std::printf("FAIL: %s\n", what.c_str()); }
	}

	glm::vec3 PlaceOf(const StoryProp& p) { return { p.At.x + p.Eye.x, 5.0f + p.Eye.y, p.At.y + p.Eye.z }; }

	// The player before a prop, `far` metres off, looking at it.
	StoryView Before(const StoryProp& p, float far)
	{
		const glm::vec3 at = PlaceOf(p);
		return { at + glm::vec3(0.0f, 0.0f, far), { 0.0f, 0.0f, -1.0f }, p.Mine };
	}

	// `seconds` of it: the lines said.
	std::vector<std::string> Run(Story& story, Game& game, const StoryView& view, float seconds)
	{
		std::vector<std::string> said;
		for (float t = 0.0f; t < seconds; t += 0.1f)
			if (const StoryBeat* b = story.Update(game, view, 0.1f, PlaceOf)) said.push_back(b->Id);
		return said;
	}
}

int GBTest_incremental_story(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	std::string error = content.Load(dir);
	if (!error.empty()) { std::printf("FAIL: %s\n", error.c_str()); return 1; }
	const IslandDesc before = content.Island;
	Look look;
	Check(LoadLook(dir, "real", look).empty() && !look.Story.empty(), "the look names its story");
	ApplyLookGround(look, content);
	Story story;
	error = story.Load(dir + "/" + look.Story);
	Check(error.empty(), error);

	GB::VisualLibrary visuals;
	error = GB::LoadVisualsFile(dir + "/" + look.Visuals, visuals);
	Check(error.empty(), error);
	for (const StoryProp& p : story.Props) Check(p.Model.empty() || visuals.Models.count(p.Model) > 0, "the model of " + p.Id + " is in the visuals");
	std::ifstream in(dir + "/lang/es.json");
	const nlohmann::json es = nlohmann::json::parse(in, nullptr, false);
	for (const StoryBeat& b : story.Beats) Check(b.Line.empty() || es["ui"].contains(b.Line), "the line of " + b.Id + " has its Spanish");
	Check(es["ui"].value("Somebody counted the days on this wall.", "") == "Alguien contó los días en esta pared.", "the mural's line is the one of the script");

	// the village: closed until the forest opens, then open with it; without the look, as it was
	std::vector<Placement> placements = content.Layout;
	for (const Placement& p : FeaturePlacements(content)) placements.push_back(p);
	Game game;
	game.Start(content, placements);
	Check(!game.ZoneOpen("pueblo") && !game.ZoneOpen("norte"), "the village is closed at the start");
	const int h1 = game.HitoIndex("hito1");
	Check(h1 >= 0, "hito1 exists");
	game.Hitos[static_cast<size_t>(h1)].Open = true;
	Check(game.ZoneOpen("pueblo") && game.ZoneOpen("norte") && !game.ZoneOpen("monte"), "the forest's hito opens the way down to the village, not the monte");
	for (const Zone& z : before.Zones) if (z.Id == "pueblo") Check(z.Opens == "hito4", "without the look the village waits for its own hito");

	{
		// the monte and the lighthouse's ledge: with the mine's own work in this look; the stairs end at the lighthouse and are no steeper than the others
		Game mine;
		mine.Start(content, placements);
		for (SiteInstance& site : mine.Sites) if (site.Target->Id == "house4") site.Built = true;
		Check(!game.ZoneOpen("monte") && mine.ZoneOpen("monte") && mine.ZoneOpen("faro"), "the monte opens with the work that opens the mine");
		for (const Zone& z : before.Zones) if (z.Id == "monte") Check(z.Opens == "hito5", "without the look the monte waits for its own hito");
		for (const Path& path : content.Island.Paths)
			if (path.Id == "escalera_mirador") Check(glm::distance(path.Points.back().At, look.Lamp.At * glm::vec2(1.0f, -1.0f)) < 7.0f, "the stairs of the lookout go on down to the lighthouse");
	}

	// its light: none of it anywhere else
	Check(look.Air.At({ -3.0f, 168.0f }) == 1.0f, "the square is all in its own light");
	for (const glm::vec2 at : { glm::vec2(0.0f, 5.0f), glm::vec2(-13.0f, 28.0f), glm::vec2(20.0f, 63.0f), glm::vec2(24.0f, 85.0f), glm::vec2(40.0f, 24.0f), glm::vec2(38.0f, 122.0f), glm::vec2(-9.0f, 127.0f), glm::vec2(-6.5f, 143.7f), glm::vec2(37.0f, 146.0f) })
		Check(look.Air.At(at) == 0.0f, "the rest of the island keeps the look's light");
	Check(look.Air.At({ -8.0f, 155.0f }) > 0.0f && look.Air.At({ -8.0f, 155.0f }) < 1.0f, "on the way down it is in between");

	// the mural: the first time, its line and no other; never again
	const StoryProp *mural = story.FindProp("mural"), *stone = story.FindProp("marks_quarry");
	Check(mural && stone, "the mural and the quarry's marks are there");
	if (!mural || !stone) return 1;
	story.Begin(game);
	const long long coins = game.Count("coin");
	const auto stock = game.Stock;
	Check(Run(story, game, Before(*stone, 2.0f), 20.0f).empty(), "the marks say nothing before the mural is seen");
	const glm::vec2 path = PlanToWorld({ -6.0f, 163.0f });
	Check(Run(story, game, { { path.x, 6.6f, path.y }, { 0, 0, 1 } }, 20.0f).empty(), "coming into the ruins says nothing");
	Check(Run(story, game, Before(*mural, 14.0f), 5.0f).empty(), "the mural says nothing from afar");
	StoryView back = Before(*mural, 3.0f);
	back.Direction = -back.Direction;
	Check(Run(story, game, back, 5.0f).empty(), "nor with the back turned to it");
	Check(Run(story, game, Before(*mural, 3.0f), 30.0f) == std::vector<std::string>{ "mural" }, "the first look at the mural says its line, once, and nothing else");
	Check(Run(story, game, Before(*mural, 3.0f), 30.0f).empty(), "and never again");
	Check(Run(story, game, Before(*stone, 2.0f), 30.0f) == std::vector<std::string>{ "same_marks" }, "the marks, once the mural is seen");
	Check(Run(story, game, Before(*story.FindProp("marks_forest"), 2.0f), 30.0f).empty(), "and only at the first of them");
	Check(game.Stock == stock && game.Count("coin") == coins, "the story gives nothing");

	// the first automaton: now, not one that was already there
	const StoryView home{ { 0.0f, 5.0f, -20.0f }, { 0, 0, -1 } };
	game.Bots.emplace_back();
	Check(Run(story, game, home, 20.0f) == std::vector<std::string>{ "first_bot" }, "the first automaton bought");
	Game later = game;
	later.Told.erase("first_bot");
	story.Begin(later);
	Check(Run(story, later, home, 20.0f).empty(), "a game loaded with automatons says nothing of the first one");

	// what turns, turns behind the player's back
	for (PostInstance& p : game.Posts) p.Built = true;
	const StoryProp* watcher = story.FindProp("watcher");
	const float was = Story::YawOf(*watcher, game);
	const glm::vec2 square = PlanToWorld({ -1.0f, 170.0f });
	Run(story, game, { { square.x, 6.6f, square.y }, { 0, 0, -1 } }, 5.0f);
	Check(Story::YawOf(*watcher, game) == was, "it does not turn with the player in the square");
	Check(Run(story, game, home, 5.0f).empty() && Story::YawOf(*watcher, game) != was, "every charger built: it has turned, and nobody says so");
	const StoryProp *deep = story.FindProp("marks_deep"), *mark = story.FindProp("new_mark");
	Check(!Story::Shown(*deep, game) && !Story::Shown(*mark, game), "the deep marks and the new one are not there yet");
	game.Mine.Restored.insert("camara");
	Run(story, game, home, 1.0f);
	Check(Story::Shown(*deep, game), "the great chamber restored: the marks are found");

	// the end: a choice at the lighthouse, once there is nothing left to buy; either way, free, and it can be made again
	{
		Check(story.FindProp(story.Choice.At) != nullptr, "the choice has its place");
		for (const std::string& text : { story.Choice.Name, story.Choice.Before, story.Choice.Options[0].Label, story.Choice.Options[1].Label, story.Choice.Options[0].Line, story.Choice.Options[1].Line })
			Check(es["ui"].contains(text), "'" + text + "' has its Spanish");
		Check(!story.CanChoose(game) && !story.Choose(game, 0) && !game.Told.count("lit"), "no choice while there is work left");
		game.Told.insert("done");
		const auto had = game.Stock;
		const StoryProp *lamp = story.FindProp("lamp_lit"), *watching = story.FindProp("watching_lookout"), *nest = story.FindProp("nest_a");
		const glm::vec2 door = PlanToWorld({ 38.8f, 160.0f });
		const StoryChoice::Option* taken = story.Choose(game, 0);
		Check(taken && taken->Beat == "lit" && Story::Shown(*lamp, game) && !Story::Shown(*nest, game), "lit: the lamp burns");
		Check(!story.Choose(game, 0), "it is lit already");
		Run(story, game, { { door.x, 20.0f, door.y }, { 0, 0, -1 } }, 20.0f);
		Check(!Story::Shown(*watching, game), "nobody comes while one looks");
		Run(story, game, home, 20.0f);
		Check(Story::Shown(*watching, game), "the old ones come to look at the sea");
		taken = story.Choose(game, 1);
		Check(taken && taken->Beat == "peace" && !Story::Shown(*lamp, game) && Story::Shown(*nest, game), "in peace: the lamp is out, the crows are back");
		Check(story.Choose(game, 0) && !game.Told.count("peace"), "and lit again");
		Check(game.Stock == had, "neither end gives or takes anything");
	}

	// saved, and a save from before the story
	const std::string file = (std::filesystem::temp_directory_path() / "gb_incremental_story_save.json").string();
	SaveFile f;
	Check(SaveToFile(file, game, f, &error), error);
	Game loaded;
	loaded.Start(content, placements);
	Check(LoadFromFile(file, loaded).What == LoadResult::Status::Loaded && loaded.Told == game.Told, "the beats told come back");
	{
		std::ifstream old(file);
		nlohmann::json j = nlohmann::json::parse(old);
		old.close();
		for (auto it = j.begin(); it != j.end();) it = it.key() == "story" ? j.erase(it) : std::next(it);
		if (j.contains("blocks")) j["blocks"].erase("story");
		std::ofstream(file) << j.dump();
	}
	loaded.Start(content, placements);
	Check(LoadFromFile(file, loaded).What == LoadResult::Status::Loaded && loaded.Told.empty(), "a save from before the story loads");
	std::filesystem::remove(file);

	// a story that is wrong is refused whole
	const std::string bad = (std::filesystem::temp_directory_path() / "gb_incremental_story_bad.json").string();
	for (const char* text : { R"({"props": [], "beats": [{"id": "a", "look": ["nobody"]}]})", R"({"props": [], "beats": [{"id": "a"}]})",
		R"({"props": [{"id": "p", "model": "", "x": 0, "y": 0, "from": "none"}], "beats": []})", R"({"props": [], "beats": [{"id": "a", "when": "rain"}]})", R"({"props": [], "beats": [{"id": "a", "when": "chosen"}]})", "{" })
	{
		std::ofstream(bad) << text;
		const size_t count = story.Beats.size();
		Check(!story.Load(bad).empty() && story.Beats.size() == count, std::string("refused: ") + text);
	}
	std::filesystem::remove(bad);
	if (s_Failures == 0) std::printf("incremental_story: %zu things, %zu beats\n", story.Props.size(), story.Beats.size());
	return s_Failures == 0 ? 0 : 1;
}
