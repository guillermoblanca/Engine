// The orders (Orders.h): the table of what can be asked for, its text, and saying one.
#include "Orders.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <map>

namespace GB::Incremental
{
	int Order::Int(size_t i) const
	{
		if (i >= With.size() || With[i].IsText || !(std::abs(With[i].Number) < 1e9)) return -1;
		return static_cast<int>(With[i].Number);
	}

	float Order::Float(size_t i, float low, float high, float otherwise) const
	{
		if (i >= With.size() || With[i].IsText || !std::isfinite(With[i].Number)) return otherwise;
		return std::clamp(static_cast<float>(With[i].Number), low, high);
	}

	Ordered::Ordered(Game& game, const char* what, std::initializer_list<OrderArg> with) : m_Game(game)
	{
		if (game.OrderDepth++ == 0 && game.OnOrder) game.OnOrder(Order{ game.Acting, what, with });
	}
	Ordered::Ordered(Game& game) : m_Game(game) { ++game.OrderDepth; }
	Ordered::~Ordered() { --m_Game.OrderDepth; }

	namespace
	{
		constexpr float kWorld = 5000.0f;   // no place is farther
		constexpr float kPower = 50.0f;     // nor a blow stronger than so many
		using Doing = std::function<void(Game&, const Order&)>;

		float Roll(const Order& o, size_t i) { return o.Float(i, 0.0f, 1.0f, 1.0f); }
		LuckRolls Luck(const Order& o, size_t i) { return { Roll(o, i), Roll(o, i + 1), o.Int(i + 2) == 1 }; }

		// With an index into a list: only one that is in it.
		template<class List, class F> Doing In(List list, F f)
		{
			return [list, f](Game& g, const Order& o) { if (const int i = o.Int(0); i >= 0 && i < static_cast<int>(list(g))) f(g, i, o); };
		}
		template<class F> Doing Word(F f) { return [f](Game& g, const Order& o) { if (const std::string w = o.Word(0); !w.empty()) f(g, w, o); }; }
		template<class F> Doing Plain(F f) { return [f](Game& g, const Order&) { f(g); }; }

