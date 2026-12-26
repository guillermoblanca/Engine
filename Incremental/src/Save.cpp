#include "Save.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <fstream>
#include <sstream>
#include <thread>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

// The saved game (Save.h). Every block reads its keys one by one with Get: a key missing or of the wrong type keeps the new game's value.
namespace GB::Incremental
{
	using json = nlohmann::json;
	namespace fs = std::filesystem;

	namespace
	{
		// The load's context: the warnings and how the saved indices map onto this content's (-1: gone).
		struct Ctx
		{
			std::vector<std::string>* Warnings = nullptr;
			std::string Block;
			std::vector<int> NodeMap, SiteMap, PostMap, BotMap;
			void Warn(const std::string& what) const { Warnings->push_back(Block + ": " + what); }
		};

		template <class T>
		bool Get(const json& o, const char* key, T& out, const Ctx& c)
		{
			if (!o.is_object()) return false;
			const auto it = o.find(key);
			if (it == o.end()) return false;
			try
			{
				T v = it->get<T>();
				out = std::move(v);
				return true;
			}
			catch (const json::exception&)
			{
				c.Warn(std::string("'") + key + "' has the wrong type: the new game's value is kept");
				return false;
			}
		}

		json Vec2(glm::vec2 v) { return json::array({ v.x, v.y }); }
		bool GetVec2(const json& o, const char* key, glm::vec2& out, const Ctx& c)
		{
			std::vector<float> v;
			if (!Get(o, key, v, c) || v.size() != 2) return false;
			out = { v[0], v[1] };
			return true;
		}
		std::vector<json> Vec2s(const std::vector<glm::vec2>& vs)
		{
			std::vector<json> out;
			for (const glm::vec2& v : vs) out.push_back(Vec2(v));
			return out;
		}

		int MapIndex(const std::vector<int>& map, int old) { return old >= 0 && old < static_cast<int>(map.size()) ? map[static_cast<size_t>(old)] : -1; }

		constexpr const char* kTasks[] = { "idle", "toWork", "work", "deliver", "toCharge", "queue", "charge", "wait" };
		constexpr const char* kDrops[] = { "none", "chute", "flume", "pile", "box", "house", "stoneChute", "kiln" };
		constexpr NodeState kStates[] = { NodeState::Standing, NodeState::Falling, NodeState::Fallen, NodeState::Stump, NodeState::Sprout, NodeState::Young };

		template <size_t N>
		int NameIndex(const char* const (&names)[N], const std::string& name)
		{
			for (size_t i = 0; i < N; ++i) if (name == names[i]) return static_cast<int>(i);
			return -1;
		}

		// ---- economy: the coins and the resources, the load, the menu's queues, the steps
		void WriteEconomy(const Game& g, const SaveFile&, json& b)
		{
			b["stock"] = g.Stock;
			b["coinFraction"] = g.CoinFraction;
			b["carriedLogs"] = g.Host().CarriedLogs;
			b["carriedPlanks"] = g.Host().CarriedPlanks;
			b["carried"] = g.Host().Carried;
			json lines = json::object();
			for (const auto& [out, line] : g.Lines) lines[out] = { { "queued", line.Queued }, { "progress", line.Progress } };
			b["lines"] = lines;
			b["stepsDone"] = g.StepsDone;
			b["pinned"] = g.Pinned;
			b["trade"] = g.TradeId;
			b["tradeChanged"] = g.TradeChanged;
		}
		void ReadEconomy(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			Get(b, "stock", g.Stock, c);
			Get(b, "coinFraction", g.CoinFraction, c);
			Get(b, "carriedLogs", g.Host().CarriedLogs, c);
			Get(b, "carriedPlanks", g.Host().CarriedPlanks, c);
			Get(b, "carried", g.Host().Carried, c);
			if (const auto it = b.find("lines"); it != b.end() && it->is_object())
				for (const auto& [out, l] : it->items())
				{
					Game::CraftLine line;
					Get(l, "queued", line.Queued, c);
					Get(l, "progress", line.Progress, c);
					g.Lines[out] = line;
				}
			Get(b, "stepsDone", g.StepsDone, c);
			Get(b, "pinned", g.Pinned, c);
			Get(b, "trade", g.TradeId, c);
			if (!g.Data->Econ.FindTrade(g.TradeId)) g.TradeId.clear();
			Get(b, "tradeChanged", g.TradeChanged, c);
		}

		// ---- tools: the tools made and the active one
		void WriteTools(const Game& g, const SaveFile&, json& b)
		{
			b["owned"] = g.Owned;
			b["active"] = g.Host().ToolId;
			b["tiers"] = g.Tiers;
			b["skills"] = g.Host().SkillClock;
			b["light"] = g.Host().LightOn;
		}
		void ReadTools(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			std::vector<std::string> owned;
			if (Get(b, "owned", owned, c))
				for (const std::string& t : owned)
				{
					if (t == "hands" || g.Data->Hand.FindTool(t)) g.Owned.insert(t);
					else c.Warn("the tool '" + t + "' is no longer in hands.json: skipped");
				}
			std::string active;
			if (Get(b, "active", active, c))
			{
				if (g.Owned.count(active)) g.Host().ToolId = active;
				else c.Warn("the active tool '" + active + "' is not owned: the hands");
			}
			Get(b, "light", g.Host().LightOn, c);
			Get(b, "tiers", g.Tiers, c);
			for (auto it = g.Tiers.begin(); it != g.Tiers.end();)
			{
				const Tool* t = g.Data->Hand.FindTool(it->first);
				it->second = std::clamp(it->second, 0, t ? static_cast<int>(t->Tiers.size()) : 0);
				it = it->second == 0 ? g.Tiers.erase(it) : std::next(it);
			}
			Get(b, "skills", g.Host().SkillClock, c);
			for (auto it = g.Host().SkillClock.begin(); it != g.Host().SkillClock.end();)
				it = g.Data->Hand.FindSkill(it->first) && it->second >= 0.0f ? std::next(it) : g.Host().SkillClock.erase(it);
		}

		// ---- tree: the upgrade nodes bought, with their levels
		void WriteTree(const Game& g, const SaveFile&, json& b) { b["levels"] = g.PerkLevel; }
		void ReadTree(Game& g, SaveFile& f, const json& b, Ctx& c)
		{
			std::map<std::string, int> levels;
			if (!Get(b, "levels", levels, c)) return;
			for (const auto& [id, saved] : levels)
			{
				const Perk* p = g.Data->Hand.FindPerk(id);
				if (!p) { c.Warn("the node '" + id + "' is no longer in the tree: skipped"); continue; }
				const int level = f.Version < 2 ? (saved + p->Merged - 1) / p->Merged : saved;   // (rounded up: nothing bought is lost)
				if (level > p->Levels) c.Warn("the node '" + id + "' has " + std::to_string(p->Levels) + " levels now: " + std::to_string(level) + " cut to them");
				if (level > 0) g.PerkLevel[id] = std::min(level, p->Levels);
			}
		}

		// ---- house: the furniture bought (the free pieces come with their rooms and are not listed), the night's pot and who sold what
		// (propuesta-casa-y-dormir.md 4). The day's marks of SoldByYou and SoldAlone go with the day block.
		void WriteHouse(const Game& g, const SaveFile&, json& b)
		{
			b["furniture"] = g.Furniture;
			b["nightBase"] = g.NightBase;
			b["soldByYou"] = g.SoldByYou;
			b["soldAlone"] = g.SoldAlone;
		}
		void ReadHouse(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			std::vector<std::string> furniture;
			if (Get(b, "furniture", furniture, c))
				for (const std::string& id : furniture)
				{
					if (g.Data->Hand.FindFurniture(id)) g.Furniture.insert(id);
					else c.Warn("the piece '" + id + "' is no longer in hands.json house: skipped");
				}
			double night = 0.0;
			if (Get(b, "nightBase", night, c))
			{
				if (std::isfinite(night) && night >= 0.0) g.NightBase = night;
				else c.Warn("'nightBase' is not a coin count: an empty pot");
			}
			Get(b, "soldByYou", g.SoldByYou, c);
			Get(b, "soldAlone", g.SoldAlone, c);
		}

		// ---- garden: the beds of the vega in their placements' order (taken, sown, grown, the pieces waiting, the crop chosen), the foods
		// working by stat with their seconds left, and the counts (the crops kept are in the economy's stock under their ids). The beds do
		// not grow while away (the progress while away is the automatons' only).
		void WriteGarden(const Game& g, const SaveFile&, json& b)
		{
			json beds = json::array();
			for (const BedInstance& bed : g.Beds)
				beds.push_back({ { "owned", bed.Owned }, { "crop", bed.Crop }, { "grown", bed.Grown }, { "ready", bed.Ready }, { "choice", bed.Choice } });
			b["beds"] = beds;
			json buffs = json::object();
			for (const auto& [stat, buff] : g.Host().Buffs) buffs[stat] = { { "power", buff.Power }, { "left", buff.Left }, { "from", buff.From } };
			b["buffs"] = buffs;
			b["harvested"] = g.Harvested;
			b["eaten"] = g.Eaten;
			b["cooked"] = g.Cooked;
		}
		void ReadGarden(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			const Hands::GardenDef& gd = g.Data->Hand.Garden;
			if (const auto it = b.find("beds"); it != b.end() && it->is_array())
			{
				if (it->size() != g.Beds.size()) c.Warn("the garden had " + std::to_string(it->size()) + " beds and has " + std::to_string(g.Beds.size()) + ": the first ones read");
				for (size_t i = 0; i < it->size() && i < g.Beds.size(); ++i)
				{
					const json& o = (*it)[i];
					BedInstance& bed = g.Beds[i];
					Get(o, "owned", bed.Owned, c);
					std::string crop, choice;
					if (Get(o, "crop", crop, c) && !crop.empty())
					{
						if (const Hands::Crop* def = gd.Find(crop))
						{
							bed.Crop = crop;
							Get(o, "grown", bed.Grown, c);
							Get(o, "ready", bed.Ready, c);
							bed.Grown = std::clamp(std::isfinite(bed.Grown) ? bed.Grown : 0.0f, 0.0f, def->GrowSeconds);
							bed.Ready = std::max(0, bed.Ready);
						}
						else c.Warn("the crop '" + crop + "' is no longer in hands.json garden: the bed is bare");
					}
					if (Get(o, "choice", choice, c) && gd.Find(choice)) bed.Choice = choice;
				}
			}
			if (const auto it = b.find("buffs"); it != b.end() && it->is_object())
				for (const auto& [stat, o] : it->items())
				{
					if (stat != "walk" && stat != "load" && stat != "damage") { c.Warn("the food on '" + stat + "' is not a stat the garden gives: skipped"); continue; }
					BuffState buff;
					Get(o, "power", buff.Power, c);
					Get(o, "left", buff.Left, c);
					Get(o, "from", buff.From, c);
					if (std::isfinite(buff.Power) && std::isfinite(buff.Left) && buff.Power > 0.0f && buff.Left > 0.0f) g.Host().Buffs[stat] = buff;
				}
			Get(b, "harvested", g.Harvested, c);
			Get(b, "eaten", g.Eaten, c);
			Get(b, "cooked", g.Cooked, c);
		}

