// D18: children do not work (GB/Game/Childhood.h).
#include "GB/Game/Childhood.h"
#include "GB/AI/Utility.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/JobBoard.h"
#include "GB/Game/Society.h"
#include "GB/Game/TribeContext.h"
#include "GB/Game/WorkPriorities.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace GB
{
	namespace
	{
		// The node a gather-like piece of work is about asks for a tool (by its kind: what the member remembers of it, or the player's mark).
		bool AsksTool(const TribeContext& ctx, const TribeMember& m, const std::string& kind, const std::string& target)
		{
			if (target.empty() || (kind != "gather" && kind != "designate")) return false;
			std::string node;
			if (const MemoryEntry* e = m.Mind.Memory.Find(target)) node = e->Kind;
			if (node.empty()) node = ColonyDesignations::KindOf(ctx, target);
			if (node.empty() && ctx.Defs.count(target)) node = target;
			const auto def = ctx.Defs.find(node);
			return def != ctx.Defs.end() && !def->second.RequiresTag.empty();
		}
	}

	Childhood::Stage Childhood::StageAt(const ChildhoodRules& rules, float age, float adultAt)
	{
		if (age >= adultAt) return Stage::Adult;
		return age < rules.NoWorkBelow ? Stage::Infant : Stage::Errands;
	}

	std::string Childhood::Refuses(const ChildhoodRules& rules, Stage stage, const std::string& job, bool tool, float fromCamp)
	{
		if (stage == Stage::Adult || job.empty()) return {};
		if (stage == Stage::Infant) return "too young to work";
		if (std::find(rules.Errands.begin(), rules.Errands.end(), job) == rules.Errands.end()) return "a child: no " + job;
		if (tool) return "a child: no work that asks for a tool";
		if (rules.Reach > 0.0f && fromCamp > rules.Reach) return "a child: too far from the camp";
		return {};
	}

	Childhood::Stage Childhood::StageOf(const TribeContext& ctx, const TribeMember& m)
	{
		if (m.Player) return Stage::Adult;   // (a player's own character does what the player does)
		const Person* p = ctx.People.Find(m.Name);
		if (!p) return Stage::Adult;
		return StageAt(ctx.Config.Society.Childhood, p->Age, ctx.Config.Society.Life.ChildUntil);
	}

	std::string Childhood::Refuses(const TribeContext& ctx, const TribeMember& m, const std::string& kind, const std::string& target, const glm::vec2* where)
	{
		const Stage stage = StageOf(ctx, m);
		if (stage == Stage::Adult || kind == "rest") return {};
		const std::string job = WorkPriorities::JobOf(ctx, &m, kind, target);
		if (job.empty()) return {};
		const float from = where ? glm::distance(*where, ctx.Config.Economy.Camp) : -1.0f;
		return Refuses(ctx.Config.Society.Childhood, stage, job, stage == Stage::Errands && AsksTool(ctx, m, kind, target), from);
	}

	bool Childhood::AllowsJob(const TribeContext& ctx, const TribeMember& m, const Job& job)
	{
		const Stage stage = StageOf(ctx, m);
		if (stage == Stage::Adult) return true;
		const std::string id = WorkPriorities::JobOf(ctx, &m, job.Kind, job.Target);
		return Refuses(ctx.Config.Society.Childhood, stage, id, false, -1.0f).empty();
	}

	void Childhood::Options(const TribeContext& ctx, const TribeMember& m, std::vector<UtilityOption>& options)
	{
		if (StageOf(ctx, m) == Stage::Adult) return;
		options.erase(std::remove_if(options.begin(), options.end(), [&](const UtilityOption& o) { return !Refuses(ctx, m, o.Kind, o.Target, &o.Where).empty(); }), options.end());
	}

	int Childhood::Carry(const TribeContext& ctx, const TribeMember& m, int limit)
	{
		const float carry = ctx.Config.Society.Childhood.Carry;
		if (carry <= 0.0f || StageOf(ctx, m) == Stage::Adult) return limit;
		return std::min(limit, std::max(1, static_cast<int>(std::floor(carry + 1e-4f))));
	}

	std::string Childhood::RefusesOrder(const TribeContext& ctx, const TribeMember& m, const std::string& verb, const std::string& target)
	{
		const bool errand = verb == "use" || verb == "deliver";
		const bool work = verb == "build" || verb == "transplant" || verb == "hunt" || verb == "fell" || verb == "quarry";
		if (!errand && !work) return {};   // goto, talk, follow (and what ColonyOrders does not know: it says so itself)
		const Stage stage = StageOf(ctx, m);
		if (stage == Stage::Adult) return {};
		if (stage == Stage::Infant) return "too young to work";
		if (verb == "use") return Refuses(ctx, m, "gather", target);
		if (verb == "deliver") return Refuses(ctx, m, "deliver", target);
		return "a child: no " + verb;
	}
}
