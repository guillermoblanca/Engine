// T420 + T422: the player's clan takes the work the player gives it (see ColonyObey.h).
#include "GB/Game/ColonyObey.h"
#include "GB/Game/Childhood.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ColonyOrders.h"
#include "GB/Game/ResearchSeats.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkPriorities.h"
#include "GB/Game/WorkPosts.h"
#include "GB/Game/WorkReach.h"
#include "GB/Game/Workshops.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace GB
{
	namespace
	{
		constexpr float kSupplyBase = 2.0f;     // the board's priority of a supply when the data says none (jobs.priority "supply")
		constexpr float kOptionWeight = 1.6f;   // the gather a supply offers its holder (as a mark's: ColonyDesignations)
		constexpr int kSupplySlots = 2;         // at most this many people on one supply
		constexpr size_t kMostWaiting = 16;     // the marks told why nobody holds them, at most (a stand of 60 marks costs 16 looks)

		// Work that is never cut for a mark: the needs, the fights, the trips away, a carry to the store, a tool being fetched.
		bool Uncuttable(const std::string& job)
		{
			static const char* kKeep[] = { "fight", "flee", "raid", "expedition", "migrate", "eat", "drink", "sleep", "warm", "recover", "care", "deposit", "gear", "rite" };
			return std::any_of(std::begin(kKeep), std::end(kKeep), [&](const char* k) { return job == k; });
		}
		// Work that is nothing in particular: anything ranks over it.
		bool Idle(const std::string& job)
		{
			return job.empty() || job == "rest" || job == "socialize" || job == "talk" || job == "regroup" || job == "wander";
		}

		bool Critical(const TribeContext& ctx, const TribeMember& m)
		{
			const AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr;
			auto level = [&](const char* need) { return asc && asc->Attributes().Has(need) ? asc->Attribute(need) : 100.0f; };
			const float critical = ctx.Config.Work.Jobs.CriticalHunger;
			return level(NeedName::Hunger) < critical || level(NeedName::Thirst) < critical;
		}

		bool HasTool(const TribeContext& ctx, const TribeMember& m, const std::string& tag)
		{
			return tag.empty() || (m.Body && ctx.World.Items && m.Body->Bag().CountTagged(*ctx.World.Items, tag) > 0);
		}

		// The simplest tool with the tag (the least power, then by id): how a missing tool is named.
		std::string ToolName(const TribeContext& ctx, const std::string& tag)
		{
			if (!ctx.World.Items) return tag;
			std::string best;
			int power = 1 << 30;
			for (const std::string& id : ctx.World.Items->Ids())
				if (const ItemDef* d = ctx.World.Items->Find(id); d && std::find(d->Tags.begin(), d->Tags.end(), tag) != d->Tags.end() && d->Power < power) { power = d->Power; best = id; }
			return best.empty() ? tag : best;
		}

		// What a queued site lacks now, and what can be brought instead: the item first, then its substitutes.
		struct Lack
		{
			std::string Site, Item;
			int Open = 0;    // less what is on its way and in the store
			int Units = 0;   // ... and less what the bags carry: what is still to be gathered
			std::vector<std::string> Items;
		};

		// The lacks of the queued sites, in the order of the queue (`only`: of that site alone), less what is on its way, in the store and in the bags.
		std::vector<Lack> Lacks(const TribeContext& ctx, const std::string& only = std::string())
		{
			std::vector<Lack> out;
			const ColonyDesignations& d = ctx.Colony.Designations;
			if (!d.Queued() || !ctx.ColonyDo) return out;
			std::map<std::string, int> carried;
			for (const TribeMember& m : ctx.Members)
				if (!m.Dead && m.Body) for (const ItemSlot& s : m.Body->Bag().Stacks()) carried[s.Id] += s.Count;
			const TribePlacedList places = ctx.Do.Placements();
			for (const std::string& site : d.QueuedSites())
			{
				if (!only.empty() && site != only) continue;
				for (const TribePlaced& p : places)
				{
					if (p.Name != site || p.State.Done) continue;
					for (const auto& [item, n] : p.State.Missing)
					{
						Lack l{ site, item, n - ctx.ColonyDo->InFlight(site, item), 0, { item } };
						if (const auto sub = p.State.Substitutes.find(item); sub != p.State.Substitutes.end()) l.Items.insert(l.Items.end(), sub->second.begin(), sub->second.end());
						int bags = 0;
						for (const std::string& x : l.Items) { l.Open -= ctx.Store.Count(x); bags += carried[x]; }
						l.Units = l.Open - bags;
						if (l.Open > 0) out.push_back(std::move(l));
					}
				}
			}
			return out;
		}

		const Lack* LackOf(const std::vector<Lack>& lacks, const std::string& item)
		{
			for (const Lack& l : lacks) if (l.Item == item) return &l;
			return nullptr;
		}
	}

	// ------------------------------------------------------------------ the nearest node
	// The nearest node the clan (and `m`, when given) knows of one of `items`, with something in it, within the work reach; for a member also
	// one it may work (nobody else on it, it knows how, the tool at hand or in the store).
	ColonyObey::Spot ColonyObey::Nearest(const TribeContext& ctx, const TribeMember* m, const std::vector<std::string>& items, const glm::vec2& from, bool skipFailed)
	{
		Spot best;
		if (!ctx.World.Gameplay) return best;
		auto consider = [&](const MemoryEntry& e)
		{
			const auto def = ctx.Defs.find(e.Kind);
			if (def == ctx.Defs.end() || std::find(items.begin(), items.end(), def->second.Item) == items.end()) return;
			const AbilitySystemComponent* a = ctx.World.Gameplay->Find(e.Name);
			if (!a || ResourceSystem::Amount(*a) <= 0) return;
			if (ctx.Reach && !ctx.Reach->Now(ctx).Within(e.Pos)) return;
			if (m)
			{
				if (ctx.Claims.HeldByOther(e.Name, m->Name) || !ctx.Knowledge.CanGather(m->Name, e.Kind)) return;
				if (skipFailed) if (const auto u = m->Unreachable.find(e.Name); u != m->Unreachable.end() && u->second.first > ctx.Time) return;
				if (!HasTool(ctx, *m, def->second.RequiresTag) && ColonyObey::StoreTool(ctx, def->second.RequiresTag).empty()) return;
			}
			const float d = glm::distance(from, e.Pos);
			if (d < best.Distance || (d == best.Distance && e.Name < best.Node)) best = { e.Name, e.Kind, e.Pos, d };
		};
		for (const auto& [name, e] : ctx.ClanMemory.All()) consider(e);
		if (m) for (const auto& [name, e] : m->Mind.Memory.All()) consider(e);
		return best;
	}

	// ------------------------------------------------------------------ the tool
	std::string ColonyObey::StoreTool(const TribeContext& ctx, const std::string& tag)
	{
		if (tag.empty() || !ctx.World.Items) return {};
		for (const ItemSlot& slot : ctx.Store.Stacks())
			if (const ItemDef* d = ctx.World.Items->Find(slot.Id); d && slot.Count > 0 && std::find(d->Tags.begin(), d->Tags.end(), tag) != d->Tags.end()) return slot.Id;
		return {};
	}

	bool ColonyObey::GearOption(const TribeContext& ctx, const TribeMember& m, const std::string& tag, float score, const std::string& why, UtilityOption& out)
	{
		if (HasTool(ctx, m, tag)) return false;
		const std::string tool = StoreTool(ctx, tag);
		if (tool.empty()) return false;
		out = UtilityOption();
		out.Kind = "gear";   // (the tribe's own: a walk to its place at the camp, the tool out of the store at the end: TribeSocial.cpp)
		out.Target = tool;
		out.Where = ctx.Do.CampSpot(m);
		out.Score = score;
		out.Factors.push_back({ "your work", score });
		out.Note = "takes the " + tool + " for " + why;
		return true;
	}

	// ------------------------------------------------------------------ the cut
	void ColonyObey::Cut(TribeContext& ctx)
	{
		const ColonyDesignations& marks = ctx.Colony.Designations;
		if (marks.Marks().empty() || !ctx.Colony.WorkTable.Active() || !ctx.ColonyDo) return;
		const float most = ctx.Config.Work.Jobs.CutMarks;
		for (const auto& [node, mark] : marks.Marks())
		{
			if (static_cast<float>(mark.Priority) > most) continue;
			const Job* job = ctx.Board.Find("designate " + node);
			if (!job || !job->Claims.empty()) continue;
			TribeMember* best = nullptr;
			float bestScore = 0.0f;
			for (TribeMember& m : ctx.Members)
			{
				if (m.Dead || !m.Body || m.Player || ctx.Colony.Orders.Has(m.Name) || Uncuttable(m.Job)) continue;
				if (Critical(ctx, m) || !ColonyOrders::Unfit(ctx, m).empty()) continue;
				if (!Childhood::Allows(ctx, m, "designate", node)) continue;   // D18: not a child, unless it is its errand
				if (ctx.Colony.Shops.Mine(ctx, m, m.Job, m.Detail) || ResearchSeats::Mine(ctx, m, m.Job)) continue;   // a workshop's make (TL3)
				const int rank = ctx.Colony.WorkTable.EffectiveRank(ctx, m, "designate", node);
				if (rank < 0) continue;   // its gather at "-"
				int now = WorkPriorities::kFree;
				if (const Job* held = ctx.Board.ClaimOf(m.Name))
				{
					if (held->Kind == "designate" || held->Kind == "supply") continue;   // on something the player asked already
					now = ctx.Colony.WorkTable.EffectiveRank(ctx, m, held->Kind, held->Target);
				}
				else if (!Idle(m.Job)) now = ctx.Colony.WorkTable.EffectiveRank(ctx, m, m.Job, m.Detail);
				if (mark.Priority <= 1 && now == WorkPosts::kRank) now = WorkPriorities::kFree;   // T424: a mark of priority 1 goes before a post
				if (now >= 0 && now < rank) continue;   // its work goes first by its table
				const float s = marks.JobScore(ctx, m, *job);
				if (s > bestScore) { bestScore = s; best = &m; }
			}
			if (!best) continue;
			TribeMember& m = *best;
			const std::string was = m.Job;
			if (m.Job == "gather" || m.Job == "approach" || m.Job == "stoke") ctx.Claims.Release(m.Detail);
			if (!ctx.Board.Claim(job->Id, m.Name, ctx.Time)) continue;
			m.Job.clear();
			m.Detail.clear();
			m.Why.clear();
			m.Mind.Orders.clear();
			m.Mind.Current = Commitment();
			if (AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr) asc->CancelAll();
			ctx.Do.Say(m, (Idle(was) ? std::string("goes to ") : "leaves its " + was + " for ") + node + ": you marked it (priority " + std::to_string(mark.Priority) + ")");
			ctx.ColonyDo->Decide(m);
		}
	}

	bool ColonyObey::Keeps(const TribeContext& ctx, const TribeMember& m, float heldScore)
	{
		if (heldScore <= 0.0f || !ctx.Colony.WorkTable.Active()) return false;
		const Job* held = ctx.Board.ClaimOf(m.Name);
		if (!held || (held->Kind != "designate" && held->Kind != "supply")) return false;
		if (held->Kind == "designate")
		{
			const ColonyDesignations::Mark* mark = ctx.Colony.Designations.MarkOf(held->Target);
			if (!mark || static_cast<float>(mark->Priority) > ctx.Config.Work.Jobs.CutMarks) return false;
		}
		return !Critical(ctx, m);
	}

	std::string ColonyObey::Waiting(const TribeContext& ctx, const std::string& node)
	{
		const ColonyDesignations& marks = ctx.Colony.Designations;
		if (!marks.MarkOf(node) || !ctx.World.Gameplay || !ctx.World.Entities) return {};
		if (const Job* job = ctx.Board.Find("designate " + node); job && !job->Claims.empty()) return {};
		const std::string kind = ColonyDesignations::KindOf(ctx, node);
		const auto def = ctx.Defs.find(kind);
		const EntityId id = ctx.World.Entities->FindByName(node);
		if (def == ctx.Defs.end() || id == NullEntity) return {};
		const glm::vec4 p = ctx.World.Entities->WorldMatrix(id)[3];
		if (ctx.Reach && !ctx.Reach->Now(ctx).Within({ p.x, p.z })) return "it lies outside the work reach";
		const std::string& tag = def->second.RequiresTag;
		int alive = 0, off = 0, unknown = 0, able = 0;
		bool held = false;
		for (const TribeMember& m : ctx.Members)
		{
			if (m.Dead || !m.Body || m.Player) continue;
			++alive;
			if (ColonyDesignations::MemberPriority(ctx, m, node) <= 0.0f) { ++off; continue; }
			if (!ctx.Knowledge.CanGather(m.Name, kind)) { ++unknown; continue; }
			held = held || HasTool(ctx, m, tag);
			if (Critical(ctx, m) || !ColonyOrders::Unfit(ctx, m).empty()) continue;
			++able;
		}
		if (alive == 0) return "there is nobody in the clan";
		if (off == alive)
		{
			const std::string work = WorkPriorities::JobOf(ctx, nullptr, "designate", node);
			return "everyone has " + (work.empty() ? std::string("this work") : work) + " at '-'";
		}
		if (off + unknown == alive) return "nobody knows how to work " + kind;
		const std::string inStore = StoreTool(ctx, tag);
		if (!tag.empty() && !held && inStore.empty()) return "nobody has a " + ToolName(ctx, tag) + " and there is none in the store";
		if (able == 0) return "everyone is too hungry, thirsty or tired";
		if (!tag.empty() && !held) return "nobody has a " + ToolName(ctx, tag) + " at hand: there is one in the store";
		return "everyone is on work that goes first";
	}

	// ------------------------------------------------------------------ the supply
	void ColonyObey::PostSupply(TribeContext& ctx)
	{
		if (!ctx.Colony.Designations.Queued() || !ctx.World.Gameplay) return;
		const JobRules& rules = ctx.Config.Work.Jobs;
		const auto p = rules.Priority.find("supply");
		const float base = p != rules.Priority.end() ? p->second : kSupplyBase;
		const int trip = std::max(1, ctx.Config.HaulAt);
		std::string site;
		for (const Lack& l : Lacks(ctx))
		{
			if (!site.empty() && l.Site != site) break;   // the first queued site that has something the clan can bring
			// (still posted while what was gathered for it is in someone's bag on its way to the store: its holder keeps it till then)
			const Spot s = Nearest(ctx, nullptr, l.Items, ctx.Config.Economy.Camp);
			if (s.Node.empty() && l.Units == l.Open) continue;
			site = l.Site;
			const int units = std::max(0, l.Units);
			ctx.Board.Post("supply", l.Item, s.Node.empty() ? std::string() : ctx.Do.SkillFamilyOf(s.Kind), static_cast<float>(units), base, std::clamp((units + trip - 1) / trip, 1, kSupplySlots),
				l.Site + " lacks " + std::to_string(l.Open) + " " + l.Item + ": first in your queue", ctx.Time, rules);
		}
	}

	bool ColonyObey::QueueFirst(const TribeContext& ctx)
	{
		const ColonyDesignations& d = ctx.Colony.Designations;
		if (!d.Queued()) return false;
		for (const auto& [id, job] : ctx.Board.Jobs()) if (job.Kind == "supply") return true;
		const TribePlacedList places = ctx.Do.Placements();
		for (const std::string& site : d.QueuedSites())
			for (const TribePlaced& p : places)
				if (p.Name == site && !p.State.Done && SiteWaits(ctx, site).empty()) return true;
		return false;
	}

	std::string ColonyObey::SiteWaits(const TribeContext& ctx, const std::string& site)
	{
		std::string waits;
		for (const Lack& l : Lacks(ctx, site))
			if (l.Units > 0 && Nearest(ctx, nullptr, l.Items, ctx.Config.Economy.Camp).Node.empty()) waits += (waits.empty() ? "" : ", ") + l.Item;
		return waits.empty() ? std::string() : "waits: " + waits + ", nobody knows where there is";
	}

	float ColonyObey::SupplyScore(const TribeContext& ctx, const TribeMember& m, const Job& job)
	{
		if (!m.Body || !ctx.World.Items) return 0.0f;
		const std::vector<Lack> lacks = Lacks(ctx);
		const Lack* l = LackOf(lacks, job.Target);
		if (!l) return 0.0f;
		int carries = 0;
		for (const std::string& x : l->Items) carries += m.Body->Bag().Count(x);
		if (carries > 0 && ctx.Board.ClaimOf(m.Name) == &job) return job.Priority;   // its holder, with what it got on its way to the store
		if (l->Units <= 0) return 0.0f;
		const Spot s = Nearest(ctx, &m, l->Items, ctx.Do.Where(m));
		if (s.Node.empty()) return 0.0f;
		const auto def = ctx.Defs.find(s.Kind);
		Inventory probe = m.Body->Bag();
		if (probe.Add(*ctx.World.Items, def->second.Item, std::max(1, def->second.PerGather)) <= 0) return 0.0f;   // its bag is full: the store first
		glm::vec2 stand;
		if (!ColonyDesignations::StandBy(ctx, m, s.Pos, stand) || !m.Body->CanReach(stand)) return 0.0f;
		const AbilitySystemComponent* asc = ctx.World.Gameplay->Find(m.Name);
		const float vigor = asc && asc->Attributes().Has(NeedName::Vigor) ? asc->Attribute(NeedName::Vigor) : 1.0f;
		const float liking = std::max(0.6f, ctx.Do.MemberWeight(m, s.Kind));
		return job.Priority * liking * Falloff(s.Distance, 120.0f) * vigor * ColonyDesignations::MemberPriority(ctx, m, s.Node);
	}

	void ColonyObey::SupplyOptions(TribeContext& ctx, TribeMember& m, const Job& held, std::vector<UtilityOption>& options)
	{
		if (!m.Body || !ctx.World.Items) return;
		const std::vector<Lack> lacks = Lacks(ctx);
		const Lack* l = LackOf(lacks, held.Target);
		Inventory& bag = m.Body->Bag();
		int have = 0;
		for (const std::string& x : l ? l->Items : std::vector<std::string>{ held.Target }) have += bag.Count(x);
		// what it got goes to the store (the site's deliver job takes it there): with enough for the lack, the lack met, or the bag full
		const Spot s = l ? Nearest(ctx, &m, l->Items, ctx.Do.Where(m)) : Spot();
		const auto def = ctx.Defs.find(s.Kind);
		bool full = false;
		if (def != ctx.Defs.end())
		{
			Inventory probe = bag;
			full = probe.Add(*ctx.World.Items, def->second.Item, std::max(1, def->second.PerGather)) <= 0;
		}
		if (have > 0 && (!l || l->Units <= 0 || full || s.Node.empty()))
		{
			UtilityOption o;
			o.Kind = "deposit";
			o.Where = ctx.Do.CampSpot(m);   // (T424: the main store is at the camp; DepositPlace moves it to a store building)
			o.Target = ctx.ColonyDo->DepositPlace(m, o.Where);
			o.Score = kOptionWeight;
			o.Factors.push_back({ "your work", kOptionWeight });
			o.Note = "carries the " + held.Target + " to the store for the first site of your queue";
			options.push_back(o);
			return;
		}
		if (!l || l->Units <= 0 || s.Node.empty() || def == ctx.Defs.end() || full) return;
		UtilityOption o;
		if (GearOption(ctx, m, def->second.RequiresTag, kOptionWeight, s.Kind, o)) { options.push_back(o); return; }
		if (!m.Mind.Memory.Find(s.Node))
			if (const AbilitySystemComponent* a = ctx.World.Gameplay->Find(s.Node)) m.Mind.Memory.Observe({ s.Node, s.Kind, s.Pos, ResourceSystem::Amount(*a), ctx.Time, false });
		o = UtilityOption();
		o.Kind = "gather";
		o.Target = s.Node;
		o.Where = s.Pos;
		const float reach = Falloff(s.Distance, 120.0f);
		const float agenda = ctx.Do.AgendaFactor(m.Role, "gather", ctx.Do.Hour(), ctx.Do.CurrentSeason());
		o.Score = kOptionWeight * reach * agenda;
		o.Factors.push_back({ "your work", kOptionWeight });
		o.Factors.push_back({ "distance", reach });
		if (agenda != 1.0f) o.Factors.push_back({ "agenda", agenda });
		o.Note = s.Node + ": the first site of your queue lacks " + held.Target;
		options.push_back(o);
	}
}