		// ---- mine: the works bought, the ore at the stops and in the train, where it stands, the counts (the miners are hired again from the works)
		void WriteMine(const Game& g, const SaveFile&, json& b)
		{
			const MineState& m = g.Mine;
			b["works"] = m.Works;
			b["restored"] = m.Restored;
			json piles = json::object();
			for (size_t i = 0; i < m.Piles.size() && i < g.Data->Mine.Stops.size(); ++i) piles[g.Data->Mine.Stops[i].Id] = m.Piles[i];
			b["piles"] = piles;
			b["train"] = { { "s", m.Train.S }, { "route", m.Train.Route }, { "load", m.Train.Load } };
			b["mined"] = m.Mined;
			b["byMiners"] = m.ByMiners;
			b["sold"] = m.Sold;
			b["tips"] = m.Tips;
			b["coins"] = m.Coins;
		}
		void ReadMine(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			const MineDef& d = g.Data->Mine;
			MineState& m = g.Mine;
			const auto ores = [&](std::map<std::string, int>& load)
			{
				for (auto it = load.begin(); it != load.end();)
				{
					if (!d.Ores.count(it->first)) { c.Warn("the ore '" + it->first + "' is no longer in mine.json: skipped"); it = load.erase(it); }
					else it = it->second <= 0 ? load.erase(it) : std::next(it);
				}
			};
			std::map<std::string, int> works;
			Get(b, "works", works, c);
			for (const auto& [id, level] : works)
			{
				const MineDef::Work* w = d.FindWork(id);
				if (!w) { c.Warn("the mine's work '" + id + "' is no longer in mine.json: skipped"); continue; }
				if (level > 0) m.Works[id] = std::min(level, w->Levels);
			}
			if (const auto it = b.find("piles"); it != b.end() && it->is_object())
				for (size_t i = 0; i < d.Stops.size(); ++i) { Get(*it, d.Stops[i].Id.c_str(), m.Piles[i], c); ores(m.Piles[i]); }
			Get(b, "mined", m.Mined, c);
			Get(b, "byMiners", m.ByMiners, c);
			Get(b, "sold", m.Sold, c);
			Get(b, "tips", m.Tips, c);
			Get(b, "coins", m.Coins, c);
			if (const auto it = b.find("restored"); it != b.end() && it->is_array())
			{
				for (const json& id : *it)
				{
					if (id.is_string() && d.FindSection(id.get<std::string>()) >= 0) m.Restored.insert(id.get<std::string>());
					else c.Warn("a stretch of the mine is no longer in mine.json: skipped");
				}
			}
			else if (!m.Works.empty() || m.Mined > 0)   // (played before the mine was found in ruins: what one could reach stays lit)
				for (const MineDef::Section& s : d.Sections)
					if (s.After.empty() || g.MineLevel(s.After) > 0) m.Restored.insert(s.Id);
			if (const auto it = b.find("train"); it != b.end() && it->is_object())
			{
				float s = m.Train.S;
				Get(*it, "s", s, c);
				Get(*it, "route", m.Train.Route, c);
				if (m.Train.Route != 1 || !g.WayOpen()) m.Train.Route = 0;
				if (std::isfinite(s)) m.Train.S = std::clamp(s, d.TipS, std::max(d.TipS, g.TrainMost()));
				Get(*it, "load", m.Train.Load, c);
				ores(m.Train.Load);
			}
			g.HireMiners();
		}

		// ---- sites: the goals' works, built and in progress (what was delivered), where they stand (the workbench is placed)
		void WriteSites(const Game& g, const SaveFile&, json& b)
		{
			json list = json::array();
			for (const SiteInstance& s : g.Sites)
				list.push_back({ { "goal", s.Target->Id }, { "at", Vec2(s.At) }, { "yaw", s.Yaw }, { "delivered", s.Delivered }, { "given", s.Given },
					{ "loaded", s.Loaded }, { "built", s.Built }, { "held", s.Held } });
			b["list"] = list;
		}
		void ReadSites(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			const auto it = b.find("list");
			if (it == b.end() || !it->is_array()) return;
			std::set<int> used;
			for (const json& s : *it)
			{
				std::string goal;
				Get(s, "goal", goal, c);
				int found = -1;
				for (size_t i = 0; i < g.Sites.size(); ++i)
					if (g.Sites[i].Target->Id == goal && !used.count(static_cast<int>(i))) { found = static_cast<int>(i); break; }
				c.SiteMap.push_back(found);
				if (found < 0) { c.Warn("the goal '" + goal + "' has no site now: skipped"); continue; }
				used.insert(found);
				SiteInstance& st = g.Sites[static_cast<size_t>(found)];
				if (st.Target->Replaces.empty())   // (what rises over another, the house's phases, stands where the layout has it now: a look may move it)
				{
					GetVec2(s, "at", st.At, c);
					Get(s, "yaw", st.Yaw, c);
				}
				Get(s, "delivered", st.Delivered, c);
				Get(s, "given", st.Given, c);
				Get(s, "loaded", st.Loaded, c);
				Get(s, "built", st.Built, c);
				Get(s, "held", st.Held, c);
				// it asks for less than when this was saved: what was left over goes back to the stock
				if (!st.Built)
					for (const auto& [mat, n] : st.Target->Materials)
						if (const auto given = st.Given.find(mat); given != st.Given.end() && given->second > n) { g.Stock[mat] += given->second - n; given->second = n; }
			}
			// a goal this save does not know: built already if it had what this one opens now (the workshop: the automatons came with the house)
			for (size_t i = 0; i < g.Sites.size(); ++i)
				if (SiteInstance& st = g.Sites[i]; !used.count(static_cast<int>(i)) && !st.Target->Since.empty() && g.Built(st.Target->Since)) { st.Built = true; st.Delivered = st.Target->Amount; }
			// a save from before the works after hito 1: the house it had open is still open
			if (!it->empty() && !it->front().contains("held"))
				for (SiteInstance& st : g.Sites) st.Held = !st.Built && !st.Target->Held.empty() && g.Built(st.Target->Held);
		}

		// ---- hitos: paid in parts, their work, open
		void WriteHitos(const Game& g, const SaveFile&, json& b)
		{
			json list = json::array();
			for (const HitoInstance& h : g.Hitos)
				list.push_back({ { "id", h.Def->Id }, { "delivered", h.Delivered }, { "paid", h.Paid }, { "work", h.Work }, { "open", h.Open } });
			b["list"] = list;
			b["opened"] = g.HitosOpened;
		}
		void ReadHitos(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			if (const auto it = b.find("list"); it != b.end() && it->is_array())
				for (const json& h : *it)
				{
					std::string id;
					Get(h, "id", id, c);
					const int k = g.HitoIndex(id);
					if (k < 0) { c.Warn("the hito '" + id + "' is no longer in economy.json: skipped"); continue; }
					HitoInstance& hi = g.Hitos[static_cast<size_t>(k)];
					Get(h, "delivered", hi.Delivered, c);
					Get(h, "paid", hi.Paid, c);
					Get(h, "work", hi.Work, c);
					Get(h, "open", hi.Open, c);
				}
			Get(b, "opened", g.HitosOpened, c);
		}

		// ---- nodes: the pines and the rocks (health, felled or growing back with its time, the logs lying)
		void WriteNodes(const Game& g, const SaveFile&, json& b)
		{
			json list = json::array();
			for (const NodeInstance& n : g.Nodes)
				list.push_back({ { "element", n.Element }, { "at", Vec2(n.At) }, { "scale", n.Scale }, { "health", n.Health }, { "full", n.Rule ? n.Rule->Health : 0.0f },
					{ "state", NodeStateName(n.State) }, { "timer", n.Timer }, { "lying", n.Lying }, { "fallYaw", n.FallYaw }, { "byBot", n.ByBot } });
			b["list"] = list;
		}
		void ReadNodes(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			const auto it = b.find("list");
			if (it == b.end() || !it->is_array()) return;
			std::vector<bool> used(g.Nodes.size(), false);
			int lost = 0;
			for (size_t k = 0; k < it->size(); ++k)
			{
				const json& n = (*it)[k];
				std::string element;
				glm::vec2 at{ 0.0f };
				Get(n, "element", element, c);
				GetVec2(n, "at", at, c);
				// the same index if it is the same element on the same spot (the layout unchanged), else the free one of that element nearest
				// the spot within half a metre
				int found = -1;
				if (k < g.Nodes.size() && !used[k] && g.Nodes[k].Element == element && glm::length(g.Nodes[k].At - at) < 0.5f) found = static_cast<int>(k);
				for (size_t i = 0; i < g.Nodes.size() && found < 0; ++i)
					if (!used[i] && g.Nodes[i].Element == element && glm::length(g.Nodes[i].At - at) < 0.5f) found = static_cast<int>(i);
				c.NodeMap.push_back(found);
				if (found < 0) { ++lost; continue; }
				used[static_cast<size_t>(found)] = true;
				NodeInstance& ni = g.Nodes[static_cast<size_t>(found)];
				Get(n, "scale", ni.Scale, c);
				Get(n, "health", ni.Health, c);
				std::string state;
				if (Get(n, "state", state, c))
				{
					bool known = false;
					for (const NodeState s : kStates) if (state == NodeStateName(s)) { ni.State = s; known = true; }
					if (!known) c.Warn("a node's state '" + state + "' is unknown: standing");
				}
				// what is standing keeps the share of its health it had, whatever the rules say now of the whole of it
				if (ni.State == NodeState::Standing && ni.Rule)
				{
					float full = 0.0f;
					if (n.contains("full")) Get(n, "full", full, c);
					if (full <= 0.0f) ni.Health = ni.Rule->Health;
					else if (full != ni.Rule->Health) ni.Health = ni.Rule->Health * std::clamp(ni.Health / full, 0.0f, 1.0f);
				}
				Get(n, "timer", ni.Timer, c);
				Get(n, "lying", ni.Lying, c);
				Get(n, "fallYaw", ni.FallYaw, c);
				Get(n, "byBot", ni.ByBot, c);
			}
			if (lost > 0) c.Warn(std::to_string(lost) + " saved nodes are not on the island now: skipped");
		}

