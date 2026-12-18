// H9 + H10 · the society of the tribe: life and death, families, genes, personality, relations and culture (the state and its rules are in
// GB/Game/Society.h). Kept apart from Tribe.cpp like the work of H7 (TribeWork.cpp); the hooks there are few: AddMember joins a founder, Die tells
// the society, Update runs StepSociety, Decide calls SocietyFactors, Execute reads WorkPace, Practise reads the learning rate, the lessons read who
// teaches whom, and Finish/Eat/Tell report what happened between members (Worked, SharedFood, Quarrel, ClanEvent). Deterministic like the rest.
#include "GB/Game/Tribe.h"
#include "GB/Game/FoodStock.h"
#include "GB/Game/Households.h"
#include "GB/Game/TribeExtension.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace GB
{
	namespace
	{
		void Factor(UtilityOption& o, const char* name, float value) { o.Factors.push_back({ name, value }); }
	}

	// ------------------------------------------------------------------ the days
	void Tribe::StepSociety(float dt)
	{
		const SocietyRules& rules = Config.Society;
		// members sitting together at the camp grow closer: each with its nearest few within CampRadius (a pair once per round)
		m_CampTimer += dt;
		if (m_CampTimer >= rules.Relations.CampSeconds)
		{
			m_CampTimer = 0.0f;
			std::vector<std::pair<const TribeMember*, glm::vec2>> here;
			for (const TribeMember& m : m_Members)
				if (!m.Dead && m.Body && glm::distance(Where(m), Config.Economy.Camp) <= Config.Community.NearCampRadius * 2.0f) here.emplace_back(&m, Where(m));
			std::set<std::pair<std::string, std::string>> done;
			for (const auto& [m, pos] : here)
			{
				std::vector<std::pair<float, const TribeMember*>> near;
				for (const auto& [o, opos] : here)
					if (o != m && glm::distance(pos, opos) <= rules.Relations.CampRadius) near.emplace_back(glm::distance(pos, opos), o);
				std::stable_sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
				for (size_t k = 0; k < near.size() && k < static_cast<size_t>(rules.Relations.CampNearest); ++k)
				{
					const std::string& a = m->Name, & b = near[k].second->Name;
					if (done.insert(a < b ? std::make_pair(a, b) : std::make_pair(b, a)).second) Relate(a, b, "camp");
				}
			}
		}
		if (m_Society.Tick(rules, dt, Config.Needs.DaySeconds)) SocietyDay();
	}

	void Tribe::SocietyDay()
	{
		const SocietyRules& rules = Config.Society;
		ClanState clan;
		for (const TribeMember& m : m_Members) if (!m.Dead && m.Body) ++clan.Alive;
		// W1: the food to spare, without what is laid by for the winter (a baby boom on the winter's food emptied the store before spring)
		// T346 (P-A1): counted in plain meals (what NeedsConfig::FoodHunger sates), so raw grain counts for less than a roast (GB/Game/FoodStock.h)
		const float perDay = FoodStock::PerDay(Config.Needs);   // (as FoodDays)
		const float reserve = WinterReserveDays(Config.Econ, Config.Seasons, WorldSeconds()) * perDay;   // (per mouth)
		clan.Food = m_Items ? std::max(0.0f, FoodStock::MealsIn(*this, m_Store) - reserve * static_cast<float>(clan.Alive)) : 0.0f;
		clan.BirthCost = reserve;   // W5: a newborn eats its share of what is left of the winter too
		clan.Shelter = HasFire() || Beds() > 0;   // (H8: a finished shelter near the camp counts as shelter too)
		if (m_Leaping && clan.Alive < m_LeapCap)   // V6: the years of a leap are lived in aggregate: the clan ate and kept its fire (nobody works in them, so the store says nothing), up to what its land fed
		{
			clan.Food = std::max(clan.Food, static_cast<float>(clan.Alive) * rules.Births.FoodPerMember);
			clan.BirthCost = 0.0f;
			clan.Shelter = true;
		}
		SocietyEvents(m_Society.Day(rules, clan));
		Newcomers();
		// the children grow (and who came of age stands at its full height)
		for (TribeMember& m : m_Members)
			if (!m.Dead && m.Body)
				if (const Person* p = m_Society.Find(m.Name); p && p->Age < rules.Life.ChildUntil + 1.0f) m.Body->SetGrowth(m_Society.Growth(rules, m.Name));
		if (!m_Extensions.empty()) { TribeContext ctx = Context(); for (const auto& e : m_Extensions) e->OnSocietyDay(ctx); }   // T10 K5 (GB/Game/TribeExtension.h)
	}

	// Newcomers (GB/Game/Newcomers.h): a village that lives well draws a couple, or one to pair with its young; they bring nothing but themselves.
	void Tribe::Newcomers()
	{
		const SocietyRules& rules = Config.Society;
		const NewcomerRules& n = rules.Newcomers;
		if (n.Every <= 0.0f || !m_Spawner) return;
		const long long day = static_cast<long long>(WorldSeconds() / std::max(1.0f, Config.Needs.DaySeconds));
		if (day % std::max(1LL, static_cast<long long>(std::lround(n.Every))) != 0) return;
		const NewcomerFacts f = NewcomerFactsNow();
		const std::string key = m_ClanName + "|" + std::to_string(day);
		const NewcomerArrival a = NewcomersToday(n, f, NewcomerRoll(key + "|come"), NewcomerRoll(key + "|couple"));
		std::vector<std::string> came;
		for (int i = 0; i < a.Count; ++i)
		{
			std::string name;
			for (size_t k = m_Members.size(); name.empty(); ++k)
			{
				const std::string c = MemberName(Config.Work, k);
				if (!m_Society.Find(c) && std::none_of(m_Members.begin(), m_Members.end(), [&](const TribeMember& x) { return x.Name == c; }) && !(m_NameTaken && m_NameTaken(c))) name = c;
			}
			const float angle = static_cast<float>(NewcomerRoll(key + "|" + name)) * 6.2832f;
			ITribeBody* body = m_Spawner(name, Config.Economy.Camp + 6.0f * glm::vec2(std::cos(angle), std::sin(angle)), 1.0f);
			if (!body) break;
			const int female = a.Count == 2 ? i : a.Female;   // (a couple: a man and a woman)
			m_Society.Admit(name, m_Society.Draft(rules, name, static_cast<uint32_t>(day), female, n.MinAge, n.MaxAge));
			const std::vector<std::string> plan = PlanRoles(f.Alive + i + 1);
			AddMember(name, plan.empty() ? std::string("forager") : plan.back(), body);
			m_Members.back().Mind.Memory.Merge(m_Clan);   // the village tells it what it knows of the land
			came.push_back(name);
		}
		if (came.size() == 2) m_Society.Marry(rules, came[0], came[1]);
		for (const std::string& name : came)
		{
			const auto m = std::find_if(m_Members.begin(), m_Members.end(), [&](const TribeMember& x) { return x.Name == name; });
			Say(*m, "comes to live in the village" + std::string(came.size() == 2 ? " with " + (name == came[0] ? came[1] : came[0]) : "") + ": " + a.Why);
		}
	}

	NewcomerFacts Tribe::NewcomerFactsNow() const
	{
		const SocietyRules& rules = Config.Society;
		NewcomerFacts f;
		f.Settled = Settled();
		for (const TribeMember& m : m_Members)
		{
			if (m.Dead || !m.Body) continue;
			++f.Alive;
			const Person* p = m_Society.Find(m.Name);
			if (p && p->Partner.empty() && p->Age >= rules.Births.PairAge) ++(p->Female ? f.SingleWomen : f.SingleMen);
		}
		f.Unhoused = Housing().Count(HousingStatus::Homeless) + Housing().Count(HousingStatus::Beggar) + Housing().Count(HousingStatus::Outskirts);
		const GB::Households::Room room = m_HomesPart->FreeRoom(Context());   // D110: a free bed for each newcomer
		f.FreeBeds = room.Beds;
		f.FreeCoupleBeds = room.CoupleBeds;
		f.FreeHomes = room.Homes;
		f.Quality = QualityOfLife();
		f.FoodDays = FoodDays();
		return f;
	}

	int Tribe::FreeBeds() const { return m_HomesPart->FreeRoom(Context()).Beds; }

	NewcomerArrival Tribe::NewcomerOutlook() const
	{
		const NewcomerRules& n = Config.Society.Newcomers;
		const NewcomerFacts f = NewcomerFactsNow();
		NewcomerArrival out;
		out.Why = NewcomersWait(n, f);
		if (!out.Why.empty()) return out;
		out.Count = f.FreeCoupleBeds >= 2 || f.FreeHomes > 0 ? 2 : 1;
		char why[128];
		std::snprintf(why, sizeof why, "someone may come: a look every %.0f days, %.0f%% each (%d free %s)", static_cast<double>(n.Every), static_cast<double>(n.Chance) * 100.0,
			f.FreeBeds, f.FreeBeds == 1 ? "bed" : "beds");
		out.Why = why;
		return out;
	}

	void Tribe::SocietyEvents(const std::vector<SocietyEvent>& events)
	{
		auto member = [&](const std::string& name) -> TribeMember*
		{
			const auto it = std::find_if(m_Members.begin(), m_Members.end(), [&](const TribeMember& x) { return x.Name == name; });
			return it == m_Members.end() ? nullptr : &*it;
		};
		auto say = [&](const std::string& who, const std::string& text)
		{
			if (TribeMember* m = member(who)) { Say(*m, text); return; }
			TribeMember clan;   // the clan itself speaks
			clan.Name = "clan";
			clan.Role = "all";
			Say(clan, text);
		};
		for (const SocietyEvent& e : events)
		{
			if (m_Telemetry) EmitEvent(e.Kind.c_str(), e.Who, e.Other, std::string(), e.Text);
			if (m_Journal.History() && (e.Kind == "pair" || e.Kind == "norm" || e.Kind == "tradition")) Happen(e.Kind, e.Kind == "pair" ? e.Who : std::string(), e.Kind == "pair" ? e.Other : std::string(), (e.Kind == "pair" ? e.Who + " " : std::string()) + e.Text);   // V1 (as a log line: "Ana pairs with Biel")
			if (e.Kind != "birth" && e.Kind != "death") SocialHears(e);   // social life: the rites of passage (TribeSocial.cpp; a birth is told by Born)
			if (e.Kind == "death")
			{
				if (TribeMember* m = member(e.Who); m && !m->Dead) Die(*m, e.Text);   // (Die tells the society, which knows already)
			}
			else if (e.Kind == "birth") Born(e.Who, e.Other);
			else if (e.Kind == "norm" || e.Kind == "tradition") say(std::string(), e.Text);
			else say(e.Who, e.Text);
		}
	}

	// A couple has a child: it gets the next free name of the data, a body from the host (beside its mother, at a child's height), its parents' genes
	// mixed and the trade of the children; it joins knowing what everyone knows at the start, and what the clan remembers of the land.
	void Tribe::Born(const std::string& mother, const std::string& father)
	{
		const SocietyRules& rules = Config.Society;
		const auto mom = std::find_if(m_Members.begin(), m_Members.end(), [&](const TribeMember& x) { return x.Name == mother; });
		TribeMember voice;
		voice.Name = mother;
		voice.Role = mom != m_Members.end() ? mom->Role : std::string("all");
		if (!m_Spawner) { Say(voice, "would have a child, but there is no one to give it a body (no spawner)"); return; }
		std::string child;
		for (size_t n = m_Members.size(); child.empty(); ++n)
		{
			const std::string name = MemberName(Config.Work, n);
			const bool taken = m_Society.Find(name) || std::any_of(m_Members.begin(), m_Members.end(), [&](const TribeMember& x) { return x.Name == name; })
				|| (m_NameTaken && m_NameTaken(name));   // (H13: nor one another clan uses)
			if (!taken) child = name;
		}
		const glm::vec2 at = mom != m_Members.end() && mom->Body && !mom->Dead ? Where(*mom) : Config.Economy.Camp;
		ITribeBody* body = m_Spawner(child, at, rules.Life.ChildHeight);
		if (!body) { Say(voice, "would have a child, but it got no body"); return; }
		m_Society.Bear(rules, child, mother, father);
		std::string role = rules.Life.ChildRole;
		if (!Config.Roles.count(role))
		{
			int alive = 0;
			for (const TribeMember& m : m_Members) if (!m.Dead && m.Body) ++alive;
			const std::vector<std::string> plan = PlanRoles(alive + 1);
			role = plan.empty() ? std::string("forager") : plan.back();
		}
		AddMember(child, role, body);
		m_Members.back().Mind.Memory.Merge(m_Clan);   // what the clan knows of the land, as if its parents had told it
		Say(voice, "has a child: " + child + " (with " + father + ")");
		SocialHears({ "birth", child, mother, std::string() });   // social life: the naming
		ClanEvent("birth");
	}

	// ------------------------------------------------------------------ the brain
	// Genes and personality (nature), the stage of life (a child leaves heavy work, an elder does less of it) and the clan's norms and traditions
	// (culture) scale every option; a lonely member seeks the companion it likes best among those it saw lately.
	void Tribe::SocietyFactors(const TribeMember& m, std::vector<UtilityOption>& options) const
	{
		const SocietyRules& rules = Config.Society;
		if (!m_Society.Find(m.Name)) return;
		for (UtilityOption& o : options)
		{
			std::string family;
			if (o.Kind == "gather")
			{
				if (const MemoryEntry* e = m.Mind.Memory.Find(o.Target)) family = SkillFamilyOf(e->Kind);
			}
			else if (o.Kind == "tool" || o.Kind == "experiment") family = SkillFamilyOf("craft");
			else if (o.Kind == "fire" || o.Kind == "stoke") family = SkillFamilyOf(o.Kind);
			const Society::Factors f = m_Society.OptionFactor(rules, m.Name, o.Kind, family);
			if (f.Total() == 1.0f) continue;
			o.Score *= f.Total();
			if (f.Nature != 1.0f) Factor(o, "nature", f.Nature);
			if (f.Life != 1.0f) Factor(o, "life", f.Life);
			if (f.Culture != 1.0f) Factor(o, "culture", f.Culture);
		}
		const auto social = std::find_if(options.begin(), options.end(), [](const UtilityOption& o) { return o.Kind == "socialize"; });
		if (social == options.end()) return;
		std::vector<std::string> seen;
		const glm::vec2 pos = Where(m);
		for (const MemoryEntry* e : m.Mind.Memory.OfKind("agent"))
			if (e->Name != m.Name && m_Time - e->Seen <= 120.0 && glm::distance(pos, e->Pos) > 3.0f)
				if (const Person* p = m_Society.Find(e->Name); p && !p->Dead) seen.push_back(e->Name);
		const std::string best = m_Society.Favourite(rules, m.Name, seen);
		if (best.empty()) return;
		const float affinity = m_Society.Affinity(rules, m.Name, best);
		if (best != social->Target && affinity > m_Society.Affinity(rules, m.Name, social->Target) + 0.05f)
		{
			social->Target = best;
			social->Where = m.Mind.Memory.Find(best)->Pos;
			social->Note += "; seeks " + best;
		}
		if (affinity > 0.0f)
		{
			const float f = 1.0f + 0.5f * affinity;   // a friend is worth the walk
			social->Score *= f;
			Factor(*social, "friend", f);
		}
	}

	// ------------------------------------------------------------------ what happens between members
	void Tribe::Worked(const TribeMember& m)
	{
		const float radius = Config.Society.Relations.WorkRadius;
		const glm::vec2 pos = Where(m);
		std::vector<std::pair<float, std::string>> near;
		for (const TribeMember& o : m_Members)
			if (&o != &m && !o.Dead && o.Body && o.Job == "gather")
				if (const float d = glm::distance(pos, Where(o)); d <= radius) near.emplace_back(d, o.Name);
		std::stable_sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		for (size_t k = 0; k < near.size() && k < 3; ++k) Relate(m.Name, near[k].second, "work");
	}

	void Tribe::SharedFood(const TribeMember& m)
	{
		if (m_FoodBy.empty() || m_FoodBy == m.Name) return;
		// the clan that values sharing feels it more (a norm of 0.5 is x1)
		const float scale = Config.Society.Culture.Norms.count("sharing") ? 0.5f + m_Society.Norm(Config.Society, "sharing") : 1.0f;
		Relate(m.Name, m_FoodBy, "food", scale);
	}

	void Tribe::Quarrel(const TribeMember& m, const std::string& node)
	{
		const auto it = m_LastWorker.find(node);
		if (it == m_LastWorker.end() || it->second == m.Name) return;
		const std::string other = it->second;
		const bool alive = std::any_of(m_Members.begin(), m_Members.end(), [&](const TribeMember& x) { return x.Name == other && !x.Dead; });
		if (!alive) return;
		Relate(m.Name, other, "conflict");
		Say(m, "is cross with " + other + ": " + other + " emptied " + node);
	}

	void Tribe::ClanEvent(const std::string& event) { SocietyEvents(m_Society.Note(Config.Society, event)); }

	// ------------------------------------------------------------------ for people
	std::string Tribe::FamilyReport(const std::string& name) const
	{
		return m_Society.Family(Config.Society, name) + "\n" + m_Society.Character(Config.Society, name);
	}

	std::string Tribe::RelationsReport(const std::string& name) const { return m_Society.Relations(Config.Society, name); }
}
