// A shared game (Coop.h, Orders.h, Net.h): the code; that every action says its order and the order does the same on another copy; a host and two
// guests playing over a line that is late and loses what may be lost; who is let in; rubbish; and the same over real sockets on this machine.
#include "Coop.h"
#include "IncrementalData.h"
#include "Net.h"
#include "Save.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}

	// An island well under way, with everything open, so that every action has something to do.
	void Rich(Game& g, const Content& content)
	{
		for (SiteInstance& s : g.Sites) s.Built = true;
		for (HitoInstance& h : g.Hitos) h.Paid = h.Open = true;
		for (const Tool& t : content.Hand.Tools) g.Owned.insert(t.Id);
		for (const auto& [r, price] : content.Econ.SalePrices) g.Stock[r] = 5000;
		for (const char* r : { "coin", "log", "plank", "stone", "clay", "tile", "copper", "flint", "seed" }) g.Stock[r] = r == std::string("coin") ? 900000000 : 5000;
		for (const MineDef::Work& w : content.Mine.Works) if (w.Id != "drill") g.Mine.Works[w.Id] = 1;
		for (const MineDef::Section& s : content.Mine.Sections) if (&s != &content.Mine.Sections.back()) g.Mine.Restored.insert(s.Id);
		for (auto& pile : g.Mine.Piles) pile = { { "malachite", 30 } };
		g.HireMiners();
		g.Elders.Wrench = true;
	}

	std::string Differs(const Game& a, const Game& b)
	{
		const auto x = ShareBlocks(a), y = ShareBlocks(b);
		std::string out;
		for (const auto& [name, text] : x) if (y.at(name) != text) out += name + " ";
		return out;
	}

	// A line between a host and its guests that takes `Late` seconds and loses some of what may be lost.
	struct Pipe
	{
		struct Sent { float At; int From, To; std::string Bytes; };
		CoopHost* Host = nullptr;
		std::vector<std::unique_ptr<CoopGuest>*> Guests;
		std::vector<Sent> Way;
		float Clock = 0.0f, Late = 0.06f, Loses = 0.1f;
		std::mt19937 Dice{ 7 };
		size_t Bytes = 0;
		void Take(CoopSide& side, int me)
		{
			std::uniform_real_distribution<float> roll(0.0f, 1.0f);
			for (CoopPacket& p : side.Out)
			{
				Bytes += p.Bytes.size();
				if (!p.Reliable && roll(Dice) < Loses) continue;
				Way.push_back({ Clock + (p.Reliable ? Late : Late * (0.5f + roll(Dice))), me, p.To, std::move(p.Bytes) });
			}
			side.Out.clear();
			side.Cut.clear();
		}
		void Step(float dt)
		{
			Clock += dt;
			Take(*Host, 0);
			for (size_t i = 0; i < Guests.size(); ++i) if (*Guests[i]) Take(**Guests[i], static_cast<int>(i) + 1);
			std::vector<Sent> later, now;
			for (Sent& s : Way) (s.At <= Clock ? now : later).push_back(std::move(s));
			Way = std::move(later);
			for (const Sent& s : now)
			{
				if (s.From == 0) { if (*Guests[static_cast<size_t>(s.To - 1)]) (*Guests[static_cast<size_t>(s.To - 1)])->Receive(0, s.Bytes); }
				else Host->Receive(s.From, s.Bytes);
			}
		}
	};
}