		// ---- posts: the small chargers bought (their places and queues go with the chargers block)
		void WritePosts(const Game& g, const SaveFile&, json& b)
		{
			json list = json::array();
			for (const PostInstance& p : g.Posts) list.push_back({ { "id", p.Def->Id }, { "built", p.Built }, { "slots", p.SlotBot }, { "queue", p.Queue } });
			b["list"] = list;
		}
		void ReadPosts(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			const auto it = b.find("list");
			if (it == b.end() || !it->is_array()) return;
			for (const json& p : *it)
			{
				std::string id;
				Get(p, "id", id, c);
				const int k = g.PostIndex(id);
				c.PostMap.push_back(k);
				if (k < 0) { c.Warn("the post '" + id + "' is no longer in economy.json: skipped"); continue; }
				Get(p, "built", g.Posts[static_cast<size_t>(k)].Built, c);
			}
		}

		// ---- ground: the logs rolling down T1, floating down the flume, the pieces sliding down T2 and T3
		void WriteGround(const Game& g, const SaveFile&, json& b)
		{
			b["rolling"] = g.Rolling;
			b["floating"] = g.Floating;
			json sliding = json::array();
			for (const Slide& s : g.Sliding) sliding.push_back({ { "left", s.Left }, { "resource", s.Resource }, { "site", s.Site }, { "bot", s.Bot } });
			b["sliding"] = sliding;
		}
		void ReadGround(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			Get(b, "rolling", g.Rolling, c);
			Get(b, "floating", g.Floating, c);
			if (const auto it = b.find("sliding"); it != b.end() && it->is_array())
				for (const json& s : *it)
				{
					Slide sl;
					int site = -1;
					Get(s, "left", sl.Left, c);
					Get(s, "resource", sl.Resource, c);
					Get(s, "site", site, c);
					Get(s, "bot", sl.Bot, c);
					sl.Site = MapIndex(c.SiteMap, site);
					if (sl.Site < 0) { c.Warn("a piece on a chute that is gone: skipped"); continue; }
					g.Sliding.push_back(sl);
				}
		}

		// ---- bots: the automatons (trade, where, task, battery, load, charger)
		void WriteBots(const Game& g, const SaveFile&, json& b)
		{
			json list = json::array();
			for (const Bot& bot : g.Bots)
				list.push_back({ { "kind", bot.Kind }, { "at", Vec2(bot.At) }, { "yaw", bot.Yaw }, { "task", kTasks[static_cast<int>(bot.Task)] },
					{ "target", bot.Target }, { "planks", bot.Planks }, { "solo", bot.Solo }, { "cargo", bot.Cargo }, { "cargoByBot", bot.CargoByBot },
					{ "drop", kDrops[static_cast<int>(bot.Drop)] }, { "dropSite", bot.DropSite }, { "timer", bot.Timer }, { "work", bot.Work },
					{ "battery", bot.Battery }, { "slot", bot.Slot }, { "charger", bot.Charger }, { "idle", bot.Idle }, { "look", bot.Look },
					{ "stuck", bot.Stuck }, { "route", Vec2s(bot.Route) }, { "last", Vec2(bot.Last) }, { "working", bot.Working } });
			b["list"] = list;
		}
		void ReadBots(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			const auto it = b.find("list");
			if (it == b.end() || !it->is_array()) return;
			for (const json& j : *it)
			{
				Bot bot;
				Get(j, "kind", bot.Kind, c);
				if (!g.Data->Econ.FindBotKind(bot.Kind)) { c.Warn("an automaton of the trade '" + bot.Kind + "', no longer in economy.json: skipped"); c.BotMap.push_back(-1); continue; }
				GetVec2(j, "at", bot.At, c);
				Get(j, "yaw", bot.Yaw, c);
				std::string task = "idle", drop = "none";
				Get(j, "task", task, c);
				Get(j, "drop", drop, c);
				const int t = NameIndex(kTasks, task), d = NameIndex(kDrops, drop);
				bot.Task = t < 0 ? BotTask::Idle : static_cast<BotTask>(t);
				bot.Drop = d < 0 ? BotDrop::None : static_cast<BotDrop>(d);
				Get(j, "target", bot.Target, c);
				Get(j, "planks", bot.Planks, c);
				Get(j, "solo", bot.Solo, c);
				Get(j, "cargo", bot.Cargo, c);
				Get(j, "cargoByBot", bot.CargoByBot, c);
				Get(j, "dropSite", bot.DropSite, c);
				Get(j, "timer", bot.Timer, c);
				Get(j, "work", bot.Work, c);
				Get(j, "battery", bot.Battery, c);
				Get(j, "slot", bot.Slot, c);
				Get(j, "charger", bot.Charger, c);
				Get(j, "idle", bot.Idle, c);
				Get(j, "look", bot.Look, c);
				Get(j, "stuck", bot.Stuck, c);
				std::vector<std::vector<float>> route;
				if (Get(j, "route", route, c))
					for (const std::vector<float>& p : route) if (p.size() == 2) bot.Route.push_back({ p[0], p[1] });
				GetVec2(j, "last", bot.Last, c);
				Get(j, "working", bot.Working, c);
				// the indices onto this content: the node or bench it works, the site it takes its load to, the charger
				// (a block that was missing maps nothing: what pointed into it is lost, and the bot starts its work again)
				bool lost = false;
				if (bot.Target >= 0 && bot.Kind == g.Data->Hours.LanternBot) { if (bot.Target >= static_cast<int>(g.Hours.Lit.size())) { bot.Target = -1; lost = true; } }
				else if (bot.Kind == g.Data->Clay.Bot) {}   // (its three jobs, no index)
				else if (bot.Kind == g.Data->Hand.Garden.Gardener) { if (bot.Target >= static_cast<int>(g.Beds.size())) { bot.Target = -1; lost = true; } }
				else if (bot.Target >= 0) { bot.Target = MapIndex(bot.Kind == "sawyer" ? c.SiteMap : c.NodeMap, bot.Target); lost |= bot.Target < 0; }
				if (bot.DropSite >= 0) { bot.DropSite = MapIndex(c.SiteMap, bot.DropSite); lost |= bot.DropSite < 0; }
				if (bot.Charger > 0) { const int p = MapIndex(c.PostMap, bot.Charger - 1); bot.Charger = p < 0 ? 0 : 1 + p; lost |= p < 0; }
				if (lost)
				{
					bot.Task = BotTask::Idle;
					bot.Target = bot.DropSite = bot.Slot = -1;
					bot.Drop = BotDrop::None;
					bot.Route.clear();
					bot.Timer = 0.0f;
				}
				c.BotMap.push_back(static_cast<int>(g.Bots.size()));
				g.Bots.push_back(std::move(bot));
			}
		}

		// ---- chargers: who is in each place of the station's charger and of the posts, and their queues
		void WriteChargers(const Game& g, const SaveFile&, json& b)
		{
			b["slots"] = g.SlotBot;
			b["queue"] = g.ChargeQueue;
		}
		std::vector<int> MapBots(const std::vector<int>& saved, const Ctx& c)
		{
			std::vector<int> out;
			for (const int k : saved) out.push_back(k < 0 ? -1 : c.BotMap.empty() ? k : MapIndex(c.BotMap, k));
			return out;
		}
		void ReadChargers(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			std::vector<int> slots, queue;
			if (Get(b, "slots", slots, c))
			{
				slots = MapBots(slots, c);
				for (size_t i = 0; i < g.SlotBot.size() && i < slots.size(); ++i) g.SlotBot[i] = slots[i];
			}
			if (Get(b, "queue", queue, c))
				for (const int k : MapBots(queue, c)) if (k >= 0) g.ChargeQueue.push_back(k);
		}
		// the posts' places and queues (saved in the posts block, read here once the bots are known)
		void ReadPostSlots(Game& g, const json& posts, Ctx& c)
		{
			const auto it = posts.find("list");
			if (it == posts.end() || !it->is_array()) return;
			for (size_t k = 0; k < it->size(); ++k)
			{
				const int p = MapIndex(c.PostMap, static_cast<int>(k));
				if (p < 0) continue;
				PostInstance& pi = g.Posts[static_cast<size_t>(p)];
				std::vector<int> slots, queue;
				if (Get((*it)[k], "slots", slots, c))
				{
					slots = MapBots(slots, c);
					for (size_t i = 0; i < pi.SlotBot.size() && i < slots.size(); ++i) pi.SlotBot[i] = slots[i];
				}
				if (Get((*it)[k], "queue", queue, c))
					for (const int b : MapBots(queue, c)) if (b >= 0) pi.Queue.push_back(b);
			}
		}

