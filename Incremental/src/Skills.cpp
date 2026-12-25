#include "Game.h"
#include <algorithm>
#include <cmath>

// The tools' tiers, the gesture of each tool's right button and the player's skills (hands.json). The app says what is aimed at and rolls the dice.
namespace GB::Incremental
{
	int Game::TierOf(const std::string& tool) const
	{
		const auto it = Tiers.find(tool);
		return it == Tiers.end() ? 0 : it->second;
	}

	const ToolTier* Game::TierNow(const std::string& tool) const
	{
		const Tool* t = Data->Hand.FindTool(tool);
		const int n = TierOf(tool);
		return t && n > 0 && n <= static_cast<int>(t->Tiers.size()) ? &t->Tiers[static_cast<size_t>(n - 1)] : nullptr;
	}

	const ToolTier* Game::NextTier(const std::string& tool) const
	{
		const Tool* t = Owns(tool) ? Data->Hand.FindTool(tool) : nullptr;
		const int n = TierOf(tool);
		return t && n < static_cast<int>(t->Tiers.size()) ? &t->Tiers[static_cast<size_t>(n)] : nullptr;
	}

	std::string Game::ElementOf(const Tool& tool) const
	{
		const ToolTier* t = TierNow(tool.Id);
		return t ? t->Element : tool.Element;
	}

	std::string Game::RemakeAt(int site, bool closed) const
	{
		if (site < 0 || site >= static_cast<int>(Sites.size()) || !Sites[static_cast<size_t>(site)].Built) return "";
		const std::string& bench = Sites[static_cast<size_t>(site)].Def->Id;
		const auto here = [&](const Tool& t)
		{
			const ToolTier* next = NextTier(t.Id);
			return next && t.TierAt == bench && (closed || GateOpen(next->After));
		};
		if (here(HeldTool())) return HeldTool().Id;
		for (const Tool& t : Data->Hand.Tools) if (here(t)) return t.Id;
		return "";
	}

	bool Game::CanRemake(const std::string& tool, int site) const
	{
		const ToolTier* next = NextTier(tool);
		const Tool* t = Data->Hand.FindTool(tool);
		if (!next || site < 0 || site >= static_cast<int>(Sites.size())) return false;
		const SiteInstance& st = Sites[static_cast<size_t>(site)];
		if (!st.Built || st.Def->Id != t->TierAt || !GateOpen(next->After)) return false;
		return std::all_of(next->Cost.begin(), next->Cost.end(), [&](const auto& c) { return Available(c.first) >= c.second; });
	}

	bool Game::Remake(const std::string& tool, int site)
	{
		if (!CanRemake(tool, site)) return false;
		for (const auto& [res, n] : NextTier(tool)->Cost)
		{
			int need = n;
			const auto take = [&](int& from) { const int k = std::min(need, from); from -= k; need -= k; };
			if (res == Data->Hand.CutResource) take(CarriedLogs);
			if (res == Data->Hand.CutOutput) take(CarriedPlanks);
			if (const auto it = Carried.find(res); it != Carried.end()) { take(it->second); if (it->second == 0) Carried.erase(it); }
			take(Stock[res]);
		}
		++Tiers[tool];
		ToolId = tool;
		return true;
	}

	// ---- the gestures

	const ToolGesture* Game::Gesture() const
	{
		const Tool& t = HeldTool();
		return t.Gesture.What == ToolGesture::Kind::None ? nullptr : &t.Gesture;
	}

	float Game::GesturePower() const
	{
		const ToolGesture* g = Gesture();
		const ToolTier* t = TierNow(HeldTool().Id);
		return g ? 1.0f + (g->Power - 1.0f) * (t ? t->Gesture : 1.0f) : 1.0f;
	}

	float Game::ChargeSeconds() const
	{
		const ToolGesture* g = Gesture();
		return g ? std::max(0.35f, g->Seconds * Stats().Interval / Data->Hand.HitSeconds) : 1.0f;
	}

	float Game::ChargeMult(float charge) const { return 1.0f + (GesturePower() - 1.0f) * std::clamp(charge, 0.0f, 1.0f); }

	void Game::NoteCrack(bool vein, int index)
	{
		if (const ToolGesture* g = Gesture(); !g || g->What != ToolGesture::Kind::Pry) return;
		if (Crack.Vein != vein || Crack.Index != index) Crack = { vein, index, 0 };
		++Crack.Count;
	}

