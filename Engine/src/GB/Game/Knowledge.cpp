#include "GB/Game/Knowledge.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr const char* kPrefix = "tech.";   // how a technology is named in a save, beside other kinds of knowledge ("place.", "recipe.")

		std::string Percent(float v)
		{
			char b[16];
			std::snprintf(b, sizeof b, "%d%%", static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 100.0f)));
			return b;
		}

		// T380: what an origin adds to in a ledger
		float& LedgerOf(ResearchLedger& l, LearnFrom from)
		{
			switch (from)
			{
			case LearnFrom::Trying: return l.Trying;
			case LearnFrom::Using: return l.Using;
			case LearnFrom::Watching: return l.Watching;
			case LearnFrom::Lessons: return l.Lessons;
			default: return l.Other;
			}
		}

		// 64-bit FNV-1a over the bytes of the parts, with a separator so "ab"+"c" is not "a"+"bc".
		uint64_t Mix(uint64_t h, const std::string& s)
		{
			for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
			h ^= 0xffu;
			h *= 1099511628211ull;
			return h;
		}
	}

	void ClanKnowledge::SetTechs(const TechTree* techs)
	{
		m_Techs = techs;
		if (m_Techs)
			for (const std::string& t : m_Techs->Starting())
			{
				m_Clan.insert(t);
				for (auto& [name, k] : m_Agents) k.Known.insert(t);
			}
	}

	void ClanKnowledge::Clear()
	{
		m_Agents.clear();
		m_Clan.clear();
		m_ClanOther.clear();
		m_LessonTimer = 0.0f;
		m_Tier = 0;
		if (m_Techs)
			for (const std::string& t : m_Techs->Starting()) m_Clan.insert(t);
	}

	void ClanKnowledge::Join(const std::string& name)
	{
		if (m_Agents.count(name)) return;
		AgentKnowledge& k = m_Agents[name];
		if (m_Techs)
			for (const std::string& t : m_Techs->Starting()) k.Known.insert(t);
	}

	void ClanKnowledge::Leave(const std::string& name) { m_Agents.erase(name); }

	void ClanKnowledge::Admit(const std::string& name, const AgentKnowledge& knows)
	{
		AgentKnowledge& k = m_Agents[name];
		k = knows;
		if (m_Techs)
			for (const std::string& t : m_Techs->Starting()) k.Known.insert(t);
	}

	std::vector<KnowledgeEvent> ClanKnowledge::Instruct(const std::string& learner, const std::string& tech, float amount, const std::string& how, LearnFrom from)
	{
		std::vector<KnowledgeEvent> out;
		const auto it = m_Agents.find(learner);
		if (!m_Techs || it == m_Agents.end() || amount <= 0.0f || !CanLearn(learner, tech)) return out;
		Understand(learner, it->second, tech, amount, how, from, out);
		return out;
	}

	const AgentKnowledge* ClanKnowledge::Of(const std::string& name) const
	{
		const auto it = m_Agents.find(name);
		return it == m_Agents.end() ? nullptr : &it->second;
	}

	bool ClanKnowledge::Knows(const std::string& name, const std::string& tech) const
	{
		if (!m_Techs) return true;
		const AgentKnowledge* k = Of(name);
		if (k) return k->Known.count(tech) > 0;
		const TechDef* t = m_Techs->Find(tech);   // someone the clan has not met knows what anyone knows from the start
		return t && t->Known;
	}

	bool ClanKnowledge::CanLearn(const std::string& name, const std::string& tech) const
	{
		if (!m_Techs) return false;
		const TechDef* t = m_Techs->Find(tech);
		if (!t || Knows(name, tech)) return false;
		return Physical(tech) && Chosen(tech);   // T181: what it requires only speeds or slows it (Pace); T373: the player's clan, only what it chose
	}

	void ClanKnowledge::SetGoals(std::vector<std::string> goals)
	{
		if (m_Chosen) goals.erase(std::remove_if(goals.begin(), goals.end(), [&](const std::string& t) { return !Chosen(t); }), goals.end());   // T373
		m_Goals = std::move(goals);
	}

	bool ClanKnowledge::CanInvent(const std::string& name, const std::string& tech) const
	{
		return CanLearn(name, tech) && Intellect(name) >= Complexity(*m_Techs, tech) - 1e-6f && TierOpen(tech);   // T181 (2): working it out alone takes the intellect; T323: and the step
	}

	int ClanKnowledge::OpenTier() const
	{
		if (!m_Techs || m_Techs->Rules.Tiers.empty()) return kNoTierGate;
		return m_Tier;
	}

	int ClanKnowledge::TierOf(const std::string& tech) const
	{
		const TechDef* t = m_Techs ? m_Techs->Find(tech) : nullptr;
		if (!t) return 0;
		// a technology the data gave no step, or one past the last step of the rules (T432: the later eras, steps 5..12: writing, forging...),
		// waits for the last step while the tree has steps (with none, kNoTierGate holds nothing back)
		const std::vector<TierStep>& steps = m_Techs->Rules.Tiers;
		if (steps.empty()) return t->Tier < 0 ? 0 : t->Tier;
		const int last = steps.back().Tier;
		return t->Tier < 0 ? last : std::min(t->Tier, last);
	}

	bool ClanKnowledge::RaiseTier(int tier)
	{
		if (tier <= m_Tier) return false;
		m_Tier = tier;
		return true;
	}

	float ClanKnowledge::Pace(const std::string& name, const std::string& tech) const
	{
		if (!m_Techs) return 1.0f;
		const AgentKnowledge* k = Of(name);
		static const std::set<std::string> none;
		return PrereqFactor(*m_Techs, tech, k ? k->Known : none);
	}

	bool ClanKnowledge::CanMake(const std::string& name, const std::string& recipe) const
	{
		if (!m_Techs) return true;
		const std::vector<std::string> locks = m_Techs->ForRecipe(recipe);
		return locks.empty() || std::any_of(locks.begin(), locks.end(), [&](const std::string& t) { return Knows(name, t); });
	}

	bool ClanKnowledge::CanGather(const std::string& name, const std::string& node) const
	{
		if (!m_Techs) return true;
		const std::vector<std::string> locks = m_Techs->ForNode(node);
		return locks.empty() || std::any_of(locks.begin(), locks.end(), [&](const std::string& t) { return Knows(name, t); });
	}

	std::set<std::string> ClanKnowledge::KnownRecipes(const std::string& name, const RecipeBook& book) const
	{
		std::set<std::string> out;
		for (const std::string& id : book.Ids()) if (CanMake(name, id)) out.insert(id);
		return out;
	}

	void ClanKnowledge::Learn(const std::string& name, AgentKnowledge& k, const std::string& tech)
	{
		(void)name;
		k.Known.insert(tech);
		k.Progress.erase(tech);
		k.Tries.erase(tech);
		k.Ledger.erase(tech);   // T380
	}

	std::string ClanKnowledge::Grant(const std::string& name, const std::string& tech)
	{
		if (!m_Techs) return "there are no technologies loaded (everything is known)";
		if (!m_Techs->Find(tech)) return "no technology '" + tech + "'";
		const auto it = m_Agents.find(name);
		if (it == m_Agents.end()) return "'" + name + "' is not in the clan";
		Learn(name, it->second, tech);
		return {};
	}

	std::string ClanKnowledge::GrantClan(const std::string& tech)
	{
		if (!m_Techs) return "there are no technologies loaded (everything is known)";
		if (!m_Techs->Find(tech)) return "no technology '" + tech + "'";
		for (auto& [name, k] : m_Agents) Learn(name, k, tech);
		m_Clan.insert(tech);
		return {};
	}

	std::string ClanKnowledge::Name(const std::string& tech) const
	{
		const TechDef* t = m_Techs ? m_Techs->Find(tech) : nullptr;
		return t && !t->Name.empty() ? t->Name : tech;
	}

	// ------------------------------------------------------------------ discovery
	double ClanKnowledge::Roll(const std::string& name, const std::string& tech, int salt, int n) const
	{
		uint64_t h = 14695981039346656037ull;
		h = Mix(h, std::to_string(m_Techs ? m_Techs->Rules.Seed : 1u));
		h = Mix(h, name);
		h = Mix(h, tech);
		h = Mix(h, std::to_string(salt) + ":" + std::to_string(n));
		h ^= h >> 29;   // the low bits of FNV are weak: fold the high ones in before taking 53 of them
		h *= 0xbf58476d1ce4e5b9ull;
		h ^= h >> 32;
		return static_cast<double>(h >> 11) / 9007199254740992.0;
	}

	std::string ClanKnowledge::NextExperiment(const std::string& name, double now, const Inventory& store, const Inventory& bag, const RecipeBook& book, std::string* recipe) const
	{
		if (!m_Techs) return {};
		const AgentKnowledge* k = Of(name);
		if (!k || now < k->NextTry) return {};
		// first what it has the materials of (by id); an idea (nothing to hold) only when there is none of those, the least tried first, so an idea that
		// is always at hand never stands in front of the others
		// the clan's next steps first: one it has the materials of, or an idea it can try
		for (const std::string& id : m_Goals)
		{
			const TechDef* t = m_Techs->Find(id);
			if (!t || t->Discovery.Experiment <= 0.0f || !CanInvent(name, id)) continue;
			for (const std::string& rid : t->Recipes)
				if (const Recipe* r = book.Find(rid); r && std::all_of(r->Inputs.begin(), r->Inputs.end(), [&](const auto& in) { return store.Count(in.first) + bag.Count(in.first) >= in.second; }))
				{
					if (recipe) *recipe = rid;
					return id;
				}
			if (t->Recipes.empty()) { if (recipe) recipe->clear(); return id; }
		}
		std::string idea;
		int ideaTries = 0;
		float ideaReady = 0.0f;
		for (const auto& [id, t] : m_Techs->Techs)
		{
			if (t.Discovery.Experiment <= 0.0f || !CanInvent(name, id)) continue;
			for (const std::string& rid : t.Recipes)
			{
				const Recipe* r = book.Find(rid);
				if (!r) continue;
				const bool have = std::all_of(r->Inputs.begin(), r->Inputs.end(), [&](const auto& in) { return store.Count(in.first) + bag.Count(in.first) >= in.second; });
				if (!have) continue;
				if (recipe) *recipe = rid;
				return id;
			}
			if (t.Recipes.empty())   // (T181: the idea it is readiest for, by what it requires; then the least tried)
			{
				const auto tried = k->Tries.find(id);
				const int n = tried == k->Tries.end() ? 0 : tried->second;
				const float ready = PrereqFactor(*m_Techs, id, k->Known);
				if (idea.empty() || ready > ideaReady + 1e-6f || (ready > ideaReady - 1e-6f && n < ideaTries)) { idea = id; ideaTries = n; ideaReady = ready; }
			}
		}
		if (!idea.empty() && recipe) recipe->clear();
		return idea;
	}

	std::vector<KnowledgeEvent> ClanKnowledge::Experiment(const std::string& name, double now, Inventory& store, Inventory& bag, const RecipeBook& book, float curiosity)
	{
		std::vector<KnowledgeEvent> out;
		std::string rid;
		const std::string tech = NextExperiment(name, now, store, bag, book, &rid);
		if (tech.empty()) return out;
		AgentKnowledge& k = m_Agents[name];
		const TechDef& t = *m_Techs->Find(tech);
		const int tries = k.Tries[tech];   // failures so far
		const double prereq = static_cast<double>(PrereqFactor(*m_Techs, tech, k.Known));   // T181: what it requires, known or not, speeds or slows it
		const double chance = std::min(1.0, static_cast<double>(t.Discovery.Experiment) * prereq * (1.0 + static_cast<double>(m_Techs->Rules.Growth) * tries));
		k.NextTry = now + static_cast<double>(t.Discovery.Seconds);
		ResearchLedger& ledger = k.Ledger[tech];   // T380 (Learn drops it when the try finds it)
		++ledger.Tries;
		const std::string with = rid.empty() ? std::string() : " with the materials of the " + rid;
		if (Roll(name, tech, 1, tries) < chance)
		{
			Learn(name, k, tech);   // (T380: what the try gave goes with the ledger: the technology is learnt)
			out.push_back({ name, "discovers " + Name(tech) + " by experimenting" + with + " (try " + std::to_string(tries + 1) + ")", std::string(), tech });
			return out;
		}
		k.Tries[tech] = tries + 1;
		// U6: a failed try is not lost: what it was worth goes to the agent's understanding, and with enough work it is found for sure
		// (T181: the more curious, the more a try teaches)
		if (const float step = static_cast<float>(chance) * m_Techs->Rules.ExperimentProgress * std::max(0.0f, curiosity); step > 0.0f)
		{
			float& p = k.Progress[tech];
			const float before = p;
			p = std::min(1.0f, p + step);
			ledger.Trying += p - before;   // T380
			if (p >= 1.0f - 1e-5f)
			{
				Learn(name, k, tech);
				out.push_back({ name, "discovers " + Name(tech) + " by experimenting" + with + " (worked out after " + std::to_string(tries + 1) + " tries)", std::string(), tech });
				return out;
			}
		}
		std::string spoilt;
		if (const Recipe* r = rid.empty() ? nullptr : book.Find(rid); r && !r->Inputs.empty() && Roll(name, tech, 2, tries) < static_cast<double>(t.Discovery.Waste))
		{
			const std::string& first = r->Inputs.begin()->first;
			if (store.Remove(first, 1) == 1 || bag.Remove(first, 1) == 1) spoilt = "; one " + first + " is spoilt";
		}
		const auto p = k.Progress.find(tech);
		const std::string far = p == k.Progress.end() ? std::string() : ", " + Percent(p->second) + " worked out";
		out.push_back({ name, "tries to work out " + Name(tech) + with + " and fails (try " + std::to_string(tries + 1) + far + ")" + spoilt });
		return out;
	}

	void ClanKnowledge::Understand(const std::string& name, AgentKnowledge& k, const std::string& tech, float amount, const std::string& how, LearnFrom from, std::vector<KnowledgeEvent>& out)
	{
		float& p = k.Progress[tech];
		const float before = p;
		// T181: watched, taught or used: what it requires speeds or slows it; (2) and so does the intellect it lacks for the technology's complexity
		p = std::min(1.0f, p + amount * PrereqFactor(*m_Techs, tech, k.Known) * GraspFactor(*m_Techs, tech, Intellect(name)));
		if (p > before) LedgerOf(k.Ledger[tech], from) += p - before;   // T380 (Learn drops it below when it is learnt)
		if (p >= 1.0f - 1e-5f)
		{
			Learn(name, k, tech);
			out.push_back({ name, "learns " + Name(tech) + " " + how, std::string(), tech });
		}
		else out.push_back({ name, "understands " + Percent(p) + " of " + Name(tech) + " " + how });
	}

	std::vector<KnowledgeEvent> ClanKnowledge::Witness(const std::string& doer, const std::string& tech, const glm::vec2& where, const std::vector<KnowledgeAgent>& agents)
	{
		std::vector<KnowledgeEvent> out;
		const TechDef* t = m_Techs ? m_Techs->Find(tech) : nullptr;
		if (!t || t->Discovery.Observe <= 0.0f) return out;
		for (const KnowledgeAgent& a : agents)
		{
			if (a.Name == doer || !a.Alive || glm::distance(a.Pos, where) > m_Techs->Rules.ObserveRadius || !CanLearn(a.Name, tech)) continue;
			const auto it = m_Agents.find(a.Name);
			if (it == m_Agents.end()) continue;
			Understand(a.Name, it->second, tech, t->Discovery.Observe, "by watching " + doer, LearnFrom::Watching, out);
		}
		return out;
	}

	std::vector<KnowledgeEvent> ClanKnowledge::WitnessRecipe(const std::string& doer, const std::string& recipe, const glm::vec2& where, const std::vector<KnowledgeAgent>& agents)
	{
		if (!m_Techs) return {};
		for (const std::string& t : m_Techs->ForRecipe(recipe))   // the technology it used: the first it knows
			if (Knows(doer, t)) return Witness(doer, t, where, agents);
		return {};
	}

	std::vector<KnowledgeEvent> ClanKnowledge::WitnessNode(const std::string& doer, const std::string& node, const glm::vec2& where, const std::vector<KnowledgeAgent>& agents)
	{
		if (!m_Techs) return {};
		for (const std::string& t : m_Techs->ForNode(node))
			if (Knows(doer, t)) return Witness(doer, t, where, agents);
		return {};
	}

	std::vector<KnowledgeEvent> ClanKnowledge::Share(const std::string& name)
	{
		std::vector<KnowledgeEvent> out;
		const AgentKnowledge* k = Of(name);
		if (!m_Techs || !k) return out;
		for (const std::string& t : k->Known)
			if (m_Clan.insert(t).second) out.push_back({ name, "shows the clan how " + Name(t) + " is done" });
		return out;
	}

	bool ClanKnowledge::Tick(float dt)
	{
		if (!m_Techs) return false;
		m_LessonTimer += dt;
		if (m_LessonTimer < m_Techs->Rules.LessonSeconds) return false;
		m_LessonTimer -= m_Techs->Rules.LessonSeconds;
		if (m_LessonTimer >= m_Techs->Rules.LessonSeconds) m_LessonTimer = 0.0f;   // a huge step holds one lesson, not a backlog
		return true;
	}

	std::vector<KnowledgeEvent> ClanKnowledge::Lesson(const std::vector<KnowledgeAgent>& agents)
	{
		std::vector<KnowledgeEvent> out;
		if (!m_Techs) return out;
		// what the learners can be taught is what someone else at the camp knows now (before this lesson changes anything)
		for (const KnowledgeAgent& learner : agents)
		{
			if (!learner.Alive || !learner.AtCamp || !learner.Idle) continue;
			const auto me = m_Agents.find(learner.Name);
			if (me == m_Agents.end()) continue;
			// T181: what it requires is no gate, so the lesson is the one it is readiest for (the best PrereqFactor; by id among equals): the
			// next step before something far ahead
			std::vector<std::pair<float, std::string>> order;
			for (const auto& [id, t] : m_Techs->Techs)
				if (t.Discovery.Teach > 0.0f && CanLearn(learner.Name, id)) order.emplace_back(-PrereqFactor(*m_Techs, id, me->second.Known), id);
			std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			for (const auto& entry : order)
			{
				const std::string& id = entry.second;
				const TechDef& t = *m_Techs->Find(id);
				auto canTeach = [&](const KnowledgeAgent& a) { return a.Alive && a.AtCamp && a.Name != learner.Name && Knows(a.Name, id) && m_Agents.count(a.Name); };
				// its mentors first (H10: parents, then those it likes best), in their order; else the first who can
				auto teacher = agents.end();
				for (const std::string& mentor : learner.Mentors)
				{
					const auto it = std::find_if(agents.begin(), agents.end(), [&](const KnowledgeAgent& a) { return a.Name == mentor; });
					if (it != agents.end() && canTeach(*it)) { teacher = it; break; }
				}
				if (teacher == agents.end()) teacher = std::find_if(agents.begin(), agents.end(), canTeach);
				if (teacher == agents.end()) continue;
				Understand(learner.Name, me->second, id, t.Discovery.Teach * learner.Learn * teacher->Teach, "from " + teacher->Name + " at the camp", LearnFrom::Lessons, out);
				out.back().Other = teacher->Name;
				break;   // one technology per lesson
			}
		}
		// the clan forgets what nobody alive knows (the technologies of the start stay: they are everywhere)
		for (auto it = m_Clan.begin(); it != m_Clan.end();)
		{
			const TechDef* t = m_Techs->Find(*it);
			const bool kept = !t || t->Known || std::any_of(agents.begin(), agents.end(), [&](const KnowledgeAgent& a) { return a.Alive && Knows(a.Name, *it); });
			if (kept) { ++it; continue; }
			out.push_back({ std::string(), "the clan forgets " + Name(*it) + ": nobody alive knows it any more" });
			it = m_Clan.erase(it);
		}
		return out;
	}

	// ------------------------------------------------------------------ for people
	std::string ClanKnowledge::Status(const std::string& name) const
	{
		if (!m_Techs) return name + " knows everything (no technologies loaded)";
		const AgentKnowledge* k = Of(name);
		if (!k) return "'" + name + "' is not in the clan";
		std::string s = name + " knows:";
		for (const std::string& t : k->Known) s += " " + t;
		if (k->Known.empty()) s += " nothing";
		if (!k->Progress.empty())
		{
			s += "; learning:";
			for (const auto& [t, p] : k->Progress) s += " " + t + " " + Percent(p);
		}
		if (!k->Tries.empty())
		{
			s += "; tried:";
			for (const auto& [t, n] : k->Tries) s += " " + t + " x" + std::to_string(n);
		}
		std::string can;
		for (const auto& [id, t] : m_Techs->Techs) if (CanLearn(name, id)) can += " " + id;
		if (!can.empty()) s += "; could learn:" + can;
		return s;
	}

	std::vector<ClanKnowledge::ResearchLine> ClanKnowledge::Research() const
	{
		std::map<std::string, ResearchLine> lines;
		for (const auto& [name, k] : m_Agents)
		{
			std::set<std::string> on;
			for (const auto& [tech, n] : k.Tries) if (n > 0) on.insert(tech);
			for (const auto& [tech, p] : k.Progress) if (p > 0.0f) on.insert(tech);
			for (const std::string& tech : on)
			{
				if (m_Clan.count(tech) || k.Known.count(tech)) continue;
				ResearchLine& l = lines[tech];
				l.Tech = tech;
				const auto p = k.Progress.find(tech);
				l.Progress = std::max(l.Progress, p == k.Progress.end() ? 0.0f : p->second);
				l.Who.push_back(name);
			}
		}
		std::vector<ResearchLine> out;
		for (auto& [tech, l] : lines) out.push_back(std::move(l));
		std::stable_sort(out.begin(), out.end(), [](const ResearchLine& a, const ResearchLine& b) { return a.Progress > b.Progress; });
		return out;
	}

	std::string ClanKnowledge::ClanStatus() const
	{
		if (!m_Techs) return "the clan knows everything (no technologies loaded)";
		std::string s = "the clan knows:";
		for (const std::string& t : m_Clan) s += " " + t;
		std::string lost;
		for (const auto& [id, t] : m_Techs->Techs) if (!m_Clan.count(id)) lost += " " + id;
		if (!lost.empty()) s += "; not yet:" + lost;
		return s;
	}

	// ------------------------------------------------------------------ saving
	std::vector<std::string> ClanKnowledge::Names(const std::string& name) const
	{
		std::vector<std::string> out;
		const AgentKnowledge* k = Of(name);
		if (!m_Techs || !k) return out;
		for (const std::string& t : k->Known) out.push_back(kPrefix + t);
		out.insert(out.end(), k->Other.begin(), k->Other.end());
		return out;
	}

	void ClanKnowledge::SetNames(const std::string& name, const std::vector<std::string>& names)
	{
		if (names.empty() || !m_Agents.count(name)) return;
		AgentKnowledge& k = m_Agents[name];
		k.Known.clear();
		k.Other.clear();
		const std::string prefix = kPrefix;
		for (const std::string& n : names)
		{
			if (n.compare(0, prefix.size(), prefix) == 0 && n.size() > prefix.size()) k.Known.insert(n.substr(prefix.size()));
			else k.Other.push_back(n);
		}
	}

	std::string ClanKnowledge::ToJson() const
	{
		Json known = Json::array();
		for (const std::string& t : m_Clan) known.push_back(kPrefix + t);
		for (const std::string& o : m_ClanOther) known.push_back(o);
		Json agents = Json::object();
		for (const auto& [name, k] : m_Agents)
		{
			if (k.Progress.empty() && k.Tries.empty() && k.NextTry == 0.0 && k.Ledger.empty()) continue;   // what it knows travels with its actor
			Json a = Json::object();
			if (!k.Progress.empty()) a["progress"] = k.Progress;
			if (!k.Tries.empty()) a["tries"] = k.Tries;
			if (k.NextTry != 0.0) a["nextTry"] = k.NextTry;
			if (!k.Ledger.empty())   // T380: tech -> [ tries, trying, using, watching, lessons, other ] (an older save has none)
			{
				Json ledger = Json::object();
				for (const auto& [tech, l] : k.Ledger) ledger[tech] = Json::array({ l.Tries, l.Trying, l.Using, l.Watching, l.Lessons, l.Other });
				a["ledger"] = ledger;
			}
			agents[name] = a;
		}
		Json j = { { "known", known }, { "lesson", m_LessonTimer } };
		if (!agents.empty()) j["agents"] = agents;
		if (!m_Goals.empty()) j["goals"] = m_Goals;   // (the experiments read them before the next plan sets them again: a load must try what the run tried)
		if (m_Tier > 0) j["tier"] = m_Tier;   // T323 (an older save has none: 0, and the clan's goals open it again at the next plan)
		return j.dump();
	}

	bool ClanKnowledge::FromJson(const std::string& text)
	{
		const Json j = Json::parse(text, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return false;
		std::set<std::string> clan;
		std::vector<std::string> other;
		float lesson = 0.0f;
		std::vector<std::string> goals;
		int tier = 0;
		std::map<std::string, AgentKnowledge> agents = m_Agents;
		for (auto& [name, k] : agents) { k.Progress.clear(); k.Tries.clear(); k.NextTry = 0.0; k.Ledger.clear(); }   // only what the section says is half done
		try
		{
			const std::string prefix = kPrefix;
			if (const auto it = j.find("known"); it != j.end())
			{
				if (!it->is_array()) return false;
				for (const Json& n : *it)
				{
					if (!n.is_string()) return false;
					const std::string s = n.get<std::string>();
					if (s.compare(0, prefix.size(), prefix) == 0 && s.size() > prefix.size()) clan.insert(s.substr(prefix.size()));
					else other.push_back(s);
				}
			}
			if (const auto it = j.find("lesson"); it != j.end())
			{
				if (!it->is_number()) return false;
				lesson = it->get<float>();
			}
			if (const auto it = j.find("goals"); it != j.end())
			{
				if (!it->is_array()) return false;
				for (const Json& g : *it) { if (!g.is_string()) return false; goals.push_back(g.get<std::string>()); }
			}
			if (const auto it = j.find("tier"); it != j.end())   // T323
			{
				if (!it->is_number_integer() || it->get<int>() < 0) return false;
				tier = it->get<int>();
			}
			if (const auto it = j.find("agents"); it != j.end())
			{
				if (!it->is_object()) return false;
				for (const auto& [name, a] : it->items())
				{
					const auto k = agents.find(name);
					if (k == agents.end() || !a.is_object()) continue;
					if (const auto p = a.find("progress"); p != a.end())
						for (const auto& [t, v] : p->items()) { if (!v.is_number()) return false; k->second.Progress[t] = std::clamp(v.get<float>(), 0.0f, 1.0f); }
					if (const auto p = a.find("tries"); p != a.end())
						for (const auto& [t, v] : p->items()) { if (!v.is_number_integer() || v.get<long long>() < 0) return false; k->second.Tries[t] = v.get<int>(); }
					if (const auto p = a.find("nextTry"); p != a.end()) { if (!p->is_number()) return false; k->second.NextTry = p->get<double>(); }
					if (const auto p = a.find("ledger"); p != a.end())   // T380
					{
						if (!p->is_object()) return false;
						for (const auto& [t, v] : p->items())
						{
							if (!v.is_array() || v.size() != 6 || !v[0].is_number_integer() || v[0].get<long long>() < 0) return false;
							for (size_t i = 1; i < 6; ++i) if (!v[i].is_number()) return false;
							ResearchLedger& l = k->second.Ledger[t];
							l.Tries = v[0].get<int>();
							l.Trying = v[1].get<float>(); l.Using = v[2].get<float>(); l.Watching = v[3].get<float>(); l.Lessons = v[4].get<float>(); l.Other = v[5].get<float>();
						}
					}
				}
			}
		}
		catch (const Json::exception&) { return false; }
		if (!clan.empty() || !other.empty()) { m_Clan = std::move(clan); m_ClanOther = std::move(other); }
		if (m_Techs)
			for (const std::string& t : m_Techs->Starting()) m_Clan.insert(t);   // never forgotten (and a save from before the technologies has none)
		m_LessonTimer = lesson;
		m_Goals = std::move(goals);
		m_Tier = tier;
		m_Agents = std::move(agents);
		return true;
	}
}