		// ---- autos: the auto recipes' levels (the water saw's big wheel) and their timers
		void WriteAutos(const Game& g, const SaveFile&, json& b)
		{
			b["levels"] = g.AutoLevel;
			b["timers"] = g.AutoTimer;
		}
		void ReadAutos(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			std::map<std::string, int> levels;
			std::map<std::string, float> timers;
			if (Get(b, "levels", levels, c))
				for (const auto& [goal, n] : levels)
				{
					if (!g.Data->Econ.FindGoal(goal)) { c.Warn("the goal '" + goal + "' of an auto level is no longer in economy.json: skipped"); continue; }
					int most = -1;   // the levels its auto recipe has (none listed: no cap known)
					for (const Hands::Recipe& r : g.Data->Hand.AutoRecipes) if (r.Goal == goal) most = std::max(most, r.Levels);
					if (most >= 0 && n > most) c.Warn("the auto level of '" + goal + "' cut to its " + std::to_string(most) + " levels");
					g.AutoLevel[goal] = most >= 0 ? std::min(n, most) : n;
				}
			if (Get(b, "timers", timers, c))
				for (const auto& [goal, t] : timers) if (g.Data->Econ.FindGoal(goal)) g.AutoTimer[goal] = t;
		}

		// ---- day: the day and the marks its summary counts from
		void WriteDay(const Game& g, const SaveFile&, json& b)
		{
			b["day"] = g.Day;
			b["time"] = g.DayTime;
			std::vector<std::string> built;
			for (size_t i = 0; i < g.Sites.size() && i < g.DayStart.Built.size(); ++i) if (g.DayStart.Built[i]) built.push_back(g.Sites[i].Target->Id);
			b["start"] = { { "clock", g.DayStart.Clock }, { "coins", g.DayStart.Coins }, { "botCoins", g.DayStart.BotCoins }, { "soldByYou", g.DayStart.SoldByYou },
				{ "soldAlone", g.DayStart.SoldAlone }, { "felled", g.DayStart.Felled },
				{ "botFelled", g.DayStart.BotFelled }, { "stones", g.DayStart.Stones }, { "built", built } };
		}
		void ReadDay(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			Get(b, "day", g.Day, c);
			if (Get(b, "time", g.DayTime, c)) g.DayTime = std::isfinite(g.DayTime) ? std::clamp(g.DayTime, 0.0f, g.Data->Hand.Day.Length()) : 0.0f;
			const auto it = b.find("start");
			if (it == b.end() || !it->is_object()) return;
			const json& s = *it;
			Get(s, "clock", g.DayStart.Clock, c);
			Get(s, "coins", g.DayStart.Coins, c);
			Get(s, "botCoins", g.DayStart.BotCoins, c);
			Get(s, "soldByYou", g.DayStart.SoldByYou, c);
			Get(s, "soldAlone", g.DayStart.SoldAlone, c);
			Get(s, "felled", g.DayStart.Felled, c);
			Get(s, "botFelled", g.DayStart.BotFelled, c);
			Get(s, "stones", g.DayStart.Stones, c);
			std::vector<std::string> built;
			if (Get(s, "built", built, c))
				for (size_t i = 0; i < g.Sites.size() && i < g.DayStart.Built.size(); ++i)
					g.DayStart.Built[i] = std::find(built.begin(), built.end(), g.Sites[i].Target->Id) != built.end();
		}

		// ---- stats: the clock and the counters (the summaries, the steps, the automatons' share)
		void WriteStats(const Game& g, const SaveFile&, json& b)
		{
			b["clock"] = g.Clock;
			b["crafted"] = g.Crafted;
			b["felled"] = g.Felled;
			b["botEarned"] = g.BotEarned;
			b["botEarnedFraction"] = g.BotEarnedFraction;
			b["botLogShare"] = g.BotLogShare;
			b["botStones"] = g.BotStones;
			b["botStonesFed"] = g.BotStonesFed;
			b["sawyerLogs"] = g.SawyerLogs;
			b["lyingIntegral"] = g.LyingIntegral;
			b["autoWorked"] = g.AutoWorked;
			b["flumeArrived"] = g.FlumeArrived;
			b["totalStrikes"] = g.TotalStrikes;
			b["coinsEarned"] = g.CoinsEarned;
			b["streak"] = g.Host().Streak;
			b["chuteArrived"] = g.ChuteArrived;
			b["slideSold"] = g.SlideSold;
			b["slideFed"] = g.SlideFed;
			b["slideCoins"] = g.SlideCoins;
			b["chainFelled"] = g.ChainFelled;
			b["botFelled"] = g.BotFelled;
			b["botCarried"] = g.BotCarried;
		}
		void ReadStats(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			Get(b, "clock", g.Clock, c);
			Get(b, "crafted", g.Crafted, c);
			Get(b, "felled", g.Felled, c);
			Get(b, "botEarned", g.BotEarned, c);
			Get(b, "botEarnedFraction", g.BotEarnedFraction, c);
			Get(b, "botLogShare", g.BotLogShare, c);
			Get(b, "botStones", g.BotStones, c);
			Get(b, "botStonesFed", g.BotStonesFed, c);
			Get(b, "sawyerLogs", g.SawyerLogs, c);
			Get(b, "lyingIntegral", g.LyingIntegral, c);
			Get(b, "autoWorked", g.AutoWorked, c);
			Get(b, "flumeArrived", g.FlumeArrived, c);
			Get(b, "totalStrikes", g.TotalStrikes, c);
			Get(b, "coinsEarned", g.CoinsEarned, c);
			Get(b, "streak", g.Host().Streak, c);
			Get(b, "chuteArrived", g.ChuteArrived, c);
			Get(b, "slideSold", g.SlideSold, c);
			Get(b, "slideFed", g.SlideFed, c);
			Get(b, "slideCoins", g.SlideCoins, c);
			Get(b, "chainFelled", g.ChainFelled, c);
			Get(b, "botFelled", g.BotFelled, c);
			Get(b, "botCarried", g.BotCarried, c);
		}

		// ---- player: where the app's player stands and looks
		void WritePlayer(const Game&, const SaveFile& f, json& b)
		{
			if (!f.Player.Valid) return;
			b["position"] = { f.Player.Position.x, f.Player.Position.y, f.Player.Position.z };
			b["yaw"] = f.Player.Yaw;
			b["pitch"] = f.Player.Pitch;
		}
		void ReadPlayer(Game&, SaveFile& f, const json& b, Ctx& c)
		{
			std::vector<float> p;
			if (!Get(b, "position", p, c) || p.size() != 3) return;
			f.Player.Position = { p[0], p[1], p[2] };
			Get(b, "yaw", f.Player.Yaw, c);
			Get(b, "pitch", f.Player.Pitch, c);
			f.Player.Valid = std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
		}

		// ---- offline: the automatons' income measured while playing
		void WriteOffline(const Game&, const SaveFile& f, json& b)
		{
			json marks = json::array();
			for (const auto& [clock, earned] : f.Income.Marks) marks.push_back(json::array({ clock, earned }));
			b["marks"] = marks;
		}
		void ReadOffline(Game&, SaveFile& f, const json& b, Ctx& c)
		{
			std::vector<std::pair<float, long long>> marks;
			if (Get(b, "marks", marks, c)) f.Income.Marks = std::move(marks);
		}

		// ---- map: the ground walked by
		void WriteMap(const Game&, const SaveFile& f, json& b) { b["seen"] = f.Map; }
		void ReadMap(Game&, SaveFile& f, const json& b, Ctx& c) { Get(b, "seen", f.Map, c); }

		// ---- story: its beats told (Story.h)
		void WriteStory(const Game& g, const SaveFile&, json& b) { b["told"] = std::vector<std::string>(g.Told.begin(), g.Told.end()); }
		void ReadStory(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			std::vector<std::string> told;
			if (Get(b, "told", told, c)) g.Told = { told.begin(), told.end() };
		}

		// ---- elders: the wrench, the parts found, the old automatons mended (Elders.h)
		void WriteElders(const Game& g, const SaveFile&, json& b)
		{
			b["wrench"] = g.Elders.Wrench;
			b["parts"] = g.Elders.Parts;
			b["awake"] = g.Elders.Awake;
			b["loaded"] = g.Elders.Loaded;
			b["filled"] = g.Elders.Filled;
			b["coins"] = g.Elders.Coins;
		}
		void ReadElders(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			EldersState& e = g.Elders;
			Get(b, "wrench", e.Wrench, c);
			for (const auto& [key, to] : { std::pair{ "parts", &e.Parts }, std::pair{ "awake", &e.Awake } })
			{
				std::vector<std::string> ids;
				if (Get(b, key, ids, c)) for (const std::string& id : ids) if (g.Data->Elders.Find(id) >= 0) to->insert(id);
			}
			Get(b, "loaded", e.Loaded, c);
			Get(b, "filled", e.Filled, c);
			Get(b, "coins", e.Coins, c);
		}

		// ---- clay: the kiln of the vega, what is in it, and what its tiles built (Clay.h)
		void WriteClay(const Game& g, const SaveFile&, json& b)
		{
			const ClayState& k = g.Clay;
			b = { { "built", k.Built }, { "byBot", k.ByBot }, { "loaded", k.Loaded }, { "burning", k.Burning }, { "ready", k.Ready }, { "left", k.Left }, { "cooling", k.Cooling },
				{ "works", k.Works }, { "fired", k.Fired }, { "tiles", k.Tiles }, { "botTiles", k.BotTiles } };
		}
		void ReadClay(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			ClayState& k = g.Clay;
			Get(b, "built", k.Built, c);
			Get(b, "byBot", k.ByBot, c);
			for (const auto& [key, to] : { std::pair{ "loaded", &k.Loaded }, std::pair{ "burning", &k.Burning }, std::pair{ "ready", &k.Ready }, std::pair{ "fired", &k.Fired }, std::pair{ "tiles", &k.Tiles }, std::pair{ "botTiles", &k.BotTiles } })
			{
				Get(b, key, *to, c);
				*to = std::max(*to, 0);
			}
			Get(b, "left", k.Left, c);
			Get(b, "cooling", k.Cooling, c);
			std::vector<std::string> ids;
			if (Get(b, "works", ids, c)) for (const std::string& id : ids) if (g.Data->Clay.Find(id) >= 0) k.Works.insert(id);
		}

