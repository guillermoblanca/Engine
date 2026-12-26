// The rounds (rounds.json; Rounds.cpp): when the island can be left, the lights a round gives, the tree of lamps and what each one brings, what a
// new round keeps and what it starts again, the marks on the wall, the way out by night, and that a saved game keeps it all and an older one loads.
#include "Arrival.h"
#include "Game.h"
#include "Hours.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Look.h"
#include "Save.h"
#include "Story.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}
	void BuildTo(Game& g, const std::string& last)
	{
		for (SiteInstance& s : g.Sites) { s.Built = true; if (s.Target->Id == last) return; }
	}
	void OpenHito(Game& g, const std::string& id)
	{
		HitoInstance& h = g.Hitos[static_cast<size_t>(g.HitoIndex(id))];
		h.Paid = h.Open = true;
	}
	void Finish(Game& g, int coins)
	{
		OpenHito(g, "hito1");
		for (SiteInstance& s : g.Sites) s.Built = true;
		g.CoinsEarned = coins;
	}
}

int GBTest_incremental_rounds(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	std::string error = content.Load(dir);
	Check(error.empty(), error);
	if (failures) return 1;
	Look look;
	error = LoadLook(dir, "real", look);
	Check(error.empty(), error);
	ApplyLookGround(look, content);
	const std::vector<Placement>& placements = content.Layout;
	const RoundsDef& def = content.Rounds;
	std::ifstream file(dir + "/lang/es.json");
	const nlohmann::json es = nlohmann::json::parse(file, nullptr, false);

	// ---- the data
	{
		int all = 0;
		for (const LampDef& d : def.Lamps)
		{
			all += d.Cost;
			Check(es["names"]["lamp"].contains(d.Id) && es["ui"].contains(d.Does), d.Id + " has its Spanish");
			Check(!d.Tools.empty() || !d.Tier.empty() || !d.Bots.empty() || d.Cap > 0 || !d.Built.empty() || d.Boxes || d.Zip || d.Skills || d.Beds > 0 || !d.Mine.empty(), d.Id + " gives something");
		}
		Check(def.Lamps.size() == 12 && all == 24, "twelve lamps, twenty-four lights");
		for (const std::string& b : def.Branches)
		{
			Check(es["names"]["lampBranch"].contains(b), b + " has its Spanish");
			Check(std::count_if(def.Lamps.begin(), def.Lamps.end(), [&](const LampDef& d) { return d.Branch == b; }) == 3, "three lamps in " + b);
		}
		for (const std::vector<std::string>* of : { &def.Stays, &def.Goes }) for (const std::string& w : *of) Check(es["ui"].contains(w), "'" + w + "' has its Spanish");
		Check(def.LightsFor(0.0) == 0 && def.LightsFor(def.PerLight) == 1 && def.LightsFor(4.0 * def.PerLight - 1.0) == 1 && def.LightsFor(13.4e6) == 4, "the lights go by the root of the coins: some four the first round");
		RoundsDef none;
		Check(none.Load(dir + "/nowhere").empty() && none.Lamps.empty(), "without the file there are no rounds");
	}

	// ---- when, and how many
	Game g;
	g.Start(content, placements);
	Check(!g.CanLeave() && g.GatherLights() == 0 && !g.NewRound(placements, {}), "with work left nobody leaves");
	Check(g.Stats().Sale == 1.0f && !g.LampSkills() && g.LampCap() == 0, "the first round is as it always was");
	Finish(g, 13400000);
	Check(g.CanLeave() && g.GatherLights() == 4 && g.GatherLights() == 0 && g.Rounds.Lights == 4, "with nothing left to buy its lights are gathered, once");
	Check(std::fabs(g.NextLight() - (25.0 * def.PerLight - 13400000.0)) < 1.0, "and it says how far the next one is");
	g.CoinsEarned = 15100000;
	Check(g.GatherLights() == 1 && g.Rounds.Lights == 5, "staying to earn more gives the next one, and only that");
	Check(!g.LampOpen("lamp_saw") && !g.BuyLamp("lamp_saw") && g.Rounds.Lights == 5, "a lamp waits for the one over it");
	Check(g.BuyLamp("lamp_axe") && !g.BuyLamp("lamp_axe") && g.BuyLamp("lamp_saw") && g.Rounds.Lights == 2 && !g.CanBuyLamp("lamp_copper"), "each is bought once, with lights");

	// ---- a new round
	g.Furniture.insert("furn_rug");
	g.Elders.Wrench = true;
	g.Elders.Awake.insert("tomeu");
	g.Fishing.Caught[content.Fishing.Fish.front().Id] = 3;
	g.Told = { "arrival", "mural", "new_mark", "done", "lit" };
	g.Stock["coin"] = 777;
	g.PerkLevel["dmg_arm"] = 5;
	g.Boxes.insert("forest_box");
	g.Mine.Restored.insert("entrada");
	g.Bots.emplace_back();
	Story story;
	error = story.Load(dir + "/" + look.Story);
	Check(error.empty(), error);
	Check(Story::Marks(g) == 1, "one mark at the end of the first round");
	// (every work that is no goal bought too, and a house kept open by an old save)
	for (const Economy::Linked& w : content.Econ.Works)
	{
		if (w.Kind == "tool") g.Owned.insert(w.Target);
		else if (w.Kind == "stall") g.Boxes.insert(w.Target);
		else if (w.Kind == "claywork") g.Clay.Works.insert(w.Target);
		else if (w.Kind == "mine") g.Mine.Works[w.Target] = 1;
		else if (w.Kind == "wheel") g.AutoLevel[w.Target] = 1;
		else if (w.Kind == "kiln") g.Clay.Built = true;
		else if (w.Kind == "zip") g.ZipBuilt = true;
		else if (w.Kind == "post") { for (PostInstance& p : g.Posts) p.Built = true; }
		else { g.Bots.emplace_back(); g.Bots.back().Kind = w.Target; }
	}
	for (SiteInstance& s : g.Sites) s.Held = s.Target->Works > 0;
	for (size_t i = 0; i < content.Econ.Works.size(); ++i) Check(g.WorkDone(static_cast<int>(i)), content.Econ.Works[i].Id + " is done before leaving");
	Game second = g;
	Check(second.NewRound(placements, story.Forget), "the round ends");
	{
		Check(second.WorksBuilt() == 0 && std::none_of(second.Sites.begin(), second.Sites.end(), [](const SiteInstance& s) { return s.Held; }), "no work and no house kept open is carried over");
		for (SiteInstance& s : second.Sites) if (s.Target->Id == "workbench") { s.Built = true; for (size_t i = 0; i < second.Sites.size(); ++i) Check(second.Sites[i].Target->Id != "house1" || !second.SiteOpen(static_cast<int>(i)), "the house's F1 asks for its works again"); s.Built = false; }
		Check(second.Rounds.Done == 1 && second.Rounds.Gathered == 0 && second.Rounds.Lights == 2 && second.Rounds.Coins == 15100000 && second.Rounds.Lamps == g.Rounds.Lamps, "the lights and the lamps stay");
		Check(second.Furniture == g.Furniture && second.Elders.Awake == g.Elders.Awake && second.Elders.Wrench && second.Fishing.Caught == g.Fishing.Caught, "the furniture, the old automatons and the fish stay");
		Check(second.Told == std::set<std::string>{ "arrival", "mural" }, "what was told stays told, but for the end");
		Check(Story::Marks(second) == 1, "its mark stays on the wall");
		Check(second.Count("coin") == 0 && second.PerkLevel.empty() && second.Boxes.empty() && second.Mine.Restored.empty() && second.Bots.empty() && second.CoinsEarned == 0, "the rest begins again");
		Check(std::none_of(second.Sites.begin(), second.Sites.end(), [](const SiteInstance& s) { return s.Built; }) && !second.HitoOpen("hito1"), "the island in ruins");
		Check(second.Owns("axe") && second.Owns("hand_saw") && !second.Owns("pick"), "but for what the lamps give");
		Check(std::fabs(second.Stats().Sale - 1.0f - def.Remembers) < 1e-5f, "what is sold pays more for the round done");
		Finish(second, 1000);
		second.Told.insert("new_mark");
		Check(Story::Marks(second) == 2, "and at its end there is one mark more");
		for (int k = 1; k <= 6; ++k)
			Check(std::count_if(story.Props.begin(), story.Props.end(), [&](const StoryProp& p) { return p.Mark == k; }) == 1, "the wall has room for six marks");
	}

	// ---- what each lamp brings
	const auto with = [&](std::initializer_list<const char*> lamps)
	{
		Game n;
		n.Start(content, placements);
		n.Rounds.Done = 1;
		for (const char* id : lamps) n.Rounds.Lamps.insert(id);
		n.Tick(0.01f);
		return n;
	};
	{
		Game n = with({ "lamp_axe", "lamp_copper" });
		const Tool* axe = content.Hand.FindTool("axe");
		Check(n.TierNow("axe") && n.TierNow("axe")->Id == "copper" && axe, "the axe comes made of copper");
		n.Owned.insert("pick");
		n.Tick(0.01f);
		Check(n.TierNow("pick") && n.TierNow("pick")->Id == "copper", "and the pick, once one has it");
		n.Tiers["axe"] = static_cast<int>(axe->Tiers.size());
		n.Tick(0.01f);
		Check(n.TierOf("axe") == static_cast<int>(axe->Tiers.size()), "a better tool is not made worse");
	}
	{
		Game n = with({ "lamp_mason", "lamp_feller" });
		Check(n.Bots.size() == 2 && n.BotCount("mason") == 1 && n.BotCount("feller") == 1, "a mason and a feller awake on arrival");
		n.Tick(0.01f);
		Check(n.Bots.size() == 2, "once a round");
		Game plain = with({});
		Check(n.BotCost("mason") == plain.BotCost("mason") && n.BotCap("mason") == plain.BotCap("mason") + 1, "out of the price and over the number");
		for (int i = 0; i < 6000; ++i) n.Tick(0.1f);
		Check(n.BotEarned > 0 && n.Count("coin") > 0 && n.BotFelled > 0, "they work before there is a workbench");
		Check(with({ "lamp_crowd" }).BotCap("porter") == plain.BotCap("porter") + 1 && with({ "lamp_crowd" }).BotCap("sawyer") == plain.BotCap("sawyer"), "one more of each trade of the paths");
		Check(plain.SkillOpen("whistle") == false && with({ "lamp_skills" }).SkillOpen("whistle"), "the skills from the first day");
	}
	{
		Game n = with({ "lamp_chutes", "lamp_works", "lamp_flume", "lamp_beds", "lamp_mine" });
		Check(!n.Built("log_chute") && n.Boxes.empty(), "nothing before its hour");
		BuildTo(n, "workbench");
		n.Tick(0.01f);
		Check(n.Built("log_chute") && n.Built("plank_chute") && n.CurrentSite() && n.CurrentSite()->Target->Id == "stone_bench" && n.CanPin("house1"), "the chutes stand with the workbench, and the works go on after them");
		BuildTo(n, "house2");
		n.Tick(0.01f);
		Check(n.Built("stone_chute") && n.Built("water_saw") && !n.Built("planer"), "the water works with the stone walls");
		OpenHito(n, "hito1");
		n.Tick(0.01f);
		Check(n.Built("log_flume"), "the flume with the forest");
		Check(std::count_if(n.Beds.begin(), n.Beds.end(), [](const BedInstance& b) { return b.Owned; }) == 4, "four beds dug");
		BuildTo(n, "house4");
		n.Tick(0.01f);
		Check(n.MineOpen() && n.Mine.Restored.count("galeria") && !n.Mine.Restored.count("camara"), "the first stretches of the mine");
		Check(n.Boxes.count("forest_box") == 1, "the sale boxes");
		content.Rides.There = true;
		n.Tick(0.01f);
		Check(n.ZipBuilt, "the cable");
	}

	// ---- saved
	{
		Game s = second;
		s.Rounds.Lamps.insert("lamp_mason");
		s.Tick(0.01f);
		Game loaded;
		loaded.Start(content, placements);
		Check(LoadFromText(loaded, SaveToText(s, SaveFile{})).What == LoadResult::Status::Loaded, "it loads");
		Check(loaded.Rounds.Done == s.Rounds.Done && loaded.Rounds.Lights == s.Rounds.Lights && loaded.Rounds.Gathered == s.Rounds.Gathered && loaded.Rounds.Lamps == s.Rounds.Lamps && loaded.Rounds.Coins == s.Rounds.Coins, "with its rounds");
		loaded.Tick(0.01f);
		Check(loaded.Bots.size() == s.Bots.size(), "the automaton of a lamp does not come twice");
		nlohmann::json j = nlohmann::json::parse(SaveToText(g, SaveFile{}));
		Check(j.contains("rounds"), "the block is there");
		j.erase("rounds");
		loaded.Start(content, placements);
		Check(LoadFromText(loaded, j.dump()).What == LoadResult::Status::Loaded && loaded.Rounds.Done == 0 && loaded.Told.count("lit"), "a game from before the rounds loads");
		Check(loaded.CanLeave() && loaded.GatherLights() == 5, "and if its lighthouse was lit, it can be left");
	}

	// ---- the way out
	{
		Arrival a;
		error = a.Read(dir + "/" + look.Story);
		Check(error.empty() && a.LeaveSeconds > 0.0f && !a.AgainLines.empty(), "the story has its way out and its second arrival " + error);
		for (const std::vector<Arrival::Said>* lines : { &a.AgainLines, &a.LeaveLines }) for (const Arrival::Said& l : *lines) Check(es["ui"].contains(l.Line), "'" + l.Line + "' has its Spanish");
		Check(es["ui"].contains(a.AgainLanded), "the second landing has its Spanish");
		const Arrival::Pose from = a.Leaving(0.0f), berth = a.At(a.Seconds), to = a.Leaving(a.LeaveSeconds);
		Check(glm::length(from.At - berth.At) < 0.2f && glm::length(to.At - berth.At) > 25.0f, "it goes from the berth out to the sea");
		float worst = 0.0f;
		for (float t = 3.0f; t < a.LeaveSeconds; t += 0.25f)
		{
			const Arrival::Pose p = a.Leaving(t), q = a.Leaving(t + 0.1f);
			const glm::vec2 d = q.At - p.At;
			if (glm::length(d) > 0.05f) worst = std::max(worst, std::fabs(std::remainder(std::atan2(d.x, d.y) - p.Yaw, 6.2831853f)));
		}
		Check(worst < 0.5f, "with its bow first");
		Check(Arrival::Black(0.0f, a.LeaveSeconds) == 1.0f && Arrival::Black(a.LeaveSeconds, a.LeaveSeconds) == 1.0f && Arrival::Black(10.0f, a.LeaveSeconds) == 0.0f, "black at both ends");
		Check(InHours(23.0f, def.Leave) && InHours(2.0f, def.Leave) && !InHours(12.0f, def.Leave), "by night");
		for (const glm::vec4& s : a.Sit)
		{
			const glm::vec2 at(s.x, s.y);   // (the decks are in the plan)
			Check(std::any_of(look.Decks.begin(), look.Decks.end(), [&](const Look::Deck& d) { return at.x > d.Min.x + 0.2f && at.x < d.Max.x - 0.2f && at.y > d.Min.y + 0.2f && at.y < d.Max.y - 0.2f; }), "each automaton sits on the dock");
		}
	}
	if (!failures) std::printf("incremental_rounds: %zu lamps\n", def.Lamps.size());
	return failures ? 1 : 0;
}
