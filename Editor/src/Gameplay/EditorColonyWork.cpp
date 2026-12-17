// T306 + T307 (C2, documentation/01_diseno/MODO_COLONIA.md §4.3): the commands of the tabs Work and Stock (the tabs are prog-ui's, T308; they
// only queue these). The tables and the goals are GB's (GB/Game/WorkPriorities.h, GB/Game/StockGoals.h), of the player's clan (HandClan).
//   game priority                                    every person's table, one per part
//   game priority <person>                           that person's table
//   game priority <person|sel|all> <category|job> <1-10|->   sets a number (sel: the person selected; all: everyone of the clan)
//   game priority <person|sel|all> reset             back to what its trade suggests
//   game stock                                       the goals: "have / goal status"
//   game stock <item|tag> <n>  |  game stock <item|tag> off
//   game stock keep <item|tag> <n|off>  |  game stock goals   T424: the same, as the guides and the Stock tab's field "keep" say it
//   game post <person[,person...]|sel> <post|none>  |  game posts   T424: the post of each person (GB/Game/WorkPosts.h)
//   game posts progress                              T431: the bar of each post, a line a person (GB/Game/PostDuty.h)
// T324 (ARBOL_TECNICO §11.2.4): the research queue (GB/Game/ResearchQueue.h); the tab Knowledge (ColonyTabs.cpp) only queues these.
//   game research                                    the queue, its progress and what the clan can research now
//   game research add|remove|top <tech>  |  game research move <tech> <n>  |  game research clear
#include "EditorApp.h"
#include "GB/Game/TechStatus.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/StockGoals.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/WorkPosts.h"
#include "GB/Game/PostDuty.h"
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace GB::Editor
{
	namespace
	{
		std::string Spaced(std::string s) { for (char& c : s) if (c == '_') c = ' '; return s; }   // (a name of the line, with _ for its spaces)
	}

	CommandResult EditorApp::PriorityCommand(const std::vector<std::string>& a)
	{
		const Clan* c = m_Clans.Find(HandClan());
		if (!c || !c->Folk) return { false, "no clan of yours" };
		Tribe& t = *c->Folk;
		WorkPriorities& table = t.WorkTable();
		if (t.Config.Work.Categories.Empty()) return { false, "the data has no categories of work (work.categories)" };
		if (a.empty())
		{
			std::string s;
			for (const TribeMember& m : t.Members()) if (!m.Dead) s += (s.empty() ? "" : " | ") + table.Show(t, m.Name);
			return { true, s.empty() ? std::string("nobody in the clan") : s };
		}
		// who: a name, the person selected, or everyone
		std::vector<std::string> who;
		if (a[0] == "all") { for (const TribeMember& m : t.Members()) if (!m.Dead) who.push_back(m.Name); }
		else if (a[0] == "sel")
		{
			const std::string& sel = !m_Game.Selected.empty() ? m_Game.Selected : m_FreeSelected;
			if (sel.empty() || !t.FindMember(sel)) return { false, "the selection is nobody of your clan" };
			who.push_back(sel);
		}
		else
		{
			const TribeMember* m = t.FindMember(a[0]);
			if (!m || m->Dead) return { false, "there is nobody called " + a[0] + " in your clan" };
			who.push_back(a[0]);
		}
		if (a.size() == 1)
		{
			std::string s;
			for (const std::string& n : who) s += (s.empty() ? "" : " | ") + table.Show(t, n);
			return { true, s };
		}
		if (a[1] == "reset")
		{
			std::string s;
			for (const std::string& n : who) { const WorkPriorities::Reply r = table.Reset(t, n); if (!r.Ok) return { false, r.Text }; s += (s.empty() ? "" : "; ") + r.Text; }
			return { true, s };
		}
		int number = 0;
		if (a.size() != 3 || !WorkPriorities::Parse(a[2], number))
			return { false, "usage: game priority [<person>|sel|all] [<category|job> <1-10|->] | game priority <person|sel|all> reset" };
		if (who.size() == 1)
		{
			const WorkPriorities::Reply r = table.Set(t, who.front(), a[1], number);
			return { r.Ok, r.Text };
		}
		for (const std::string& n : who)
			if (const WorkPriorities::Reply r = table.Set(t, n, a[1], number); !r.Ok) return { false, r.Text };
		return { true, "all " + std::to_string(who.size()) + ": " + a[1] + " " + WorkPriorities::Text(number) };
	}

	CommandResult EditorApp::StockCommand(const std::vector<std::string>& a)
	{
		const Clan* c = m_Clans.Find(HandClan());
		if (!c || !c->Folk) return { false, "no clan of yours" };
		Tribe& t = *c->Folk;
		StockGoals& goals = t.Goals();
		if (a.empty() || (a.size() == 1 && a[0] == "goals")) return { true, goals.List(t) };
		if (a.size() == 3 && a[0] == "keep") return StockCommand({ a[1], a[2] });   // T424: `game stock keep <item|tag> <n|off>`
		if (a.size() != 2) return { false, "usage: game stock [goals | keep <item|tag> <n|off> | <item|tag> <n|off>]" };
		if (a[1] == "off") { const StockGoals::Reply r = goals.Off(a[0]); return { r.Ok, r.Text }; }
		char* end = nullptr;
		const long n = std::strtol(a[1].c_str(), &end, 10);
		if (end == a[1].c_str() || *end != '\0') return { false, "usage: game stock [<item|tag> <n>|off]" };
		const StockGoals::Reply r = goals.Set(t, a[0], static_cast<int>(n));
		return { r.Ok, r.Text };
	}

	// T424: `game post <person[,person...]|sel> <post|none>` and `game posts`: the post of each person of the player's clan (GB/Game/WorkPosts.h);
	// the person's card and the Work tab only queue these. `sel` is every person of the colony's selection (or the one selected).
	CommandResult EditorApp::PostCommand(const std::string& sub, const std::vector<std::string>& a)
	{
		const Clan* c = m_Clans.Find(HandClan());
		if (!c || !c->Folk) return { false, "no clan of yours" };
		Tribe& t = *c->Folk;
		WorkPosts& posts = t.WorkTable().Posts();
		const TribeContext ctx = t.Context();
		if (sub == "posts" && a.size() == 1 && a[0] == "progress") return { true, PostDuty::Report(ctx) };   // T431: the bar of each post
		if (sub == "posts") { if (!a.empty()) return { false, "usage: game posts [progress]" }; return { true, posts.List(ctx) }; }
		if (a.size() != 2) return { false, "usage: game post <person[,person...]|sel> <post|none> (posts: " + WorkPosts::Known(ctx) + ")" };
		if (!m_Game.Active) PruneColonySelection();
		std::vector<std::string> who;
		std::stringstream names(a[0]);
		for (std::string n; std::getline(names, n, ',');)
		{
			if (n == "sel")
			{
				if (!m_Game.Active && !m_Colony.Selection.empty()) for (const std::string& s : m_Colony.Selection) who.push_back(s);
				else if (const std::string& one = !m_Game.Selected.empty() ? m_Game.Selected : m_FreeSelected; !one.empty()) who.push_back(one);
			}
			else if (!n.empty()) who.push_back(Spaced(n));
		}
		if (who.empty()) return { false, "the selection is nobody of your clan" };
		std::string s;
		for (const std::string& n : who)
		{
			const WorkPosts::Reply r = posts.Set(ctx, n, a[1]);
			if (!r.Ok) return { false, r.Text };
			s += (s.empty() ? "" : "; ") + r.Text;
		}
		return { true, s };
	}

	CommandResult EditorApp::ResearchCommand(const std::vector<std::string>& a)
	{
		const Clan* c = m_Clans.Find(HandClan());
		if (!c || !c->Folk) return { false, "no clan of yours" };
		Tribe& t = *c->Folk;
		ResearchQueue& queue = t.Research();
		const char* usage = "usage: game research [add|remove|top <tech> | move <tech> <n> | clear]";
		// T338 (D6): "? N more" counts only the technologies the tree draws (those with a tier: TechStatus)
		if (a.empty()) return { true, queue.List(t, TechStatus(t, {}).ShownFilter()) };
		if (a[0] == "clear" && a.size() == 1) { const ResearchQueue::Reply r = queue.Clear(t); return { r.Ok, r.Text }; }
		if (a[0] == "move")   // T339 (K-c): to place n of the queue (1-based), the drag of the Knowledge tab
		{
			if (a.size() != 3) return { false, usage };
			char* end = nullptr;
			const long n = std::strtol(a[2].c_str(), &end, 10);
			if (end == a[2].c_str() || *end != '\0' || n < 1) return { false, usage };
			const ResearchQueue::Reply r = queue.Move(t, a[1], static_cast<int>(n));
			return { r.Ok, r.Text };
		}
		if (a.size() != 2) return { false, usage };
		const ResearchQueue::Reply r = a[0] == "add" ? queue.Add(t, a[1]) : a[0] == "remove" ? queue.Remove(t, a[1]) : a[0] == "top" ? queue.Top(t, a[1])
			: ResearchQueue::Reply{ false, usage };
		return { r.Ok, r.Text };
	}
}