		// ---- village: what of it came back, what is in the forge's fire and what is asked for (Village.h)
		json AskOut(const AskState& a) { return { { "resource", a.Resource }, { "count", a.Count }, { "given", a.Given }, { "number", a.Number }, { "since", std::min(a.Since, 1e6f) } }; }
		void AskIn(const Game& g, const json& b, const char* key, AskState& a, Ctx& c)
		{
			const auto it = b.find(key);
			if (it == b.end() || !it->is_object()) return;
			Get(*it, "resource", a.Resource, c);
			Get(*it, "count", a.Count, c);
			Get(*it, "given", a.Given, c);
			Get(*it, "number", a.Number, c);
			Get(*it, "since", a.Since, c);
			a.Number = std::clamp(a.Number, 0, 1000000);
			a.Since = std::isfinite(a.Since) ? std::max(a.Since, 0.0f) : 0.0f;
			a.Count = std::max(a.Count, 0);
			a.Given = std::clamp(a.Given, 0, a.Count);
			if (!a.Resource.empty() && !g.Data->Econ.SalePrices.count(a.Resource)) { a.Resource.clear(); a.Count = a.Given = 0; }
		}
		void WriteVillage(const Game& g, const SaveFile&, json& b)
		{
			const VillageState& v = g.Village;
			b = { { "back", v.Back }, { "errands", v.Errands }, { "feast", v.Feast }, { "choice", v.Choice }, { "piece", v.Piece }, { "batch", v.Batch }, { "blows", v.Blows },
				{ "heat", v.Heat }, { "forged", v.Forged }, { "market", AskOut(v.Market) }, { "errand", AskOut(v.Errand) } };
		}
		void ReadVillage(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			VillageState& v = g.Village;
			std::vector<std::string> ids;
			if (Get(b, "back", ids, c)) for (const std::string& id : ids) if (g.Data->Village.Find(id)) v.Back.insert(id);
			for (const auto& [key, to] : { std::pair{ "errands", &v.Errands }, std::pair{ "batch", &v.Batch }, std::pair{ "blows", &v.Blows }, std::pair{ "forged", &v.Forged } })
			{
				Get(b, key, *to, c);
				*to = std::clamp(*to, 0, 1000000);
			}
			Get(b, "feast", v.Feast, c);
			Get(b, "choice", v.Choice, c);
			Get(b, "piece", v.Piece, c);
			Get(b, "heat", v.Heat, c);
			v.Heat = std::isfinite(v.Heat) ? std::clamp(v.Heat, 0.0f, g.Data->Village.Heat) : 0.0f;
			v.Batch = std::min(v.Batch, g.Data->Village.ForgeMost);
			if (!g.Data->Village.Design(v.Choice)) v.Choice.clear();
			if (!g.Data->Village.Design(v.Piece) || v.Batch < 1) { v.Piece.clear(); v.Batch = v.Blows = 0; }
			AskIn(g, b, "market", v.Market, c);
			AskIn(g, b, "errand", v.Errand, c);
		}

		// ---- fishing: what has been caught (Fishing.h; the line that is out is not kept)
		void WriteFishing(const Game& g, const SaveFile&, json& b) { b = { { "caught", g.Fishing.Caught }, { "used", g.Fishing.Used } }; }
		void ReadFishing(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			Get(b, "caught", g.Fishing.Caught, c);
			Get(b, "used", g.Fishing.Used, c);
			for (auto it = g.Fishing.Caught.begin(); it != g.Fishing.Caught.end();)
				if (it->second < 1 || !g.Data->Fishing.Find(it->first)) it = g.Fishing.Caught.erase(it); else ++it;
		}

		// ---- carpentry: the design chosen and the piece on the bench (Carpentry.h)
		void WriteCarpentry(const Game& g, const SaveFile&, json& b)
		{
			const CarpentryState& k = g.Carpentry;
			b = { { "choice", k.Choice }, { "piece", k.Piece }, { "joined", k.Joined }, { "made", k.Made }, { "used", k.Used }, { "botHarvested", g.BotHarvested } };
		}
		void ReadCarpentry(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			CarpentryState& k = g.Carpentry;
			Get(b, "choice", k.Choice, c);
			Get(b, "piece", k.Piece, c);
			Get(b, "joined", k.Joined, c);
			Get(b, "made", k.Made, c);
			Get(b, "used", k.Used, c);
			Get(b, "botHarvested", g.BotHarvested, c);
			k.Joined = std::max(k.Joined, 0);
			if (!g.Data->Carpentry.Find(k.Choice)) k.Choice.clear();
			if (!g.Data->Carpentry.Find(k.Piece)) { k.Piece.clear(); k.Joined = 0; }
		}

		// ---- boxes: the small sale boxes set up (economy.json stalls)
		void WriteBoxes(const Game& g, const SaveFile&, json& b) { b = { { "set", g.Boxes } }; }
		void ReadBoxes(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			std::vector<std::string> set;
			Get(b, "set", set, c);
			g.Boxes.clear();
			for (const std::string& id : set) if (g.Data->Econ.FindStall(id)) g.Boxes.insert(id);
		}

		// ---- rounds: the rounds done, the lights and the lamps (Rounds.h)
		void WriteRounds(const Game& g, const SaveFile&, json& b)
		{
			const RoundsState& r = g.Rounds;
			b = { { "done", r.Done }, { "lights", r.Lights }, { "gathered", r.Gathered }, { "lamps", r.Lamps }, { "given", r.Given }, { "came", r.Came }, { "coins", r.Coins } };
		}
		void ReadRounds(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			RoundsState& r = g.Rounds;
			Get(b, "done", r.Done, c);
			Get(b, "lights", r.Lights, c);
			Get(b, "gathered", r.Gathered, c);
			Get(b, "given", r.Given, c);
			Get(b, "coins", r.Coins, c);
			r.Done = std::max(r.Done, 0);
			r.Lights = std::max(r.Lights, 0);
			r.Gathered = std::max(r.Gathered, 0);
			for (const auto& [key, to] : { std::pair{ "lamps", &r.Lamps }, std::pair{ "came", &r.Came } })
			{
				std::vector<std::string> ids;
				if (Get(b, key, ids, c))
					for (const std::string& id : ids) { if (g.Data->Rounds.Find(id)) to->insert(id); else c.Warn("the lamp '" + id + "' is no longer in rounds.json: skipped"); }
			}
		}

		// ---- players: those who played here besides the one whose game it is (Players.h; the host's own things are in the other blocks). Loaded,
		// they are away until they come again.
		void WritePlayers(const Game& g, const SaveFile&, json& b)
		{
			json guests = json::array();
			for (size_t i = 1; i < g.Players.size(); ++i)
			{
				const PlayerState& p = g.Players[i];
				json buffs = json::object();
				for (const auto& [stat, f] : p.Buffs) buffs[stat] = { { "power", f.Power }, { "left", f.Left }, { "from", f.From } };
				guests.push_back({ { "name", p.Name }, { "carriedLogs", p.CarriedLogs }, { "carriedPlanks", p.CarriedPlanks }, { "carried", p.Carried }, { "active", p.ToolId },
					{ "light", p.LightOn }, { "skills", p.SkillClock }, { "buffs", buffs } });
			}
			b["guests"] = guests;
		}
		void ReadPlayers(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			const auto it = b.find("guests");
			if (it == b.end() || !it->is_array()) return;
			for (const json& j : *it)
			{
				PlayerState p;
				p.Here = false;
				Get(j, "name", p.Name, c);
				if (p.Name.empty()) { c.Warn("a player without a name: skipped"); continue; }
				Get(j, "carriedLogs", p.CarriedLogs, c);
				Get(j, "carriedPlanks", p.CarriedPlanks, c);
				Get(j, "carried", p.Carried, c);
				Get(j, "active", p.ToolId, c);
				Get(j, "light", p.LightOn, c);
				Get(j, "skills", p.SkillClock, c);
				p.CarriedLogs = std::max(p.CarriedLogs, 0);
				p.CarriedPlanks = std::max(p.CarriedPlanks, 0);
				std::erase_if(p.Carried, [](const auto& e) { return e.second <= 0; });
				std::erase_if(p.SkillClock, [&](const auto& e) { return !g.Data->Hand.FindSkill(e.first) || !(e.second >= 0.0f); });
				if (!g.Owned.count(p.ToolId)) p.ToolId = "hands";
				if (const auto foods = j.find("buffs"); foods != j.end() && foods->is_object())
					for (const auto& [stat, o] : foods->items())
					{
						BuffState f;
						Get(o, "power", f.Power, c);
						Get(o, "left", f.Left, c);
						Get(o, "from", f.From, c);
						if (std::isfinite(f.Power) && std::isfinite(f.Left) && f.Power > 0.0f && f.Left > 0.0f) p.Buffs[stat] = f;
					}
				g.Players.push_back(std::move(p));
			}
		}

		// ---- rides: the zip line's cable (Rides.h)
		void WriteRides(const Game& g, const SaveFile&, json& b) { b = { { "zip", g.ZipBuilt } }; }
		void ReadRides(Game& g, SaveFile&, const json& b, Ctx& c) { Get(b, "zip", g.ZipBuilt, c); }

