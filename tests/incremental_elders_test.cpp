// The old automatons mended (elders.json; Elders.cpp): the wrench, the parts and their price, what each one gives, the order loaded alone, and
// that a saved game keeps them and an older one loads without.
#include "Game.h"
#include "Look.h"
#include "Save.h"
#include "Story.h"
#include <cmath>
#include <cstdio>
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
		const int h = g.HitoIndex(id);
		Check(h >= 0, "there is a " + id);
		if (h >= 0) g.Hitos[static_cast<size_t>(h)].Paid = g.Hitos[static_cast<size_t>(h)].Open = true;
	}
	int SiteOf(const Game& g, const std::string& element)
	{
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.Sites[i].Def->Id == element) return static_cast<int>(i);
		return -1;
	}
	void Give(Game& g, const std::map<std::string, int>& cost) { for (const auto& [r, n] : cost) g.Stock[r] += n; }
	void Wake(Game& g, const std::string& id) { g.Elders.Awake.insert(id); }
}

int GBTest_incremental_elders(int, char**)
{
	Content content;
	std::string error = content.Load(DefaultContentDir());
	Check(error.empty(), error);
	if (failures) return 1;
	const EldersDef& all = content.Elders;
	Check(all.List.size() == 5 && !all.There, "five of them, there only when the look has them");
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "house5");
		OpenHito(g, "hito1");
		Check(!g.WrenchOpen() && !g.PartLies(0), "without the look: neither the wrench nor the parts");
	}
	content.Elders.There = true;

	// ---- the props they are, in the story
	{
		Story story;
		error = story.Load(DefaultContentDir() + "/story.json");
		Check(error.empty(), error);
		for (const ElderDef& e : all.List) Check(story.FindProp(e.Prop) != nullptr, e.Id + " sits somewhere: " + e.Prop);
	}
	// ---- the wrench, a part, the price
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "house3");
		const int bench = SiteOf(g, "workbench"), other = SiteOf(g, "better_saw_bench");
		Give(g, all.WrenchCost);
		Check(!g.WrenchAt(bench) && !g.PartLies(0), "nothing before hito 1");
		OpenHito(g, "hito1");
		Check(g.WrenchAt(bench) && !g.WrenchAt(other) && !g.MakeWrench(other), "then the wrench, at the workbench alone");
		Give(g, all.List[0].Cost);
		Check(!g.CanMend(0), "without it nothing is mended");
		Check(g.MakeWrench(bench) && !g.WrenchOpen() && !g.MakeWrench(bench), "made once");
		Check(g.Count("coin") == all.List[0].Cost.at("coin"), "and paid");
		Check(!g.CanMend(0) && g.PartLies(0) && g.TakePart(0) && !g.TakePart(0), "it lacks a part, taken once");
		const int last = all.Find("margalida");
		Check(last >= 0 && !g.PartLies(last), "the keeper waits for the way to the lighthouse");
		g.Stock["native_copper"] -= 1;
		Check(!g.Mend(0), "one copper short");
		g.Me().Carried["native_copper"] = 1;
		Check(g.Mend(0) && g.ElderAwake(0) && g.Count("coin") == 0 && g.Count("native_copper") == 0 && !g.Me().Carried.count("native_copper"), "mended, with what is in the arms too");
		Check(!g.Mend(0), "for good");
	}
	// ---- the smith: the coins of a tier, not its copper
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "house1");
		g.Owned.insert("axe");
		const ToolTier& stone = *g.NextTier("axe");
		Give(g, stone.Cost);
		Check(g.TierCost(stone) == stone.Cost, "the price as ever without the smith");
		Wake(g, "tomeu");
		const int coins = stone.Cost.at("coin");
		Check(g.Remake("axe", SiteOf(g, "workbench")) && g.Count("coin") == coins - static_cast<int>(coins * 0.75 + 0.5) && g.Count("stone") == 0, "a quarter less in coins, the same stone");
	}
	// ---- the woodsman: a pine is back sooner
	{
		float back[2] = {};
		for (int k = 0; k < 2; ++k)
		{
			Game g;
			g.Start(content, content.Layout);
			if (k == 1) Wake(g, "biel");
			int pine = -1;
			for (size_t i = 0; i < g.Nodes.size() && pine < 0; ++i) if (g.Nodes[i].Element == "pine") pine = static_cast<int>(i);
			g.ToStump(pine);
			while (g.Nodes[static_cast<size_t>(pine)].State != NodeState::Standing && back[k] < 600.0f) { g.Tick(0.1f); back[k] += 0.1f; }
		}
		std::printf("a pine is back in %.1f s, %.1f with the woodsman\n", back[0], back[1]);
		Check(std::fabs(back[0] / back[1] - 1.6f) < 0.02f, "1.6 times as fast");
	}
	// ---- the lookout: the whistle twice as long, and it still ends before the next
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "house2");
		Wake(g, "nofre");
		Check(g.UseSkill("whistle") && std::fabs(g.SkillLeft("whistle") - 40.0f) < 0.01f, "40 s");
		for (int i = 0; i < 410; ++i) g.Tick(0.1f);
		Check(g.SkillLeft("whistle") == 0.0f && g.SkillWait("whistle") > 0.0f, "then the wait");
	}
	// ---- the porter of the dock: the order out of the stock, never out of the arms, and never what the goal needs
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "house2");
		g.Data = &content;
		content.Hours.HasBoard = true;
		g.Hours.InPort = true;
		g.Hours.Resource = "log";
		g.Hours.Count = 4;
		g.Hours.Given = 0;
		g.DayTime = 0.3f * content.Hand.Day.Length();
		g.Hours.InPort = true;
		g.Me().CarriedLogs = 2;
		g.Stock["log"] = 3;
		for (int i = 0; i < 100; ++i) g.Tick(0.1f);
		Check(g.Hours.Given == 0, "nobody loads it without her");
		Wake(g, "xisca");
		const long long mine = g.SoldByYou;
		for (int i = 0; i < 400; ++i) g.Tick(0.1f);
		Check(g.Hours.Given == 3 && g.Me().CarriedLogs == 2 && g.Count("log") == 0, "the three of the pile, not those in the arms");
		Check(g.Elders.Loaded == 3 && g.Elders.Filled == 0 && g.Elders.Coins > 0 && g.SoldByYou == mine, "paid, and not counted as sold by hand");
		g.Stock["log"] = 5;
		for (int i = 0; i < 200; ++i) g.Tick(0.1f);
		Check(g.Hours.Done() && g.Count("log") == 4 && g.Elders.Filled == 1, "one more fills it, and the rest stays");
	}
	// ---- the keeper of the light: longer and better while away
	{
		long long coins[2] = {};
		for (int k = 0; k < 2; ++k)
		{
			Game g;
			g.Start(content, content.Layout);
			if (k == 1) Wake(g, "margalida");
			SaveFile file;
			file.SavedAt = 1000.0;
			for (int i = 0; i <= 60; ++i) file.Income.Mark(10.0f * static_cast<float>(i), 100LL * i);
			const AwaySummary a = ApplyAway(g, file, 1000.0 + 20.0 * 3600.0);
			coins[k] = a.Coins;
			Check(std::fabs(a.CountedSeconds - (k ? 12.0 : 8.0) * 3600.0) < 1.0, k ? "twelve hours count" : "eight hours count");
		}
		Check(coins[0] > 0 && std::fabs(static_cast<double>(coins[1]) / static_cast<double>(coins[0]) - 1.875) < 0.01, "12 h at 75 % against 8 h at 60 %");
	}
	// ---- saved and read back; an older save has none
	{
		Game g;
		g.Start(content, content.Layout);
		SaveFile file;
		const std::string before = SaveToText(g, file);
		g.Elders.Wrench = true;
		g.Elders.Parts = { "tomeu", "biel" };
		g.Elders.Awake = { "tomeu" };
		g.Elders.Filled = 2;
		const std::string text = SaveToText(g, file);
		Game back;
		back.Start(content, content.Layout);
		Check(LoadFromText(back, text).What == LoadResult::Status::Loaded && back.Elders.Wrench && back.Elders.Parts == g.Elders.Parts && back.Elders.Awake == g.Elders.Awake && back.Elders.Filled == 2, "the save keeps them");
		std::string old = before;
		const size_t at = old.find("\"elders\"");
		Check(at != std::string::npos, "they have their block");
		if (at != std::string::npos) old.replace(at, 8, "\"olders\"");
		Game older;
		older.Start(content, content.Layout);
		Check(LoadFromText(older, old).What == LoadResult::Status::Loaded && !older.Elders.Wrench && older.Elders.Awake.empty(), "a save from before them loads, with none");
	}
	if (failures == 0) std::printf("incremental_elders: ok\n");
	return failures == 0 ? 0 : 1;
}