		const std::map<std::string, Doing, std::less<>>& Table()
		{
			const auto nodes = [](Game& g) { return g.Nodes.size(); };
			const auto sites = [](Game& g) { return g.Sites.size(); };
			const auto beds = [](Game& g) { return g.Beds.size(); };
			const auto veins = [](Game& g) { return g.Data->Mine.Veins.size(); };
			const auto elders = [](Game& g) { return g.Data->Elders.List.size(); };
			static const std::map<std::string, Doing, std::less<>> table
			{
				// the tools and the hands
				{ "strike", In(nodes, [](Game& g, int i, const Order& o) { g.Strike(i, Roll(o, 1), o.Float(2, 0.0f, kPower, 1.0f), Roll(o, 3), Luck(o, 4)); }) },
				{ "saw", In(nodes, [](Game& g, int i, const Order& o) { g.Saw(i, Roll(o, 1), o.Float(2, 0.0f, kPower, 1.0f)); }) },
				{ "pry", [](Game& g, const Order& o)
				{
					const bool vein = o.Int(0) == 1;
					const int i = o.Int(1);
					if (i >= 0 && i < static_cast<int>(vein ? g.Data->Mine.Veins.size() : g.Nodes.size())) g.Pry(vein, i, Roll(o, 2), Luck(o, 3));
				} },
				{ "sweep", [](Game& g, const Order& o)
				{
					const glm::vec2 toward(o.Float(3, -1.0f, 1.0f), o.Float(4, -1.0f, 1.0f));
					g.Sweep(o.Int(0) == 1, { o.Float(1, -kWorld, kWorld), o.Float(2, -kWorld, kWorld) }, toward);
				} },
				{ "skill", Word([](Game& g, const std::string& w, const Order&) { if (g.Data->Hand.FindSkill(w)) g.UseSkill(w); }) },
				{ "select", Word([](Game& g, const std::string& w, const Order&) { g.Select(w); }) },
				{ "light", Plain([](Game& g) { g.ToggleLight(); }) },
				{ "pickUp", In(nodes, [](Game& g, int i, const Order&) { g.PickUp(i); }) },
				{ "drop", Plain([](Game& g) { g.Drop(); }) },
				{ "eat", Word([](Game& g, const std::string& w, const Order&) { if (g.IsCrop(w)) g.Eat(w); }) },
				{ "landFish", Word([](Game& g, const std::string& w, const Order&) { if (g.Data->Fishing.Find(w)) g.LandFish(w); }) },
				// the works, the boxes, the tree
				{ "deliver", In(sites, [](Game& g, int i, const Order&) { g.Deliver(i); }) },
				{ "place", In(sites, [](Game& g, int i, const Order& o) { g.Place(i, { o.Float(1, -kWorld, kWorld), o.Float(2, -kWorld, kWorld) }, o.Float(3, -100.0f, 100.0f)); }) },
				{ "craft", In(sites, [](Game& g, int i, const Order& o) { if (g.Data->Hand.FindTool(o.Word(1))) g.Craft(o.Word(1), i); }) },
				{ "remake", In(sites, [](Game& g, int i, const Order& o) { if (g.Owns(o.Word(1))) g.Remake(o.Word(1), i); }) },
				{ "cut", In(sites, [](Game& g, int i, const Order& o) { g.Cut(i, Roll(o, 1)); }) },
				{ "queue", Word([](Game& g, const std::string& w, const Order& o) { if (g.ActiveRecipe(w)) g.Queue(w, o.Int(1)); }) },
				{ "chute", In(sites, [](Game& g, int i, const Order&) { g.Chute(i); }) },
				{ "flume", In(sites, [](Game& g, int i, const Order&) { g.Flume(i); }) },
				{ "pushFloating", [](Game& g, const Order& o) { g.PushFloating(o.Float(0, 0.0f, 1.0f), o.Float(1, 0.0f, 1.0f)); } },
				{ "payHito", In([](Game& g) { return g.Hitos.size(); }, [](Game& g, int i, const Order&) { g.PayHito(i); }) },
				{ "pin", [](Game& g, const Order& o) { g.Pin(o.Word(0)); } },
				{ "trade", Word([](Game& g, const std::string& w, const Order&) { g.ChooseTrade(w); }) },
				{ "sell", [](Game& g, const Order& o)
				{
					const Economy::Stall* at = nullptr;
					for (const Economy::Stall& s : g.Data->Econ.Stalls) if (s.Element == o.Word(3)) at = &s;
					if (!at || g.StallOpen(at->Element)) g.Sell(Roll(o, 0), Roll(o, 1), o.Int(2) == 1, at);
				} },
				{ "buyStall", Word([](Game& g, const std::string& w, const Order&) { g.BuyStall(w); }) },
				{ "buy", Word([](Game& g, const std::string& w, const Order&) { if (g.Offer(w).Def) g.Buy(w); }) },
				{ "buyBot", Word([](Game& g, const std::string& w, const Order&) { if (g.Data->Econ.FindBotKind(w)) g.BuyBot(w); }) },
				{ "buyPost", In([](Game& g) { return g.Posts.size(); }, [](Game& g, int i, const Order&) { g.BuyPost(i); }) },
				{ "upgradeAuto", Word([](Game& g, const std::string& w, const Order&) { if (g.CanUpgradeAuto(w)) g.UpgradeAuto(w); }) },
				{ "buyFurniture", Word([](Game& g, const std::string& w, const Order&) { if (g.OfferFurniture(w).Def) g.BuyFurniture(w); }) },
				{ "buyZip", Plain([](Game& g) { g.BuyZip(); }) },
				// (the night and the way out are everybody's: only whose island it is says when)
				{ "wait", [](Game& g, const Order& o) { if (const int w = o.Int(0); w >= 0 && w <= static_cast<int>(Together::Boat)) g.Wait(static_cast<Together>(w)); } },
				{ "sleep", Plain([](Game& g) { if (g.Acting == 0 && g.CanSleep()) g.Sleep(); }) },
				{ "setSail", Plain([](Game& g) { if (g.Acting == 0) g.SetSail(); }) },
				{ "cook", Plain([](Game& g) { g.Cook(); }) },
				// the garden
				{ "buyBed", In(beds, [](Game& g, int i, const Order&) { g.BuyBed(i); }) },
				{ "sow", In(beds, [](Game& g, int i, const Order& o) { if (o.Word(1).empty() || g.IsCrop(o.Word(1))) g.Sow(i, o.Word(1)); }) },
				{ "cycleChoice", In(beds, [](Game& g, int i, const Order& o) { g.CycleChoice(i, o.Int(1) < 0 ? -1 : 1); }) },
				{ "harvest", In(beds, [](Game& g, int i, const Order&) { g.Harvest(i); }) },
				{ "reapBeds", In(beds, [](Game& g, int i, const Order&) { g.ReapBeds(i); }) },
				{ "useBed", In(beds, [](Game& g, int i, const Order&) { g.UseBed(i); }) },
				// the mine
				{ "strikeVein", In(veins, [](Game& g, int i, const Order& o) { g.StrikeVein(i, Roll(o, 1), o.Float(2, 0.0f, kPower, 1.0f), Luck(o, 3)); }) },
				{ "buyMineWork", Word([](Game& g, const std::string& w, const Order&) { if (g.CanBuyMineWork(w)) g.BuyMineWork(w); }) },
				{ "restore", In([](Game& g) { return g.Data->Mine.Sections.size(); }, [](Game& g, int i, const Order&) { g.Restore(i); }) },
				{ "setRoute", [](Game& g, const Order& o) { if (o.Int(0) == 0 || o.Int(0) == 1) g.SetRoute(o.Int(0)); } },
				{ "ringBell", In([](Game& g) { return g.Data->Mine.Bells.size(); }, [](Game& g, int i, const Order&) { g.RingBell(i); }) },
				{ "loadTrain", Plain([](Game& g) { g.LoadTrain(); }) },
				{ "takeFromPile", In([](Game& g) { return g.Mine.Piles.size(); }, [](Game& g, int i, const Order&) { g.TakeFromPile(i); }) },
				{ "tipArms", Plain([](Game& g) { g.TipArms(); }) },
				{ "board", [](Game& g, const Order& o) { g.Board(o.Int(0) == 1); } },
				{ "drive", [](Game& g, const Order& o) { g.Drive(o.Float(0, -1.0f, 1.0f)); } },
				// the hours, the old automatons, the clay, the bench, the lights
				{ "lightLantern", In([](Game& g) { return g.Hours.Lit.size(); }, [](Game& g, int i, const Order&) { g.LightLantern(i); }) },
				{ "giveOrder", Plain([](Game& g) { g.GiveOrder(); }) },
				{ "makeWrench", In(sites, [](Game& g, int i, const Order&) { g.MakeWrench(i); }) },
				{ "takePart", In(elders, [](Game& g, int i, const Order&) { g.TakePart(i); }) },
				{ "mend", In(elders, [](Game& g, int i, const Order&) { g.Mend(i); }) },
				{ "rebuildKiln", Plain([](Game& g) { g.RebuildKiln(); }) },
				{ "loadKiln", Plain([](Game& g) { g.LoadKiln(); }) },
				{ "lightKiln", Plain([](Game& g) { g.LightKiln(); }) },
				{ "openKiln", Plain([](Game& g) { g.OpenKiln(); }) },
				{ "takeTiles", Plain([](Game& g) { g.TakeTiles(); }) },
				{ "buildClayWork", Plain([](Game& g) { g.BuildClayWork(); }) },
				{ "cycleDesign", Plain([](Game& g) { g.CycleDesign(); }) },
				{ "carve", [](Game& g, const Order& o) { g.Carve(o.Float(0, 0.0f, 1.0f, 0.0f)); } },
				{ "restoreVillage", Word([](Game& g, const std::string& w, const Order&) { g.RestoreVillage(w); }) },
				{ "drink", Plain([](Game& g) { g.Drink(); }) },
				{ "cycleForge", Plain([](Game& g) { g.CycleForge(); }) },
				{ "forge", [](Game& g, const Order& o) { g.Forge(o.Float(0, 0.0f, 1.0f, 0.0f)); } },
				{ "sellMarket", Plain([](Game& g) { g.SellMarket(); }) },
				{ "giveErrand", Plain([](Game& g) { g.GiveErrand(); }) },
				{ "gatherLights", Plain([](Game& g) { g.GatherLights(); }) },
				{ "buyLamp", Word([](Game& g, const std::string& w, const Order&) { if (g.CanBuyLamp(w)) g.BuyLamp(w); }) },
				// the story, and the lines said once
				{ "tell", Word([](Game& g, const std::string& w, const Order& o) { if (w.size() < 64) g.Tell(w, o.Int(1) != 0); }) },
				{ "used", Word([](Game& g, const std::string& w, const Order&) { g.FirstUse(w); }) },
			};
			return table;
		}
	}