		// ---- hours: the lanterns that burn (by their place, a look may move them in its list) and the boat's order
		void WriteHours(const Game& g, const SaveFile&, json& b)
		{
			std::vector<glm::vec2> lit;
			for (size_t i = 0; i < g.Hours.Lit.size(); ++i) if (g.Hours.Lit[i]) lit.push_back(g.Data->Hours.Lanterns[i]);
			b["lit"] = Vec2s(lit);
			b["byHand"] = g.Hours.ByHand;
			b["byBot"] = g.Hours.ByBot;
			b["order"] = { { "inPort", g.Hours.InPort }, { "resource", g.Hours.Resource }, { "count", g.Hours.Count }, { "given", g.Hours.Given },
				{ "orders", g.Hours.Orders }, { "filled", g.Hours.Filled }, { "since", std::min(g.Hours.Since, 1e6f) } };
		}
		void ReadHours(Game& g, SaveFile&, const json& b, Ctx& c)
		{
			HoursState& h = g.Hours;
			std::vector<std::vector<float>> lit;
			if (Get(b, "lit", lit, c))
				for (const std::vector<float>& p : lit)
					for (size_t i = 0; i < h.Lit.size() && p.size() == 2; ++i)
						if (glm::length(g.Data->Hours.Lanterns[i] - glm::vec2(p[0], p[1])) < 0.5f) h.Lit[i] = 1;
			Get(b, "byHand", h.ByHand, c);
			Get(b, "byBot", h.ByBot, c);
			const auto it = b.find("order");
			if (it == b.end() || !it->is_object()) return;
			Get(*it, "orders", h.Orders, c);
			Get(*it, "filled", h.Filled, c);
			Get(*it, "since", h.Since, c);
			Get(*it, "resource", h.Resource, c);
			Get(*it, "count", h.Count, c);
			Get(*it, "given", h.Given, c);
			Get(*it, "inPort", h.InPort, c);
			if (!std::isfinite(h.Since) || h.Since < 0.0f) h.Since = 1e6f;
			h.Orders = std::max(0, h.Orders);
			if (h.Count < 1 || h.Given < 0 || g.Data->Econ.SalePrices.count(h.Resource) == 0) { h.InPort = false; h.Count = h.Given = 0; h.Resource.clear(); }
		}

		struct Block
		{
			const char* Name;
			void (*Write)(const Game&, const SaveFile&, json&);
			void (*Read)(Game&, SaveFile&, const json&, Ctx&);
		};

		// The blocks, in the order they are read (the sites, nodes and posts before the bots that point at them; the bots before the
		// chargers; the house, a purchase that changes the stats like the tree, before anything that may read the stats). A new system adds
		// its line here, as the house did:
		//     { "house", WriteHouse, ReadHouse },
		// with WriteHouse filling its json object and ReadHouse reading it key by key with Get (a missing block: ReadHouse is not called).
		const std::vector<Block>& Blocks()
		{
			static const std::vector<Block> blocks = {
				{ "economy", WriteEconomy, ReadEconomy },
				{ "tools", WriteTools, ReadTools },
				{ "tree", WriteTree, ReadTree },
				{ "house", WriteHouse, ReadHouse },
				{ "garden", WriteGarden, ReadGarden },
				{ "sites", WriteSites, ReadSites },
				{ "hitos", WriteHitos, ReadHitos },
				{ "mine", WriteMine, ReadMine },
				{ "nodes", WriteNodes, ReadNodes },
				{ "posts", WritePosts, ReadPosts },
				{ "hours", WriteHours, ReadHours },
				{ "elders", WriteElders, ReadElders },
				{ "clay", WriteClay, ReadClay },
				{ "carpentry", WriteCarpentry, ReadCarpentry },
				{ "village", WriteVillage, ReadVillage },
				{ "fishing", WriteFishing, ReadFishing },
				{ "rides", WriteRides, ReadRides },
				{ "rounds", WriteRounds, ReadRounds },
				{ "players", WritePlayers, ReadPlayers },
				{ "boxes", WriteBoxes, ReadBoxes },
				{ "ground", WriteGround, ReadGround },
				{ "bots", WriteBots, ReadBots },
				{ "chargers", WriteChargers, ReadChargers },
				{ "autos", WriteAutos, ReadAutos },
				{ "day", WriteDay, ReadDay },
				{ "stats", WriteStats, ReadStats },
				{ "player", WritePlayer, ReadPlayer },
				{ "offline", WriteOffline, ReadOffline },
				{ "story", WriteStory, ReadStory },
				{ "map", WriteMap, ReadMap },
			};
			return blocks;
		}

		// After the load: every automaton's task agrees with the chargers' places and queues, and points at something that exists; one that
		// does not starts again from Idle (it decides anew in its next tick). Also what a missing block may leave out of step.
		void Reconcile(Game& g, std::vector<std::string>& warnings)
		{
			const int nb = static_cast<int>(g.Bots.size());
			const auto validBot = [&](int k) { return k >= 0 && k < nb; };
			for (int c = 0; c < g.Chargers(); ++c)
			{
				for (int& k : g.SlotsOf(c)) if (!validBot(k)) k = -1;
				std::vector<int>& q = g.QueueOf(c);
				q.erase(std::remove_if(q.begin(), q.end(), [&](int k) { return !validBot(k); }), q.end());
			}
			int reset = 0;
			for (int i = 0; i < nb; ++i)
			{
				Bot& b = g.Bots[static_cast<size_t>(i)];
				bool ok = b.Charger >= 0 && b.Charger < g.Chargers();
				if (ok && b.Target >= 0 && b.Kind != g.Data->Clay.Bot)
					ok = b.Kind == g.Data->Hand.Garden.Gardener ? b.Target < static_cast<int>(g.Beds.size()) : b.Kind == g.Data->Hours.LanternBot ? b.Target < static_cast<int>(g.Hours.Lit.size()) : b.Kind == "sawyer" ? b.Target < static_cast<int>(g.Sites.size()) : b.Target < static_cast<int>(g.Nodes.size());
				if (ok && b.DropSite >= 0) ok = b.DropSite < static_cast<int>(g.Sites.size());
				if (ok && b.Task == BotTask::Charge)
				{
					std::vector<int>& slots = g.SlotsOf(b.Charger);
					ok = b.Slot >= 0 && b.Slot < static_cast<int>(slots.size()) && slots[static_cast<size_t>(b.Slot)] == i;
				}
				if (ok && b.Task == BotTask::Queue)
				{
					const std::vector<int>& q = g.QueueOf(b.Charger);
					ok = std::find(q.begin(), q.end(), i) != q.end();
				}
				if (ok) continue;
				++reset;
				b.Charger = std::clamp(b.Charger, 0, g.Chargers() - 1);
				b.Task = BotTask::Idle;
				b.Target = b.DropSite = -1;
				b.Drop = BotDrop::None;
				b.Route.clear();
				b.Timer = 0.0f;
			}
			// a place or a queue held by a bot that is not charging there is freed
			for (int c = 0; c < g.Chargers(); ++c)
			{
				std::vector<int>& slots = g.SlotsOf(c);
				for (size_t s = 0; s < slots.size(); ++s)
				{
					const int k = slots[s];
					if (k < 0) continue;
					const Bot& b = g.Bots[static_cast<size_t>(k)];
					if (b.Charger != c || b.Slot != static_cast<int>(s) || (b.Task != BotTask::Charge && b.Task != BotTask::ToCharge && b.Task != BotTask::Queue)) slots[s] = -1;
				}
				std::vector<int>& q = g.QueueOf(c);
				q.erase(std::remove_if(q.begin(), q.end(), [&](int k) { return g.Bots[static_cast<size_t>(k)].Charger != c || g.Bots[static_cast<size_t>(k)].Task != BotTask::Queue; }), q.end());
			}
			if (reset > 0) warnings.push_back("bots: " + std::to_string(reset) + " automatons did not agree with the island and start their work again");
			if (!g.Owned.count(g.Host().ToolId)) g.Host().ToolId = "hands";
		}
	}

	void IncomeMeter::Mark(float clock, long long botEarned)
	{
		// a clock that went back (a new game) starts the window again
		if (!Marks.empty() && clock < Marks.back().first) Marks.clear();
		Marks.emplace_back(clock, botEarned);
		while (Marks.size() > 2 && clock - Marks[1].first >= WindowSeconds) Marks.erase(Marks.begin());
	}

	double IncomeMeter::Rate() const
	{
		if (Marks.size() < 2) return 0.0;
		const double seconds = static_cast<double>(Marks.back().first - Marks.front().first);
		if (seconds < 60.0) return 0.0;
		return std::max(0.0, static_cast<double>(Marks.back().second - Marks.front().second) / seconds);
	}

	std::string SaveToText(const Game& g, const SaveFile& file)
	{
		json root = json::object();
		root["version"] = kSaveVersion;
		root["game"] = "incremental";
		root["savedAt"] = file.SavedAt;
		for (const auto& [key, block] : file.Unknown)
		{
			try { root[key] = json::parse(block); }
			catch (const json::exception&) {}
		}
		for (const Block& b : Blocks())
		{
			json block = json::object();
			b.Write(g, file, block);
			root[b.Name] = block;
		}
		return root.dump(1, '\t');
	}

	namespace
	{
		bool Private(const std::string& block) { return block == "player" || block == "offline" || block == "map"; }

