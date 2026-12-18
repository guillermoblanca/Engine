// H7 · roles and the work of the clan (E3 aptitudes by practice, E8 job board): the part of the tribe that decides WHO does WHAT.
// T10 K11: the job board, the review of the trades, the claims, the bonus of a job and the pyramid of needs live in ClanWork (GB/Game/ClanWork.h),
// a component on the tribe's context; the tribe's methods of the same names call it in one line. What stays here: the aptitudes (MemberWeight,
// IsProfession, Practise), the score of a job for a member (JobScore: it dispatches to every part that posts), FoodDays, MaslowTier and the
// chronicle's row. Deterministic like the rest: maps in id order, ties to the first, no randomness.
#include "GB/Game/ClanWork.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/Childhood.h"
#include "GB/Game/ColonyState.h"
#include "GB/Game/ColonyObey.h"
#include "GB/Game/StockKeeper.h"
#include "GB/Game/FoodStock.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace GB
{
	// ------------------------------------------------------------------ aptitudes
	float Tribe::MemberWeight(const TribeMember& m, const std::string& kind) const
	{
		const float base = RoleWeight(m.Role, kind);
		const std::string family = SkillFamilyOf(kind);
		if (family.empty()) return base;
		const SkillRules& rules = Config.Work.Skills;
		return base + rules.Weight * std::clamp(SkillLevel(m.Skills, family) / std::max(rules.Max, 1e-3f), 0.0f, 1.0f);   // what it is good at, it likes doing
	}

	bool Tribe::IsProfession(const TribeMember& m, const std::string& family) const
	{
		const auto role = Config.Roles.find(m.Role);
		return !family.empty() && role != Config.Roles.end() && role->second.Skill == family;
	}

	// A finished piece of work trains the family of what was worked: `activity` is "gather", "craft", "stoke" or "fire" (how many units of practice
	// one piece is: SkillRules::Practice) and `key` the node kind or the option it was ("craft").
	void Tribe::Practise(TribeMember& m, const std::string& activity, const std::string& key, float units)
	{
		const SkillRules& rules = Config.Work.Skills;
		const std::string family = SkillFamilyOf(key);
		if (family.empty()) return;
		const auto per = rules.Practice.find(activity);
		// H9: how fast it learns is inherited (genes) and a child learns faster; the skill itself is not inherited
		const float practice = units * (per != rules.Practice.end() ? per->second : 1.0f) * m_Society.LearnRate(Config.Society, m.Name, family);
		const float before = SkillLevel(m.Skills, family);
		::GB::Practise(m.Skills, rules, family, practice, IsProfession(m, family));
		const float after = SkillLevel(m.Skills, family);
		// the log says when a member reaches a new tenth of a skill (not every point: it would fill the log)
		if (static_cast<int>(after / 10.0f) > static_cast<int>(before / 10.0f)) Say(m, "is better at " + family + " (" + std::to_string(static_cast<int>(after)) + ")");
	}

	// ------------------------------------------------------------------ T10 K11: one-line calls on ClanWork (GB/Game/ClanWork.h)
	std::vector<std::string> Tribe::PlanRoles(int count, bool current) const { return m_WorkPart.PlanRoles(Context(), count, current); }
	bool Tribe::ReviewRoles() { TribeContext ctx = Context(); return m_WorkPart.ReviewRoles(ctx, Bias); }
	void Tribe::PostJobs() { TribeContext ctx = Context(); m_WorkPart.PostJobs(ctx, m_Plan); }
	void Tribe::ClaimJob(TribeMember& m, const std::map<std::string, Nearest>& known) { TribeContext ctx = Context(); m_WorkPart.ClaimJob(ctx, m, [&](const Job& j) { return Childhood::AllowsJob(ctx, m, j) ? JobScore(m, j, known) : 0.0f; }); }   // (D18: no job a child may not do)
	void Tribe::JobBonus(const TribeMember& m, std::vector<UtilityOption>& options) const { m_WorkPart.JobBonus(Context(), m, options); }
	void Tribe::MaslowOptions(const TribeMember& m, float hunger, float thirst, int foodInBag, bool foodHeld, std::vector<UtilityOption>& options) const { m_WorkPart.MaslowOptions(Context(), m, hunger, thirst, foodInBag, foodHeld, m_Outside, options); }
	float Tribe::FoodShortage() const { return m_WorkPart.FoodShortage(Context()); }
	float Tribe::SurvivalFactor(const Job& job) const { return m_WorkPart.SurvivalFactor(Context(), job); }
	std::string Tribe::JobsReport() const { return m_WorkPart.Report(Context()) + ProposalsReport(); }   // H15: what the players proposed and what the clan said

	// What a job is worth to a member now: its priority, the member's liking for that work (role and aptitude), how far it is and how fit the member is.
	// 0 = it cannot do it (it knows no node of the item, lacks the tool the node asks for, it is not its tool, it does not keep fires...).
	float Tribe::JobScore(const TribeMember& m, const Job& job, const std::map<std::string, Nearest>& known) const
	{
		if (!m.Body) return 0.0f;
		const AbilitySystemComponent* asc = m_Gameplay ? m_Gameplay->Find(m.Name) : nullptr;
		const float vigor = asc && asc->Attributes().Has(NeedName::Vigor) ? asc->Attribute(NeedName::Vigor) : 1.0f;
		const glm::vec2 pos = Where(m);
		Inventory& bag = m.Body->Bag();
		if (job.Kind == "gather")
		{
			if (m_Store.Count(job.Target) >= StoreCap(job.Target)) return 0.0f;
			float liking = 0.0f, distance = 1e30f;
			bool any = false;
			for (const auto& [kind, def] : m_Defs)
			{
				if (def.Item != job.Target) continue;
				if (!def.RequiresTag.empty() && bag.CountTagged(*m_Items, def.RequiresTag) == 0) continue;
				const auto it = known.find(kind);
				if (it == known.end() || !it->second.Any) continue;   // a job is only for whoever knows where to do it
				any = true;
				liking = std::max(liking, MemberWeight(m, kind));
				if (!it->second.Name.empty()) distance = std::min(distance, it->second.Distance);
			}
			if (!any) return 0.0f;
			if (distance > 1e29f) distance = 60.0f;   // it knows of some, all taken or not trusted now: as if far
			return job.Priority * liking * Falloff(distance, 40.0f) * vigor;
		}
		if (job.Kind == "expedition") return ExpeditionJobScore(m, job);   // H12
		if (job.Kind == "hunt") return ConflictJobScore(m, job);   // H14
		if (job.Kind == "designate") return m_Colony->Designations.JobScore(Context(), m, job);   // T270 (ColonyDesignations.h)
		if (job.Kind == "supply") return ColonyObey::SupplyScore(Context(), m, job);   // T422 (ColonyObey.h)
		if (job.Kind == "keep") return StockKeeper::Score(Context(), m, job);   // T424 (StockKeeper.h)

		if (job.Kind == "make" || job.Kind == "farm" || job.Kind == "haul") return EconomyJobScore(m, job);   // H18
		if (job.Kind == "deliver" || job.Kind == "build") return SettlementJobScore(m, job) * vigor;   // H8 (Settlement.cpp)
		const float home = Falloff(glm::distance(pos, Config.Economy.Camp), 100.0f);
		if (job.Kind == "craft")
		{
			const auto role = Config.Roles.find(m.Role);
			if (role == Config.Roles.end() || role->second.Tool != job.Target || bag.CountTagged(*m_Items, role->second.ToolTag) > 0 || !CanCraftTool(m)) return 0.0f;
			return job.Priority * home * vigor;   // its own tool: nobody else can make it for it
		}
		if (job.Kind == "fire" || job.Kind == "stoke")
		{
			const float liking = MemberWeight(m, "fire");
			if (liking <= 0.0f) return 0.0f;
			if (job.Kind == "stoke" && !(asc && std::find(asc->Granted().begin(), asc->Granted().end(), "Stoke") != asc->Granted().end())) return 0.0f;
			if (job.Kind == "fire")
			{
				const auto role = Config.Roles.find(m.Role);
				if (role == Config.Roles.end() || role->second.Tool.empty() || bag.CountTagged(*m_Items, role->second.ToolTag) == 0) return 0.0f;   // as the "fire" option asks
			}
			return job.Priority * liking * home * vigor;
		}
		return 0.0f;
	}

	// ------------------------------------------------------------------ the pyramid of needs (Maslow)
	// The lowest tier is staying alive: food, water, warmth. While the clan is short of food nothing above it is worth doing, and the food jobs are
	// worth more; once the clan has the days of food it wants, the pyramid steps aside and the rest of the board (tools, buildings, knowledge) goes on.
	float Tribe::FoodDays() const
	{
		return FoodStock::Days(*this);   // T346 (P-A1): by what the food sates, not by its units (GB/Game/FoodStock.h)
	}

	std::string Tribe::MaslowTier() const
	{
		if (FoodShortage() > 0.25f) return "survival";
		bool afraid = false;
		for (const TribeMember& m : m_Members)
		{
			if (m.Dead) continue;
			const std::map<std::string, float> needs = NeedLevels(m);
			if (const auto it = needs.find(NeedName::Safety); it != needs.end() && it->second < 40.0f) afraid = true;
		}
		if (!HasFire() && Beds() == 0) return "warmth";
		if (afraid) return "safety";
		return "growth";
	}

	void Tribe::RecordRow()
	{
		ChronicleRow row;
		row.Time = m_Time;
		row.Hour = Hour();
		row.Day = static_cast<int>((m_Time / std::max(1.0, static_cast<double>(Config.Needs.DaySeconds))) + static_cast<double>(Config.Needs.StartHour) / 24.0) + 1;
		row.Tier = MaslowTier();
		row.FoodDays = FoodDays();
		row.Fire = FireBurning();
		row.Beds = Beds();
		row.Buildings = BuildingCount();
		for (const std::string& id : m_Items->Ids())
			if (const int n = m_Store.Count(id)) row.Store[id] = n;
		for (const TribeMember& m : m_Members)
		{
			ChronicleMember c;
			c.Name = m.Name;
			c.Role = m.Role;
			c.Job = m.Job;
			c.Detail = m.Detail;
			c.Dead = m.Dead;
			(m.Dead ? row.Dead : row.Alive) += 1;
			const std::map<std::string, float> needs = NeedLevels(m);
			auto level = [&](const char* n) { const auto it = needs.find(n); return it == needs.end() ? -1.0f : it->second; };
			c.Hunger = level(NeedName::Hunger);
			c.Thirst = level(NeedName::Thirst);
			c.Rest = level(NeedName::Rest);
			c.Warmth = level(NeedName::Warmth);
			c.Health = level(NeedName::Health);
			row.Members.push_back(std::move(c));
		}
		m_Journal.Record().Add(std::move(row));
	}
}
