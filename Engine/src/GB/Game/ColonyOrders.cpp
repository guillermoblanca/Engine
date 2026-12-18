// T268: direct orders, their mandate and what cuts them (see ColonyOrders.h). Everything a step does is one of the tribe's own jobs ("gather",
// "deposit", "build", "deliver", "talk") or a walk of the order's own ("goto", "follow"), given through the tribe's Order, Execute and
// ExecuteSettlement, so the body, the abstract agent, the log and the telemetry see an order as they see any other work.
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/Childhood.h"
#include "GB/Game/ColonyObey.h"
#include "GB/Game/Felling.h"
#include "GB/Game/Quarrying.h"
#include "GB/Game/SeedForage.h"
#include "GB/Game/Transplant.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/TribeContext.h"
#include "GB/Game/WorkReach.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr float kArrive = 1.2f;       // goto: there within this (the acceptance asks 1.5 m)
		constexpr float kFollowGap = 1.8f;    // follow: it stays this far behind its leader ...
		constexpr float kFollowSlack = 3.0f;  // ... and sets off again when the leader is farther than this
		constexpr int kMostFails = 3;         // steps in a row that came to nothing: the order is cut
		constexpr int kMostWaits = 10;        // build: turns waiting for materials someone else is bringing (3 s each)
		constexpr float kRestFloor = 20.0f;   // rest under this cuts an order (the raid's own "in need": TribeConflict.cpp)
		constexpr size_t kNotices = 32;

		std::string Underscored(std::string s)
		{
			std::replace(s.begin(), s.end(), ' ', '_');
			return s;
		}
		std::string Fixed1(float v)
		{
			char b[32];
			std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v));
			return b;
		}
		std::string GoTo(const glm::vec2& at, const char* tail)
		{
			char b[96];
			std::snprintf(b, sizeof b, "goto %.2f %.2f | %s", static_cast<double>(at.x), static_cast<double>(at.y), tail);
			return b;
		}
		bool OwnJob(const std::string& job) { return job == "goto" || job == "follow" || Transplant::OwnJob(job) || SeedForage::OwnJob(job); }   // the order's own walks (the tribe's Finish knows nothing of them)
	}

	const ColonyOrders::Mandate* ColonyOrders::Of(const std::string& member) const
	{
		const auto it = m_Mandates.find(member);
		return it == m_Mandates.end() ? nullptr : &it->second;
	}

	std::string ColonyOrders::Describe(const Mandate& d)
	{
		if (d.Verb == "goto") return "go to " + Fixed1(d.At.x) + ", " + Fixed1(d.At.y);
		if (d.Verb == "transplant") return Transplant::Describe(d);   // T325
		if (d.Verb == "forage") return SeedForage::Describe(d);   // D114
		return d.Verb + " " + d.Target;
	}

	std::string ColonyOrders::Line() const
	{
		std::string s;
		for (const auto& [name, d] : m_Mandates)
			s += (s.empty() ? "" : ", ") + name + " " + (d.Verb == "goto" ? "goto " + Fixed1(d.At.x) + " " + Fixed1(d.At.y) : d.Verb == "transplant" ? Transplant::Describe(d) : d.Verb == "forage" ? SeedForage::Describe(d) : d.Verb + " " + d.Target);
		return s;
	}

	std::string ColonyOrders::Unfit(const Tribe& tribe, const TribeMember& m) { return Unfit(tribe.Context(), m); }

	std::string ColonyOrders::Unfit(const TribeContext& ctx, const TribeMember& m)
	{
		const AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr;
		if (asc)
		{
			const float weak = ctx.Config.Work.Jobs.CriticalHunger * 0.5f;   // Maslow's "too weak to leave" (TribeWork.cpp)
			auto level = [&](const char* need) { return asc->Attributes().Has(need) ? asc->Attribute(need) : 100.0f; };
			if (level(NeedName::Thirst) < weak) return "very thirsty";
			if (level(NeedName::Hunger) < weak) return "very hungry";
			if (level(NeedName::Rest) < kRestFloor) return "exhausted";
		}
		if (ctx.ColonyDo->Mood(m.Name) < ctx.Config.Social.Mood.Low * 0.5f) return "in low spirits";
		return {};
	}

	void ColonyOrders::Drop(TribeContext& ctx, TribeMember& m)
	{
		const auto it = m_Mandates.find(m.Name);
		if (it == m_Mandates.end()) return;
		const Mandate d = it->second;
		m_Mandates.erase(it);
		if (d.Verb == "transplant") ctx.ColonyDo->TransplantAbandon(m, d);   // T333: the cutting does not die with it nor leave with it
		m_Notices.push_back({ m.Name, d.Verb, d.Target, m.Dead ? "died" : "left", ctx.Time });
		if (m_Notices.size() > kNotices) m_Notices.erase(m_Notices.begin());
	}

	ColonyOrders::Reply ColonyOrders::Cancel(Tribe& tribe, const std::string& member) { TribeContext ctx = tribe.Context(); return Cancel(ctx, member); }

	ColonyOrders::Reply ColonyOrders::Cancel(TribeContext& ctx, const std::string& member)
	{
		TribeMember* m = ctx.ColonyDo->MemberNamed(member);
		if (!m || !Has(member)) return { false, member + " has no order" };
		const Mandate d = m_Mandates[member];
		CloseJob(ctx, *m);
		if (d.Verb == "transplant") ctx.ColonyDo->TransplantAbandon(*m, d);   // T325: what it carries goes back in the ground
		m_Mandates.erase(member);
		if (const auto held = ctx.Claims.All().find(d.Target); held != ctx.Claims.All().end() && held->second == member) ctx.Claims.Release(d.Target);
		ctx.Do.Say(*m, "is let off the order to " + Describe(d));
		if (!m->Dead && m->Body) ctx.ColonyDo->Decide(*m);
		return { true, member + " is let off the order to " + Describe(d) };
	}

	ColonyOrders::Reply ColonyOrders::Give(Tribe& tribe, const std::string& member, const std::string& verb, const std::vector<std::string>& args) { TribeContext ctx = tribe.Context(); return Give(ctx, member, verb, args); }

	ColonyOrders::Reply ColonyOrders::Give(TribeContext& ctx, const std::string& member, const std::string& verb, const std::vector<std::string>& args)
	{
		if (verb == "cancel") return Cancel(ctx, member);
		TribeMember* found = ctx.ColonyDo->MemberNamed(member);
		if (!found) return { false, "there is nobody called " + member + " in the clan" };
		TribeMember& m = *found;
		if (m.Dead || !m.Body) return { false, member + " cannot: " + (m.Dead ? "dead" : "no body") };
		if (m.Player) return { false, member + " is your own character: use game use, approach or the keys" };
		if (m.Job == "fight" || m.Job == "flee" || m.Job == "raid" || m.Job == "expedition" || m.Job == "migrate")
			return { false, member + " cannot now: " + (m.Job == "expedition" || m.Job == "migrate" ? std::string("away from the camp") : "in a " + m.Job) };
		if (const std::string unfit = Unfit(ctx, m); !unfit.empty())
		{
			ctx.Do.Say(m, "refuses the order: " + unfit);
			return { false, member + " refuses the order: " + unfit };
		}
		if (const std::string child = Childhood::RefusesOrder(ctx, m, verb, args.empty() ? std::string() : args.front()); !child.empty())   // D18: a child does no work (or only errands)
		{
			ctx.Do.Say(m, "refuses the order: " + child);
			return { false, member + " refuses the order: " + child };
		}
		auto joined = [&]() { std::string s; for (const std::string& a : args) s += (s.empty() ? "" : " ") + a; return s; };
		Mandate d;
		d.Verb = verb;
		d.Since = ctx.Time;
		if (verb == "goto")
		{
			char* end = nullptr;
			if (args.size() < 2) return { false, "usage: goto <x> <z>" };
			const float x = std::strtof(args[0].c_str(), &end);
			const bool okx = end && *end == '\0';
			const float z = std::strtof(args[1].c_str(), &end);
			if (!okx || !end || *end != '\0') return { false, "usage: goto <x> <z>" };
			d.At = { x, z };
			if (!m.Body->CanReach(d.At)) return { false, member + " cannot get to " + Fixed1(x) + ", " + Fixed1(z) };
		}
		else if (verb == "use")
		{
			d.Target = joined();
			const AbilitySystemComponent* node = ctx.World.Gameplay->Find(d.Target);
			if (!node || !node->HasTag("Resource.Node")) return { false, "there is no node called " + d.Target };
			bool known = false;
			for (const auto& [id, def] : ctx.Defs) if (node->HasTag("Resource.Node." + id)) known = true;
			if (!known) return { false, d.Target + " is not a node the clan can work" };
			if (ResourceSystem::Amount(*node) <= 0) return { false, d.Target + " is empty" };
			if (const EntityId e = ctx.World.Entities ? ctx.World.Entities->FindByName(d.Target) : NullEntity; e != NullEntity && ctx.Reach)   // O5: the work is within the reach
			{
				const glm::vec4 p = ctx.World.Entities->WorldMatrix(e)[3];
				if (const std::string why = WorkReach::Why(ctx.Reach->Now(ctx), { p.x, p.z }); !why.empty()) return { false, member + " cannot work " + d.Target + ": " + why };
			}
		}
		else if (verb == "build" || verb == "deliver")
		{
			d.Target = joined();
			const AbilitySystemComponent* site = ctx.World.Gameplay->Find(d.Target);
			if (!ctx.World.Buildings || !site || !site->HasTag("Building.Site") || !BuildingOf(*site, *ctx.World.Buildings)) return { false, "there is no open site called " + d.Target };
		}
		else if (verb == "talk" || verb == "follow")
		{
			d.Target = joined();
			const TribeMember* other = ctx.ColonyDo->MemberNamed(d.Target);
			if (!other || other == &m) return { false, member + " cannot " + verb + " " + d.Target + ": not someone else of the clan" };
			if (other->Dead || !other->Body) return { false, d.Target + " is dead" };
			d.At = ctx.Do.Where(*other);
		}
		else if (verb == "transplant")   // T325: the node and the place, and its own verb (transplant, transplant_tree) in the node's data
		{
			if (const std::string why = ctx.ColonyDo->TransplantPrepare(m, joined(), d); !why.empty())
				return { false, why.rfind("does not know", 0) == 0 || why.rfind("cannot get", 0) == 0 ? member + " " + why : why };
		}
		else if (verb == "forage")   // D114: look for wild seed on the ground there (GB/Game/SeedForage.h)
		{
			if (const std::string why = SeedForage::Prepare(ctx, m, args, d); !why.empty()) return { false, why };
		}
		else if (verb == "hunt")   // T411: no mandate (a hunt is a fight, and a fight cuts a mandate): the clan's own hunt takes it from here
			return Hunt(ctx, m, joined());
		else if (verb == "fell" || verb == "quarry")   // T423: a tree or a rock of the world, made its node (as a mark makes it), then used
		{
			char* end = nullptr;
			if (args.size() < 2) return { false, "usage: " + verb + " <x> <z>" };
			const float x = std::strtof(args[0].c_str(), &end);
			const bool okx = end && *end == '\0';
			const float z = std::strtof(args[1].c_str(), &end);
			if (!okx || !end || *end != '\0') return { false, "usage: " + verb + " <x> <z>" };
			if (ctx.Reach)   // (asked before a tree of the world is made a node: one out of the reach stays as it is)
				if (const std::string why = WorkReach::Why(ctx.Reach->Now(ctx), { x, z }); !why.empty()) return { false, member + " cannot " + verb + " there: " + why };
			if (const std::string why = ctx.ColonyDo->TechWhyNot("use", verb == "fell" ? "tree" : "rock"); !why.empty()) return { false, member + " " + why };
			std::string why;
			const std::string node = verb == "fell" ? Felling::TreeAt(ctx, { x, z }, false, why) : Quarrying::RockAt(ctx, { x, z }, why);
			if (node.empty()) return { false, why };
			return Give(ctx, member, "use", { node });
		}
		else return { false, "unknown order " + verb + " (goto, use, fell, quarry, build, deliver, talk, follow, hunt, forage, cancel)" };
		// T322: a verb some technology unlocks needs the clan to know one of them ("use" is matched as use:<kind of node>)
		std::string what;
		if (verb == "use")
			if (const AbilitySystemComponent* node = ctx.World.Gameplay->Find(d.Target))
				for (const auto& [id, def] : ctx.Defs) if (node->HasTag("Resource.Node." + id)) { what = id; break; }
		if (verb != "transplant")   // (transplant asked its own verb in Prepare: a tree's is transplant_tree)
			if (const std::string why = ctx.ColonyDo->TechWhyNot(verb, what); !why.empty()) return { false, member + " " + why };

		// it drops what it was doing: its claims and its job on the board go, the job it was on ends here (no Finish: it did not get there)
		if (const auto old = m_Mandates.find(member); old != m_Mandates.end())
		{
			if (old->second.Verb == "transplant") ctx.ColonyDo->TransplantAbandon(m, old->second);   // T325
			if (const auto held = ctx.Claims.All().find(old->second.Target); held != ctx.Claims.All().end() && held->second == member) ctx.Claims.Release(old->second.Target);
		}
		if (m.Job == "gather" || m.Job == "approach" || m.Job == "stoke") ctx.Claims.Release(m.Detail);
		ctx.Board.Release(member);
		m.Job.clear();
		m.Detail.clear();
		m.Why.clear();
		m.Mind.Orders.clear();
		if (AbilitySystemComponent* asc = ctx.World.Gameplay->Find(member)) asc->CancelAll();   // (an ability under way would block the order's first one)
		m_Mandates[member] = d;
		ctx.Do.Say(m, "is ordered to " + Describe(d));
		Mandate& held = m_Mandates[member];
		std::string why;
		const Outcome first = Step(ctx, m, held, why);
		if (first == Outcome::Failed)
		{
			m_Mandates.erase(member);
			ctx.Do.Say(m, "cannot carry out the order: " + why);
			ctx.ColonyDo->Decide(m);
			return { false, member + " cannot " + Describe(d) + ": " + why };
		}
		if (first == Outcome::Done)
		{
			m_Mandates.erase(member);
			ctx.Do.Say(m, "has done the order: " + Describe(d));
			ctx.ColonyDo->Decide(m);
			return { true, member + " has already done it (" + Describe(d) + ")" };
		}
		return { true, member + " goes to " + Describe(d) };
	}

	// T411: `hunt <animal>`: the member drops what it was doing and goes after that animal as the clan's hunters do (TribeConflict: the chase, a
	// group hunt's wait, the kill and its butchering into the store). Nothing is held here: when the hunt ends the member goes back to its own life.
	ColonyOrders::Reply ColonyOrders::Hunt(TribeContext& ctx, TribeMember& m, const std::string& prey)
	{
		const AbilitySystemComponent* animal = ctx.World.Gameplay->Find(prey);
		if (!animal || !animal->HasTag("Animal") || animal->HasTag("State.Dead")) return { false, "there is no animal called " + prey };
		const CombatSystem* combat = ctx.World.Combat;
		if (!combat || (!combat->Rules.HuntFor(*animal) && !combat->Rules.PredatorFor(*animal))) return { false, prey + " is not an animal the clan hunts" };
		if (const HuntRule* rule = combat->Rules.HuntFor(*animal); rule && !rule->ToolTag.empty() && ctx.World.Items && m.Body->Bag().CountTagged(*ctx.World.Items, rule->ToolTag) == 0)
			return { false, m.Name + " cannot hunt " + prey + " without a weapon for it (" + rule->ToolTag + ")" };   // (as the clan's own hunters: ConflictJobScore)
		if (const std::string why = ctx.ColonyDo->TechWhyNot("hunt", ""); !why.empty()) return { false, m.Name + " " + why };
		glm::vec2 at(0.0f);
		if (const EntityId e = ctx.World.Entities ? ctx.World.Entities->FindByName(prey) : NullEntity; e != NullEntity)
		{
			const glm::vec4 p = ctx.World.Entities->WorldMatrix(e)[3];
			at = { p.x, p.z };
			if (ctx.Reach)   // O5: the work is within the reach
				if (const std::string why = WorkReach::Why(ctx.Reach->Now(ctx), at); !why.empty()) return { false, m.Name + " cannot hunt " + prey + ": " + why };
		}
		if (const auto old = m_Mandates.find(m.Name); old != m_Mandates.end())   // (an order it held goes: the hunt is the order now)
		{
			if (old->second.Verb == "transplant") ctx.ColonyDo->TransplantAbandon(m, old->second);
			if (const auto held = ctx.Claims.All().find(old->second.Target); held != ctx.Claims.All().end() && held->second == m.Name) ctx.Claims.Release(old->second.Target);
			m_Mandates.erase(old);
		}
		if (m.Job == "gather" || m.Job == "approach" || m.Job == "stoke") ctx.Claims.Release(m.Detail);
		ctx.Board.Release(m.Name);
		m.Job.clear();
		m.Detail.clear();
		m.Why.clear();
		m.Mind.Orders.clear();
		if (AbilitySystemComponent* asc = ctx.World.Gameplay->Find(m.Name)) asc->CancelAll();
		UtilityOption o;
		o.Kind = "hunt";
		o.Target = prey;
		o.Where = at;
		o.Score = 1.0f;
		o.Commit = 5.0f;
		o.Note = "ordered";
		ctx.Do.Say(m, "is ordered to hunt " + prey);
		if (!ctx.ColonyDo->Execute(m, o)) { ctx.ColonyDo->Decide(m); return { false, m.Name + " cannot hunt " + prey + " now" }; }
		return { true, m.Name + " goes hunting " + prey };
	}

	void ColonyOrders::CloseJob(TribeContext& ctx, TribeMember& m)
	{
		if (m.Job.empty()) return;
		if (OwnJob(m.Job))
		{
			m.Job.clear();
			m.Detail.clear();
			m.Mind.Orders.clear();
			return;
		}
		ctx.ColonyDo->Finish(m);   // a job of the tribe's: its own accounting (what was gathered, delivered, said)
	}

	void ColonyOrders::End(TribeContext& ctx, TribeMember& m, const std::string& reason, bool decide)
	{
		const auto it = m_Mandates.find(m.Name);
		if (it == m_Mandates.end()) return;
		const Mandate d = it->second;
		m_Mandates.erase(it);
		if (d.Verb == "transplant") ctx.ColonyDo->TransplantAbandon(m, d);   // T325: cut with the plant in the bag: it goes back in the ground
		if (const auto held = ctx.Claims.All().find(d.Target); held != ctx.Claims.All().end() && held->second == m.Name) ctx.Claims.Release(d.Target);
		if (reason.empty()) ctx.Do.Say(m, "has done the order: " + Describe(d));
		else
		{
			ctx.Do.Say(m, "drops the order: " + reason);
			m_Notices.push_back({ m.Name, d.Verb, d.Target, reason, ctx.Time });
			if (m_Notices.size() > kNotices) m_Notices.erase(m_Notices.begin());
		}
		if (!decide) return;
		CloseJob(ctx, m);
		ctx.ColonyDo->Decide(m);   // its own life again at once: a hungry one goes to eat now
	}

	void ColonyOrders::Threat(TribeContext& ctx, TribeMember& m)
	{
		if (m_Mandates.empty() || !Has(m.Name)) return;
		End(ctx, m, "a threat", false);   // (the fight or the flight already steers it)
	}

	bool ColonyOrders::Turn(TribeContext& ctx, TribeMember& m)
	{
		if (m_Mandates.empty()) return false;
		const auto it = m_Mandates.find(m.Name);
		if (it == m_Mandates.end()) return false;
		if (m.Dead || !m.Body || m.Player) { m_Mandates.erase(it); return false; }
		if (const std::string unfit = Unfit(ctx, m); !unfit.empty())
		{
			End(ctx, m, unfit, true);
			return true;
		}
		if (const std::string child = Childhood::RefusesOrder(ctx, m, it->second.Verb, it->second.Target); !child.empty()) { End(ctx, m, child, true); return true; }   // D18 (an order of a save from before it)
		Mandate& d = it->second;
		if (d.Verb == "follow")
		{
			std::string why;
			if (StepFollow(ctx, m, d, why) == Outcome::Failed) End(ctx, m, why, true);
			return true;
		}
		if (ctx.Do.IsBusy(m)) return true;   // still at it
		std::string why;
		const Outcome next = Step(ctx, m, d, why);
		if (next == Outcome::Going) return true;
		End(ctx, m, next == Outcome::Done ? std::string() : why, true);
		return true;
	}

	ColonyOrders::Outcome ColonyOrders::Step(TribeContext& ctx, TribeMember& m, Mandate& d, std::string& why)
	{
		if (d.Verb == "goto") return StepGoto(ctx, m, d, why);
		if (d.Verb == "use") return StepUse(ctx, m, d, why);
		if (d.Verb == "build" || d.Verb == "deliver") return StepSite(ctx, m, d, why);
		if (d.Verb == "talk") return StepTalk(ctx, m, d, why);
		if (d.Verb == "follow") return StepFollow(ctx, m, d, why);
		if (d.Verb == "forage")   // D114 (GB/Game/SeedForage.h): the job that ended is read before it is closed
		{
			const std::string ended = m.Job;
			const bool failed = !ended.empty() && ctx.Do.HasFailed(m);
			CloseJob(ctx, m);
			const SeedForage::Outcome o = SeedForage::Step(ctx, m, d, ended, failed, why);
			return o == SeedForage::Outcome::Going ? Outcome::Going : o == SeedForage::Outcome::Done ? Outcome::Done : Outcome::Failed;
		}
		if (d.Verb == "transplant") { const Transplant::Outcome o = static_cast<Transplant::Outcome>(ctx.ColonyDo->TransplantStep(m, d, why)); return o == Transplant::Outcome::Going ? Outcome::Going : o == Transplant::Outcome::Done ? Outcome::Done : Outcome::Failed; }   // T325
		why = "unknown order";
		return Outcome::Failed;
	}

	ColonyOrders::Outcome ColonyOrders::StepGoto(TribeContext& ctx, TribeMember& m, Mandate& d, std::string& why)
	{
		if (m.Job == "goto")
		{
			if (ctx.Do.HasFailed(m)) ++d.Fails;
			CloseJob(ctx, m);
		}
		if (glm::distance(ctx.Do.Where(m), d.At) <= kArrive) return Outcome::Done;
		if (d.Fails >= kMostFails || d.Steps > kMostFails + 2) { why = "cannot get there"; return Outcome::Failed; }
		if (!ctx.Do.Order(m, GoTo(d.At, "wait 0.1"))) { why = "cannot get there"; return Outcome::Failed; }
		++d.Steps;
		m.Job = "goto";
		m.Detail = Fixed1(d.At.x) + " " + Fixed1(d.At.y);
		return Outcome::Going;
	}

	ColonyOrders::Outcome ColonyOrders::StepUse(TribeContext& ctx, TribeMember& m, Mandate& d, std::string& why)
	{
		const AbilitySystemComponent* node = ctx.World.Gameplay->Find(d.Target);
		std::string kind;
		const ResourceNodeDef* def = nullptr;
		if (node)
			for (const auto& [id, nd] : ctx.Defs) if (node->HasTag("Resource.Node." + id)) { kind = id; def = &nd; break; }
		Inventory& bag = m.Body->Bag();
		const std::string item = def ? def->Item : std::string();
		// the step that ended: a gather (did it bring anything?) or a deposit
		const std::string ended = m.Job;
		bool settle = d.Steps == 0;   // (its first trip: whatever it was using a moment ago may still be running)
		if (ended == "gather")
		{
			const std::string reason = ctx.Do.HasFailed(m) ? ctx.ColonyDo->WhyFailed(m) : std::string();
			// its last ability was still running when the order came (the editor's bodies: "blocked by State.Busy"): that is no fault, it waits a moment
			if (reason.find("State.Busy") != std::string::npos || reason.find("already running") != std::string::npos) { settle = true; ++d.Waits; }
			const bool failed = !reason.empty() && reason.find("Depleted") == std::string::npos && !settle;
			const int got = item.empty() ? 0 : bag.Count(item) - m.WorkStart;
			if (got <= 0 && failed) ++d.Fails;
			else if (got > 0) d.Fails = 0;
		}
		else if (ended == "deposit" && !item.empty() && bag.Count(item) > 0) ++d.Fails;   // it could not leave it: the store is full or out of reach
		else if (ended == "gear" && def && !def->RequiresTag.empty() && bag.CountTagged(*ctx.World.Items, def->RequiresTag) == 0) ++d.Fails;   // the tool was gone
		CloseJob(ctx, m);
		if (!node || !def) return d.Steps > 0 ? Outcome::Done : (why = "the node is gone", Outcome::Failed);   // (felled for good: done)
		// T423: a bag of it in the store is the order done; a tree is felled to the end (a node that goes once empty: its stump, or nothing)
		const bool toTheEnd = def->Ability == "Chop" || def->OnEmptyRemove;
		if (ended == "deposit" && !toTheEnd && bag.Count(item) == 0 && d.Steps > 1) return Outcome::Done;
		// T420/T423: the tool the node asks for: from the store first (fetching it is part of the order)
		if (!def->RequiresTag.empty() && bag.CountTagged(*ctx.World.Items, def->RequiresTag) == 0 && d.Fails < kMostFails)
		{
			UtilityOption gear;
			if (!ColonyObey::GearOption(ctx, m, def->RequiresTag, 1.0f, kind, gear)) { why = "it has no tool for " + d.Target + " and the store has none"; return Outcome::Failed; }
			if (!ctx.ColonyDo->ExecuteSocial(m, gear)) { why = "cannot get to the store"; return Outcome::Failed; }
			++d.Steps;
			return Outcome::Going;
		}
		const int amount = ResourceSystem::Amount(*node);
		if (amount <= 0) d.Spent = true;   // (a node that grows back is not worked for ever: empty once, the order is done)
		Inventory probe = bag;
		const bool room = probe.Add(*ctx.World.Items, item, std::max(1, def->PerGather)) > 0;
		if (d.Fails >= kMostFails || d.Waits > kMostWaits) { why = "cannot work " + d.Target; return Outcome::Failed; }
		// someone else of the clan is working the node now: it waits its turn, never two at one node (SimQA's claims). Two sent to the same node
		// take turns (one swings while the other carries to the store) for as long as the node lasts; behind a member's own gather it waits a little
		if (amount > 0 && room && !d.Spent)
			for (const TribeMember& o : ctx.Members)
				if (&o != &m && !o.Dead && (o.Job == "gather" || o.Job == "approach") && o.Detail == d.Target)
				{
					const auto other = m_Mandates.find(o.Name);
					const bool ordered = other != m_Mandates.end() && other->second.Verb == "use" && other->second.Target == d.Target;
					if (!ordered && ++d.Waits > kMostWaits) { why = o.Name + " works " + d.Target; return Outcome::Failed; }
					if (!ctx.Do.Order(m, "wait 3")) { why = "cannot wait"; return Outcome::Failed; }
					m.Job = "goto";   // (a wait of the order's own: no claim on the node)
					m.Detail = d.Target;
					return Outcome::Going;
				}
		if (amount > 0 && room && !d.Spent)
		{
			// a trip of swings at the node, as the tribe's own gather (Tribe::Execute): its ability, its claim, what it held before
			const std::string ability = !def->Ability.empty() ? def->Ability : kind == "tree" ? "Chop" : kind == "rock" ? "Mine" : kind == "fiber_grass" ? "PullFiber" : "Gather";
			const int per = std::max(1, def->PerGather);
			const int swings = std::max(1, std::min(ctx.Config.Economy.Swings, (amount + per - 1) / per));
			std::string text = settle ? "wait 1 | " : "";
			for (int i = 0; i < swings; ++i) text += std::string(i ? " | " : "") + "ability " + ability + " " + Underscored(d.Target) + " | wait 1";
			if (!ctx.Do.Order(m, text)) { why = "cannot work " + d.Target; return Outcome::Failed; }
			m.WorkKind = kind;
			m.WorkStart = bag.Count(item);
			ctx.Claims.Claim(d.Target, m.Name);
			m.Job = "gather";
			m.Detail = d.Target;
			if (d.Steps == 0) ctx.Do.Say(m, "goes to " + d.Target + " (" + ability + ")");
			++d.Steps;
			return Outcome::Going;
		}
		// the bag is full or the node is spent: what it gathered goes to the store, then it goes on (or is done)
		if ((bag.Count(item) > 0 || !room) && ended != "deposit")
		{
			UtilityOption o;
			o.Kind = "deposit";
			o.Where = ctx.Do.CampSpot(m);   // (T424: the main store is at the camp; DepositPlace moves it to a store building)
			o.Target = ctx.ColonyDo->DepositPlace(m, o.Where);
			if (!ctx.ColonyDo->Execute(m, o)) { why = "cannot carry it to the store"; return Outcome::Failed; }
			ctx.Claims.Claim(d.Target, m.Name);   // (the node stays its own while it is away)
			++d.Steps;
			return Outcome::Going;
		}
		if (d.Spent) return Outcome::Done;
		why = "its bag is full";
		return Outcome::Failed;
	}

	ColonyOrders::Outcome ColonyOrders::StepSite(TribeContext& ctx, TribeMember& m, Mandate& d, std::string& why)
	{
		const std::string ended = m.Job;
		if ((ended == "build" || ended == "deliver") && ctx.Do.HasFailed(m) && ctx.ColonyDo->SiteWorkable(d.Target)) ++d.Fails;
		else if (ended == "build" || ended == "deliver") d.Fails = 0;
		CloseJob(ctx, m);
		const AbilitySystemComponent* site = ctx.World.Buildings ? ctx.World.Gameplay->Find(d.Target) : nullptr;
		const BuildingDef* def = site ? BuildingOf(*site, *ctx.World.Buildings) : nullptr;
		if (!site || !def || !site->HasTag("Building.Site")) return Outcome::Done;   // it stands (or is gone)
		const SiteState state = ReadSite(*site, *def);
		if (state.Done) return Outcome::Done;
		if (d.Phase < 0) d.Phase = state.Phase;   // T423: the phase it was given on
		else if (d.Verb == "build" && state.Phase > d.Phase) return Outcome::Done;   // ... is done
		if (d.Fails >= kMostFails) { why = "cannot work on " + d.Target; return Outcome::Failed; }
		// the tribe's own options for this site (where to stand, what to carry): build when its phase has its materials, else carry them
		std::vector<UtilityOption> opts;
		ctx.ColonyDo->SettlementOptions(m, opts);
		const UtilityOption* build = nullptr;
		const UtilityOption* deliver = nullptr;
		for (const UtilityOption& o : opts)
		{
			if (o.Target != d.Target) continue;
			if (o.Kind == "build") build = &o;
			else if (o.Kind == "deliver") deliver = &o;
		}
		if (d.Verb == "build" && build && state.Ready)
		{
			if (ctx.ColonyDo->ExecuteSettlement(m, *build) > 0) { ++d.Steps; d.Waits = 0; return Outcome::Going; }
			++d.Fails;
		}
		else if (deliver)
		{
			if (ctx.ColonyDo->ExecuteSettlement(m, *deliver) > 0) { ++d.Steps; d.Waits = 0; return Outcome::Going; }
			++d.Fails;
		}
		else if (d.Verb == "deliver") return Outcome::Done;   // nothing more it can carry there
		if (d.Fails >= kMostFails) { why = "cannot work on " + d.Target; return Outcome::Failed; }
		// the phase waits for materials someone is bringing (or that nothing in the store can give): it waits a little, then gives up
		if (++d.Waits > kMostWaits) { why = d.Target + " lacks materials"; return Outcome::Failed; }
		if (!ctx.Do.Order(m, "wait 3")) { why = "cannot wait"; return Outcome::Failed; }
		m.Job = "goto";   // (a wait of the order's own: no job of the tribe's)
		m.Detail = d.Target;
		return Outcome::Going;
	}

	ColonyOrders::Outcome ColonyOrders::StepTalk(TribeContext& ctx, TribeMember& m, Mandate& d, std::string& why)
	{
		if (d.Steps > 0) { CloseJob(ctx, m); return Outcome::Done; }   // the talk it went to is over
		CloseJob(ctx, m);
		TribeMember* other = ctx.ColonyDo->MemberNamed(d.Target);
		if (!other || other->Dead || !other->Body) { why = d.Target + " is not there"; return Outcome::Failed; }
		UtilityOption o;
		o.Kind = "talk";
		o.Target = other->Name;
		o.Where = (ctx.Do.Where(m) + ctx.Do.Where(*other)) * 0.5f;
		if (!ctx.ColonyDo->ExecuteSocial(m, o)) { why = "they have nothing to talk about now"; return Outcome::Failed; }
		++d.Steps;
		return Outcome::Going;
	}

	ColonyOrders::Outcome ColonyOrders::StepFollow(TribeContext& ctx, TribeMember& m, Mandate& d, std::string& why)
	{
		const TribeMember* leader = ctx.ColonyDo->MemberNamed(d.Target);
		if (!leader || leader->Dead || !leader->Body) { why = d.Target + " is gone"; return Outcome::Failed; }
		const glm::vec2 at = ctx.Do.Where(m), there = ctx.Do.Where(*leader);
		const float gap = glm::distance(at, there);
		const bool busy = ctx.Do.IsBusy(m);
		if (!busy && !m.Job.empty() && !OwnJob(m.Job)) CloseJob(ctx, m);   // (a job of the tribe's that ended under it)
		if (gap <= kFollowSlack)   // close enough: it stands and waits for the leader to move
		{
			if (!busy) { ctx.Do.Order(m, "wait 1"); m.Job = "follow"; m.Detail = d.Target; }
			return Outcome::Going;
		}
		if (busy && m.Job == "follow" && glm::distance(d.At, there) < kFollowSlack) return Outcome::Going;   // on its way to where the leader is
		const glm::vec2 dir = (there - at) / gap;
		if (!ctx.Do.Order(m, GoTo(there - dir * kFollowGap, "wait 0.5")))
		{
			if (++d.Fails >= kMostFails * 3) { why = "cannot keep up with " + d.Target; return Outcome::Failed; }
			return Outcome::Going;
		}
		d.At = there;
		d.Fails = 0;
		++d.Steps;
		m.Job = "follow";
		m.Detail = d.Target;
		return Outcome::Going;
	}

	std::string ColonyOrders::ToJson() const
	{
		Json j;
		j["version"] = 1;
		Json all = Json::object();
		for (const auto& [name, d] : m_Mandates)
		{
			all[name] = Json{ { "verb", d.Verb }, { "target", d.Target }, { "at", Json::array({ d.At.x, d.At.y }) }, { "since", d.Since }, { "steps", d.Steps }, { "fails", d.Fails }, { "waits", d.Waits }, { "spent", d.Spent ? 1 : 0 } };
			if (!d.Carry.empty()) all[name]["carry"] = d.Carry;   // T325 (only while something is carried: older saves read the same)
			if (d.Phase >= 0) all[name]["phase"] = d.Phase;       // T423 (only once a build has its phase: older saves read the same)
		}
		j["mandates"] = all;
		return j.dump();
	}

	bool ColonyOrders::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object() || j.value("version", 0) != 1 || !j.contains("mandates") || !j["mandates"].is_object()) return false;
		std::map<std::string, Mandate> read;
		for (const auto& [name, jm] : j["mandates"].items())
		{
			if (!jm.is_object() || !jm.contains("verb") || !jm["verb"].is_string()) return false;
			Mandate d;
			d.Verb = jm["verb"].get<std::string>();
			d.Target = jm.value("target", std::string());
			if (jm.contains("at") && jm["at"].is_array() && jm["at"].size() == 2) d.At = { jm["at"][0].get<float>(), jm["at"][1].get<float>() };
			d.Since = jm.value("since", 0.0);
			d.Steps = jm.value("steps", 0);
			d.Fails = jm.value("fails", 0);
			d.Waits = jm.value("waits", 0);
			d.Spent = jm.value("spent", 0) != 0;
			d.Carry = jm.value("carry", std::string());   // T325
			d.Phase = jm.value("phase", -1);              // T423
			read[name] = d;
		}
		m_Mandates = std::move(read);
		return true;
	}
}