		void WriteLive(const Game& g, json& b)
		{
			std::vector<bool> here;
			std::vector<int> waits;
			for (const PlayerState& p : g.Players) { here.push_back(p.Here); waits.push_back(static_cast<int>(p.Waits)); }
			b["here"] = here;
			b["waits"] = waits;
			b["waited"] = { g.BedClock, g.BoatClock };
			b["hostLight"] = g.Host().LightOn;
			b["hostName"] = g.Host().Name;
			const MineState::TrainState& t = g.Mine.Train;
			b["train"] = { { "v", t.V }, { "aboard", t.Aboard }, { "yours", t.Yours }, { "rider", t.Rider }, { "throttle", t.Throttle }, { "called", t.Called }, { "toTip", t.ToTip },
				{ "filling", t.Filling }, { "idle", t.Idle }, { "waited", t.Waited }, { "pour", t.Pour }, { "tipping", t.Tipping } };
			json miners = json::array();
			for (const MineState::Miner& m : g.Mine.Miners) miners.push_back({ m.Work, m.Battery, m.Charge, m.Waiting ? 1 : 0 });
			b["miners"] = miners;
			b["veins"] = g.Mine.Health;
			b["mineFraction"] = g.Mine.Fraction;
		}
		void ReadLive(Game& g, const json& b, Ctx& c)
		{
			std::vector<bool> here;
			if (Get(b, "here", here, c)) for (size_t i = 1; i < here.size() && i < g.Players.size(); ++i) g.Players[i].Here = here[i];
			std::vector<int> waits;
			if (Get(b, "waits", waits, c))
				for (size_t i = 0; i < waits.size() && i < g.Players.size(); ++i) g.Players[i].Waits = static_cast<Together>(std::clamp(waits[i], 0, static_cast<int>(Together::Boat)));
			std::vector<float> waited;
			if (Get(b, "waited", waited, c) && waited.size() == 2) { g.BedClock = waited[0]; g.BoatClock = waited[1]; }
			Get(b, "hostLight", g.Host().LightOn, c);
			Get(b, "hostName", g.Host().Name, c);
			if (const auto it = b.find("train"); it != b.end() && it->is_object())
			{
				MineState::TrainState& t = g.Mine.Train;
				Get(*it, "v", t.V, c);
				Get(*it, "aboard", t.Aboard, c);
				Get(*it, "yours", t.Yours, c);
				Get(*it, "rider", t.Rider, c);
				Get(*it, "throttle", t.Throttle, c);
				Get(*it, "called", t.Called, c);
				Get(*it, "toTip", t.ToTip, c);
				Get(*it, "filling", t.Filling, c);
				Get(*it, "idle", t.Idle, c);
				Get(*it, "waited", t.Waited, c);
				Get(*it, "pour", t.Pour, c);
				Get(*it, "tipping", t.Tipping, c);
			}
			std::vector<std::vector<float>> miners;
			if (Get(b, "miners", miners, c))
				for (size_t i = 0; i < miners.size() && i < g.Mine.Miners.size(); ++i)
					if (miners[i].size() == 4) { MineState::Miner& m = g.Mine.Miners[i]; m.Work = miners[i][0]; m.Battery = miners[i][1]; m.Charge = miners[i][2]; m.Waiting = miners[i][3] > 0.0f; }
			std::vector<float> veins;
			if (Get(b, "veins", veins, c) && veins.size() == g.Mine.Health.size()) g.Mine.Health = veins;
			Get(b, "mineFraction", g.Mine.Fraction, c);
		}
	}

	std::map<std::string, std::string> ShareBlocks(const Game& g)
	{
		std::map<std::string, std::string> out;
		const SaveFile none;
		for (const Block& b : Blocks())
		{
			if (Private(b.Name)) continue;
			json block = json::object();
			b.Write(g, none, block);
			out[b.Name] = block.dump();
		}
		json live = json::object();
		WriteLive(g, live);
		out["live"] = live.dump();
		return out;
	}

	bool LoadShared(Game& g, const std::map<std::string, std::string>& blocks, std::vector<std::string>* warnings)
	{
		std::string text = "{\"version\":" + std::to_string(kSaveVersion);
		for (const auto& [name, block] : blocks) if (name != "live" && !Private(name)) text += ",\"" + name + "\":" + block;
		for (const Block& b : Blocks()) if (Private(b.Name)) text += std::string(",\"") + b.Name + "\":{}";
		const LoadResult r = LoadFromText(g, text + "}");
		if (warnings) *warnings = r.Warnings;
		if (r.What != LoadResult::Status::Loaded) return false;
		if (const auto it = blocks.find("live"); it != blocks.end())
			if (const json live = json::parse(it->second, nullptr, false); live.is_object())
			{
				std::vector<std::string> said;
				Ctx c;
				c.Warnings = &said;
				c.Block = "live";
				ReadLive(g, live, c);
			}
		return true;
	}

	LoadResult LoadFromText(Game& g, const std::string& text)
	{
		LoadResult r;
		json root;
		try
		{
			root = json::parse(text);
		}
		catch (const json::exception& e)
		{
			r.What = LoadResult::Status::Corrupt;
			r.Error = std::string("does not parse: ") + e.what();
			return r;
		}
		if (!root.is_object() || !g.Data)
		{
			r.What = LoadResult::Status::Corrupt;
			r.Error = g.Data ? "not a JSON object" : "the game was not started";
			return r;
		}
		r.What = LoadResult::Status::Loaded;
		Ctx c;
		c.Warnings = &r.Warnings;
		c.Block = "save";
		Get(root, "version", r.File.Version, c);
		Get(root, "savedAt", r.File.SavedAt, c);
		if (r.File.Version > kSaveVersion) r.Warnings.push_back("save: written by a newer version (" + std::to_string(r.File.Version) + "): what this one knows is read");
		std::set<std::string> known{ "version", "game", "savedAt" };
		for (const Block& b : Blocks())
		{
			known.insert(b.Name);
			c.Block = b.Name;
			const auto it = root.find(b.Name);
			if (it == root.end() || !it->is_object()) { r.Warnings.push_back(std::string(b.Name) + ": missing: a new game's"); continue; }
			try
			{
				b.Read(g, r.File, *it, c);
				if (std::string(b.Name) == "bots")
					if (const auto posts = root.find("posts"); posts != root.end()) { c.Block = "posts"; ReadPostSlots(g, *posts, c); }
			}
			catch (const std::exception& e)
			{
				r.Warnings.push_back(std::string(b.Name) + ": " + e.what() + ": partly a new game's");
			}
		}
		for (const auto& [key, v] : root.items())
			if (!known.count(key))
			{
				r.File.Unknown[key] = v.dump();
				r.Warnings.push_back("save: unknown block '" + key + "': kept as it is");
			}
		Reconcile(g, r.Warnings);
		return r;
	}

	namespace
	{
		// The text on the disk itself, not only in the system's cache, before the caller renames it over the old file.
		bool WriteThrough(const fs::path& path, const std::string& text)
		{
			std::FILE* f = nullptr;
#ifdef _WIN32
			if (_wfopen_s(&f, path.c_str(), L"wb") != 0) f = nullptr;
#else
			f = std::fopen(path.c_str(), "wb");
#endif
			if (!f) return false;
			bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0;
#ifdef _WIN32
			ok = ok && _commit(_fileno(f)) == 0;
#else
			ok = ok && fsync(fileno(f)) == 0;
#endif
			return std::fclose(f) == 0 && ok;
		}

		bool ReadText(const std::string& path, std::string& text)
		{
			std::ifstream in(path, std::ios::binary);
			if (!in) return false;
			std::stringstream ss;
			ss << in.rdbuf();
			text = ss.str();
			return true;
		}
	}

	bool WriteFileAtomic(const std::string& path, const std::string& text, std::string* error)
	{
		std::error_code ec;
		const fs::path p(path);
		if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
		const fs::path tmp = p.string() + ".tmp";
		if (!WriteThrough(tmp, text))
		{
			if (error) *error = "cannot write " + tmp.string();
			fs::remove(tmp, ec);
			return false;
		}
		// (on Windows an antivirus may hold the old file a moment: a few tries)
		for (int t = 0; t < 4; ++t)
		{
			fs::rename(tmp, p, ec);
			if (!ec) return true;
			std::this_thread::sleep_for(std::chrono::milliseconds(40));
		}
		if (error) *error = "cannot rename " + tmp.string() + ": " + ec.message();
		fs::remove(tmp, ec);
		return false;
	}

	std::string CopyPath(const std::string& path, int copy) { return path + ".bak" + std::to_string(copy); }
	std::string BeforePath(const std::string& path) { return path + ".before"; }

	std::string SlotPath(const std::string& path, int slot)
	{
		if (slot <= 1) return path;
		const fs::path p(path);
		return (p.parent_path() / (p.stem().string() + std::to_string(slot) + p.extension().string())).string();
	}

	bool WriteSave(const std::string& path, const std::string& text, std::string* error)
	{
		// the copies: copied, not moved, so <path> is there at every moment. One that cannot be made does not stop the save.
		std::error_code ec;
		if (fs::exists(path, ec))
		{
			const std::string one = CopyPath(path, 1), two = CopyPath(path, 2);
			const auto made = fs::last_write_time(two, ec);
			const bool due = ec || std::chrono::duration<double>(fs::file_time_type::clock::now() - made).count() >= kCopySeconds;
			if (due && fs::exists(one, ec))
			{
				for (int i = kSaveCopies; i > 2; --i) fs::rename(CopyPath(path, i - 1), CopyPath(path, i), ec);
				fs::rename(one, two, ec);
			}
			fs::copy_file(path, one, fs::copy_options::overwrite_existing, ec);
		}
		return WriteFileAtomic(path, text, error);
	}

	bool SaveToFile(const std::string& path, const Game& g, const SaveFile& file, std::string* error)
	{
		return WriteSave(path, SaveToText(g, file), error);
	}

	LoadResult LoadFromFile(const std::string& path, Game& g)
	{
		LoadResult r;
		std::string text;
		if (!ReadText(path, text)) return r;   // Missing
		r = LoadFromText(g, text);
		if (r.What != LoadResult::Status::Corrupt) return r;
		// kept aside for a look, and the newest copy that reads takes its place (a load that failed left the game as it was)
		std::error_code ec;
		const std::string bad = path + ".bad";
		fs::remove(bad, ec);
		fs::rename(path, bad, ec);
		const std::string why = r.Error + (ec ? " (could not move it to " + bad + ": " + ec.message() + ")" : " (moved to " + bad + ")");
		for (int i = 1; i <= kSaveCopies; ++i)
		{
			if (!ReadText(CopyPath(path, i), text)) continue;
			LoadResult c = LoadFromText(g, text);
			if (c.What != LoadResult::Status::Loaded) continue;
			c.Copy = CopyPath(path, i);
			c.Error = why;
			return c;
		}
		r.Error = why;
		return r;
	}

