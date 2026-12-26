#include "HudData.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace GB::Incremental
{
	namespace
	{
		// how much of its rows one has
		void Sum(GoalView& v)
		{
			v.Ready = !v.Rows.empty();
			for (const GoalView::Row& r : v.Rows)
			{
				v.Share += static_cast<float>(r.Have) / static_cast<float>(std::max(r.Need, 1)) / static_cast<float>(v.Rows.size());
				v.Ready = v.Ready && r.Missing() <= 0;
			}
		}
	}

	GoalView ViewOf(const Game& g, Meta what)
	{
		GoalView v;
		v.What = what;
		const auto row = [&](const std::string& res, int need, int there)
		{
			GoalView::Row r;
			r.Resource = res;
			r.Need = need;
			r.There = std::min(there, need);
			r.Have = std::min(need, there + (res == "coin" ? g.Count(res) : g.Available(res)));
			v.Rows.push_back(r);
		};
		if (what.What == Meta::Kind::Site)
		{
			const SiteInstance& s = g.Sites[static_cast<size_t>(what.Index)];
			if (s.Target->Amount > 0) row(s.Target->Resource, s.Target->Amount, s.Built ? s.Target->Amount : s.Delivered);
			for (const auto& [res, n] : s.Target->Materials)
			{
				const auto it = s.Given.find(res);
				row(res, n, s.Built ? n : it == s.Given.end() ? 0 : it->second);
			}
		}
		else if (what.What == Meta::Kind::Hito)
		{
			const HitoInstance& h = g.Hitos[static_cast<size_t>(what.Index)];
			for (const auto& [res, n] : h.Def->Cost)
			{
				const auto it = h.Delivered.find(res);
				row(res, n, h.Paid ? n : it == h.Delivered.end() ? 0 : it->second);
			}
			if (h.Paid && !h.Open) v.Work = std::max(0.0f, (1.0f - g.HitoProgress(what.Index)) * h.Def->WorkSeconds);
		}
		else if (what.What == Meta::Kind::Work)
			for (const auto& [res, n] : g.WorkCost(what.Index)) row(res, n, 0);
		Sum(v);
		return v;
	}

	std::vector<ToolOffer> ToolsOffered(const Game& g)
	{
		std::vector<ToolOffer> out;
		for (const Tool& t : g.Data->Hand.Tools)
		{
			const auto coins = t.CraftCost.find("coin");
			if ((t.Role != "fell" && t.Role != "saw") || t.CraftAt.empty() || g.Owns(t.Id) || coins == t.CraftCost.end() || !g.GateOpen(t.After)) continue;
			for (size_t i = 0; i < g.Sites.size(); ++i)
				if (g.Sites[i].Built && g.Sites[i].Def->Id == t.CraftAt) { out.push_back({ &t, static_cast<int>(i), coins->second }); break; }
		}
		return out;
	}

	GoalView CurrentGoal(const Game& g)
	{
		const Meta meta = g.CurrentMeta();
		GoalView next = ViewOf(g, meta);
		int most = -1;   // the coins of the next goal (-1: none left)
		for (const GoalView::Row& r : next.Rows) if (r.Resource == "coin") most = r.Need;
		// (a work that is a tool to make is told as the tools are)
		const std::string made = meta.What == Meta::Kind::Work && g.Data->Econ.Works[static_cast<size_t>(meta.Index)].Kind == "tool" ? g.Data->Econ.Works[static_cast<size_t>(meta.Index)].Target : "";
		if (made.empty() && (meta.What == Meta::Kind::End || next.Work >= 0.0f || (!g.Pinned.empty() && g.CanPin(g.Pinned)))) return next;   // (what the player chose is the goal)
		const Tool* tool = nullptr;
		int bench = -1, cost = 0;
		// (dearer than the next goal, it is the goal too once it can be paid)
		for (const ToolOffer& o : ToolsOffered(g))
			if (made.empty() ? (o.Coins <= most || o.Coins <= g.Count("coin")) && (!tool || o.Coins < cost) : o.What->Id == made) { tool = o.What; bench = o.Bench; cost = o.Coins; }
		if (!tool) return next;
		GoalView v;
		v.What = { Meta::Kind::Site, bench };
		v.Tool = tool->Id;
		for (const auto& [res, n] : tool->CraftCost)
		{
			GoalView::Row r;
			r.Resource = res;
			r.Need = n;
			r.Have = std::min(n, res == "coin" ? g.Count(res) : g.Available(res));
			v.Rows.push_back(r);
		}
		Sum(v);
		return v;
	}

	IncomeView::Mark IncomeView::Take(const Game& g)
	{
		Mark m;
		m.Clock = g.Clock;
		m.Coins = g.SoldByYou + g.SoldAlone;
		m.Carried = g.BotCarried;
		m.Felled = g.BotFelled;
		m.Stones = g.BotStones;
		m.Sawn = g.SawyerLogs;
		m.Tiles = g.Clay.BotTiles;
		m.Crops = g.BotHarvested;
		for (const Bot& b : g.Bots) ++m.Bots[b.Kind];
		return m;
	}

	void IncomeView::Reset(const Game& g)
	{
		m_Marks.clear();
		m_Marks.push_back(Take(g));
	}

	void IncomeView::Update(const Game& g)
	{
		if (m_Marks.empty() || g.Clock < m_Marks.back().Clock) { Reset(g); return; }
		// (the last mark is always now; a new one every second)
		if (m_Marks.size() > 1 && m_Marks.back().Clock - m_Marks[m_Marks.size() - 2].Clock < 1.0f) m_Marks.back() = Take(g);
		else m_Marks.push_back(Take(g));
		while (m_Marks.size() > 2 && g.Clock - m_Marks[1].Clock >= kTrades) m_Marks.pop_front();
	}

	long long IncomeView::CoinsPerMinute() const
	{
		if (m_Marks.empty()) return 0;
		const Mark& now = m_Marks.back();
		long long before = now.Coins;
		for (auto it = m_Marks.rbegin(); it != m_Marks.rend() && now.Clock - it->Clock <= kCoins + 0.01f; ++it) before = it->Coins;
		return std::max(0LL, now.Coins - before);
	}

	IncomeView::Trade IncomeView::Of(const Game& g, const std::string& kind) const
	{
		const Hands& h = g.Data->Hand;
		const HandStats s = g.Stats();
		const NodeRule* pine = h.FindNode("pine");
		const Hands::Recipe* saw = g.ActiveRecipe(h.CutOutput);
		const int logs = pine && pine->Yield.count(h.CutResource) ? pine->Yield.at(h.CutResource) : 0;
		Trade t;
		double each = 1.0;                   // pieces for each of its counter
		int Mark::*counter = nullptr;
		if (kind == "porter") { t.Resource = h.CutResource; counter = &Mark::Carried; }
		else if (kind == "feller") { t.Resource = h.CutResource; counter = &Mark::Felled; each = logs; }
		else if (kind == "mason") { t.Resource = "stone"; counter = &Mark::Stones; }
		else if (kind == "sawyer") { t.Resource = h.CutOutput; counter = &Mark::Sawn; each = saw ? saw->PerInput : 0; }
		else if (kind == g.Data->Clay.Bot) { t.Resource = g.Data->Clay.Output; counter = &Mark::Tiles; }
		else if (kind == h.Garden.Gardener && !h.Garden.Crops.empty()) { t.Resource = h.Garden.Crops.front().Id; counter = &Mark::Crops; }
		else return t;
		// measured since the trade has had as many of them as now, once that is a minute
		const int count = g.BotCount(kind);
		if (count > 0 && !m_Marks.empty())
		{
			const Mark& now = m_Marks.back();
			const Mark* first = &now;
			for (auto it = m_Marks.rbegin(); it != m_Marks.rend(); ++it)
			{
				const auto had = it->Bots.find(kind);
				if (had == it->Bots.end() || had->second != count) break;
				first = &*it;
			}
			if (const double seconds = static_cast<double>(now.Clock - first->Clock); seconds >= 60.0)
			{
				t.Pieces = static_cast<double>(now.*counter - first->*counter) * each * 60.0 / seconds;
				t.Measured = true;
			}
		}
		if (!t.Measured)
		{
			// the pace of its work alone, for each of them
			double seconds = 0.0;
			if (kind == "feller" && pine && s.BotDamage * s.BotAxe * h.BotWood > 0.0f) seconds = std::ceil(static_cast<double>(pine->Health / (s.BotDamage * s.BotAxe * h.BotWood))) * h.BotInterval;
			else if (kind == "mason")
			{
				const NodeRule* rock = h.FindNode("stone_rock");
				if (rock && h.BotDamage * s.BotGather > 0.0f) seconds = static_cast<double>(rock->Health / (h.BotDamage * s.BotGather) * h.BotInterval);
			}
			else if (kind == "sawyer" && s.BotGather * s.BotSaw > 0.0f) seconds = static_cast<double>(h.SawSeconds / (s.BotGather * s.BotSaw));
			if (seconds <= 0.0) return t;
			t.Pieces = 60.0 / seconds * each * std::max(count, 1);
		}
		t.Coins = t.Pieces * g.ArrivalValue(t.Resource);
		return t;
	}

	double IncomeView::PaybackMinutes(const Game& g, const std::string& kind) const
	{
		const Trade t = Of(g, kind);
		if (t.Coins <= 0.0) return -1.0;
		return static_cast<double>(g.BotCost(kind)) / (t.Coins / static_cast<double>(std::max(g.BotCount(kind), 1)));
	}

	void OfferWatch::Reset(const Game& g)
	{
		m_Told.clear();
		Update(g);
	}

	std::vector<std::string> OfferWatch::Update(const Game& g)
	{
		std::vector<std::pair<int, std::string>> found;
		for (const Perk& p : g.Data->Hand.Perks)
		{
			const PerkOffer o = g.Offer(p.Id);
			if (!o.Affordable) continue;
			const auto it = m_Told.find(p.Id);
			if (it != m_Told.end() && it->second >= o.Level + 1) continue;
			m_Told[p.Id] = o.Level + 1;
			found.push_back({ o.Cost, p.Id });
		}
		std::sort(found.begin(), found.end());
		std::vector<std::string> out;
		for (auto& [cost, id] : found) out.push_back(std::move(id));
		return out;
	}

	LoadView LoadOf(const Game& g)
	{
		LoadView v;
		v.Now = g.LoadNow();
		v.Most = g.Stats().Load;
		const auto add = [&](const std::string& res, int n) { if (n > 0) v.Pieces.push_back({ res, n }); };
		add(g.Data->Hand.CutResource, g.Me().CarriedLogs);
		add(g.Data->Hand.CutOutput, g.Me().CarriedPlanks);
		for (const auto& [res, n] : g.Me().Carried) add(res, n);
		if (v.Pieces.size() == 1) v.Fits = v.Pieces[0].second + g.Room(v.Pieces[0].first);
		return v;
	}

	int VeinStrikes(const Game& g, int vein)
	{
		return g.StrikesFor(g.Mine.Health[static_cast<size_t>(vein)], g.Stats(), "metal");
	}

	bool Explored::Visit(glm::vec2 at)
	{
		const glm::ivec2 lo = glm::max(CellOf(at - kSight), glm::ivec2(0)), hi = glm::min(CellOf(at + kSight), glm::ivec2(kSide - 1));
		bool fresh = false;
		for (int y = lo.y; y <= hi.y; ++y)
			for (int x = lo.x; x <= hi.x; ++x)
				if (!Seen(x, y) && glm::length(Centre(x, y) - at) <= kSight)
				{
					m_Rows[static_cast<size_t>(y)][static_cast<size_t>(x / 64)] |= uint64_t(1) << (x % 64);
					fresh = true;
				}
		return fresh;
	}

	int Explored::Count() const
	{
		int n = 0;
		for (int y = 0; y < kSide; ++y) for (int x = 0; x < kSide; ++x) n += Seen(x, y);
		return n;
	}

	std::string Explored::Text() const
	{
		// four cells a digit, row after row, the rows with nothing as a dot
		std::string out = std::to_string(kSide) + ":";
		for (int y = 0; y < kSide; ++y)
		{
			std::string row;
			bool any = false;
			for (int x = 0; x < kSide; x += 4)
			{
				int digit = 0;
				for (int k = 0; k < 4; ++k) digit |= Seen(x + k, y) << k;
				any = any || digit;
				row += "0123456789abcdef"[digit];
			}
			out += any ? row : ".";
		}
		return out;
	}

	bool Explored::Read(const std::string& text)
	{
		const std::string head = std::to_string(kSide) + ":";
		if (text.rfind(head, 0) != 0) return false;
		Explored read;
		size_t at = head.size();
		for (int y = 0; y < kSide; ++y)
		{
			if (at >= text.size()) return false;
			if (text[at] == '.') { ++at; continue; }
			for (int x = 0; x < kSide; x += 4, ++at)
			{
				const char c = at < text.size() ? text[at] : '?';
				const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
				if (digit < 0) return false;
				read.m_Rows[static_cast<size_t>(y)][static_cast<size_t>(x / 64)] |= static_cast<uint64_t>(digit) << (x % 64);
			}
		}
		if (at != text.size()) return false;
		*this = read;
		return true;
	}
}
