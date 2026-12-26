// The tools' tiers, the right button's gestures and the player's skills (hands.json; Skills.cpp): what opens them, what they cost and do, and
// that a saved game keeps them and an older one loads without. `GBRenderTests incremental_skills pace [minutes] [seeds]`: a simulated player goes
// through the game with and without them, and says when each key purchase came.
#include "Game.h"
#include "Save.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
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
	void BuildTo(Game& g, const std::string& last)
	{
		for (SiteInstance& s : g.Sites) { s.Built = true; if (s.Target->Id == last) return; }
	}
	int SiteOf(const Game& g, const std::string& element)
	{
		for (size_t i = 0; i < g.Sites.size(); ++i) if (g.Sites[i].Def->Id == element) return static_cast<int>(i);
		return -1;
	}
	int Standing(const Game& g, const std::string& element, int skip = -1)
	{
		for (size_t i = 0; i < g.Nodes.size(); ++i)
			if (static_cast<int>(i) != skip && g.Nodes[i].Element == element && g.Nodes[i].State == NodeState::Standing && g.ZoneOpen(g.Nodes[i].Zone)) return static_cast<int>(i);
		return -1;
	}
	void OpenHito(Game& g, const std::string& id)
	{
		const int h = g.HitoIndex(id);
		Check(h >= 0, "there is a " + id);
		if (h >= 0) { g.Hitos[static_cast<size_t>(h)].Paid = g.Hitos[static_cast<size_t>(h)].Open = true; g.HitosOpened = h + 1; }
	}

	// ---- the simulated player: it walks (a quarter more than the straight line), strikes at the swing's rhythm, sells, and buys what comes next;
	// upgrades when they are cheap beside it. No beats caught, no garden, no nights: slower than a person who does those, the same both ways.
	struct Player
	{
		Game G;
		glm::vec2 At{ 0.0f };
		double T = 0.0;
		bool Extras = false;
		bool Old = false;   // and mends the old automatons
		bool Trades = false;    // and the gardener, and the furniture of the carpenter's bench
		double Furniture = 0.0; // coins its furniture paid
		int Rounds = 0;
		bool Kiln = false;  // and works the clay (clay.json)
		double Tiles = 0.0; // coins its own tiles paid
		std::mt19937 Rng;
		std::uniform_real_distribution<float> U{ 0.0f, 1.0f };
		std::vector<std::pair<std::string, double>> Keys;
		bool Saver = false;   // keeps the coins for the next tool or goal, and spends little on the way (the others buy what is cheap first)
		bool Log = false;   // every purchase, said as it is made (Curve)
		double Limit = 7200.0;
		bool UntilEnd = false;   // stop with nothing left to buy
		// the path played (the director 2026-12-26): wood, stone, bots, or random (works, trade and what is done, at the dice's choice); "" as the game suggests
		std::string Path, Doing, StopAt;
		double StoneCoins = 0.0;   // of what was sold, the stone struck by hand
		int Hands = 0;             // strikes and strokes given
		double NextState = 0.0;
		std::vector<std::string> Mixed;

		std::vector<std::string> Order()
		{
			// (after hito 1 its own works first, then the cheapest of the rest: what is not said is as the game suggests)
			if (G.HitoOpen("hito1"))
			{
				if (Path == "wood") return { "forest_box", "log_flume", "crosscut_saw", "zip", "mine_box", "planer" };
				if (Path == "stone") return { "kiln", "clay_wheel", "clay_pipes", "shoring", "mine_box", "drill", "second_chamber" };
				if (Path == "bots") return { "kiln", "potter", "second_chamber", "clay_wheel", "post_bosque", "big_wheel", "water_saw", "haul", "miner", "drill" };
			}
			if (Path == "wood") return { "log_chute", "plank_chute", "better_saw_bench", "bot_workshop", "planer", "water_saw" };
			if (Path == "stone") return { "stone_bench", "log_chute", "bot_workshop", "stone_chute", "plank_chute", "better_saw_bench" };
			if (Path == "bots") return { "bot_workshop", "log_chute", "plank_chute", "better_saw_bench", "planer", "stone_bench", "stone_chute", "water_saw" };
			if (Mixed.empty())
			{
				for (const Goal& g : G.Data->Econ.Goals) if (g.Work) Mixed.push_back(g.Id);
				for (const Economy::Linked& w : G.Data->Econ.Works) Mixed.push_back(w.Id);
				std::shuffle(Mixed.begin(), Mixed.end(), Rng);
			}
			return Mixed;
		}
		// the trade and the work of the path; the houses and the hito as the game says
		void Choose()
		{
			if (Path.empty()) return;
			const std::vector<std::string> order = Order();
			if (G.TradeId.empty() && G.TradeOpen()) G.ChooseTrade(Path == "random" ? G.Data->Econ.Trades[static_cast<size_t>(U(Rng) * 2.99f)].Id : Path);
			if (Path == "random") { if (std::fmod(T, 600.0) < 60.0 || Doing.empty()) Doing = std::vector<std::string>{ "wood", "stone", "bots" }[static_cast<size_t>(U(Rng) * 2.99f)]; }
			else Doing = Path;
			if (!G.Pinned.empty()) G.Pin("");
			// the house as soon as its works stand, the hito as soon as it is offered; before them, the works in the path's order
			for (const char* id : { "hito1", "house1", "house2", "house3", "house4", "house5" }) if (G.CanPin(id)) { G.Pin(id); return; }
			for (const std::string& id : order) if (G.CanPin(id)) { G.Pin(id); return; }
		}
		// a load of stone dressed at its bench, and every few loads sold: down its chute, or at the box
		int Loads = 0;
		void StoneRound()
		{
			const int rock = Nearest("stone"), bench = SiteOf(G, "stone_bench"), chute = SiteOf(G, "stone_chute");
			if (G.Me().CarriedLogs + G.Me().CarriedPlanks > 0) SellAll();
			if (const int home = G.CurrentSiteIndex(); G.Me().Carried.count("stone") && G.MaterialNeeded(home, "stone") > 0) { Walk(G.Sites[static_cast<size_t>(home)].At); G.Deliver(home); return; }
			if (rock < 0 && !G.Carrying()) { Wait(2.0f); return; }
			if (rock >= 0) { Walk(G.Nodes[static_cast<size_t>(rock)].At); Work(rock); }
			++Loads;
			const bool dress = G.Built("stone_bench");
			if (dress) { Walk(G.Sites[static_cast<size_t>(bench)].At); G.Queue("cut_stone", -1); Wait(0.3f); }
			if (G.Built("stone_chute"))
			{
				const double n = G.Count("cut_stone") * G.ArrivalValue("cut_stone") + (dress ? 0.0 : G.Available("stone") * G.ArrivalValue("stone"));
				Walk(G.Sites[static_cast<size_t>(chute)].At);
				if (G.Chute(chute) > 0) StoneCoins += n;
				Wait(0.3f);
				if (G.Me().CarriedLogs + G.Me().CarriedPlanks > 0) SellAll();
				return;
			}
			if (dress && Loads % 3 != 0 && G.Count("coin") + G.Count("cut_stone") * G.ArrivalValue("cut_stone") < NextCost()) return;
			Walk(BoxAt());
			const long long was = G.CoinsEarned;
			for (int k = 0; k < 60 && G.CanSell(); ++k) { G.Sell(U(Rng), U(Rng)); Wait(0.25f); }
			StoneCoins += static_cast<double>(G.CoinsEarned - was);
		}

		void Wait(float seconds)
		{
			T += seconds;
			while (seconds > 1e-4f) { const float dt = std::min(seconds, 0.1f); G.Tick(dt); seconds -= dt; }
		}
		void Walk(glm::vec2 to)
		{
			const HandStats s = G.Stats();
			Wait(std::max(0.0f, 1.25f * glm::length(to - At) - 1.6f) / (G.Carrying() ? s.Carry : s.Run));
			At = to;
		}
		// the strikes a pine takes with the best tool, without luck
		double PineStrikes()
		{
			const std::string held = G.Me().ToolId;
			Hold(G.BestTool("wood"));
			const float on = G.Stats().On("wood");
			G.Me().ToolId = held;
			for (const NodeInstance& n : G.Nodes) if (n.Element == "pine") return std::ceil(n.Rule->Health / on - 1e-3f);
			return 0.0;
		}
		void Say(const char* kind, const std::string& id)
		{
			if (!Log) return;
			const HandStats s = G.Stats();
			std::fflush(stdout), std::printf("BUY,%.2f,%s,%s,%lld,%lld,%d,%.2f,%.3f,%.2f,%zu,%.1f\n", T / 60.0, kind, id.c_str(), static_cast<long long>(G.CoinsEarned), static_cast<long long>(G.BotEarned), s.Load, s.Damage, s.Interval, s.Carry, G.Bots.size(), PineStrikes());
		}
		void Key(const std::string& id) { Keys.emplace_back(id, T); Say("key", id); }
		void Hold(const std::string& tool) { if (G.Owns(tool)) G.Me().ToolId = tool; }
		LuckRolls Luck() { return { U(Rng), U(Rng) }; }

		glm::vec2 BoxAt() const
		{
			for (const Placement& p : G.Data->Layout) if (p.Element == "sell_box") return { p.X, p.Z };
			return { 0.0f, 0.0f };
		}

		// strikes a node until it is down (or, a rock, until the arms are full)
		void Work(int node)
		{
			const NodeInstance& n = G.Nodes[static_cast<size_t>(node)];
			Hold(G.BestTool(n.Rule->Material));
			for (int guard = 0; guard < 400 && G.CanStrike(node); ++guard)
			{
				++Hands;
				if (Extras && G.Bots.size() > 0 && G.SkillOpen("whistle") && G.SkillWait("whistle") <= 0.0f) G.UseSkill("whistle");
				if (Extras && !n.Rule->Plant && G.SkillOpen("eye") && G.SkillWait("eye") <= 0.0f) G.UseSkill("eye");
				if (Extras && G.SkillOpen("sweep") && G.SkillWait("sweep") <= 0.0f && !n.Rule->Respawn)
				{
					int near = 0;
					for (const NodeInstance& o : G.Nodes) near += o.State == NodeState::Standing && glm::length(o.At - At) < 4.5f;
					if (near >= 2) { G.Sweep(false, At, glm::normalize(n.At - At + glm::vec2(1e-3f))); Wait(0.6f); continue; }
				}
				const HandStats s = G.Stats();
				LuckRolls luck = Luck();
				luck.Weak = Extras && !n.Rule->Plant && G.SkillLeft("eye") > 0.0f && U(Rng) < 0.7f;   // (it misses the mark now and then)
				const ToolGesture* k = Extras ? G.Gesture() : nullptr;
				if (k && k->What == ToolGesture::Kind::Pry && G.CanPry(false, node)) { G.Pry(false, node, U(Rng), luck); Wait(s.Interval + 0.1f); continue; }
				if (k && k->What == ToolGesture::Kind::Charge && n.Health > 2.0f * s.On(n.Rule->Material))
				{
					const float share = std::clamp((n.Health / s.On(n.Rule->Material) - 1.0f) / (G.GesturePower() - 1.0f), 0.25f, 1.0f);
					Wait(share * G.ChargeSeconds());
					G.Strike(node, U(Rng), G.ChargeMult(share), U(Rng), luck);
				}
				else G.Strike(node, U(Rng), 1.0f, U(Rng), luck);
				Wait(s.Interval);
			}
		}

		void SawLogs(int node)
		{
			bool pull = false;
			for (int guard = 0; guard < 300 && G.CanSaw(node); ++guard)
			{
				const float mult = Extras ? G.Sway(pull) : 1.0f;
				pull = !pull;
				++Hands;
				G.Saw(node, U(Rng), mult);
				Wait(G.Stats().Interval);
			}
		}

		int Nearest(const char* material, const char* element = nullptr) const
		{
			int best = -1;
			float most = 1e9f;
			for (size_t i = 0; i < G.Nodes.size(); ++i)
			{
				const NodeInstance& n = G.Nodes[i];
				if (!G.CanStrike(static_cast<int>(i)) || (element ? n.Element != element : n.Rule->Material != material)) continue;
				if (const float d = glm::length(n.At - At); d < most) { most = d; best = static_cast<int>(i); }
			}
			return best;
		}

		// everything in the arms and the stock turned to coins: cut at the bench, planed, down the chute or to the box
		void SellAll()
		{
			const auto use = [&](const char* element, const char* output)
			{
				const int s = SiteOf(G, element);
				if (s < 0 || !G.Sites[static_cast<size_t>(s)].Built || G.Queueable(output) <= 0) return;
				Walk(G.Sites[static_cast<size_t>(s)].At);
				G.Queue(output, -1);
				Wait(0.3f);
			};
			if (G.Me().CarriedLogs > 0 || G.Count("log") > 0) { use(G.Built("better_saw_bench") ? "better_saw_bench" : "workbench", "plank"); }
			use("planer", "planed");
			if (Trades && G.CarpentryOpen() && Joinery()) return;
			if (const int c = SiteOf(G, "plank_chute"); c >= 0 && G.Sites[static_cast<size_t>(c)].Built && G.ChuteTakes(c) > 0) { Walk(G.Sites[static_cast<size_t>(c)].At); G.Chute(c); Wait(0.3f); }
			if (G.Me().Carried.count("stone") || !G.Built("plank_chute"))
				if (G.CanSell()) { Walk(BoxAt()); for (int k = 0; k < 60 && G.CanSell(); ++k) { G.Sell(U(Rng), U(Rng)); Wait(0.25f); } }
		}

		// The planed planks made into furniture (the dearest that can be made), a load of it to the box; seven strokes of ten at the moment.
		bool Joinery()
		{
			glm::vec2 bench{ 0.0f };
			float yaw = 0.0f;
			if (!G.CarpenterBench(bench, yaw) || G.Available("planed") < 30) return false;
			Walk(bench);
			for (int pieces = 0; pieces < 8;)
			{
				for (size_t k = 0; k < G.Data->Carpentry.Designs.size(); ++k) { G.CycleDesign(); if (G.DesignNow()->Id == "table" && G.CanAfford(G.DesignNow()->Cost)) break; }
				if (!G.CanAfford(G.DesignNow()->Cost)) G.Carpentry.Choice = "chair";
				if (G.Carve() != CarveResult::Started) break;
				for (int guard = 0; guard < 60 && !G.Carpentry.Piece.empty(); ++guard)
				{
					Wait(0.5f);
					const bool good = U(Rng) < 0.7f;
					for (int k = 0; k < 40 && good != (std::fabs(G.CarveMark() - 0.5f) < 0.1f); ++k) Wait(0.05f);
					G.Carve();
				}
				++pieces;
			}
			Walk(BoxAt());
			const long long was = G.CoinsEarned;
			for (int k = 0; k < 12 && G.CanSell(); ++k) { G.Sell(U(Rng), U(Rng)); Wait(0.25f); }
			Furniture += static_cast<double>(G.CoinsEarned - was);
			++Rounds;
			return true;
		}

		double NextCost() const
		{
			const Meta m = G.CurrentMeta();   // (the hito first: while it is the goal there is no current site)
			if (m.What == Meta::Kind::Hito) return static_cast<double>(G.HitoNeeded(m.Index));
			if (m.What == Meta::Kind::Work) return static_cast<double>(G.WorkCost(m.Index).at("coin"));
			const SiteInstance* s = G.CurrentSite();
			return s ? static_cast<double>(s->Target->Amount) : 1e9;
		}

		void Spend()
		{
			for (int guard = 0; guard < 60; ++guard)
			{
				bool did = false;
				// (a house finished by a mason's last stone is not paid here: said all the same)
				for (const SiteInstance& st : G.Sites)
					if (st.Built && std::none_of(Keys.begin(), Keys.end(), [&](const auto& k) { return k.first == st.Target->Id; })) Key(st.Target->Id);
				Choose();
				const double next = NextCost();
				for (const char* tool : { "axe", "hand_saw", "crosscut_saw" })
					if (const Tool* t = G.Data->Hand.FindTool(tool); !G.Owns(tool))
						if (const int s = SiteOf(G, t->CraftAt); s >= 0 && G.CanCraft(tool, s)) { Walk(G.Sites[static_cast<size_t>(s)].At); G.Craft(tool, s); Key(tool); did = true; }
				if (const Meta m = G.CurrentMeta(); m.What == Meta::Kind::Hito)
				{
					if (G.CanPayHito(m.Index) && G.Count("coin") >= G.HitoNeeded(m.Index)) { G.PayHito(m.Index); if (G.Hitos[static_cast<size_t>(m.Index)].Paid) { Key(G.Hitos[static_cast<size_t>(m.Index)].Def->Id); did = true; } }
				}
				else if (m.What == Meta::Kind::Work) did |= BuyWork(m.Index);
				else if (const int s = G.CurrentSiteIndex(); s >= 0)
				{
					SiteInstance& st = G.Sites[static_cast<size_t>(s)];
					if (G.CanDeliver(s) && (G.MaterialsIn(s) ? G.Count("coin") >= st.Target->Amount : G.Available("stone") > 0))
					{
						Walk(st.At);
						G.Deliver(s);
						did = st.Built;
					}
				}
				for (const Economy::BotKind& k : G.Data->Econ.BotKinds)
					if (k.Id != "lamplighter" && (Trades || k.Id != "gardener") && G.CanBuyBot(k.Id) && G.BotCost(k.Id) < (Path == "bots" ? 0.6 : 0.35) * next) { const bool bought = G.BuyBot(k.Id); if (bought) Say("bot", k.Id); if (bought && k.Id == "gardener") Key(k.Id); did |= bought; }
				if (Extras)
				{
					for (int i = 0; i < static_cast<int>(G.Posts.size()); ++i)
						if (G.CanBuyPost(i) && G.Posts[static_cast<size_t>(i)].Def->Cost < 0.3 * next && G.BuyPost(i)) { Say("post", std::to_string(i)); did = true; }
					if (const double c = G.AutoLevelCost("water_saw"); c > 0.0 && c < 0.3 * next && G.CanUpgradeAuto("water_saw") && G.UpgradeAuto("water_saw")) { Say("wheel", "water_saw"); did = true; }
				}
				// what is being saved for: the next goal, or a tool that can already be made and costs less
				double aim = next;
				for (const Tool& t : G.Data->Hand.Tools)
					if (t.Role != "fish" && t.Role != "light" && t.Role != "reap" && !t.CraftAt.empty() && !G.Owns(t.Id) && G.Built(t.CraftAt) && G.GateOpen(t.After)) aim = std::min(aim, static_cast<double>(t.CraftCost.at("coin")));
				const double most = Saver ? 0.05 * aim : 0.12 * next;
				const Perk* cheap = nullptr;
				for (const Perk& p : G.Data->Hand.Perks)
					if (const PerkOffer o = G.Offer(p.Id); o.Affordable && o.Cost < most && (!cheap || o.Cost < G.Offer(cheap->Id).Cost)) cheap = &p;
				// (who lives off the automatons looks after them first)
				if (Path == "bots" && G.Bots.size() > 0)
				{
					const Perk* its = nullptr;
					for (const Perk& p : G.Data->Hand.Perks)
						if (const PerkOffer o = G.Offer(p.Id); o.Affordable && G.TradeFactor(p.Branch) < 1.0 && o.Cost < 0.2 * next && (!its || o.Cost < G.Offer(its->Id).Cost)) its = &p;
					if (its) cheap = its;
				}
				if (cheap && G.Buy(cheap->Id)) { Say("perk", cheap->Id); did = true; }
				if (Extras)
					for (const Tool& t : G.Data->Hand.Tools)
						if (const ToolTier* k = G.NextTier(t.Id); k && G.GateOpen(k->After) && (Mines || !k->Cost.count("iron_ore")) && !k->Cost.count("hematite") && k->Cost.at("coin") < 0.3 * next && G.Count("coin") >= k->Cost.at("coin"))
						{
							const int s = SiteOf(G, t.TierAt);
							if (k->Cost.count("iron_ore") && !Gather({ { "iron_ore", k->Cost.at("iron_ore") } })) continue;
							for (const auto& [res, n] : k->Cost)
								while (res != "coin" && G.Available(res) < n && T < Limit)
								{
									const int node = res == "stone" ? Nearest("stone") : res == "native_copper" ? Nearest("", "copper_vein") : -1;
									if (node < 0) break;
									Walk(G.Nodes[static_cast<size_t>(node)].At);
									Work(node);
									Walk(G.Sites[static_cast<size_t>(s)].At);
									G.Drop();
								}
							Walk(G.Sites[static_cast<size_t>(s)].At);
							const std::string id = t.Id + ":" + k->Id;
							if (G.Remake(t.Id, s)) { Key(id); did = true; }
						}
				if (Old && !did) did = Elders(next);
				if (Trades && G.GardenOpen() && G.BedCost() >= 0.0 && G.BedCost() < 0.3 * next)
					for (int i = 0; i < static_cast<int>(G.Beds.size()); ++i)
						if (G.CanBuyBed(i)) { Walk(G.Beds[static_cast<size_t>(i)].At); G.UseBed(i); G.Sow(i); did = true; break; }
				if (Kiln && !did) did = Clay(next);
				if (Mines && G.MineOpen() && !did) did = MineSpend(next);
				if (!did) return;
			}
		}

		// ---- the mine, by its rules alone (nobody walks in it here): so many metres to a vein, its strikes, and the arms tipped at the mouth
		bool Mines = false;
		glm::vec2 MouthAt() const { return PlanToWorld({ 40.0f, 119.0f }); }
		bool Light(const std::string& section)
		{
			for (size_t i = 0; i < G.Data->Mine.Sections.size(); ++i) if (G.Data->Mine.Sections[i].Id == section && G.CanRestore(static_cast<int>(i))) { Walk(MouthAt()); return G.Restore(static_cast<int>(i)); }
			return false;
		}
		bool MineSpend(double next)
		{
			for (const MineDef::Section& s : G.Data->Mine.Sections) if (s.Cost < 0.05 * next && s.Id != "fondo" && Light(s.Id)) return true;
			for (const MineDef::Work& w : G.Data->Mine.Works)
				if (G.CanBuyMineWork(w.Id) && G.MineWorkCost(w.Id) < (Path == "bots" ? 0.35 : 0.2) * next) { Walk(MouthAt()); if (G.BuyMineWork(w.Id)) { if (G.MineLevel(w.Id) == 1) Key(w.Id); else Say("mine", w.Id); return true; } }
			return false;
		}
		// the arms filled at a vein (the dearest that can be reached, or one of an ore)
		bool MineLoad(const std::string& ore = "")
		{
			int best = -1;
			for (size_t i = 0; i < G.Data->Mine.Veins.size(); ++i)
			{
				const MineDef::Vein& v = G.Data->Mine.Veins[i];
				if (!G.VeinOpen(static_cast<int>(i)) || !G.MineLit(v.Section) || (!ore.empty() && v.Resource != ore)) continue;
				const auto worth = [&](int k) { const MineDef::Ore& o = G.Data->Mine.Ores.at(G.Data->Mine.Veins[static_cast<size_t>(k)].Resource); return o.Price * static_cast<double>(o.Yield) / static_cast<double>(o.Health); };
				if (best < 0 || worth(static_cast<int>(i)) > worth(best)) best = static_cast<int>(i);
			}
			if (best < 0 || !G.Owns("pick")) return false;
			Walk(MouthAt());
			Hold("pick");
			const float deep = std::max(G.Data->Mine.Veins[static_cast<size_t>(best)].At.y, 4.0f);
			Wait(1.2f * deep / G.Stats().Run);
			for (int guard = 0; guard < 400 && !G.VeinFull(best); ++guard) { ++Hands; G.StrikeVein(best, U(Rng), 1.0f, Luck()); Wait(G.Stats().Interval); }
			Wait(1.2f * deep / G.Stats().Carry);
			return G.OreCarried() > 0;
		}
		bool MineRound()
		{
			if (!Mines || !G.MineOpen() || !G.Owns("pick")) return false;
			SellAll();
			if (!MineLoad()) return false;
			const long long was = G.CoinsEarned;
			G.TipArms();
			OreCoins += static_cast<double>(G.CoinsEarned - was);
			return true;
		}
		double OreCoins = 0.0;
		// until the train goes alone, somebody has to take it in and out: about 40 seconds, for a train full of what the miners left at the stops
		bool RideTrain()
		{
			if (!Mines || !G.MineOpen() || G.MineLevel("miner") == 0 || G.MineLevel("haul") > 0) return false;
			int waiting = 0;
			for (size_t i = 0; i < G.Mine.Piles.size(); ++i) waiting += G.PileCount(static_cast<int>(i));
			if (waiting < G.TrainCapacity()) return false;
			SellAll();
			Walk(MouthAt());
			Wait(40.0f);
			std::map<std::string, int> arms = std::move(G.Me().Carried), load;
			int left = G.TrainCapacity();
			for (size_t i = G.Mine.Piles.size(); i-- > 0;)   // (the chamber's first)
				for (auto& [res, n] : G.Mine.Piles[i]) { const int k = std::min(n, left); n -= k; left -= k; load[res] += k; }
			G.Me().Carried = load;
			G.TipArms();
			G.Me().Carried = std::move(arms);
			return true;
		}

		// what a work takes besides its coins, brought to the piles; false: it cannot be had yet
		bool Gather(const std::map<std::string, int>& cost)
		{
			for (const auto& [res, n] : cost)
			{
				if (res == "coin") continue;
				for (int guard = 0; guard < 200 && G.Available(res) < n; ++guard)
				{
					if (res == "stone")
					{
						const int rock = Nearest("stone");
						if (rock < 0) { Wait(2.0f); continue; }
						Walk(G.Nodes[static_cast<size_t>(rock)].At);
						Work(rock);
						Walk(BoxAt());
						G.Drop();
					}
					else if (res == "plank")
					{
						const int bench = SiteOf(G, G.Built("better_saw_bench") ? "better_saw_bench" : "workbench");
						if (G.Count("log") == 0)
						{
							const int pine = Nearest("wood");
							if (pine < 0) { Wait(2.0f); continue; }
							Walk(G.Nodes[static_cast<size_t>(pine)].At);
							Work(pine);
							Wait(1.4f);
							if (G.CanPickUp(pine)) G.PickUp(pine);
						}
						Walk(G.Sites[static_cast<size_t>(bench)].At);
						G.Queue("plank", -1);
						Wait(0.3f);
					}
					else if (res == "iron_ore") { if (!G.MineLit(1) && !Light("ramal")) return false; if (!MineLoad("iron_ore")) return false; G.Drop(); }
					else return false;
				}
				if (G.Available(res) < n) return false;
			}
			return true;
		}
		bool BuyWork(int work)
		{
			const Economy::Linked& w = G.Data->Econ.Works[static_cast<size_t>(work)];
			const std::map<std::string, int> cost = G.WorkCost(work);
			if (w.Kind == "tool" || G.Count("coin") < cost.at("coin") || !Gather(cost)) return false;   // (the tools are made as they come)
			if (w.Kind == "bots") G.BuyBot(w.Target);
			else if (w.Kind == "post") { for (int i = 0; i < static_cast<int>(G.Posts.size()); ++i) if (G.Posts[static_cast<size_t>(i)].Def->Id == w.Target) G.BuyPost(i); }
			else if (w.Kind == "wheel") G.UpgradeAuto(w.Target);
			else if (w.Kind == "kiln" || w.Kind == "claywork") { Walk(G.Data->Clay.Front); if (w.Kind == "kiln") G.RebuildKiln(); else G.BuildClayWork(); }
			else if (w.Kind == "zip") { Walk(G.Data->Rides.Posts.front().At); G.BuyZip(); }
			else if (w.Kind == "stall") { for (const Placement& p : G.Data->Layout) if (p.Element == w.Target) Walk({ p.X, p.Z }); G.BuyStall(w.Target); }
			else if (w.Kind == "mine") { if (w.Target == "miner" && G.MineWorkMost("miner") == 0) Light("entrada"); Walk(MouthAt()); G.BuyMineWork(w.Target); }
			if (!G.WorkDone(work)) return false;
			Key(w.Id);
			return true;
		}

		// The kiln of the vega and what its tiles build, as it can.
		bool Clay(double next)
		{
			const auto dear = [&](const std::map<std::string, int>& cost) { return cost.at("coin") > 0.3 * next || !G.CanAfford(cost); };
			const ClayDef& d = G.Data->Clay;
			if (!G.ClayOpen()) return false;
			if (!G.Clay.Built)
			{
				if (d.Cost.at("coin") > 0.3 * next || G.Count("coin") < d.Cost.at("coin")) return false;
				while (G.Available("stone") < d.Cost.at("stone") && T < Limit)
				{
					const int rock = Nearest("stone");
					if (rock < 0) return false;
					Walk(G.Nodes[static_cast<size_t>(rock)].At);
					Work(rock);
					Walk(BoxAt());
					G.Drop();
				}
				Walk(d.Front);
				if (!G.RebuildKiln()) return false;
				Key("kiln");
				return true;
			}
			const ClayWork* w = G.NextClayWork();
			if (!w || dear(w->Cost)) return false;
			Walk(d.Front);
			if (G.BuildClayWork()) Key(w->Id);
			return true;
		}

		// A round of clay by hand, while there is no potter: dug, fired, felling nearby meanwhile, opened on time, sold.
		bool ClayRound()
		{
			const ClayDef& d = G.Data->Clay;
			if (!Kiln || !G.Clay.Built || G.BotCount("potter") > 0 || G.Clay.Burning > 0) return false;
			if (G.Clay.Ready == 0)
			{
				const int pit = Nearest("clay");
				if (pit < 0) return false;
				if (G.Available("log") < G.KilnFuel(G.KilnMost())) return false;
				Walk(G.Nodes[static_cast<size_t>(pit)].At);
				Work(pit);
				Walk(d.Front);
				G.LoadKiln();
				G.LightKiln();
				G.Drop();   // (the clay that does not fit, at home)
				Wait(d.Seconds + 1.0f);
				G.OpenKiln();
			}
			Walk(d.Front);
			G.TakeTiles();
			if (G.Count("tile") < G.TilesKept()) { G.Drop(); return true; }
			Walk(BoxAt());
			const long long was = G.CoinsEarned;
			for (int k = 0; k < 5 && G.CanSell(true); ++k) { G.Sell(U(Rng), U(Rng), true); Wait(0.25f); }
			Tiles += static_cast<double>(G.CoinsEarned - was);
			return true;
		}

		// The wrench and the old automatons (elders.json), one a turn, with the copper dug by hand; planks and iron only once they are there.
		bool Elders(double next)
		{
			const auto dear = [&](const std::map<std::string, int>& cost)
			{
				const double coins = cost.at("coin");
				return coins > 0.3 * next || G.Count("coin") < coins;
			};
			const auto gather = [&](const std::map<std::string, int>& cost)
			{
				for (const auto& [res, n] : cost)
				{
					if (res == "coin") continue;
					while (res == "native_copper" && G.Available(res) < n && T < Limit)
					{
						const int node = Nearest("", "copper_vein");
						if (node < 0) break;
						Walk(G.Nodes[static_cast<size_t>(node)].At);
						Work(node);
						Walk(BoxAt());
						G.Drop();
					}
					if (G.Available(res) < n) return false;
				}
				return true;
			};
			const EldersDef& all = G.Data->Elders;
			const int bench = SiteOf(G, all.WrenchAt);
			if (G.WrenchAt(bench))
			{
				if (dear(all.WrenchCost) || !gather(all.WrenchCost)) return false;
				Walk(G.Sites[static_cast<size_t>(bench)].At);
				if (!G.MakeWrench(bench)) return false;
				Key("wrench");
				return true;
			}
			for (int i = 0; i < static_cast<int>(all.List.size()); ++i)
			{
				const ElderDef& e = all.List[static_cast<size_t>(i)];
				if (G.ElderAwake(i) || (!G.PartLies(i) && !G.ElderHasPart(i)) || dear(e.Cost) || !gather(e.Cost)) continue;
				if (G.PartLies(i)) { Walk(e.PartAt); G.TakePart(i); }
				Walk(e.PostAt);
				Wait(all.Seconds);
				if (!G.Mend(i)) continue;
				Key("elder:" + e.Id);
				return true;
			}
			return false;
		}

		void Run()
		{
			At = BoxAt();
			while (T < Limit)
			{
				Spend();
				if (UntilEnd && G.CanLeave()) return;
				if (Log && T > NextState)
				{
					NextState = T + 120.0;
					std::map<std::string, int> n;
					for (const NodeInstance& o : G.Nodes) if (o.Rule->Plant && G.ZoneOpen(o.Zone)) { ++n[o.State == NodeState::Standing ? "up" : o.State == NodeState::Fallen ? "lying" : "growing"]; }
					for (const Bot& b : G.Bots) ++n[b.Kind + (b.Task == BotTask::Idle || b.Task == BotTask::Wait ? " idle" : b.Task == BotTask::Charge || b.Task == BotTask::ToCharge || b.Task == BotTask::Queue ? " charging" : b.Task == BotTask::Work ? " works" : " walks")];
					std::printf("STATE,%.1f,coins %lld,logs %d,planks %d,planed %d", T / 60.0, static_cast<long long>(G.CoinsEarned), G.Count("log"), G.Count("plank"), G.Count("planed"));
					std::printf(",has %d,cut %d,arms %d/%d of %d logs %d planks,at %.0f %.0f", G.Count("coin"), G.Count("cut_stone"), G.LoadNow(), G.Stats().Load, G.Me().CarriedLogs, G.Me().CarriedPlanks, At.x, At.y);
					for (const auto& [k, v] : G.Me().Carried) std::printf(",arms %s %d", k.c_str(), v);
					for (const auto& [k, v] : n) std::printf(",%s %d", k.c_str(), v);
					std::printf("\n");
				}
				if (!StopAt.empty() && G.GateOpen(StopAt)) return;
				if (ClayRound() || RideTrain()) continue;
				const int site = G.CurrentSiteIndex();
				const bool stones = !G.Owns("axe") || (site >= 0 && G.MaterialNeeded(site, "stone") > G.Available("stone") && G.Count("coin") > 0.4 * NextCost());
				if (stones)
				{
					const int rock = Nearest("stone");
					if (rock < 0) { Wait(2.0f); continue; }
					Walk(G.Nodes[static_cast<size_t>(rock)].At);
					Work(rock);
					if (!G.Owns("axe") || site < 0) SellAll();
					else if (G.CanDeliver(site)) { Walk(G.Sites[static_cast<size_t>(site)].At); G.Deliver(site); }
					continue;
				}
				if (Doing == "stone" && MineRound()) continue;
				if (Doing == "stone" && G.GateOpen("stone_bench")) { StoneRound(); continue; }
				// (with fellers and porters at work this player lets the axe be: cuts, sends down, buys, and looks on)
				if (Doing == "bots" && G.BotCount("feller") >= 3 && G.BotCount("porter") >= 2 && !stones)
				{
					if (Extras && G.SkillOpen("whistle") && G.SkillWait("whistle") <= 0.0f) G.UseSkill("whistle");
					if (G.Count("log") * 4 + G.Count("plank") + G.Count("planed") > 40) SellAll();
					Wait(6.0f);
					continue;
				}
				const int pine = Nearest("wood");
				if (pine >= 0)
				{
					Walk(G.Nodes[static_cast<size_t>(pine)].At);
					Work(pine);
					Wait(1.4f);
				}
				else
				{
					// nothing stands: what lies, if anything does
					int lying = -1;
					for (size_t i = 0; i < G.Nodes.size(); ++i) if (G.Nodes[i].State == NodeState::Fallen && G.ZoneOpen(G.Nodes[i].Zone) && (lying < 0 || glm::length(G.Nodes[i].At - At) < glm::length(G.Nodes[static_cast<size_t>(lying)].At - At))) lying = static_cast<int>(i);
					SellAll();
					if (lying < 0) { Wait(2.0f); continue; }
					Walk(G.Nodes[static_cast<size_t>(lying)].At);
				}
				// (with porters the logs are theirs: now and then down to the bench, to cut and send what they have piled)
				if (Doing == "bots" && G.BotCount("porter") >= 2)
				{
					if (G.Count("log") * 4 + G.Count("plank") > 60 + G.Stats().Load) SellAll();
					else if (pine < 0) Wait(2.0f);
					continue;
				}
				for (size_t i = 0; i < G.Nodes.size(); ++i)
				{
					if (G.Nodes[i].State != NodeState::Fallen || glm::length(G.Nodes[i].At - At) > 7.0f) continue;
					Hold(G.Owns("crosscut_saw") ? "crosscut_saw" : "hand_saw");
					if (G.SawTool()) SawLogs(static_cast<int>(i));
					else if (G.CanPickUp(static_cast<int>(i))) { G.PickUp(static_cast<int>(i)); Wait(0.3f); }
				}
				if (G.LoadNow() + 3 > G.Stats().Load || (!G.Owns("hand_saw") && G.Carrying())) SellAll();
			}
		}
	};

	// One game, every purchase in a line (minute, kind, id, coins earned, by the automatons, load, damage, a strike's seconds, walking loaded, automatons).
	int Curve(const Content& content, double minutes, int seed, bool saver)
	{
		Player p;
		p.Saver = saver;
		p.G.Start(content, content.Layout);
		p.Extras = p.Old = p.Kiln = p.Trades = p.Mines = p.Log = true;
		p.Rng.seed(static_cast<unsigned>(seed));
		p.Limit = 60.0 * minutes;
		p.Run();
		return 0;
	}

	// One path to hito 1, in a line: when each gate was passed, and where the coins came from.
	Player PathGame(const Content& content, const std::string& path, int seed, bool saver, bool log, double minutes)
	{
		Player p;
		p.Saver = saver;
		p.Path = path;
		p.StopAt = "hito1";
		p.G.Start(content, content.Layout);
		p.Extras = p.Trades = true;
		p.Log = log;
		p.Rng.seed(static_cast<unsigned>(seed));
		p.Limit = 60.0 * minutes;
		p.Run();
		return p;
	}
	int PathLine(const Content& content, const std::string& path, int seed, bool saver, bool log)
	{
		const Player p = PathGame(content, path == "suggest" ? "" : path, seed, saver, log, path == "random" || path == "suggest" ? 160.0 : 85.0);
		std::string keys;
		for (const char* k : { "axe", "house1", "house2", "house3", "hito1" })
		{
			double at = -1.0;
			for (const auto& [id, t] : p.Keys) if (id == k) at = t / 60.0;
			char buf[32];
			std::snprintf(buf, sizeof buf, ",%.1f", at);
			keys += buf;
		}
		std::printf("PATH,%s,%d,%s%s,%.2f,%.2f,%.1f,%zu\n", path.c_str(), seed, saver ? "saver" : "fast", keys.c_str(), p.StoneCoins / static_cast<double>(p.G.CoinsEarned), static_cast<double>(p.G.BotEarned) / static_cast<double>(p.G.CoinsEarned), p.Hands / (p.T / 60.0), p.G.Bots.size());
		return 0;
	}

	// From hito 1 to house F5: a game played there (`from`: a path, or suggest) and kept in a file, then each path played on from the same place.
	int Snap(const Content& content, const std::string& from, int seed, const std::string& file)
	{
		Player p = PathGame(content, from == "suggest" ? "" : from, seed, false, false, 160.0);
		if (!p.G.Pinned.empty()) p.G.Pin("");
		p.G.TradeId.clear();
		nlohmann::json j;
		j["blocks"] = ShareBlocks(p.G);
		j["minutes"] = p.T / 60.0;
		j["at"] = { p.At.x, p.At.y };
		std::ofstream(file) << j.dump();
		std::printf("SNAP,%s,%d,%.1f,%d works\n", from.c_str(), seed, p.T / 60.0, p.G.WorksBuilt());
		return p.G.HitoOpen("hito1") ? 0 : 1;
	}
	int Late(const Content& content, const std::string& file, const std::string& path, int seed, bool saver, bool log)
	{
		std::ifstream in(file);
		const nlohmann::json j = nlohmann::json::parse(in);
		Player p;
		p.G.Start(content, content.Layout);
		if (!LoadShared(p.G, j["blocks"].get<std::map<std::string, std::string>>(), nullptr)) return 1;
		p.At = { j["at"][0].get<float>(), j["at"][1].get<float>() };
		p.Path = path == "suggest" ? "" : path;
		p.Extras = p.Old = p.Kiln = p.Trades = p.Mines = true;
		p.Saver = saver;
		p.Log = log;
		p.StopAt = "house5";
		p.Rng.seed(static_cast<unsigned>(seed));
		p.Limit = 60.0 * 170.0;
		p.Run();
		const auto at = [&](const char* id) { for (const auto& [k, t] : p.Keys) if (k == id) return t / 60.0; return p.G.Built(id) ? p.T / 60.0 : -1.0; };
		const double f4 = at("house4"), f5 = at("house5");
		std::string made;
		for (const auto& [k, t] : p.Keys) if (p.G.WorkIndex(k) >= 0 || k == "log_flume" || k == "planer" || k == "water_saw") made += " " + k + " " + std::to_string(static_cast<int>(t / 60.0));
		std::printf("LATE,%s,%d,%s,F4 %.1f,F5 %.1f,(%.1f),bots %.2f,ore %.0f K,tiles %.0f K,potter %.0f K,train %.0f K,each plank %.0f tile %.0f stone %.0f quartz %.0f,miners %d;%s\n", path.c_str(), seed, saver ? "saver" : "fast", f4, f5, f5 - f4, static_cast<double>(p.G.BotEarned) / static_cast<double>(p.G.CoinsEarned), p.OreCoins / 1000.0, p.Tiles / 1000.0, p.G.Clay.BotTiles * p.G.ArrivalValue("tile") / 1000.0, (static_cast<double>(p.G.Mine.Coins) - p.OreCoins) / 1000.0, p.G.ArrivalValue("plank"), p.G.ArrivalValue("tile"), p.G.ArrivalValue(p.G.Dressed("stone")), p.G.ArrivalValue("quartz"), p.G.MineLevel("miner"), made.c_str());
		return 0;
	}

	int Pace(const Content& content, double minutes, int seeds)
	{
		std::map<std::string, std::vector<double>> times[5];
		std::vector<std::string> order;
		for (int with = 0; with < 5; ++with)
			for (int seed = 1; seed <= seeds; ++seed)
			{
				Player p;
				p.G.Start(content, content.Layout);
				p.Extras = with > 0;
				p.Old = with >= 2;
				p.Kiln = with >= 3;
				p.Trades = with == 4;
				p.Rng.seed(static_cast<unsigned>(seed));
				p.Limit = 60.0 * minutes;
				p.Run();
				if (p.Kiln) std::printf("seed %d: %d firings, %d tiles (%d the potter's), %.0f coins of its own tiles; at the end %.0f coins earned, %d a load\n", seed, p.G.Clay.Fired, p.G.Clay.Tiles, p.G.Clay.BotTiles, p.Tiles, static_cast<double>(p.G.CoinsEarned), p.G.Stats().Load);
				if (p.Trades) std::printf("seed %d: %d crops of the gardener, %d pieces of furniture in %d rounds, %.0f coins of them\n", seed, p.G.BotHarvested, p.G.Carpentry.Made, p.Rounds, p.Furniture);
				for (const auto& [id, t] : p.Keys)
				{
					if (std::find(order.begin(), order.end(), id) == order.end()) order.push_back(id);
					times[with][id].push_back(t / 60.0);
				}
			}
		std::printf("%-20s %10s %10s %10s %10s %10s\n", "minutes (mean)", "without", "with", "and elders", "and clay", "and trades");
		for (const std::string& id : order)
		{
			std::printf("%-20s", id.c_str());
			for (const auto& all : times)
			{
				const auto it = all.find(id);
				double sum = 0.0;
				if (it != all.end()) for (const double t : it->second) sum += t;
				if (it == all.end() || static_cast<int>(it->second.size()) < seeds) std::printf(" %10s", "-"); else std::printf(" %10.1f", sum / seeds);
			}
			std::printf("\n");
		}
		return 0;
	}

	// Several rounds in a row (Rounds.h), each until nothing is left to buy; the lights spent on what they buy, the cheapest first.
	int PaceRounds(const Content& content, int rounds, int seed)
	{
		Player p;
		p.G.Start(content, content.Layout);
		p.Extras = p.Old = p.Kiln = p.Trades = p.UntilEnd = true;
		p.Rng.seed(static_cast<unsigned>(seed));
		for (int round = 1; round <= rounds; ++round)
		{
			const double from = p.T;
			p.Limit = from + 60.0 * 300.0;
			p.Keys.clear();
			p.Run();
			const long long coins = p.G.CoinsEarned;
			const int lights = p.G.GatherLights();
			std::string bought;
			for (bool more = true; more;)
			{
				const LampDef* next = nullptr;
				for (const LampDef& d : content.Rounds.Lamps) if (p.G.CanBuyLamp(d.Id) && (!next || d.Cost < next->Cost)) next = &d;
				more = next && p.G.BuyLamp(next->Id);
				if (more) bought += " " + next->Id;
			}
			std::string keys;
			for (const auto& [id, t] : p.Keys)
				for (const char* k : { "house1", "house2", "house3", "hito1", "log_flume", "house4", "house5" })
					if (id == k) keys += " " + id + " " + std::to_string(static_cast<int>((t - from) / 60.0));
			std::printf("seed %d round %d: %.0f min, %lld coins, %d lights;%s;%s\n", seed, round, (p.T - from) / 60.0, coins, lights, keys.c_str(), bought.c_str());
			std::fflush(stdout);
			if (!p.G.NewRound(content.Layout, {})) { std::printf("the round does not end in 300 minutes\n"); return 1; }
		}
		return 0;
	}
}