	SaveInfo PeekSave(const std::string& path)
	{
		SaveInfo info;
		std::string text;
		if (!ReadText(path, text)) return info;
		info.Exists = true;
		const json root = json::parse(text, nullptr, false);
		if (!root.is_object()) return info;
		info.Reads = true;
		std::vector<std::string> sink;
		Ctx c;
		c.Warnings = &sink;
		const auto block = [&](const char* name) { const auto it = root.find(name); return it != root.end() && it->is_object() ? *it : json::object(); };
		Get(root, "savedAt", info.SavedAt, c);
		Get(block("day"), "day", info.Day, c);
		Get(block("stats"), "clock", info.Played, c);
		std::map<std::string, long long> stock;
		if (Get(block("economy"), "stock", stock, c)) info.Coins = stock["coin"];
		const json sites = block("sites");
		if (const auto list = sites.find("list"); list != sites.end() && list->is_array())
			for (const json& site : *list)
			{
				bool built = false;
				if (Get(site, "built", built, c) && built) ++info.Works;
			}
		return info;
	}

	void SetAside(const std::string& path)
	{
		std::error_code ec;
		const SaveInfo info = PeekSave(path);
		if (!info.Exists) return;
		const std::string before = BeforePath(path);
		if (info.Played >= kWorthSeconds || !fs::exists(before, ec)) fs::rename(path, before, ec);
		else fs::remove(path, ec);
		if (ec) return;   // (still there: its copies are still its own)
		for (int i = 1; i <= kSaveCopies; ++i) fs::remove(CopyPath(path, i), ec);
	}

	bool SwapBefore(const std::string& path)
	{
		std::error_code ec;
		const std::string before = BeforePath(path), hold = path + ".swap";
		if (!PeekSave(before).Reads) return false;
		const bool had = fs::exists(path, ec);
		if (had) { fs::rename(path, hold, ec); if (ec) return false; }
		fs::rename(before, path, ec);
		if (ec) { std::error_code back; if (had) fs::rename(hold, path, back); return false; }
		if (had) fs::rename(hold, before, ec);
		for (int i = 1; i <= kSaveCopies; ++i) fs::remove(CopyPath(path, i), ec);
		return true;
	}

	namespace
	{
		std::string Env(const char* name)
		{
#ifdef _MSC_VER
			// getenv without MSVC's deprecation warning (warnings are errors), as in GB/Qa/Qa.cpp
			char* value = nullptr;
			size_t size = 0;
			std::string out;
			if (_dupenv_s(&value, &size, name) == 0 && value) out = value;
			std::free(value);
			return out;
#else
			const char* v = std::getenv(name);
			return v ? v : "";
#endif
		}
	}

	std::string UserDataDir()
	{
#ifdef _WIN32
		const std::string base = Env("APPDATA");
		if (!base.empty()) return (fs::path(base) / "GB" / "incremental").string();
#else
		if (const std::string xdg = Env("XDG_DATA_HOME"); !xdg.empty()) return (fs::path(xdg) / "GB" / "incremental").string();
		if (const std::string home = Env("HOME"); !home.empty()) return (fs::path(home) / ".local" / "share" / "GB" / "incremental").string();
#endif
		std::error_code ec;
		const fs::path here = fs::current_path(ec);
		return ec ? std::string(".") : here.string();
	}

	std::string DefaultSavePath() { return (fs::path(UserDataDir()) / "save.json").string(); }
	std::string DefaultSettingsPath() { return (fs::path(UserDataDir()) / "settings.json").string(); }

	double WallClockNow()
	{
		return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
	}

	AwaySummary ApplyAway(Game& g, SaveFile& file, double nowSeconds)
	{
		AwaySummary a;
		if (!g.Data || file.SavedAt <= 0.0) return a;
		a.AwaySeconds = std::max(0.0, nowSeconds - file.SavedAt);
		const Economy& ec = g.Data->Econ;
		const ElderDef* watch = g.GiftOf("watch");   // (the old keeper looks after the island)
		a.CountedSeconds = std::min(a.AwaySeconds, static_cast<double>(watch ? std::max(watch->Power, ec.OfflineMaxHours) : ec.OfflineMaxHours) * 3600.0);
		const double coins = file.Income.Rate() * static_cast<double>(watch ? std::max(watch->Rate, ec.OfflineRate) : ec.OfflineRate) * a.CountedSeconds;
		a.Coins = static_cast<long long>(std::floor(std::min(coins, 2.0e9)));
		if (a.Coins <= 0) { a.Coins = 0; return a; }
		const long long room = std::max(0LL, 2000000000LL - static_cast<long long>(g.Count("coin")));
		a.Coins = std::min(a.Coins, room);
		g.Stock["coin"] += static_cast<int>(a.Coins);
		g.CoinsEarned += static_cast<int>(std::min<long long>(a.Coins, 2000000000LL - g.CoinsEarned));
		g.BotEarned += a.Coins;
		// (the house B: not through Game::Earn, so the night's pot does not fill while away; counted as sold on its own, so the day's
		// summary still adds up: SoldByYou + SoldAlone = Coins)
		g.SoldAlone += a.Coins;
		for (auto& mark : file.Income.Marks) mark.second += a.Coins;
		return a;
	}

	Settings LoadSettings(const std::string& path, std::vector<std::string>* warnings)
	{
		Settings s;
		std::ifstream in(path, std::ios::binary);
		if (!in) return s;
		std::stringstream ss;
		ss << in.rdbuf();
		json root;
		try { root = json::parse(ss.str()); }
		catch (const json::exception& e)
		{
			if (warnings) warnings->push_back(std::string("settings.json does not parse (") + e.what() + "): the defaults");
			return s;
		}
		if (!root.is_object()) return s;
		std::vector<std::string> sink;
		Ctx c;
		c.Warnings = warnings ? warnings : &sink;
		c.Block = "settings";
		Get(root, "shake", s.Shake, c);
		Get(root, "volume", s.Volume, c);
		Get(root, "grassQuality", s.GrassQuality, c);
		Get(root, "controller", s.Controller, c);
		Get(root, "uiScale", s.UiScale, c);
		Get(root, "hud", s.Hud, c);
		if (s.Hud != "hologram" && s.Hud != "flat") s.Hud = "mixed";
		Get(root, "hudLag", s.HudLag, c);
		Get(root, "slot", s.Slot, c);
		Get(root, "name", s.Name, c);
		s.Slot = std::clamp(s.Slot, 1, kSaveSlots);
		Get(root, "effects", s.Effects, c);
		Get(root, "ambience", s.Ambience, c);
		Get(root, "interface", s.Interface, c);
		Get(root, "mouse", s.Mouse, c);
		Get(root, "invertY", s.InvertY, c);
		Get(root, "keys", s.Keys, c);
		Get(root, "samples", s.Samples, c);
		Get(root, "shadowSize", s.ShadowSize, c);
		Get(root, "lanternShadows", s.LanternShadows, c);
		Get(root, "skyShade", s.SkyShade, c);
		Get(root, "sunShafts", s.SunShafts, c);
		Get(root, "relief", s.Relief, c);
		Get(root, "renderScale", s.RenderScale, c);
		Get(root, "fov", s.Fov, c);
		Get(root, "vsync", s.VSync, c);
		Get(root, "fullscreen", s.Fullscreen, c);
		Get(root, "telemetry", s.Telemetry, c);
		const auto within = [](float& v, float lo, float hi, float otherwise) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : otherwise; };
		for (float* v : { &s.Effects, &s.Ambience, &s.Interface }) within(*v, 0.0f, 1.0f, 1.0f);
		within(s.Mouse, 0.2f, 3.0f, 1.0f);
		within(s.RenderScale, 0.5f, 1.0f, 1.0f);
		within(s.Fov, 50.0f, 85.0f, 60.0f);
		s.Samples = s.Samples >= 8 ? 8 : s.Samples >= 4 ? 4 : s.Samples >= 2 ? 2 : 1;
		s.ShadowSize = s.ShadowSize >= 4096 ? 4096 : s.ShadowSize >= 2048 ? 2048 : 1024;
		s.UiScale = std::isfinite(s.UiScale) ? std::clamp(s.UiScale, 0.7f, 1.4f) : 1.0f;
		s.Shake = std::clamp(s.Shake, 0.0f, 1.0f);
		s.Volume = std::clamp(s.Volume, 0.0f, 1.0f);
		static const std::set<std::string> known = { "version", "shake", "volume", "grassQuality", "controller", "uiScale", "hud", "hudLag", "slot", "name", "effects", "ambience", "interface",
			"mouse", "invertY", "keys", "samples", "shadowSize", "lanternShadows", "skyShade", "sunShafts", "relief", "renderScale", "fov", "vsync", "fullscreen", "telemetry" };
		for (const auto& [key, v] : root.items())
			if (!known.count(key)) s.Unknown[key] = v.dump();
		return s;
	}

	bool SaveSettings(const std::string& path, const Settings& s, std::string* error)
	{
		json root = json::object();
		for (const auto& [key, text] : s.Unknown)
		{
			try { root[key] = json::parse(text); }
			catch (const json::exception&) {}
		}
		root["version"] = 1;
		root["shake"] = s.Shake;
		root["volume"] = s.Volume;
		if (!s.GrassQuality.empty()) root["grassQuality"] = s.GrassQuality;
		root["controller"] = s.Controller;
		root["uiScale"] = s.UiScale;
		root["hud"] = s.Hud;
		root["hudLag"] = s.HudLag;
		root["slot"] = s.Slot;
		if (!s.Name.empty()) root["name"] = s.Name;
		root["effects"] = s.Effects;
		root["ambience"] = s.Ambience;
		root["interface"] = s.Interface;
		root["mouse"] = s.Mouse;
		root["invertY"] = s.InvertY;
		root["keys"] = s.Keys;
		root["samples"] = s.Samples;
		root["shadowSize"] = s.ShadowSize;
		root["lanternShadows"] = s.LanternShadows;
		root["skyShade"] = s.SkyShade;
		root["relief"] = s.Relief;
		root["sunShafts"] = s.SunShafts;
		root["renderScale"] = s.RenderScale;
		root["fov"] = s.Fov;
		root["vsync"] = s.VSync;
		root["fullscreen"] = s.Fullscreen;
		root["telemetry"] = s.Telemetry;
		return WriteFileAtomic(path, root.dump(1, '\t'), error);
	}
}