	namespace Orders
	{
		bool Do(Game& game, const Order& order)
		{
			const auto it = Table().find(order.What);
			if (it == Table().end() || order.Player < 0 || order.Player >= static_cast<int>(game.Players.size()) || !game.Players[static_cast<size_t>(order.Player)].Here) return false;
			for (const OrderArg& a : order.With)   // (every id is plain letters)
				if (a.Text.size() > 64 || std::any_of(a.Text.begin(), a.Text.end(), [](char c) { return c < 0x20 || c > 0x7e; })) return false;
			const Ordered quiet(game);
			const As them(game, order.Player);
			it->second(game, order);
			return true;
		}

		std::vector<std::string> All()
		{
			std::vector<std::string> out;
			for (const auto& [name, doing] : Table()) out.push_back(name);
			return out;
		}

		std::string ToText(const Order& order)
		{
			nlohmann::json j = nlohmann::json::array({ order.What });
			for (const OrderArg& a : order.With) if (a.IsText) j.push_back(a.Text); else j.push_back(a.Number);
			return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
		}

		bool FromText(std::string_view text, Order& order)
		{
			if (text.size() > 1024) return false;
			const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
			if (!j.is_array() || j.empty() || j.size() > 12 || !j[0].is_string()) return false;
			order.What = j[0].get<std::string>();
			order.With.clear();
			for (size_t i = 1; i < j.size(); ++i)
			{
				if (j[i].is_string()) order.With.emplace_back(j[i].get<std::string>());
				else if (j[i].is_number()) order.With.emplace_back(j[i].get<double>());
				else return false;
			}
			return true;
		}
	}
}