int GBTest_incremental_skills(int argc, char** argv)
{
	Content content;
	const std::string error = content.Load(argc > 4 ? std::string(argv[4]) : DefaultContentDir());   // (another folder: the same game with other numbers)
	content.Elders.There = content.Clay.There = content.Rides.There = true;
	Check(error.empty(), error);
	if (failures) return 1;
	if (argc > 1 && std::string(argv[1]) == "rounds") return PaceRounds(content, argc > 2 ? std::atoi(argv[2]) : 3, argc > 3 ? std::atoi(argv[3]) : 1);
	if (argc > 1 && std::string(argv[1]) == "curve") return Curve(content, argc > 2 ? std::atof(argv[2]) : 240.0, argc > 3 ? std::atoi(argv[3]) : 1, argc > 5 && std::string(argv[5]) == "saver");
	if (argc > 1 && std::string(argv[1]) == "path") return PathLine(content, argc > 2 ? argv[2] : "wood", argc > 3 ? std::atoi(argv[3]) : 1, argc > 5 && std::string(argv[5]) == "saver", argc > 6);
	if (argc > 5 && std::string(argv[1]) == "snap") return Snap(content, argv[2], std::atoi(argv[3]), argv[5]);
	if (argc > 5 && std::string(argv[1]) == "late") return Late(content, argv[5], argv[2], std::atoi(argv[3]), argc > 6 && std::string(argv[6]) == "saver", argc > 7);
	if (argc > 1 && std::string(argv[1]) == "pace") return Pace(content, argc > 2 ? std::atof(argv[2]) : 60.0, argc > 3 ? std::atoi(argv[3]) : 3);

	// ---- the tiers
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "workbench");
		const int bench = SiteOf(g, "workbench"), saws = SiteOf(g, "better_saw_bench");
		g.Stock["coin"] = 700;
		g.Stock["stone"] = 14;
		g.Me().Carried["stone"] = 6;
		Check(g.RemakeAt(bench).empty() && !g.CanRemake("axe", bench), "nothing is remade before the axe is made");
		g.Owned.insert("axe");
		Check(g.RemakeAt(bench).empty() && g.RemakeAt(bench, true) == "axe", "the stone axe waits for the house's first phase, and the bench says so");
		const float before = g.DamageOf(*content.Hand.FindTool("axe"));
		BuildTo(g, "house1");
		Check(g.RemakeAt(bench) == "axe" && g.RemakeAt(saws).empty(), "then the workbench offers it, and only that bench");
		Check(!g.Remake("axe", saws) && g.Remake("axe", bench), "remade at its own bench");
		Check(g.Count("coin") == 100 && g.Count("stone") == 0 && !g.Me().Carried.count("stone"), "paid: 600 coins and 20 stones, the arms' first");
		Check(g.TierOf("axe") == 1 && std::fabs(g.DamageOf(*content.Hand.FindTool("axe")) - 1.25f * before) < 1e-4f && g.ElementOf(*content.Hand.FindTool("axe")) == "tool_axe_stone", "a quarter more damage, another axe in the hand");
		Check(!g.Remake("axe", bench), "the copper one waits for hito 1");
		OpenHito(g, "hito1");
		g.Stock["coin"] = 40000;
		Check(!g.Remake("axe", bench), "and for its copper");
		g.Stock["native_copper"] = 20;
		Check(g.Remake("axe", bench) && g.TierNow("axe")->Id == "copper" && g.Count("coin") == 0 && g.Count("native_copper") == 0, "the copper axe");
	}
	// the seam of the quarry: from hito 1, and it is whole again
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "house1");
		int vein = -1;
		for (size_t i = 0; i < g.Nodes.size(); ++i) if (g.Nodes[i].Element == "copper_vein") vein = static_cast<int>(i);
		Check(vein >= 0 && !g.CanStrike(vein), "the quarry has a seam of copper, shut before hito 1");
		OpenHito(g, "hito1");
		Check(vein >= 0 && g.CanStrike(vein), "open with it");
		if (vein >= 0)
		{
			for (int i = 0; i < 60; ++i) g.Strike(vein, 1.0f);
			Check(g.Me().Carried["native_copper"] > 1 && g.CanStrike(vein) == !g.Full(vein), "it gives copper more than once");
			Check(content.Econ.SalePrices.count("native_copper") == 0 && !g.CanSell(), "that nobody buys: it changes no income");
			g.Drop();
			Check(g.Count("native_copper") > 1, "laid on the pile it is kept");
		}
	}
	// ---- the gestures
	{
		Game g;
		g.Start(content, content.Layout);
		BuildTo(g, "house2");
		Check(!g.Gesture(), "the bare hand has none");
		g.Owned = { "hands", "axe", "pick", "hand_saw" };
		g.Me().ToolId = "axe";
		Check(g.Gesture() && g.ChargeMult(0.0f) == 1.0f && std::fabs(g.ChargeMult(1.0f) - 4.0f) < 1e-4f && g.ChargeMult(0.5f) < g.ChargeMult(1.0f), "the axe's blow: up to x4");
		const float plain = g.ChargeSeconds();
		g.PerkLevel["spd_swing"] = 5;
		Check(g.ChargeSeconds() < plain, "gathered sooner with a faster swing");
		g.PerkLevel.clear();
		g.Tiers["axe"] = 4;
		Check(g.GesturePower() > 4.0f, "stronger with a better axe");

		g.Me().ToolId = "pick";
		const int rock = Standing(g, "stone_rock"), other = Standing(g, "stone_rock", rock);
		const int count = g.Gesture()->Count;
		Check(rock >= 0 && other >= 0 && !g.CanPry(false, rock) && !g.Pry(false, rock, 1.0f).Struck, "no crack yet");
		g.Nodes[static_cast<size_t>(rock)].Health = g.Nodes[static_cast<size_t>(other)].Health = 1000.0f;
		for (int i = 0; i < count - 1; ++i) g.Strike(rock, 1.0f);
		Check(!g.CanPry(false, rock), "nor one strike before");
		g.Strike(rock, 1.0f);
		Check(g.CanPry(false, rock) && !g.CanPry(false, other) && !g.CanPry(true, rock), "open after its strikes, on that rock alone");
		const float hit = g.Stats().On("stone"), pried = g.Pry(false, rock, 1.0f).Damage;
		Check(std::fabs(pried - 3.0f * hit) < 1e-3f && !g.CanPry(false, rock), "pried it takes x3, and the crack is shut");
		for (int i = 0; i < count - 1; ++i) g.Strike(rock, 1.0f);
		g.Strike(other, 1.0f);
		g.Strike(rock, 1.0f);
		Check(!g.CanPry(false, rock), "another rock between starts it over");

		g.Me().ToolId = "hand_saw";
		float m = g.Sway(false);
		Check(m == 1.0f, "the first stroke is a plain one");
		for (int i = 0; i < 6; ++i) { const float now = g.Sway(i % 2 == 0); Check(now >= m, "each stroke in turn is worth more"); m = now; }
		Check(std::fabs(m - 2.0f) < 1e-4f, "up to x2");
		Check(g.Sway(true) > 1.0f && g.Sway(true) == 1.0f, "twice the same way starts over");
		g.Sway(false);
		g.Tick(3.0f);
		Check(g.Sway(true) == 1.0f, "and so does stopping");
	}
	// ---- the skills
	{
		Game g;
		g.Start(content, content.Layout);
		Check(!g.SkillOpen("sweep") && !g.UseSkill("whistle"), "none at the start");
		BuildTo(g, "house1");
		Check(g.SkillOpen("sweep") && !g.SkillOpen("whistle") && !g.SkillOpen("eye"), "the sweeping blow with the first phase");
		BuildTo(g, "house2");
		Check(g.SkillOpen("whistle") && !g.SkillOpen("eye"), "the whistle with the second");
		BuildTo(g, "house3");
		Check(g.SkillOpen("eye"), "the eye with the third");
		g.Owned.insert("axe");
		g.Me().ToolId = "axe";
		// the place with most pines about it
		const float reach = content.Hand.FindSkill("sweep")->Radius;
		glm::vec2 at(0.0f), toward(0.0f, 1.0f);
		size_t most = 0;
		for (const NodeInstance& n : g.Nodes)
			for (int a = 0; a < 8; ++a)
			{
				const glm::vec2 d(std::sin(0.785f * static_cast<float>(a)), std::cos(0.785f * static_cast<float>(a)));
				Game t = g;
				if (const size_t k = t.Sweep(false, n.At - 1.5f * d, d).size(); k > most) { most = k; at = n.At - 1.5f * d; toward = d; }
			}
		Check(g.Sweep(false, { 900.0f, 900.0f }, toward).empty() && g.SkillWait("sweep") == 0.0f, "at nothing it is not spent");
		const auto hits = g.Sweep(false, at, toward);
		Check(hits.size() == most && most >= 2, "it strikes several at once");
		for (const auto& [i, r] : hits) Check(glm::length(g.Nodes[static_cast<size_t>(i)].At - at) <= reach && r.Damage > 2.9f * g.Stats().On(g.Nodes[static_cast<size_t>(i)].Rule->Material), "each within reach, x3");
		Check(g.Sweep(false, at, toward).empty() && g.SkillWait("sweep") > 40.0f, "then it waits");
		const int rock = Standing(g, "stone_rock");
		g.Nodes[static_cast<size_t>(rock)].Health = 1000.0f;
		LuckRolls weak;
		weak.Weak = true;
		Check(g.Strike(rock, 1.0f, 1.0f, 1.0f, weak).Crit && !g.Strike(rock, 1.0f).Crit, "the weak spot: a sure critical");
		Check(g.UseSkill("whistle") && !g.UseSkill("whistle") && g.SkillLeft("whistle") > 19.0f, "the whistle, once");

		// ---- saved and read back
		g.Tiers["axe"] = 2;
		SaveFile file;
		const std::string text = SaveToText(g, file);
		Game back;
		back.Start(content, content.Layout);
		Check(LoadFromText(back, text).What == LoadResult::Status::Loaded, "the save is read");
		Check(back.TierOf("axe") == 2 && std::fabs(back.SkillWait("sweep") - g.SkillWait("sweep")) < 0.01f && back.SkillLeft("whistle") > 19.0f, "with the tiers and the waits");
		g.Tick(21.0f);
		Check(g.SkillLeft("whistle") == 0.0f && g.SkillWait("whistle") > 0.0f, "it ends before one can whistle again");
		for (int i = 0; i < 100; ++i) g.Tick(1.0f);
		Check(g.SkillWait("whistle") == 0.0f && g.SkillWait("sweep") == 0.0f && g.Me().SkillClock.empty(), "and all are ready again");
	}
	// the whistle hurries the automatons: the same minutes, more work
	{
		int felled[2] = {};
		for (int k = 0; k < 2; ++k)
		{
			Game g;
			g.Start(content, content.Layout);
			BuildTo(g, "house2");
			g.Stock["coin"] = 100000;
			Check(g.BuyBot("feller") && g.BuyBot("porter"), "a feller and a porter");
			for (int i = 0; i < 3000; ++i) { if (k == 1) g.UseSkill("whistle"); g.Tick(0.1f); }
			felled[k] = g.Felled + g.Count("log");
		}
		std::printf("whistle: %d pines and logs without it, %d with it\n", felled[0], felled[1]);
		Check(felled[1] > felled[0], "more is felled and carried with the whistle");
	}
	if (failures == 0) std::printf("incremental_skills: ok\n");
	return failures == 0 ? 0 : 1;
}
