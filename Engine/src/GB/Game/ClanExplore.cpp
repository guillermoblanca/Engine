// H12 · exploration, expeditions and migration (see ClanExplore.h, and TribeExplore.cpp for the loop): the clan's map region by region, the
// expeditions it sends to find what it lacks and the check of its home that makes it move the camp.
// T10 K8: the bodies are the tribe's of before (TribeExplore.cpp), moved as they were; only the reads of the tribe go through the context
// (ctx.X for its core, ctx.Do.X and ctx.ExploreDo->X for its methods). Moving the camp stays in the tribe (Tribe::MoveCamp, through the services).
#include "GB/Game/ClanExplore.h"
#include "GB/Game/ColonyAutonomy.h"
#include "GB/Game/ColonyObey.h"
#include "GB/Game/MaterialAges.h"
#include "GB/Game/UseLearning.h"
#include "GB/Gameplay/Techs.h"
#include "GB/Game/FarmZones.h"
#include "GB/Game/ClanLogistics.h"
#include "GB/AI/Memory.h"
#include "GB/AI/Needs.h"
#include "GB/AI/Utility.h"
#include "GB/Game/JobBoard.h"
#include "GB/Game/ShoreWater.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/GameplayWorld.h"
#include "GB/Gameplay/Items.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace GB
{
	namespace
	{
		constexpr float kAtCamp = 8.0f;   // a member back from an expedition this close to the camp has told the clan

		void Go(char* buffer, size_t size, const glm::vec2& at, const char* tail)
		{
			std::snprintf(buffer, size, "goto %.2f %.2f | %s", static_cast<double>(at.x), static_cast<double>(at.y), tail);
		}

		std::string Place(const glm::vec2& p)   // (a copy of TribeExplore.cpp's, which MoveCamp uses)
		{
			return "(" + std::to_string(static_cast<int>(std::lround(p.x))) + ", " + std::to_string(static_cast<int>(std::lround(p.y))) + ")";
		}

		std::string Joined(const std::vector<std::string>& names)
		{
			std::string s;
			for (size_t i = 0; i < names.size(); ++i) s += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
			return s;
		}
	}

	// ------------------------------------------------------------------ setting up
	void ClanExplore::SetRegions(const RegionMap* regions, std::function<float(float, float)> height, ShoreWater& shore)
	{
		m_Regions = regions && !regions->Empty() ? regions : nullptr;
		m_Height = std::move(height);
		shore.Clear();   // T396: the water of another world
		ClanAtlas& atlas = m_Explore.Atlas;
		const size_t cells = m_Regions ? static_cast<size_t>(m_Regions->CellCount()) : 0;
		if (m_Regions && atlas.Seen.size() != cells)   // another world (or a save of none): what the clan knew of the old one means nothing here
		{
			atlas.Seen.assign(cells, 0);
			atlas.Lore.clear();
		}
	}

	// The members' map joins the clan's at the camp (Share calls it): the cells it saw, the last visit of their regions and, from the clan's memory,
	// the nodes it knows in each region.
	void ClanExplore::ShareAtlas(const TribeContext& ctx, TribeMember& m)
	{
		if (!m_Regions) return;
		ClanAtlas& atlas = m_Explore.Atlas;
		const auto pending = atlas.Pending.find(m.Name);
		if (pending != atlas.Pending.end())
		{
			for (const auto& [cell, when] : pending->second)
			{
				if (cell < 0 || cell >= static_cast<int>(atlas.Seen.size())) continue;
				RegionLore& lore = atlas.Lore[m_Regions->CellRegion(cell)];
				lore.LastVisit = std::max(lore.LastVisit, when);
				if (atlas.Seen[static_cast<size_t>(cell)]) continue;
				atlas.Seen[static_cast<size_t>(cell)] = 1;
				++lore.SeenCells;
			}
			atlas.Pending.erase(pending);
		}
		RefreshLore(ctx);
	}

	void ClanExplore::RefreshLore(const TribeContext& ctx)
	{
		ClanAtlas& atlas = m_Explore.Atlas;
		std::map<int, std::map<std::string, int>> counts;
		for (const auto& [name, e] : ctx.ClanMemory.All())
			if (ctx.Defs.count(e.Kind)) ++counts[m_Regions->RegionAt(e.Pos)][e.Kind];
		for (const auto& [region, kinds] : counts) atlas.Lore[region].Resources = kinds;   // a region the memory says nothing of keeps what it last knew
		for (auto& [region, lore] : atlas.Lore)
			lore.Explored = static_cast<float>(lore.SeenCells) / static_cast<float>(std::max(m_Regions->CellsIn(region), 1));
	}

	// ------------------------------------------------------------------ the clock
	void ClanExplore::Step(TribeContext& ctx, float dt, ShoreWater& shore)
	{
		if (!m_Regions) return;
		ExplorationState& x = m_Explore;
		const ExpeditionRules& rules = ctx.Config.Explore.Expeditions;
		if (x.Atlas.Seen.size() != static_cast<size_t>(m_Regions->CellCount())) SetRegions(m_Regions, m_Height, shore);
		x.SeeTimer += dt;
		if (x.SeeTimer >= rules.SeeEvery)
		{
			x.SeeTimer = 0.0f;
			std::vector<int> cells;
			for (const TribeMember& m : ctx.Members)
			{
				if (m.Dead || !m.Body) continue;
				m_Regions->CellsNear(ctx.Do.Where(m), ctx.Config.Vision.Range, cells);
				std::map<int, double>& mine = x.Atlas.Pending[m.Name];
				for (const int c : cells) mine[c] = ctx.Time;
			}
		}
		x.Timer += dt;
		if (x.Timer >= rules.Every) { const float step = x.Timer; x.Timer = 0.0f; StepExpedition(ctx, step); }
		x.HomeTimer += dt;
		if (x.HomeTimer >= ctx.Config.Explore.Migration.Every) { const float step = x.HomeTimer; x.HomeTimer = 0.0f; CheckHome(ctx, step); }
	}

	// ------------------------------------------------------------------ expeditions
	bool ClanExplore::ChooseExpeditionRegion(const TribeContext& ctx, const std::string& item, int& region, std::string& why) const
	{
		const ExpeditionRules& rules = ctx.Config.Explore.Expeditions;
		float best = 0.0f;
		region = -1;
		for (const RegionSummary& g : m_Regions->Regions())
		{
			if (g.Water) continue;
			if (const auto t = m_Explore.Tried.find(item + "@" + std::to_string(g.Id)); t != m_Explore.Tried.end() && ctx.Time - t->second < static_cast<double>(rules.Retry)) continue;
			const auto lore = m_Explore.Atlas.Lore.find(g.Id);
			int known = 0;
			float fit = 0.0f;
			for (const auto& [kind, def] : ctx.Defs)
			{
				if (def.Item != item) continue;
				if (lore != m_Explore.Atlas.Lore.end())
					if (const auto r = lore->second.Resources.find(kind); r != lore->second.Resources.end()) known += r->second;
				float share = 0.0f;
				if (def.Spawn.Placed())
				{
					for (const std::string& biome : def.Spawn.Biomes)
						for (int b = 0; b < 7; ++b)
							if (biome == BiomeName(static_cast<Biome>(b))) share += g.Biomes[static_cast<size_t>(b)];
				}
				else share = 0.2f;   // it grows we do not know where: any land might have it
				fit = std::max(fit, std::min(share, 1.0f));
			}
			const float explored = lore != m_Explore.Atlas.Lore.end() ? lore->second.Explored : 0.0f;
			const float chance = known > 0 ? 1.0f : fit * (1.0f - explored);
			if (chance <= 0.0f) continue;
			const float d = glm::distance(ctx.Config.Economy.Camp, g.Anchor);
			if (d > rules.MaxDistance) continue;
			const float travel = 1.0f / (1.0f + d / rules.TravelScale);
			const float risk = std::max(0.05f, 1.0f - rules.RiskWeight * g.Danger);
			const float score = chance * travel * risk;
			if (score > best + 1e-6f)
			{
				best = score;
				region = g.Id;
				char buf[200];
				if (known > 0) std::snprintf(buf, sizeof buf, "the clan saw %d nodes of it there; %.0f m away, danger %.2f", known, static_cast<double>(d), static_cast<double>(g.Danger));
				else std::snprintf(buf, sizeof buf, "%.0f%% of its ground suits it and %.0f%% is unknown; %.0f m away, danger %.2f", static_cast<double>(fit * 100.0f),
					static_cast<double>((1.0f - explored) * 100.0f), static_cast<double>(d), static_cast<double>(g.Danger));
				why = buf;
			}
		}
		return region >= 0;
	}

	// The setup of an expedition for `item` to `region` (the clan's own, prospectors, or the player's: `asked`): its scout points, the line of the
	// clan and the job on the board.
	void ClanExplore::Begin(TribeContext& ctx, const std::string& item, int region, const std::string& why, bool prospect, bool asked)
	{
		ExplorationState& x = m_Explore;
		const ExpeditionRules& rules = ctx.Config.Explore.Expeditions;
		Expedition& e = x.Current;
		const RegionSummary& g = *m_Regions->Find(region);
		e = Expedition();
		e.Id = x.NextId++;
		e.Item = item;
		e.Region = region;
		e.RegionName = g.Name;
		e.Stage = "forming";
		e.Posted = ctx.Time;
		e.Why = why;
		e.Prospect = prospect;
		// the scout points: spread over the region (farthest first from what is chosen), then walked nearest-first from the camp
		std::vector<glm::vec2> candidates;
		for (const int t : m_Regions->TilesOf(region)) candidates.push_back(m_Regions->TileAnchor(t));
		std::vector<glm::vec2> chosen{ g.Anchor };
		while (static_cast<int>(chosen.size()) < std::max(rules.ScoutPoints, 1) && chosen.size() < candidates.size() + 1)
		{
			float far = -1.0f;
			size_t pick = 0;
			for (size_t i = 0; i < candidates.size(); ++i)
			{
				float d = 1e30f;
				for (const glm::vec2& c : chosen) d = std::min(d, glm::distance(c, candidates[i]));
				if (d > far + 1e-4f) { far = d; pick = i; }
			}
			if (far < 1.0f) break;
			chosen.push_back(candidates[pick]);
		}
		glm::vec2 from = ctx.Config.Economy.Camp;
		while (!chosen.empty())
		{
			size_t next = 0;
			for (size_t i = 1; i < chosen.size(); ++i)
				if (glm::distance(from, chosen[i]) < glm::distance(from, chosen[next]) - 1e-4f) next = i;
			from = chosen[next];
			e.Points.push_back(from);
			chosen.erase(chosen.begin() + static_cast<std::ptrdiff_t>(next));
		}
		if (prospect)
		{
			ctx.Do.TellClan("sends prospectors to " + g.Name + " to look for " + item + ", the material of an age to come (" + why + ")");
			ctx.ColonyDo->EmitEvent("prospect", "", item, g.Name, why);
		}
		else if (asked) ctx.Do.TellClan("sends an expedition to " + g.Name + " to look for " + item + ", as you asked (" + why + ")");
		else ctx.Do.TellClan("knows nowhere " + item + " grows: it calls for an expedition to " + g.Name + " (" + why + ")");
		ctx.ExploreDo->PostJobs();   // on the board at once, so the members can claim it as they decide
	}

	std::string ClanExplore::RegionFor(const TribeContext& ctx, const std::string& item, std::string& why) const
	{
		int region = -1;
		why.clear();
		if (!m_Regions || !ChooseExpeditionRegion(ctx, item, region, why)) return {};
		const RegionSummary* g = m_Regions->Find(region);
		return g ? g->Name : std::string();
	}

	std::string ClanExplore::Call(TribeContext& ctx, const std::string& item)
	{
		ExplorationState& x = m_Explore;
		if (x.Current.Active()) return "an expedition is out already, looking for " + x.Current.Item;
		if (x.Moving) return "the clan is on the move";
		if (!m_Regions) return "the world has no regions to look in";
		bool someone = false;
		for (const TribeMember& m : ctx.Members) someone = someone || (!m.Dead && m.Body && ctx.ExploreDo->CanGatherItem(m, item));
		if (!someone) return "nobody of the clan could gather " + item + " yet (it needs a tool or a technology)";
		int region = -1;
		std::string why;
		if (!ChooseExpeditionRegion(ctx, item, region, why)) return "no region looks worth looking in for " + item;
		Begin(ctx, item, region, why, false, true);
		return {};
	}

	void ClanExplore::StepExpedition(TribeContext& ctx, float step)
	{
		ExplorationState& x = m_Explore;
		const ExpeditionRules& rules = ctx.Config.Explore.Expeditions;
		Expedition& e = x.Current;
		if (x.Moving) return;   // a clan on the move sends nobody away
		if (!e.Active() && !ColonyAutonomy::OwnExpeditions(ctx)) { x.Unmet.clear(); x.ProspectWait = 0.0f; return; }   // T464: the player's clan calls none by itself: a proposal (ColonyAutonomy::Proposals; `game expedition`)
		if (!e.Active())
		{
			// what the clan wants (its gather jobs) and nobody knows where to find
			std::map<std::string, float> unmet;
			const bool supplying = ColonyObey::QueueFirst(ctx);   // T422: the player's queued sites can go on: no expedition for a material meanwhile
			for (const auto& [id, job] : ctx.Board.Jobs())
			{
				if (job.Kind != "gather" || ctx.ExploreDo->KnowsNodeOf(job.Target, false)) continue;
				if (supplying && !ctx.Do.IsFood(job.Target)) continue;
				if (!ctx.ExploreDo->NeededNow(job.Target, ctx.ExploreDo->FoodShortage() > 0.0f)) continue;   // (only what the clan needs now: not the reeds or logs nothing asks for)
				bool someone = false;
				for (const TribeMember& m : ctx.Members) someone = someone || ctx.ExploreDo->CanGatherItem(m, job.Target);
				if (!someone) continue;   // (copper without a pickaxe: finding it would not help yet)
				const auto was = x.Unmet.find(job.Target);
				unmet[job.Target] = (was != x.Unmet.end() ? was->second : 0.0f) + step;
			}
			x.Unmet = unmet;
			std::string item;
			float priority = 0.0f;
			for (const auto& [it, seconds] : x.Unmet)
				if (seconds >= rules.Scarcity)
					if (const Job* job = ctx.Board.Find("gather " + it); job && job->Priority > priority) { priority = job->Priority; item = it; }
			bool prospect = false;
			if (item.empty())
			{
				// 2026-12-15: nothing it needs now to look for: with its basics covered, the clan prospects for a material of its next age
				// (MaterialAges::Prospect) once every ExpeditionRules::Prospect seconds
				if (rules.Prospect <= 0.0f || !unmet.empty() || supplying || !UseLearning::Basics(ctx)) { x.ProspectWait = 0.0f; return; }
				x.ProspectWait += step;
				if (x.ProspectWait < rules.Prospect) return;
				x.ProspectWait = 0.0f;
				item = MaterialAges::Prospect(ctx);
				if (item.empty()) return;
				prospect = true;
			}
			else x.Unmet[item] = 0.0f;   // looked into: again after another Scarcity seconds
			int region = -1;
			std::string why;
			if (!ChooseExpeditionRegion(ctx, item, region, why))
			{
				if (!prospect) ctx.Do.TellClan("lacks " + item + " and knows of no region worth looking in for it");
				return;
			}
			if (prospect)
				if (const MaterialAge* now = MaterialAges::CurrentAge(ctx))
					why = "the clan works " + now->Id + " and looks ahead; " + why;
			Begin(ctx, item, region, why, prospect, false);
			return;
		}

		if (e.Stage == "forming")
		{
			std::vector<std::string> party;
			if (const Job* job = ctx.Board.Find("expedition " + e.Item))
				for (const JobClaim& c : job->Claims)
					for (const TribeMember& m : ctx.Members)
						if (m.Name == c.Member && !m.Dead && m.Body && static_cast<int>(party.size()) < rules.MaxParty) party.push_back(m.Name);
			const double waited = ctx.Time - e.Posted;
			if (static_cast<int>(party.size()) >= rules.MinParty || (!party.empty() && waited >= static_cast<double>(rules.Gather)))
			{
				e.Stage = "out";
				e.Started = ctx.Time;
				e.Party = party;
				for (const std::string& who : party) e.Leg[who] = 0;
				++x.Atlas.Lore[e.Region].Expeditions;
				for (TribeMember& m : ctx.Members)   // some food for the road
				{
					if (std::find(party.begin(), party.end(), m.Name) == party.end()) continue;
					m.HomeTries = 0;   // (its way home starts at the camp, not where the last expedition's left it)
					for (int k = 0; k < rules.Food; ++k)
					{
						const std::string food = ctx.ExploreDo->FirstFood(ctx.Store);
						if (food.empty() || ctx.Store.Transfer(*ctx.World.Items, m.Body->Bag(), food, 1) != 1) break;
					}
				}
				ctx.Do.TellClan("sends " + Joined(party) + " to " + e.RegionName + " to look for " + e.Item);
			}
			else if (waited >= 3.0 * static_cast<double>(rules.Gather))
			{
				ctx.Do.TellClan("finds nobody to go to " + e.RegionName + " for " + e.Item + ": the expedition is called off");
				e = Expedition();
			}
			return;
		}

		// out: the claims stay alive while the party walks; it ends when everyone is back (or dead), or after MaxSeconds (then they come home)
		bool all = true;
		const int home = static_cast<int>(e.Points.size());
		for (const std::string& who : e.Party)
		{
			const auto m = std::find_if(ctx.Members.begin(), ctx.Members.end(), [&](const TribeMember& t) { return t.Name == who; });
			if (m == ctx.Members.end() || m->Dead || !m->Body) continue;
			ctx.Board.Progress(who, 0.0f, ctx.Time);
			if (e.Leg[who] <= home) all = false;
		}
		const double out = ctx.Time - e.Started;
		if (!all && out >= static_cast<double>(rules.MaxSeconds))
			for (auto& [who, leg] : e.Leg) leg = std::max(leg, home);   // time is up: home
		if (all || out >= 1.5 * static_cast<double>(rules.MaxSeconds)) EndExpedition(ctx);
	}

	void ClanExplore::EndExpedition(TribeContext& ctx)
	{
		ExplorationState& x = m_Explore;
		Expedition& e = x.Current;
		RefreshLore(ctx);
		int found = 0;
		std::string kinds;
		if (const auto lore = x.Atlas.Lore.find(e.Region); lore != x.Atlas.Lore.end())
			for (const auto& [kind, n] : lore->second.Resources)
				if (const auto def = ctx.Defs.find(kind); def != ctx.Defs.end() && def->second.Item == e.Item && n > 0) { found += n; kinds += (kinds.empty() ? "" : ", ") + std::to_string(n) + " " + kind; }
		const bool known = ctx.ExploreDo->KnowsNodeOf(e.Item, true);
		ExpeditionRecord r;
		r.Id = e.Id;
		r.Item = e.Item;
		r.Region = e.Region;
		r.RegionName = e.RegionName;
		r.Found = found > 0 || known;
		r.Started = e.Started;
		r.Ended = ctx.Time;
		r.Party = e.Party;
		x.History.push_back(r);
		if (x.History.size() > 32) x.History.erase(x.History.begin());
		if (e.Prospect && (found > 0 || known))
		{
			const std::string goal = MaterialAges::Goal(ctx);
			ctx.Do.TellClan("the prospectors found " + e.Item + (goal.empty() ? std::string() : ": the clan reaches for " + goal));
			ctx.ColonyDo->EmitEvent("prospect", "", e.Item, "found", e.RegionName);
		}
		if (found > 0) ctx.Do.TellClan("hears from the expedition to " + e.RegionName + ": " + kinds + " (" + e.Item + ")");
		else if (known) ctx.Do.TellClan("hears from the expedition to " + e.RegionName + ": no " + e.Item + " there, but it now knows where some grows");
		else
		{
			ctx.Do.TellClan("hears from the expedition to " + e.RegionName + ": no " + e.Item + " there");
			x.Tried[e.Item + "@" + std::to_string(e.Region)] = ctx.Time;
		}
		for (const std::string& who : e.Party)
			if (const Job* held = ctx.Board.ClaimOf(who); held && held->Kind == "expedition") ctx.Board.Release(who);
		x.Unmet.erase(e.Item);
		e = Expedition();
	}

	void ClanExplore::PostJobs(TribeContext& ctx)
	{
		const Expedition& e = m_Explore.Current;
		if (!m_Regions || !e.Active()) return;
		const ExpeditionRules& rules = ctx.Config.Explore.Expeditions;
		std::string family;
		for (const auto& [kind, def] : ctx.Defs) if (def.Item == e.Item) { family = ctx.Do.SkillFamilyOf(kind); break; }
		const int slots = e.Stage == "forming" ? std::max(rules.MaxParty, 1) : std::max(static_cast<int>(e.Party.size()), 1);
		ctx.Board.Post("expedition", e.Item, family, 1.0f, rules.Priority, slots, "to " + e.RegionName + ": " + e.Why, ctx.Time, ctx.Config.Work.Jobs);
	}

	// Forming: whoever can gather the item, by how much it likes that work (role and aptitude) and how fit it is. Out: the party keeps it.
	float ClanExplore::JobScore(const TribeContext& ctx, const TribeMember& m, const Job& job) const
	{
		const Expedition& e = m_Explore.Current;
		if (!e.Active() || e.Item != job.Target || m.Dead || !m.Body) return 0.0f;
		if (e.Stage == "out") return std::find(e.Party.begin(), e.Party.end(), m.Name) != e.Party.end() ? 10.0f : 0.0f;
		if (!e.Prospect && !ctx.ExploreDo->CanGatherItem(m, e.Item)) return 0.0f;   // (prospectors only look: anyone may go)
		float liking = e.Prospect ? 0.5f : 0.0f;
		for (const auto& [kind, def] : ctx.Defs) if (def.Item == e.Item) liking = std::max(liking, ctx.Do.MemberWeight(m, kind));
		const AbilitySystemComponent* asc = ctx.World.Gameplay ? ctx.World.Gameplay->Find(m.Name) : nullptr;
		const float vigor = asc && asc->Attributes().Has(NeedName::Vigor) ? asc->Attribute(NeedName::Vigor) : 1.0f;
		const float health = asc && asc->Attributes().Has(NeedName::Health) ? std::clamp(asc->Attribute(NeedName::Health) / 100.0f, 0.0f, 1.0f) : 1.0f;
		return job.Priority * liking * vigor * health;
	}

	// ------------------------------------------------------------------ the options of a member
	void ClanExplore::Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& options)
	{
		if (!m_Regions) return;
		const Expedition& e = m_Explore.Current;
		char buf[160];
		if (e.Stage == "out")
			if (const auto leg = e.Leg.find(m.Name); leg != e.Leg.end() && leg->second <= static_cast<int>(e.Points.size()))
			{
				const int n = static_cast<int>(e.Points.size());
				UtilityOption o;
				o.Kind = "expedition";
				o.Target = e.RegionName;
				o.Where = leg->second < n ? e.Points[static_cast<size_t>(leg->second)] : ctx.Do.CampSpot(m);
				// the way home would not open (a search past its cells' budget from 250 m away, temperate seed 5: "no way to" the camp for the rest
				// of the run): back the way the party came, one place of the expedition at a time, the nearest to the camp last, then the camp
				if (leg->second == n && m.HomeTries > 0 && n - 1 - m.HomeTries >= 0)
					o.Where = e.Points[static_cast<size_t>(n - 1 - m.HomeTries)];
				o.Score = ctx.Config.Explore.Expeditions.Score;
				o.Commit = 20.0f;
				o.Factors.push_back({ "expedition", o.Score });
				if (leg->second < n) std::snprintf(buf, sizeof buf, "looks for %s in %s (place %d of %d)", e.Item.c_str(), e.RegionName.c_str(), leg->second + 1, n);
				else std::snprintf(buf, sizeof buf, "comes home from %s to tell the clan", e.RegionName.c_str());
				o.Note = buf;
				options.push_back(o);
			}
		if (m_Explore.Moving && !m_Explore.Arrived.count(m.Name))
		{
			UtilityOption o;
			o.Kind = "migrate";
			o.Target = m_Explore.Moves.empty() ? std::string() : m_Explore.Moves.back().Region;
			o.Where = ctx.Do.CampSpot(m);
			o.Score = ctx.Config.Explore.Migration.Score;
			o.Commit = 30.0f;
			o.Factors.push_back({ "the clan moves", o.Score });
			o.Note = "the clan moves its camp to " + Place(ctx.Config.Economy.Camp);
			options.push_back(o);
		}
	}

	bool ClanExplore::Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o)
	{
		char go[96];
		if (o.Kind == "migrate")
		{
			Go(go, sizeof go, o.Where, "wait 1");
			if (!ctx.Do.Order(m, go)) return false;
			m.Job = "migrate";
			m.Detail = o.Target;
			return true;
		}
		Expedition& e = m_Explore.Current;
		const auto leg = e.Leg.find(m.Name);
		if (e.Stage != "out" || leg == e.Leg.end()) return false;
		const int n = static_cast<int>(e.Points.size());
		if (leg->second < n && !m.Body->CanReach(o.Where))   // a lake or a cliff in the way: the next place
		{
			ctx.Do.Say(m, "cannot get to " + Place(o.Where) + " in " + e.RegionName + ": it goes on to the next place");
			++leg->second;
			return false;
		}
		Go(go, sizeof go, o.Where, leg->second < n ? "wait 3" : "wait 1");   // it looks around before it goes on
		if (!ctx.Do.Order(m, go)) return false;
		m.Job = "expedition";
		m.Detail = e.RegionName;
		if (leg->second == 0 && m.Mind.Current.Kind != "expedition") ctx.Do.Say(m, "sets off for " + e.RegionName + " to look for " + e.Item);
		return true;
	}

	void ClanExplore::Finish(TribeContext& ctx, TribeMember& m, const std::string& job)
	{
		const glm::vec2 pos = ctx.Do.Where(m);
		if (job == "migrate")
		{
			if (glm::distance(pos, ctx.Config.Economy.Camp) > ctx.Config.Explore.Migration.Arrive) return;   // (did not get there: it chooses again)
			ctx.Do.Say(m, "is at the new camp");
			MarkArrived(ctx, m);
			return;
		}
		Expedition& e = m_Explore.Current;
		const auto leg = e.Leg.find(m.Name);
		if (e.Stage != "out" || leg == e.Leg.end()) return;
		const int n = static_cast<int>(e.Points.size());
		ctx.Board.Progress(m.Name, 1.0f, ctx.Time);
		if (leg->second < n)
		{
			if (ctx.Do.HasFailed(m)) ctx.Do.Say(m, "could not get to place " + std::to_string(leg->second + 1) + " in " + e.RegionName);
			++leg->second;
			if (leg->second == n) ctx.Do.Say(m, "has seen what it could of " + e.RegionName + " and heads home");
			return;
		}
		if (leg->second == n && glm::distance(pos, ctx.Config.Economy.Camp) > kAtCamp && (ctx.Do.HasFailed(m) || m.HomeTries > 0))
		{
			// the way home is closed (a search that ran out of its budget, a lake): back through the expedition's places (Options), each trip one
			// step nearer, failed or not; past them all and a few tries at the camp, not for ever
			if (++m.HomeTries >= n + 3)
			{
				m.HomeTries = 0;
				leg->second = n + 1;
				ctx.Do.Say(m, "cannot find the way home from " + e.RegionName + " and gives up telling the clan");
			}
			return;
		}
		if (leg->second == n && glm::distance(pos, ctx.Config.Economy.Camp) <= kAtCamp)
		{
			m.HomeTries = 0;
			leg->second = n + 1;
			m.Mind.SharedAt = -1e9;   // it tells the clan now, whatever it told last
			ctx.ExploreDo->Share(m);
			ctx.Do.Say(m, "is back from " + e.RegionName + " and tells the clan what it saw");
		}
	}

	// ------------------------------------------------------------------ the home and the move
	float ClanExplore::SiteScore(const TribeContext& ctx, const glm::vec2& at) const
	{
		const MigrationRules& rules = ctx.Config.Explore.Migration;
		std::map<std::string, int> near;   // item -> nodes of it known near the place
		std::map<std::string, bool> items;
		for (const auto& [kind, def] : ctx.Defs) items[def.Item] = true;
		bool well = false;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			if (glm::distance(e.Pos, at) > rules.HomeRadius) continue;
			if (e.Kind == "well") { well = true; continue; }
			const auto def = ctx.Defs.find(e.Kind);
			if (def == ctx.Defs.end() || (e.Amount == 0 && def->second.RegenSeconds <= 0.0f)) continue;
			++near[def->second.Item];
		}
		float sum = 0.0f, weights = 0.0f;
		for (const auto& [item, any] : items)
		{
			const float w = ctx.Do.IsFood(item) ? 2.0f : 1.0f;   // the food weighs most: a clan lives where it can eat
			const auto n = near.find(item);
			sum += w * std::min(n != near.end() ? static_cast<float>(n->second) : 0.0f, 3.0f) / 3.0f;
			weights += w;
		}
		float score = weights > 0.0f ? sum / weights : 0.0f;
		if (const TradeLedger& trade = ctx.Logistics.State().Trade; rules.TradeRich > 0.0f && (!trade.In.empty() || !trade.Out.empty()))
		{
			float rich = 0.0f;   // step 4: plenty of one good it can trade away
			for (const auto& [item, n] : near)
				if (!ctx.Do.IsFood(item)) rich = std::max(rich, std::clamp((static_cast<float>(n) - 3.0f) / 5.0f, 0.0f, 1.0f));
			score += rules.TradeRich * rich;
		}
		if (well || (m_Regions && m_Regions->WaterDistanceAt(at) <= rules.WaterLost)) score += 0.3f;
		if (m_Regions)
			if (const RegionSummary* g = m_Regions->Find(m_Regions->RegionAt(at))) score -= 0.5f * ctx.Config.Explore.Expeditions.RiskWeight * g->Danger;
		return score;
	}

	bool ClanExplore::ChooseCampSite(const TribeContext& ctx, const CampSiteRequest& request, CampSite& site) const
	{
		if (!m_Regions) return false;
		const TribeMember* walker = nullptr;
		for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) { walker = &m; break; }
		if (!walker) return false;
		float best = -1e30f;
		bool any = false;
		for (int t = 0; t < m_Regions->TilesX() * m_Regions->TilesZ(); ++t)
		{
			const int region = m_Regions->TileRegion(t);
			const RegionSummary* g = m_Regions->Find(region);
			const auto lore = m_Explore.Atlas.Lore.find(region);
			if (!g || g->Water || lore == m_Explore.Atlas.Lore.end() || lore->second.SeenCells == 0) continue;   // only where the clan has been
			const glm::vec2 at = m_Regions->TileAnchor(t);
			const float d = glm::distance(at, request.From);
			if (d < request.HomeRadius) continue;   // a move, not a shuffle
			const float score = SiteScore(ctx, at) - d / 2000.0f;   // (nearer wins a tie)
			if (score <= best || !walker->Body->CanReach(at)) continue;
			best = score;
			site.At = at;
			site.Score = SiteScore(ctx, at);
			site.Region = region;
			char buf[96];
			std::snprintf(buf, sizeof buf, "%s, worth %.2f against %.2f at home", g->Name.c_str(), static_cast<double>(site.Score), static_cast<double>(request.HomeScore));
			site.Why = buf;
			any = true;
		}
		return any;
	}

	void ClanExplore::MarkArrived(TribeContext& ctx, const TribeMember& m)
	{
		ExplorationState& x = m_Explore;
		if (!x.Moving || x.Arrived.count(m.Name)) return;
		x.Arrived.insert(m.Name);
		// the move is over when every member of the AI is there: a player goes where the person wants (StepPlayer counts it when it gets there), and
		// waiting for it held the clan in its move (no expedition, no look at the home) until the stragglers' rule
		bool all = true, any = false;
		for (const TribeMember& t : ctx.Members)
		{
			if (t.Dead || !t.Body || t.Player) continue;
			any = true;
			if (!x.Arrived.count(t.Name)) all = false;
		}
		if (!all || (!any && !m.Player)) return;
		x.Moving = false;
		x.Arrived.clear();
		ctx.Do.TellClan("has all its members at its new camp " + Place(ctx.Config.Economy.Camp));
	}

	bool ClanExplore::LedByPlayer(const TribeContext& ctx)
	{
		if (ctx.Colony.Zones.Player()) return true;
		if (ctx.HomeDo && ctx.HomeDo->PlayerClan()) return true;   // (UNI-2: the colony's player clan, T388)
		for (const TribeMember& m : ctx.Members) if (m.Player && !m.Dead) return true;
		return false;
	}

	SiteSurvey ClanExplore::SurveySite(const TribeContext& ctx, const glm::vec2& at) const
	{
		const MigrationRules& rules = ctx.Config.Explore.Migration;
		const glm::vec2 campAt = ctx.Config.Economy.Camp;
		SiteSurvey s;
		s.At = at;
		s.Radius = rules.HomeRadius;
		s.Score = SiteScore(ctx, at);
		s.HomeScore = SiteScore(ctx, campAt);
		// what the clan knows there, and what it has by its camp now (to tell what the place lacks)
		std::set<std::string> home;
		bool seen = false;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			const bool here = glm::distance(e.Pos, at) <= rules.HomeRadius;
			const bool camp = glm::distance(e.Pos, campAt) <= rules.HomeRadius;
			if (!here && !camp) continue;
			if (e.Kind == "well") { s.Well = s.Well || here; seen = seen || here; continue; }
			const auto def = ctx.Defs.find(e.Kind);
			if (def == ctx.Defs.end()) continue;
			const std::string& item = def->second.Item;
			const bool alive = e.Amount != 0 || def->second.RegenSeconds > 0.0f;   // (as SiteScore: a bush picked bare grows again)
			if (camp && alive) home.insert(item);
			if (!here) continue;
			seen = true;
			if (!alive) ++s.Spent[item];
			else if (ctx.Do.IsFood(item)) ++s.Food[item];
			else ++s.Other[item];
		}
		s.Water = s.Well;
		if (m_Regions)
		{
			const int region = m_Regions->RegionAt(at);
			if (const RegionSummary* g = m_Regions->Find(region))
			{
				s.Region = g->Name;
				s.Danger = g->Danger;
				if (g->Water) { s.Ok = false; s.Why = "it is water"; }
			}
			const auto lore = m_Explore.Atlas.Lore.find(region);
			seen = seen || (lore != m_Explore.Atlas.Lore.end() && lore->second.SeenCells > 0);
			s.WaterDistance = m_Regions->WaterDistanceAt(at);
			s.Water = s.Water || s.WaterDistance <= rules.WaterLost;
		}
		// UNI-3b: what a member sees there the clan knows, to settle (before it walks back to the camp and the clan's map takes it, ShareAtlas): a
		// member standing within HomeRadius of the place, a node of its own memory there, or a cell it had in view and has not told yet
		for (const TribeMember& m : ctx.Members)
		{
			if (seen) break;
			if (m.Dead || !m.Body) continue;
			if (glm::distance(ctx.Do.Where(m), at) <= rules.HomeRadius) { seen = true; break; }
			for (const auto& [name, e] : m.Mind.Memory.All())
				if (glm::distance(e.Pos, at) <= rules.HomeRadius) { seen = true; break; }
		}
		if (!seen && m_Regions && !m_Explore.Atlas.Pending.empty())
		{
			std::vector<int> cells;
			m_Regions->CellsNear(at, rules.HomeRadius, cells);
			for (const auto& [who, mine] : m_Explore.Atlas.Pending)
				for (const int c : cells)
					if (mine.count(c)) { seen = true; break; }
		}
		s.Known = seen || glm::distance(at, campAt) <= rules.HomeRadius;   // (the ground round the camp is the clan's own)
		if (s.Ok)
		{
			const TribeMember* walker = nullptr;
			for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) { walker = &m; break; }
			if (!walker) { s.Ok = false; s.Why = "nobody of the clan is alive"; }
			else if (!walker->Body->CanReach(at)) { s.Ok = false; s.Why = "nobody of the clan can get there"; }
		}
		if (m_Regions && !s.Water) s.Missing.push_back("water");
		if (s.Food.empty()) s.Missing.push_back("food");
		for (const std::string& item : home)
			if (!s.Food.count(item) && !s.Other.count(item)) s.Missing.push_back(item);
		for (const TribePlaced& p : ctx.Do.Placements())
			if (p.State.Done) ++(glm::distance(p.Pos, at) <= ctx.Config.SettlementRadius ? s.Buildings : s.Left);
		return s;
	}

	std::string ClanExplore::SettleAt(TribeContext& ctx, const glm::vec2& at)
	{
		ExplorationState& x = m_Explore;
		if (x.Settled) return "the clan has settled already, at " + Place(ctx.Config.Economy.Camp);
		const SiteSurvey s = SurveySite(ctx, at);
		if (!s.Ok) return "the clan cannot settle there: " + s.Why;
		if (!s.Known) return "nobody of the clan has seen that ground yet: explore it first";
		const bool move = glm::distance(at, ctx.Config.Economy.Camp) > ctx.Config.Explore.Migration.Arrive;
		if (move && !ctx.ExploreDo->MoveCamp(at, "the clan settles there")) return "nobody of the clan is alive";
		Settle(ctx, s.Region.empty() ? std::string() : " in " + s.Region);   // (the same line as before UNI-2: es.json reads it)
		return {};
	}

	void ClanExplore::Settle(TribeContext& ctx, const std::string& why)
	{
		ExplorationState& x = m_Explore;
		x.Settled = true;
		x.SettledSince = ctx.Time;
		x.Poor = 0.0f;
		x.PoorWhy.clear();
		const std::string text = "settles for good at " + Place(ctx.Config.Economy.Camp) + why;
		ctx.Do.TellClan(text);
		if (ctx.ColonyDo)
		{
			char b[96];
			std::snprintf(b, sizeof b, "x=%.1f z=%.1f day=%.2f", static_cast<double>(ctx.Config.Economy.Camp.x), static_cast<double>(ctx.Config.Economy.Camp.y),
				ctx.Time / static_cast<double>(std::max(1.0f, ctx.Config.Seasons.Climate.DaySeconds)));
			ctx.ColonyDo->EmitEvent("settle", std::string(), std::string(), b, text);
		}
	}

	void ClanExplore::CheckSettled(TribeContext& ctx)
	{
		ExplorationState& x = m_Explore;
		if (x.Settled) return;
		const MigrationRules& rules = ctx.Config.Explore.Migration;
		int built = 0;
		std::string hut;
		for (const TribePlaced& p : ctx.Do.Placements())
		{
			if (!p.State.Done) continue;
			++built;
			if (hut.empty() && p.Def && p.Def->Settles) hut = p.Name;
		}
		if (!hut.empty()) { Settle(ctx, ": " + hut + " stands"); return; }   // (§D3.8: where it lives, as a village)
		if (x.Moving || rules.Rooted <= 0 || built < rules.Rooted || LedByPlayer(ctx)) return;
		Settle(ctx, ": " + std::to_string(built) + " buildings of its own stand there");
	}

	void ClanExplore::CheckHome(TribeContext& ctx, float step)
	{
		ExplorationState& x = m_Explore;
		const MigrationRules& rules = ctx.Config.Explore.Migration;
		bool alive = false;
		for (const TribeMember& m : ctx.Members) alive = alive || (!m.Dead && m.Body);
		if (!alive) return;
		if (x.Moving)
		{
			if (!x.Moves.empty() && ctx.Time - x.Moves.back().At > 2.0 * static_cast<double>(rules.Settle)) { x.Moving = false; x.Arrived.clear(); }   // stragglers: they find it in their own time
			return;
		}
		// (nomad to settled: CheckSettled, every step of the tribe; UNI-2)
		if (ctx.Time - x.CampSince < static_cast<double>(rules.Settle)) return;
		const float score = SiteScore(ctx, ctx.Config.Economy.Camp);
		x.Peak = std::max(x.Peak, score);
		bool food = false, well = false;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			if (glm::distance(e.Pos, ctx.Config.Economy.Camp) > rules.HomeRadius) continue;
			if (e.Kind == "well") well = true;
			const auto def = ctx.Defs.find(e.Kind);
			if (def != ctx.Defs.end() && ctx.Do.IsFood(def->second.Item) && (e.Amount != 0 || def->second.RegenSeconds > 0.0f)) food = true;
		}
		const bool dry = !well && m_Regions->WaterDistanceAt(ctx.Config.Economy.Camp) > rules.WaterLost;
		const bool poor = x.Peak > 0.0f && score < rules.Poor * x.Peak;
		std::string why;
		if (!food) why = "nothing to eat is known near the camp";
		else if (dry) why = "there is no water near the camp";
		else if (poor) why = "the land near the camp gives little now";
		if (why.empty()) { x.Poor = std::max(0.0f, x.Poor - rules.Recover * step); return; }
		if (x.Poor == 0.0f || x.PoorWhy != why) ctx.Do.TellClan("worries: " + why);
		x.Poor += step;
		x.PoorWhy = why;
		const float wait = !food && rules.AfterNoFood > 0.0f ? std::min(rules.AfterNoFood, rules.After) : rules.After;   // (never longer than After)
		if (x.Poor < wait) return;
		if (x.Settled)   // a village does not walk away from its houses: it only says so now and then (and its expeditions go on looking)
		{
			ctx.Do.TellClan("is settled and stays, though " + why);
			x.Poor = wait * 0.5f;
			return;
		}
		if (!x.Moves.empty() && ctx.Time - x.Moves.back().At < static_cast<double>(rules.Cooldown)) return;
		CampSiteRequest request;
		request.From = ctx.Config.Economy.Camp;
		request.HomeRadius = rules.HomeRadius;
		request.HomeScore = score;
		for (const auto& [kind, def] : ctx.Defs)
			if (std::find(request.Wanted.begin(), request.Wanted.end(), def.Item) == request.Wanted.end()) request.Wanted.push_back(def.Item);
		CampSite site;
		const bool ok = m_SiteChooser ? m_SiteChooser(request, site) : ChooseCampSite(ctx, request, site);
		if (ok && site.Score >= score + rules.MinGain) ctx.ExploreDo->MoveCamp(site.At, why + "; " + site.Why);
		else
		{
			ctx.Do.TellClan("would leave (" + why + ") but knows no better place yet");
			x.Poor = wait * 0.5f;   // looks again in a while (the members keep exploring)
		}
	}

	// ------------------------------------------------------------------ for people
	std::string ClanExplore::Report(const TribeContext& ctx) const
	{
		if (!m_Regions) return "no regions: the clan explores only around its camp (generate a world first)\n";
		const ExplorationState& x = m_Explore;
		char buf[256];
		std::string s;
		const int home = m_Regions->RegionAt(ctx.Config.Economy.Camp);
		std::snprintf(buf, sizeof buf, "camp %s in %s; home worth %.2f (best %.2f)%s\n", Place(ctx.Config.Economy.Camp).c_str(), m_Regions->Find(home) ? m_Regions->Find(home)->Name.c_str() : "?",
			static_cast<double>(SiteScore(ctx, ctx.Config.Economy.Camp)), static_cast<double>(x.Peak), x.Moving ? "; the clan is moving" : x.Settled ? "; settled" : "; nomad");
		s += buf;
		if (x.Poor > 0.0f) { std::snprintf(buf, sizeof buf, "  poor for %.0f s of %.0f: %s\n", static_cast<double>(x.Poor), static_cast<double>(ctx.Config.Explore.Migration.After), x.PoorWhy.c_str()); s += buf; }
		const Expedition& e = x.Current;
		if (e.Active())
		{
			s += "expedition " + std::to_string(e.Id) + " (" + e.Stage + "): " + e.Item + " in " + e.RegionName + " - " + e.Why + "\n";
			for (const std::string& who : e.Party)
			{
				const auto leg = e.Leg.find(who);
				const int l = leg != e.Leg.end() ? leg->second : 0;
				const int n = static_cast<int>(e.Points.size());
				s += "  " + who + ": " + (l < n ? "place " + std::to_string(l + 1) + " of " + std::to_string(n) : l == n ? std::string("coming home") : std::string("back")) + "\n";
			}
		}
		for (const auto& [item, seconds] : x.Unmet) { std::snprintf(buf, sizeof buf, "  nobody knows where %s grows (%.0f s)\n", item.c_str(), static_cast<double>(seconds)); s += buf; }
		for (const ExpeditionRecord& r : x.History)
		{
			std::snprintf(buf, sizeof buf, "  expedition %d to %s for %s: %s (%.0f..%.0f s)\n", r.Id, r.RegionName.c_str(), r.Item.c_str(), r.Found ? "found" : "nothing", r.Started, r.Ended);
			s += buf;
		}
		for (const MigrationRecord& r : x.Moves) s += "  moved from " + Place(r.From) + " to " + Place(r.To) + " (" + r.Region + "): " + r.Why + "\n";
		s += "what the clan knows:\n";
		for (const auto& [region, lore] : x.Atlas.Lore) s += RegionLoreReport(region);
		return s;
	}

	std::string ClanExplore::RegionLoreReport(int region) const
	{
		if (!m_Regions || !m_Regions->Find(region)) return {};
		const auto lore = m_Explore.Atlas.Lore.find(region);
		char buf[200];
		if (lore == m_Explore.Atlas.Lore.end())
		{
			std::snprintf(buf, sizeof buf, "  %2d %s: unknown to the clan\n", region, m_Regions->Find(region)->Name.c_str());
			return buf;
		}
		const RegionLore& l = lore->second;
		std::snprintf(buf, sizeof buf, "  %2d %s: %.0f%% explored, last seen at %.0f s, %d expeditions;", region, m_Regions->Find(region)->Name.c_str(),
			static_cast<double>(l.Explored * 100.0f), l.LastVisit, l.Expeditions);
		std::string s = buf;
		if (l.Resources.empty()) s += " no nodes known";
		for (const auto& [kind, n] : l.Resources) s += " " + kind + " " + std::to_string(n);
		return s + "\n";
	}
}