int GBTest_incremental_coop(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	const std::string error = content.Load(dir);
	Check(error.empty(), error);
	if (failures) return 1;
	content.Elders.There = content.Clay.There = content.Rides.There = content.Village.There = true;
	if (content.Rides.Posts.empty()) content.Rides.Posts.resize(2);
	if (content.Hours.Lanterns.empty()) content.Hours.Lanterns = { { 1.0f, 2.0f }, { 5.0f, 2.0f } };
	Game blank;
	blank.Start(content, content.Layout);

	// ---- the code
	{
		const Invite a{ 0x5DB8D822u, 0xC0A8010Fu, 27315, 0xDEADBEEFu };
		const std::string code = a.Code();
		Invite b;
		Check(code.size() == 27 && Invite::Read(code, b) && a == b, "a code reads back: " + code);
		std::string by = " ";
		for (const char c : code) by += c == '-' ? ' ' : c == '0' ? 'o' : c == '1' ? 'l' : static_cast<char>(std::tolower(c));
		Check(Invite::Read(by + "\n", b) && a == b, "written by hand too");
		int missed = 0;
		for (size_t i = 0; i < code.size(); ++i) { std::string wrong = code; if (wrong[i] == '-') continue; wrong[i] = wrong[i] == 'A' ? 'B' : 'A'; if (Invite::Read(wrong, b)) ++missed; }
		Check(missed <= 1 && !Invite::Read("", b) && !Invite::Read(code.substr(1), b) && !Invite::Read(code + "A", b), "a letter wrong is seen");
	}
	Check(ContentMark(dir) == ContentMark(dir) && ContentMark(dir) != 14695981039346656037ull, "the data have their mark");

	// ---- every action says its order, and the order does the same on another copy
	{
		using Act = std::function<void(Game&)>;
		const auto node = [&](const Game& g, auto good) { for (size_t i = 0; i < g.Nodes.size(); ++i) if (good(static_cast<int>(i))) return static_cast<int>(i); return 0; };
		const auto site = [&](const Game& g, auto good) { for (size_t i = 0; i < g.Sites.size(); ++i) if (good(static_cast<int>(i))) return static_cast<int>(i); return 0; };
		const auto tree = [&](Game& g) { return node(g, [&](int i) { return g.CanStrike(i) && g.Nodes[static_cast<size_t>(i)].Element.rfind("pine", 0) == 0; }); };
		const auto felled = [&](Game& g) { StrikeResult r; const int i = tree(g); g.Fell(i, 0, r); g.Nodes[static_cast<size_t>(i)].State = NodeState::Fallen; return i; };
		struct Case { const char* Name; Act Before, Do; };
		const Act none = [](Game&) {};
		int target = 0;
		const std::vector<Case> cases
		{
			{ "strike", none, [&](Game& g) { g.Strike(tree(g), 0.9f, 1.3f, 0.5f, { 0.2f, 0.7f, true }); } },
			{ "saw", [&](Game& g) { g.Me().ToolId = "hand_saw"; target = felled(g); }, [&](Game& g) { g.Saw(target, 0.0f, 1.5f); } },
			{ "pry", [&](Game& g) { g.Me().ToolId = "pick"; target = node(g, [&](int i) { return g.CanStrike(i) && g.Nodes[static_cast<size_t>(i)].Rule->Yield.count("stone") > 0; }); g.Me().Crack = { false, target, 50 }; }, [&](Game& g) { g.Pry(false, target, 0.4f, { 0.1f, 0.2f }); } },
			{ "sweep", [](Game& g) { g.Rounds.Lamps.insert("lamp_skills"); }, [&](Game& g) { g.Sweep(false, g.Nodes[static_cast<size_t>(tree(g))].At + glm::vec2(0.5f), { 0.6f, 0.8f }); } },
			{ "skill", [](Game& g) { g.Rounds.Lamps.insert("lamp_skills"); }, [](Game& g) { g.UseSkill("whistle"); } },
			{ "select", none, [](Game& g) { g.Select("pick"); } },
			{ "light", none, [](Game& g) { g.ToggleLight(); } },
			{ "pickUp", [&](Game& g) { target = felled(g); }, [&](Game& g) { g.PickUp(target); } },
			{ "drop", [](Game& g) { g.Me().CarriedLogs = 1; }, [](Game& g) { g.Drop(); } },
			{ "eat", none, [](Game& g) { g.Eat(g.EatChoice()); } },
			{ "landFish", none, [&](Game& g) { g.LandFish(content.Fishing.Fish.front().Id); } },
			{ "deliver", [&](Game& g) { g.Sites[1].Built = false; }, [&](Game& g) { g.Deliver(1); } },
			{ "place", [&](Game& g) { target = site(g, [&](int i) { return g.Sites[static_cast<size_t>(i)].Target->Placed; }); }, [&](Game& g) { g.Place(target, { 12.5f, -7.25f }, 1.5f); } },
			{ "craft", [&](Game& g) { for (const Tool& t : content.Hand.Tools) if (t.Id == "crosscut_saw" || t.Id == "axe" || t.Id == "pick") g.Owned.erase(t.Id); }, [&](Game& g) { const int s = site(g, [&](int i) { return !g.CraftableAt(i).empty(); }); g.Craft(g.CraftableAt(s), s); } },
			{ "remake", [](Game& g) { g.Me().ToolId = "axe"; }, [&](Game& g) { const int s = site(g, [&](int i) { return !g.RemakeAt(i).empty(); }); g.Remake(g.RemakeAt(s), s); } },
			{ "cut", none, [&](Game& g) { g.Cut(site(g, [&](int i) { return g.CanCut(i); }), 0.5f); } },
			{ "queue", none, [&](Game& g) { g.Queue("plank", 7); } },
			{ "chute", [](Game& g) { g.Me().CarriedLogs = 2; }, [&](Game& g) { g.Chute(site(g, [&](int i) { return g.CanChute(i); })); } },
			{ "flume", [](Game& g) { g.Me().CarriedLogs = 2; }, [&](Game& g) { g.Flume(site(g, [&](int i) { return g.CanFlume(i); })); } },
			{ "pushFloating", [](Game& g) { g.Floating = { 0.6f * g.Data->Hand.Flume.Seconds, 0.59f * g.Data->Hand.Flume.Seconds }; }, [](Game& g) { g.PushFloating(0.4f, 0.02f); } },
			{ "payHito", [](Game& g) { g.Hitos.back().Paid = g.Hitos.back().Open = false; g.Sites.back().Built = true; }, [](Game& g) { g.PayHito(static_cast<int>(g.Hitos.size()) - 1); } },
			{ "sell", [](Game& g) { g.Me().Carried["stone"] = 3; }, [&](Game& g) { g.Sell(0.3f, 0.6f, true, &content.Econ.Stalls.front()); } },
			{ "buyStall", none, [&](Game& g) { for (const Economy::Stall& s : content.Econ.Stalls) if (g.StallOffered(s.Element)) { g.BuyStall(s.Element); return; } g.BuyStall("none"); } },
			{ "buy", none, [&](Game& g) { for (const Perk& p : content.Hand.Perks) if (g.Offer(p.Id).Affordable) { g.Buy(p.Id); return; } } },
			{ "buyBot", none, [](Game& g) { g.BuyBot("porter"); } },
			{ "pin", [](Game& g) { g.Sites[1].Built = false; }, [](Game& g) { g.Pin(g.Sites[1].Target->Id); } },
			{ "trade", none, [](Game& g) { g.ChooseTrade("stone"); } },
			{ "buyPost", none, [](Game& g) { g.BuyPost(0); } },
			{ "upgradeAuto", none, [&](Game& g) { for (const Hands::Recipe& r : content.Hand.AutoRecipes) if (g.CanUpgradeAuto(r.Goal)) { g.UpgradeAuto(r.Goal); return; } } },
			{ "buyFurniture", none, [&](Game& g) { for (const Hands::Furniture& f : content.Hand.FurnitureList) if (g.OfferFurniture(f.Id).Affordable) { g.BuyFurniture(f.Id); return; } } },
			{ "buyZip", none, [](Game& g) { g.BuyZip(); } },
			{ "wait", none, [](Game& g) { g.Wait(Together::Bed); } },
			{ "sleep", [](Game& g) { g.Acting = 0; g.NightBase = 500.0; g.Players[1].Waits = Together::Bed; }, [](Game& g) { g.Sleep(); } },
			{ "setSail", [](Game& g) { g.Acting = 0; g.CoinsEarned = 2000000000; for (const Perk& p : g.Data->Hand.Perks) g.PerkLevel[p.Id] = 1; g.Players[1].Waits = Together::Boat; }, [](Game& g) { g.SetSail(); } },
			{ "cook", [&](Game& g) { for (const Hands::Furniture& f : content.Hand.FurnitureList) g.Furniture.insert(f.Id); }, [](Game& g) { g.Cook(); } },
			{ "buyBed", none, [](Game& g) { g.BuyBed(0); } },
			{ "sow", [](Game& g) { g.Beds[0].Owned = true; }, [](Game& g) { g.Sow(0); } },
			{ "cycleChoice", [](Game& g) { g.Beds[0].Owned = true; }, [](Game& g) { g.CycleChoice(0, -1); } },
			{ "harvest", [&](Game& g) { g.Beds[0].Owned = true; g.Beds[0].Crop = content.Hand.Garden.Crops.front().Id; g.Beds[0].Ready = 3; }, [](Game& g) { g.Harvest(0); } },
			{ "reapBeds", [&](Game& g) { for (BedInstance& b : g.Beds) { b.Owned = true; b.Crop = content.Hand.Garden.Crops.front().Id; b.Ready = 2; } }, [](Game& g) { g.ReapBeds(0); } },
			{ "useBed", none, [](Game& g) { g.UseBed(0); } },
			{ "strikeVein", [](Game& g) { g.Me().ToolId = "pick"; }, [](Game& g) { for (int v = 0; v < static_cast<int>(g.Mine.Health.size()); ++v) if (g.VeinOpen(v)) { g.StrikeVein(v, 0.5f, 1.2f); return; } } },
			{ "buyMineWork", none, [](Game& g) { g.BuyMineWork("drill"); } },
			{ "restore", none, [&](Game& g) { g.Restore(static_cast<int>(content.Mine.Sections.size()) - 1); } },
			{ "setRoute", [](Game& g) { g.Mine.Train.S = g.Data->Mine.TipS; g.Mine.Works.erase("wagon"); }, [](Game& g) { g.SetRoute(1); } },
			{ "ringBell", none, [](Game& g) { g.RingBell(0); } },
			{ "loadTrain", [](Game& g) { g.Me().Carried["malachite"] = 2; }, [](Game& g) { g.LoadTrain(); } },
			{ "takeFromPile", none, [](Game& g) { g.TakeFromPile(0); } },
			{ "tipArms", [](Game& g) { g.Me().Carried["malachite"] = 2; }, [](Game& g) { g.TipArms(); } },
			{ "board", none, [](Game& g) { g.Board(true); } },
			{ "drive", [](Game& g) { g.Board(true); }, [](Game& g) { g.Drive(0.75f); } },
			{ "lightLantern", [](Game& g) { while (!g.LanternTime()) g.DayTime = std::fmod(g.DayTime + 10.0f, g.Data->Hand.Day.Length()); }, [](Game& g) { for (int i = 0; i < static_cast<int>(g.Hours.Lit.size()); ++i) if (g.CanLight(i)) { g.LightLantern(i); return; } g.LightLantern(0); } },
			{ "giveOrder", [](Game& g) { g.Hours.InPort = true; g.Hours.Resource = "stone"; g.Hours.Count = 20; g.Hours.Given = 0; }, [](Game& g) { g.GiveOrder(); } },
			{ "makeWrench", [](Game& g) { g.Elders.Wrench = false; }, [&](Game& g) { g.MakeWrench(site(g, [&](int i) { return g.WrenchAt(i); })); } },
			{ "takePart", none, [&](Game& g) { for (int i = 0; i < static_cast<int>(content.Elders.List.size()); ++i) if (g.PartLies(i)) { g.TakePart(i); return; } g.TakePart(0); } },
			{ "mend", [&](Game& g) { for (const ElderDef& e : content.Elders.List) g.Elders.Parts.insert(e.Id); }, [&](Game& g) { for (int i = 0; i < static_cast<int>(content.Elders.List.size()); ++i) if (g.CanMend(i)) { g.Mend(i); return; } g.Mend(0); } },
			{ "rebuildKiln", none, [](Game& g) { g.RebuildKiln(); } },
			{ "loadKiln", [](Game& g) { g.Clay.Built = true; }, [](Game& g) { g.LoadKiln(); } },
			{ "lightKiln", [](Game& g) { g.Clay.Built = true; g.Clay.Loaded = 12; }, [](Game& g) { g.LightKiln(); } },
			{ "openKiln", [](Game& g) { g.Clay.Built = true; g.Clay.Ready = 12; g.Clay.Cooling = 9.0f; }, [](Game& g) { g.OpenKiln(); } },
			{ "takeTiles", [](Game& g) { g.Clay.Built = true; g.Clay.Ready = 12; }, [](Game& g) { g.TakeTiles(); } },
			{ "buildClayWork", [](Game& g) { g.Clay.Built = true; }, [](Game& g) { g.BuildClayWork(); } },
			{ "cycleDesign", none, [](Game& g) { g.CycleDesign(); } },
			{ "carve", none, [](Game& g) { g.Carve(); } },
			{ "restoreVillage", [](Game& g) { g.Rounds.Done = 5; }, [](Game& g) { g.RestoreVillage("fountain"); } },
			{ "drink", [](Game& g) { g.Village.Back.insert("fountain"); }, [](Game& g) { g.Drink(); } },
			{ "cycleForge", [](Game& g) { g.Village.Back.insert("forge"); }, [](Game& g) { g.CycleForge(); } },
			{ "forge", [](Game& g) { g.Village.Back.insert("forge"); g.Stock["native_copper"] = 9; }, [](Game& g) { g.Forge(); } },
			{ "sellMarket", [](Game& g) { g.Village.Back.insert("market"); g.Village.Market.Resource = "stone"; g.Village.Market.Count = 20; }, [](Game& g) { g.SellMarket(); } },
			{ "giveErrand", [](Game& g) { g.Village.Back.insert("neighbour"); g.Village.Errand.Resource = "stone"; g.Village.Errand.Count = 20; }, [](Game& g) { g.GiveErrand(); } },
			{ "gatherLights", [](Game& g) { g.CoinsEarned = 2000000000; for (const Perk& p : g.Data->Hand.Perks) g.PerkLevel[p.Id] = 1; }, [](Game& g) { g.GatherLights(); } },
			{ "buyLamp", [](Game& g) { g.Rounds.Lights = 99; }, [&](Game& g) { for (const auto& l : content.Rounds.Lamps) if (g.CanBuyLamp(l.Id)) { g.BuyLamp(l.Id); return; } } },
			{ "tell", none, [](Game& g) { g.Tell("a_beat"); } },
			{ "used", none, [](Game& g) { g.FirstUse("fishing"); } },
		};
		std::set<std::string> tried;
		std::string idle;
		for (const Case& c : cases)
		{
			tried.insert(c.Name);
			Game a = blank;
			Rich(a, content);
			a.Join("Ana");
			a.Acting = 1;
			c.Before(a);
			Game b = a;
			const Game before = a;
			std::vector<Order> said;
			a.OnOrder = [&](const Order& o) { said.push_back(o); };
			c.Do(a);
			Check(said.size() == 1 && said[0].What == c.Name && said[0].Player == a.Acting, std::string("it says its order, once: ") + c.Name + " (" + std::to_string(said.size()) + ")");
			if (said.empty()) continue;
			Order read;
			Check(Orders::FromText(Orders::ToText(said[0]), read), std::string("the order is read back: ") + c.Name);
			const int who = read.Player = a.Acting;
			b.Acting = 0;
			b.OnOrder = [&](const Order&) { Check(false, "an order done says nothing"); };
			Check(Orders::Do(b, read) && b.Acting == 0 && b.OrderDepth == 0, std::string("and done: ") + c.Name);
			b.Acting = who;
			Check(Differs(a, b).empty(), std::string("with the same end: ") + c.Name + " differs in " + Differs(a, b));
			if (Differs(a, before).empty()) idle += std::string(c.Name) + " ";
		}
		for (const std::string& name : Orders::All()) Check(tried.count(name) > 0, "an order this test does not do: " + name);
		std::printf("orders: %zu; these did nothing here: %s\n", tried.size(), idle.c_str());
		Check(std::count(idle.begin(), idle.end(), ' ') <= 3, "nearly all of them do something: " + idle);
	}

	// ---- a state goes over whole
	{
		Game a = blank;
		Rich(a, content);
		for (const char* kind : { "porter", "feller", "mason", "sawyer" }) for (int k = 0; k < 2; ++k) a.BuyBot(kind);
		a.Host().Name = "Guille";
		a.Join("Ana");
		for (int k = 0; k < 600; ++k) a.Tick(0.05f);
		Game b = blank;
		std::vector<std::string> warnings;
		using Clock = std::chrono::steady_clock;
		const auto t0 = Clock::now();
		const auto blocks = ShareBlocks(a);
		const auto t1 = Clock::now();
		const bool read = LoadShared(b, blocks, &warnings);
		Check(b.Host().Name == a.Host().Name, "with the name of the host");
		Check(read && warnings.empty(), "a state is read" + (warnings.empty() ? std::string() : ": " + warnings.front()));
		const auto t2 = Clock::now();
		size_t bytes = 0;
		for (const auto& [n, t] : blocks) bytes += t.size();
		std::printf("a state: %zu KB, %.1f ms to write, %.1f ms to read\n", bytes / 1024, std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(t2 - t1).count());
		Check(Differs(a, b).empty(), "and it is the same: differs in " + Differs(a, b));
		for (int k = 0; k < 60; ++k) { a.Tick(0.05f); b.Tick(0.05f); }
		Check(a.Count("coin") == b.Count("coin") && glm::length(a.Bots[0].At - b.Bots[0].At) < 0.5f, "and goes on the same");
	}

	// ---- a host and two guests
	{
		Game hostGame = blank, anaGame = blank, bielGame = blank;
		Rich(hostGame, content);
		hostGame.Stock["coin"] = 50000;
		for (const char* kind : { "porter", "feller", "mason" }) hostGame.BuyBot(kind);
		CoopHost host(hostGame, 42, 1234);
		auto ana = std::make_unique<CoopGuest>(anaGame, blank, 42, 1234, "Ana"), biel = std::make_unique<CoopGuest>(bielGame, blank, 42, 1234, " Ana\n");
		Pipe pipe;
		pipe.Host = &host;
		pipe.Guests = { &ana, &biel };
		CoopPose pose[3];
		std::mt19937 dice(3);
		std::uniform_real_distribution<float> roll(0.0f, 1.0f);
		Game* games[3] = { &hostGame, &anaGame, &bielGame };
		float worst = 0.0f, jump = 0.0f;
		glm::vec3 seen{ 0.0f };
		int orders = 0, quickest = 0;
		const float dt = 1.0f / 60.0f;
		const auto step = [&](bool play)
		{
			for (int k = 0; k < 3; ++k)
			{
				Game& g = *games[k];
				g.Tick(dt * (1.0f + 0.002f * static_cast<float>(k)));   // (nobody's clock is the same)
				pose[k].State.At = { 3.0f * pipe.Clock, 0.0f, static_cast<float>(k) };
				pose[k].State.Velocity = { 3.0f, 0.0f, 0.0f };
				pose[k].State.Act = "chop";
				if (play && (k == 0 || (k == 1 ? ana->In() : biel->In())) && roll(dice) < 0.05f)
				{
					++orders;
					const int before = g.LoadNow();
					const int what = static_cast<int>(roll(dice) * 6.0f);
					if (what == 0) g.Queue("plank", 3);
					else if (what == 1) { if (g.CanSell()) g.Sell(roll(dice), roll(dice)); }
					else if (what == 2) g.Drop();
					else for (size_t i = static_cast<size_t>(roll(dice) * static_cast<float>(g.Nodes.size())); i < g.Nodes.size(); ++i)
						if (g.CanStrike(static_cast<int>(i))) { for (int h = 0; h < 12 && g.CanStrike(static_cast<int>(i)); ++h) g.Strike(static_cast<int>(i), roll(dice)); break; }
						else if (g.CanPickUp(static_cast<int>(i))) { g.PickUp(static_cast<int>(i)); break; }
					if (g.LoadNow() != before) ++quickest;
				}
			}
			host.Update(dt, pose[0]);
			ana->Update(dt, pose[1]);
			if (biel) biel->Update(dt, pose[2]);
			pipe.Step(dt);
			if (host.Track(1).Any())
			{
				const glm::vec3 at = host.Track(1).Update(dt).State.At;
				if (pipe.Clock > 2.0f) { worst = std::max(worst, std::fabs(at.x - pose[1].State.At.x)); jump = std::max(jump, glm::length(at - seen)); }
				seen = at;
			}
		};
		for (int k = 0; k < 60; ++k) step(false);
		Check(ana->In() && biel->In() && ana->Me() == 1 && biel->Me() == 2 && host.Guests() == 2, "both are in");
		Check(hostGame.Players[1].Name == "Ana" && hostGame.Players[2].Name == "Ana 2" && anaGame.Acting == 1, "each with a name of their own");
		Check(anaGame.Count("coin") == hostGame.Count("coin") && anaGame.Bots.size() == 3, "on the host's island");
		{
			const int coins = anaGame.Count("coin");
			anaGame.BuyBot("sawyer");
			Check(anaGame.Bots.size() == 4 && anaGame.Count("coin") < coins, "what one does is done at once in their own");
			for (int k = 0; k < 30; ++k) step(false);
			Check(hostGame.Bots.size() == 4 && bielGame.Bots.size() == 4, "and a moment later in everybody's");
			bool told = false;
			for (const CoopEvent& e : biel->Events) told |= e.What == CoopEvent::Kind::Did && e.Player == 1 && e.Done.What == "buyBot";
			Check(told, "who are told who did it");
		}
		for (int k = 0; k < 60 * 60; ++k) step(true);
		for (int k = 0; k < 60 * 4; ++k) step(false);
		std::printf("a minute of three: %d actions (%d into the arms), %zu KB in all, %d states, the last %zu KB; seen %.2f m late at 3 m/s, the longest step %.3f m\n", orders, quickest, pipe.Bytes / 1024, ana->Syncs(), host.SyncBytes() / 1024, worst, jump);
		Check(orders > 200 && quickest > 20, "they all played");
		Check(jump < 0.12f && worst < 1.2f, "the others are seen to walk, not to jump");
		// a state just taken: what the players did is the same in the three (the automatons go on by themselves in between)
		host.SyncNow();
		for (int k = 0; k < 12; ++k) step(false);
		for (const Game* g : { &anaGame, &bielGame })
		{
			Check(g->Me().CarriedLogs == hostGame.Players[static_cast<size_t>(g->Acting)].CarriedLogs && g->Me().Carried == hostGame.Players[static_cast<size_t>(g->Acting)].Carried, "the arms of each are as the host has them");
			Check(std::abs(g->Count("coin") - hostGame.Count("coin")) <= 60 && g->PerkLevel == hostGame.PerkLevel && g->TotalStrikes == hostGame.TotalStrikes, "and the coins");
			int other = 0;
			for (size_t i = 0; i < g->Nodes.size(); ++i) if (g->Nodes[i].State != hostGame.Nodes[i].State) ++other;
			Check(other <= 1, "and every tree and rock");
		}
		// ---- one goes, and comes back
		hostGame.Players[2].Carried["stone"] = 2;
		const int stones = hostGame.Count("stone");
		biel->Close();
		for (int k = 0; k < 30; ++k) step(false);
		Check(host.Guests() == 1 && hostGame.PlayersHere() == 2 && hostGame.Count("stone") >= stones + 2, "one who goes leaves the load");
		bool left = false;
		for (const CoopEvent& e : ana->Events) left |= e.What == CoopEvent::Kind::Left && e.Player == 2 && e.Name == "Ana 2";
		Check(left && anaGame.PlayersHere() == 2, "and the other sees them go");
		biel = std::make_unique<CoopGuest>(bielGame, blank, 42, 1234, "Ana 2");
		for (int k = 0; k < 30; ++k) step(false);
		Check(biel->In() && biel->Me() == 2, "back to their place");
		// ---- the night is everybody's
		{
			const auto on = [&](float seconds) { for (int k = 0; k < static_cast<int>(seconds * 60.0f); ++k) step(false); };
			const int day = hostGame.Day;
			anaGame.Wait(Together::Bed);
			on(1.0f);
			Check(hostGame.Players[1].Waits == Together::Bed && bielGame.Players[1].Waits == Together::Bed && hostGame.WaitLeft(Together::Bed) > 15.0f && !hostGame.Ready(Together::Bed), "one lies down: the others see it, and it waits for them");
			anaGame.Sleep();   // (a guest's copy does not say when: nobody else hears of it)
			on(0.5f);
			Check(hostGame.Day == day, "a guest does not bring the morning");
			on(3.5f);
			Check(anaGame.Day == day, "nor keeps it");
			anaGame.Wait(Together::Bed);
			on(0.5f);
			anaGame.Wait(Together::Nothing);
			on(0.5f);
			Check(hostGame.WaitLeft(Together::Bed) < 0.0f && hostGame.BedClock == 0.0f, "she gets up again: nobody waits");
			for (Game* g : games) g->Wait(Together::Bed);
			on(0.5f);
			Check(hostGame.Ready(Together::Bed), "all in bed: it is time");
			hostGame.Sleep();
			on(0.5f);
			bool night = true;
			for (const Game* g : games) night &= g->Day == day + 1 && g->LastNight.Day == day && std::none_of(g->Players.begin(), g->Players.end(), [](const PlayerState& p) { return p.Waits != Together::Nothing; });
			Check(night, "and all wake to the same morning");
			hostGame.Wait(Together::Bed);
			on(content.Hand.SleepWait - 1.0f);
			Check(!hostGame.Ready(Together::Bed), "alone in bed it takes a while");
			on(1.5f);
			Check(hostGame.Ready(Together::Bed), "but it does not wait for ever");
			hostGame.Wait(Together::Nothing);
			// ---- and so is the boat, which is the host's
			for (const Perk& p : content.Hand.Perks) hostGame.PerkLevel[p.Id] = 99;
			hostGame.CoinsEarned = 2000000000;
			host.SyncNow();
			on(0.5f);
			Check(hostGame.CanLeave() && anaGame.CanLeave(), "nothing is left to buy");
			anaGame.Wait(Together::Boat);
			on(0.5f);
			Check(hostGame.Players[1].Waits == Together::Boat && hostGame.WaitLeft(Together::Boat) < 0.0f, "a guest aboard waits for the host");
			hostGame.Wait(Together::Boat);
			on(0.5f);
			Check(hostGame.WaitLeft(Together::Boat) > 0.0f && !hostGame.Ready(Together::Boat), "who waits for the one ashore");
			bielGame.Wait(Together::Boat);
			on(0.5f);
			Check(hostGame.Ready(Together::Boat), "until all are aboard");
			ana->Events.clear();
			hostGame.SetSail();
			on(0.3f);
			bool sails = false;
			for (const CoopEvent& e : ana->Events) sails |= e.What == CoopEvent::Kind::Did && e.Player == 0 && e.Done.What == "setSail";
			const int done = hostGame.Rounds.Done;
			Check(sails && hostGame.NewRound(content.Layout, {}), "and they are told that it goes");
			host.SyncNow();
			on(0.5f);
			Check(anaGame.Rounds.Done == done + 1 && bielGame.Rounds.Done == done + 1 && anaGame.PlayersHere() == 3, "and arrive at the same round");
			ana->Events.clear();
			hostGame.ToggleLight();
			on(0.2f);
			Check(std::any_of(ana->Events.begin(), ana->Events.end(), [](const CoopEvent& e) { return e.What == CoopEvent::Kind::Did && e.Done.What == "light"; }), "where what the host does is still told");
			anaGame.ToggleLight();
			on(0.5f);
			Check(!hostGame.HandLight(1) && hostGame.Players[1].LightOn == anaGame.Me().LightOn, "each one's lantern is known to all");
		}
		// ---- who is not let in
		const auto refused = [&](uint64_t mark, uint32_t key, const std::string& name)
		{
			Game other = blank;
			auto guest = std::make_unique<CoopGuest>(other, blank, mark, key, name);
			pipe.Guests.push_back(&guest);
			for (int k = 0; k < 30; ++k) step(false);
			std::string why;
			for (const CoopEvent& e : guest->Events) if (e.What == CoopEvent::Kind::Refused) why = e.Name;
			host.Gone(static_cast<int>(pipe.Guests.size()));
			guest.reset();
			return why;
		};
		std::unique_ptr<CoopGuest> gone[3];
		Check(refused(42, 1, "Cati") == "key" && refused(41, 1234, "Cati") == "version" && refused(42, 1234, "\n") == "name", "a wrong key, another version, no name");
		Check(host.Guests() == 2 && hostGame.Players.size() == 3, "and nothing changes");
	}

	// ---- rubbish does no harm
	{
		Game g = blank;
		Rich(g, content);
		CoopHost host(g, 42, 9);
		Game guestGame = blank;
		CoopGuest guest(guestGame, blank, 42, 9, "Ana");
		host.Receive(1, guest.Out[0].Bytes);
		Check(host.Guests() == 1, "one is in");
		std::string state;
		for (const CoopPacket& p : host.Out) if (p.Bytes[0] == 'S') state = p.Bytes;
		std::mt19937 dice(11);
		const std::vector<std::string> names = Orders::All();
		const std::vector<OrderArg> odd{ 0, 1, -1, 2, 7, 1e9, -1e30, 0.5, "", "log", "axe", "porter", "nothing", std::string(500, 'x'), std::string("\xff\xfe") };
		for (int k = 0; k < 6000; ++k)
		{
			Order o;
			o.Player = static_cast<int>(dice() % 4) - 1;
			o.What = names[dice() % names.size()];
			for (size_t n = dice() % 7; n > 0; --n) o.With.push_back(odd[dice() % odd.size()]);
			Orders::Do(g, o);
			if (k % 50 == 0) g.Tick(0.05f);
		}
		for (int k = 0; k < 3000; ++k)
		{
			std::string bytes = k % 3 == 0 ? state.substr(0, dice() % state.size()) : std::string(1 + dice() % 80, '\0');
			if (k % 3 != 0) for (char& c : bytes) c = static_cast<char>(dice());
			if (k % 3 != 0) bytes[0] = "HOPBSN"[dice() % 6];
			else if (bytes.size() > 40) for (int n = 0; n < 4; ++n) bytes[dice() % bytes.size()] = static_cast<char>(dice());
			host.Receive(2 + static_cast<int>(dice() % 3), bytes);
			if (k < 400) guest.Receive(0, k % 3 == 0 ? bytes : "S" + bytes);
			host.Out.clear();
		}
		Check(host.Guests() == 1 && std::isfinite(g.Clock) && !ShareBlocks(g).empty(), "the host goes on");
	}
	// ---- over real sockets, on this machine
	{
		Check(PrivateAddress(0xC0A80102u) && PrivateAddress(0x0A000001u) && PrivateAddress(0x64400001u) && !PrivateAddress(0x5DB8D822u) && !PrivateAddress(0x64800001u) && AddressText(0xC0A80102u) == "192.168.1.2", "which addresses are of a house");
		const uint8_t id[12] = { 0xb7, 0xe7, 0xa7, 0x01, 0xbc, 0x34, 0xd6, 0x86, 0xfa, 0x87, 0xdf, 0xae };
		// (the answer of RFC 5769 2.2: 192.0.2.1)
		std::string answer("\x01\x01\x00\x18\x21\x12\xa4\x42", 8);
		answer.append(reinterpret_cast<const char*>(id), 12);
		answer.append("\x80\x22\x00\x05test \x20\x20\x20", 12);
		answer.append("\x00\x20\x00\x08\x00\x01\xa1\x47\xe1\x12\xa6\x43", 12);
		Check(StunQuestion(id).size() == 20 && StunAnswer(answer, id) == 0xC0000201u, "the address in a STUN answer");
		bool fine = true;
		for (size_t n = 0; n < answer.size(); ++n) fine &= StunAnswer(answer.substr(0, n), id) == 0;
		Check(fine, "and none in half of one");

		Game hostGame = blank, anaGame = blank;
		Rich(hostGame, content);
		auto server = CoopNet::Listen(kCoopPort), second = CoopNet::Listen(kCoopPort);
		Check(server && second && server->Port() != second->Port(), "two servers on one machine, each its port");
		if (failures) return 1;
		second.reset();
		const Doorway door(server->Port(), false);
		CoopHost host(hostGame, 42, 77);
		// (the first address answers to nobody: the other does)
		Invite invite{ 0x7F000001u, 0x7F000002u, server->Port(), 77 };
		Check(Invite::Read(invite.Code(), invite), "the code");
		invite.Home = 0xC0000201u;
		auto client = CoopNet::Connect(invite);
		CoopGuest ana(anaGame, blank, 42, invite.Key, "Ana");
		CoopPose pose;
		const auto play = [&](int frames)
		{
			for (int k = 0; k < frames; ++k)
			{
				host.Update(0.016f, pose);
				ana.Update(0.016f, pose);
				server->Pump(host, 1);
				client->Pump(ana, 1);
			}
		};
		for (int k = 0; k < 200 && !ana.In(); ++k) play(5);
		Check(ana.In() && client->Now() == CoopNet::State::Connected && anaGame.Count("coin") == hostGame.Count("coin"), "a guest comes in by the code");
		anaGame.BuyBot("porter");
		play(60);
		Check(hostGame.Bots.size() == 1 && host.Track(1).Any() && ana.Track(0).Any() && client->RoundTrip() > 0.0f, "what they do goes to the host, and where each one is");
		Check(door.Now().Done, "the address in the house is known");
		std::printf("sockets: port %u, there and back %.0f ms, at home %s\n", server->Port(), 1000.0f * client->RoundTrip(), AddressText(door.Now().Home).c_str());
		host.Close();
		play(60);
		bool closed = false;
		for (const CoopEvent& e : ana.Events) closed |= e.What == CoopEvent::Kind::Closed;
		Check(closed, "the host closes the island and the guest is told");
		server->Goodbye();
		client = CoopNet::Connect(invite);
		CoopGuest late(anaGame, blank, 42, invite.Key, "Ana");
		client->Pump(late, 20);
		Check(client->Now() == CoopNet::State::Connecting && !late.In(), "nobody answers then");
	}
	if (!failures) std::printf("incremental_coop: OK\n");
	return failures ? 1 : 0;
}