	int Game::CracksOn(bool vein, int index) const { return Crack.Vein == vein && Crack.Index == index ? Crack.Count : 0; }

	bool Game::CanPry(bool vein, int index) const
	{
		const ToolGesture* g = Gesture();
		return g && g->What == ToolGesture::Kind::Pry && index >= 0 && CracksOn(vein, index) >= g->Count;
	}

	StrikeResult Game::Pry(bool vein, int index, float critRoll, const LuckRolls& luck)
	{
		if (!CanPry(vein, index)) return {};
		const StrikeResult r = vein ? StrikeVein(index, critRoll, GesturePower(), luck) : Strike(index, critRoll, GesturePower(), 1.0f, luck);
		if (r.Struck) Crack = {};
		return r;
	}

	float Game::Sway(bool pull)
	{
		const ToolGesture* g = Gesture();
		if (!g || g->What != ToolGesture::Kind::Sway) return 1.0f;
		// (in turn, and soon after the last stroke; twice the same way starts over)
		const bool goesOn = pull != Swaying.Pull && Swaying.Age < g->Seconds + Stats().Interval;
		Swaying.Count = goesOn ? std::min(Swaying.Count + 1, g->Count) : 0;
		Swaying.Pull = pull;
		Swaying.Age = 0.0f;
		return 1.0f + (GesturePower() - 1.0f) * static_cast<float>(Swaying.Count) / static_cast<float>(g->Count);
	}

	// ---- the skills

	bool Game::SkillOpen(const std::string& id) const
	{
		const SkillDef* s = Data->Hand.FindSkill(id);
		return s && GateOpen(s->After);
	}

	float Game::SkillWait(const std::string& id) const
	{
		const SkillDef* s = Data->Hand.FindSkill(id);
		const auto it = SkillClock.find(id);
		return s && it != SkillClock.end() ? std::max(0.0f, s->Cooldown - it->second) : 0.0f;
	}

	float Game::SkillLeft(const std::string& id) const
	{
		const SkillDef* s = Data->Hand.FindSkill(id);
		const auto it = SkillClock.find(id);
		return s && it != SkillClock.end() ? std::max(0.0f, s->Seconds - it->second) : 0.0f;
	}

	bool Game::UseSkill(const std::string& id)
	{
		if (!SkillOpen(id) || SkillWait(id) > 0.0f) return false;
		SkillClock[id] = 0.0f;
		return true;
	}

	std::vector<std::pair<int, StrikeResult>> Game::Sweep(bool mine, glm::vec2 at, glm::vec2 toward)
	{
		std::vector<std::pair<int, StrikeResult>> hits;
		const SkillDef* s = Data->Hand.FindSkill("sweep");
		if (!s || !SkillOpen("sweep") || SkillWait("sweep") > 0.0f) return hits;
		const auto inFront = [&](glm::vec2 p)
		{
			const glm::vec2 d = p - at;
			const float far = glm::length(d);
			return far <= s->Radius && (far < 1.0f || glm::dot(d / far, toward) > 0.3f);   // (some 70 degrees either side)
		};
		const size_t count = mine ? Data->Mine.Veins.size() : Nodes.size();
		for (size_t i = 0; i < count; ++i)
		{
			const int k = static_cast<int>(i);
			if (!inFront(mine ? Data->Mine.Veins[i].At : Nodes[i].At)) continue;
			if (!mine) if (const glm::vec2 away = Nodes[i].At - at; Nodes[i].State == NodeState::Standing && glm::length(away) > 0.01f) Nodes[i].FallYaw = std::atan2(-away.x, -away.y);
			if (StrikeResult r = mine ? StrikeVein(k, 1.0f, s->Power) : Strike(k, 1.0f, s->Power); r.Struck) hits.emplace_back(k, std::move(r));
		}
		if (!hits.empty()) SkillClock["sweep"] = 0.0f;
		return hits;
	}

	HandStats Game::Whistled(HandStats stats) const
	{
		if (SkillLeft("whistle") <= 0.0f) return stats;
		const float x = Data->Hand.FindSkill("whistle")->Power;
		stats.BotSpeed *= x;
		stats.BotDamage *= x;
		stats.BotGather *= x;
		return stats;
	}

	void Game::TickSkills(float dt)
	{
		Swaying.Age += dt;
		for (auto it = SkillClock.begin(); it != SkillClock.end();)
		{
			it->second += dt;
			it = SkillWait(it->first) <= 0.0f ? SkillClock.erase(it) : std::next(it);
		}
	}
}
