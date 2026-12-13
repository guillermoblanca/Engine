// T5c: the clan's part of the trails (see ClanTrails.h; the grid and its rules are Trails.cpp): reading the members' walks, the fading,
// marking a stretch to pave and the "pave" option (carried out and finished here).
// T10 K6: the bodies are the tribe's of before (Trails.cpp), moved as they were; only the reads of the tribe go through the context.
#include "GB/Game/ClanTrails.h"
#include "GB/Game/VillageLayout.h"
#include "GB/AI/Utility.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace GB
{
	namespace
	{
		void Factor(UtilityOption& o, const char* name, float value) { o.Factors.push_back({ name, value }); }
	}

	float ClanTrails::Pace(const TribeContext& ctx, const glm::vec2& at) const
	{
		return ctx.Config.Trails.Enabled && m_Trails.Ready() ? m_Trails.Pace(at, ctx.Config.Trails) : 1.0f;
	}

	// The navigation reads again the ground under the cells whose tier changed (in blocks of kNavBlock metres, in order): within the tick, so a
	// run is the same whatever its frames. `all`: every cell with a trail (switched on or off, a load, a grid left behind).
	namespace { constexpr float kNavBlock = 8.0f; }

	std::set<std::pair<int, int>> ClanTrails::TrailNavBlocks(bool all)
	{
		TrailState& t = m_Trails;
		bool everything = false;
		std::vector<int> cells = t.TakeNav(everything);
		std::set<std::pair<int, int>> blocks;
		if (!m_TrailNav || !t.Ready()) return blocks;
		if (all || everything)
		{
			cells.clear();
			for (int k = 0; k < t.Side() * t.Side(); ++k) if (t.Wear(k) > 0.0f || t.Paved(k)) cells.push_back(k);
		}
		for (int k : cells)
		{
			const glm::vec2 c = t.Centre(k);
			blocks.insert({ static_cast<int>(std::floor(c.x / kNavBlock)), static_cast<int>(std::floor(c.y / kNavBlock)) });
		}
		return blocks;
	}

	void ClanTrails::TellTrailNav(const std::set<std::pair<int, int>>& blocks)
	{
		if (!m_TrailNav) return;
		for (const auto& [bx, bz] : blocks)
		{
			const glm::vec2 lo(static_cast<float>(bx) * kNavBlock, static_cast<float>(bz) * kNavBlock);
			m_TrailNav(lo, lo + glm::vec2(kNavBlock));
		}
	}

	void ClanTrails::FlushTrailNav(bool all) { TellTrailNav(TrailNavBlocks(all)); }

	void ClanTrails::Replace(TrailState&& next)
	{
		auto area = [](const TrailState& s) { return std::make_pair(s.Origin(), s.Origin() + glm::vec2(static_cast<float>(s.Side()) * s.Cell())); };
		const bool had = m_Trails.Ready();
		const auto old = area(m_Trails);
		m_Trails = std::move(next);
		if (!m_TrailNav) return;
		if (had) m_TrailNav(old.first, old.second);   // (a grid's whole area: the ground it trod and the ground the new state treads read alike)
		if (m_Trails.Ready()) { const auto now = area(m_Trails); m_TrailNav(now.first, now.second); }
	}

	void ClanTrails::Step(TribeContext& ctx, float dt)
	{
		const TrailRules& r = ctx.Config.Trails;
		TrailState& t = m_Trails;
		if (!r.Enabled)
		{
			if (t.PaceApplied)   // switched off: everyone walks at its own pace again
				for (TribeMember& m : ctx.Members) if (m.Body && !m.Dead) m.Body->SetPace(1.0f);
			t.PaceApplied = false;
			if (t.NavOn) { t.NavOn = false; FlushTrailNav(true); }   // (the host's ease reads nothing of a clan whose trails are off)
			return;
		}
		// the grid is round the camp: made the first time, made again when the camp moved off its middle (a migration) or the rules changed its cells
		const glm::vec2 camp = ctx.Config.Economy.Camp;
		const float half = 0.5f * static_cast<float>(t.Side()) * t.Cell();
		if (!t.Ready() || std::fabs(t.Cell() - std::max(r.CellSize, 0.5f)) > 1e-4f || glm::distance(camp, t.Origin() + glm::vec2(half)) > 0.3f * r.Extent)
		{
			const bool moved = t.Ready();
			const std::set<std::pair<int, int>> old = moved && t.NavOn ? TrailNavBlocks(true) : std::set<std::pair<int, int>>();
			t.Reset(camp, r);
			TellTrailNav(old);   // (the old cells, unworn now, are read again)
			if (moved) ctx.TrailDo->TrailNote("the trails round the old camp are left behind");
		}
		t.SampleTimer += dt;
		if (t.SampleTimer >= r.SampleSeconds)
		{
			t.SampleTimer = std::fmod(t.SampleTimer, std::max(r.SampleSeconds, 0.01f));
			const float step = 0.75f * t.Cell();
			for (TribeMember& m : ctx.Members)
			{
				if (m.Dead || !m.Body) { t.Last.erase(m.Name); continue; }
				const glm::vec2 pos = ctx.Do.Where(m);
				const auto it = t.Last.find(m.Name);
				if (it == t.Last.end()) t.Last.emplace(m.Name, pos);
				else
				{
					const float d = glm::distance(it->second, pos);
					if (d > r.MaxJump) it->second = pos;   // moved, not walked (a teleport, a load)
					else if (d >= step) { t.Passes += t.Walk(it->second, pos, r); it->second = pos; }
				}
				if (!m.Abstract) m.Body->SetPace(t.Pace(pos, r));   // (an abstract member's speed is read in StepAbstract)
			}
			t.PaceApplied = true;
		}
		t.DecayTimer += dt;
		if (t.DecayTimer >= r.DecaySeconds)
		{
			t.Decay(t.DecayTimer, ctx.Config.Needs.DaySeconds, r);
			t.DecayTimer = 0.0f;
			if (r.StreetWear > 0.0f && ctx.ColonyDo)   // the village's streets and plaza stay worn (its layout: GB/Game/VillageLayout.h)
			{
				LayoutFrame frame;
				ctx.ColonyDo->VillageLayoutOf(frame);
				const ITribeBody* body = nullptr;
				for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) { body = m.Body; break; }
				int i = 0, j = 0;
				for (const glm::vec2& p : LayoutStreetPoints(frame, 0.5f * t.Cell()))
					if (t.CellOf(p, i, j) && (!body || (body->CanStandAt(p) && body->WaterDepthAt(p) <= 0.2f))) t.Lay(t.Index(i, j), r.StreetWear, r);
			}
		}
		PlanPaving(ctx, dt);
		// what changed in this step (walks, fading, paving since the last step) reaches the navigation now; all of it the first time (a load, switched on)
		const bool first = !t.NavOn;
		t.NavOn = true;
		FlushTrailNav(first);
	}

	// Spare material for paths: what the store holds above its stock target (times Reserve) and above what the building sites still lack.
	int ClanTrails::PaveSurplus(const TribeContext& ctx, const std::string& item) const
	{
		const std::map<std::string, int> sites = ctx.TrailDo->SiteDemand();
		const auto site = sites.find(item);
		const int keep = static_cast<int>(std::ceil(ctx.TrailDo->StockWanted(item) * ctx.Config.Trails.Pave.Reserve)) + (site != sites.end() ? site->second : 0);
		return ctx.Store.Count(item) - keep;
	}

	void ClanTrails::PlanPaving(TribeContext& ctx, float dt)
	{
		const TrailRules& r = ctx.Config.Trails;
		const TrailPaveRules& p = r.Pave;
		TrailState& t = m_Trails;
		if (!p.Enabled || !t.Ready()) return;
		if (t.Paving.Active())
		{
			if (ctx.Time - t.Paving.Since > static_cast<double>(p.TimeoutSeconds))
			{
				bool working = false;
				for (const TribeMember& m : ctx.Members) working = working || (!m.Dead && m.Job == "pave");
				if (!working)
				{
					++t.StretchesDropped;
					ctx.TrailDo->TrailNote("gives up paving the path (" + std::to_string(t.Paving.Cells.size()) + " cells left)");
					t.Paving = TrailState::Stretch();
				}
			}
			return;
		}
		t.PlanTimer += dt;
		if (t.PlanTimer < p.PlanSeconds) return;
		t.PlanTimer = 0.0f;
		// the material: the first of the list the clan has to spare for a whole stretch
		const PaveMaterial* use = nullptr;
		for (const PaveMaterial& mat : p.Materials)
			if (ctx.World.Items && ctx.World.Items->Find(mat.Item) && PaveSurplus(ctx, mat.Item) >= mat.PerCell * p.MinCells) { use = &mat; break; }
		if (!use) return;
		// the most worn cell not paved yet, then along the most worn of its neighbours both ways
		const int n = t.Side();
		const ITribeBody* body = nullptr;
		for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body) { body = m.Body; break; }
		auto standable = [&](int index) { return !body || body->CanStandAt(t.Centre(index)); };
		int seed = -1;
		float best = p.PaveAt - 1e-4f;
		for (int k = 0; k < n * n; ++k)
			if (!t.Paved(k) && t.Wear(k) > best && standable(k)) { best = t.Wear(k); seed = k; }
		if (seed < 0) return;
		std::vector<int> chain{ seed };
		auto grow = [&](bool atBack)
		{
			while (static_cast<int>(chain.size()) < p.MaxCells)
			{
				const int from = atBack ? chain.back() : chain.front();
				const int fi = from % n, fj = from / n;
				int next = -1;
				float top = p.ExtendAt - 1e-4f;
				for (int dj = -1; dj <= 1; ++dj)
					for (int di = -1; di <= 1; ++di)
					{
						const int i = fi + di, j = fj + dj;
						if ((di == 0 && dj == 0) || i < 0 || j < 0 || i >= n || j >= n) continue;
						const int k = t.Index(i, j);
						if (t.Paved(k) || t.Wear(k) <= top || std::find(chain.begin(), chain.end(), k) != chain.end() || !standable(k)) continue;
						top = t.Wear(k);
						next = k;
					}
				if (next < 0) return;
				if (atBack) chain.push_back(next); else chain.insert(chain.begin(), next);
			}
		};
		grow(true);
		grow(false);
		if (static_cast<int>(chain.size()) < p.MinCells) return;
		// it is laid from the end nearer the camp
		if (glm::distance(t.Centre(chain.back()), ctx.Config.Economy.Camp) < glm::distance(t.Centre(chain.front()), ctx.Config.Economy.Camp)) std::reverse(chain.begin(), chain.end());
		t.Paving.Cells = std::move(chain);
		t.Paving.Item = use->Item;
		t.Paving.PerCell = use->PerCell;
		t.Paving.Since = ctx.Time;
		++t.StretchesMarked;
		char line[160];
		const glm::vec2 at = t.Centre(t.Paving.Cells.front());
		std::snprintf(line, sizeof line, "marks %zu cells of its most worn path to pave with %s, from (%.0f, %.0f)", t.Paving.Cells.size(), use->Item.c_str(), static_cast<double>(at.x), static_cast<double>(at.y));
		ctx.TrailDo->TrailNote(line);
	}

	void ClanTrails::Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& opts)
	{
		const TrailRules& r = ctx.Config.Trails;
		const TrailState& t = m_Trails;
		if (!r.Enabled || !r.Pave.Enabled || !t.Paving.Active() || !m.Body || m.Player || ctx.People.IsChild(ctx.Config.Society, m.Name)) return;
		for (const TribeMember& o : ctx.Members) if (&o != &m && !o.Dead && o.Job == "pave") return;   // one paver at a time: the stretch is laid in order
		const TrailState::Stretch& s = t.Paving;
		const int carried = m.Body->Bag().Count(s.Item);
		if (carried < s.PerCell && PaveSurplus(ctx, s.Item) < s.PerCell) return;
		const glm::vec2 at = t.Centre(s.Cells.front());
		const float bw = std::max(0.5f, ctx.Do.MemberWeight(m, "build"));   // anyone helps; a builder (or a member good at building) more
		const float reach = Falloff(glm::distance(ctx.Do.Where(m), at), 120.0f);
		const float day = ctx.Do.AgendaFactor(m.Role, "gather", ctx.Do.Hour(), ctx.Do.CurrentSeason());   // paving is work: the agenda of work
		UtilityOption o;
		o.Kind = "pave";
		o.Target = "path";
		o.Where = at;
		o.Score = r.Pave.Score * bw * reach * day;
		Factor(o, "role", bw);
		Factor(o, "distance", reach);
		if (day != 1.0f) Factor(o, "agenda", day);
		char note[128];
		std::snprintf(note, sizeof note, "the clan paves its most worn path: %zu cells left, with %s", s.Cells.size(), s.Item.c_str());
		o.Note = note;
		opts.push_back(o);
	}

	bool ClanTrails::Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o)
	{
		(void)o;
		TrailState& t = m_Trails;
		TrailState::Stretch& s = t.Paving;
		const TrailPaveRules& p = ctx.Config.Trails.Pave;
		if (!s.Active() || !m.Body) return false;
		Inventory& bag = m.Body->Bag();
		int cells = std::min(static_cast<int>(s.Cells.size()), p.CellsPerTrip);
		const int want = cells * s.PerCell - bag.Count(s.Item);
		const int moved = want > 0 ? ctx.Store.Transfer(*ctx.World.Items, bag, s.Item, std::min(want, std::max(0, PaveSurplus(ctx, s.Item)))) : 0;
		cells = std::min(cells, bag.Count(s.Item) / std::max(1, s.PerCell));
		if (cells <= 0)
		{
			if (moved > 0) bag.Transfer(*ctx.World.Items, ctx.Store, s.Item, moved);
			return false;
		}
		std::string orders;
		char step[96];
		for (int i = 0; i < cells; ++i)
		{
			const glm::vec2 c = t.Centre(s.Cells[static_cast<size_t>(i)]);
			std::snprintf(step, sizeof step, "%sgoto %.2f %.2f | wait %.1f", i ? " | " : "", static_cast<double>(c.x), static_cast<double>(c.y), static_cast<double>(p.WorkSeconds));
			orders += step;
		}
		if (!ctx.Do.Order(m, orders))
		{
			if (moved > 0) bag.Transfer(*ctx.World.Items, ctx.Store, s.Item, moved);
			return false;
		}
		m.Job = "pave";
		m.Detail = "path";
		s.Since = ctx.Time;
		++t.PaveTrips;
		if (m.Mind.Current.Kind != "pave") ctx.Do.Say(m, "carries " + std::to_string(cells * s.PerCell) + " " + s.Item + " to pave " + std::to_string(cells) + " cells of the path");
		return true;
	}

	bool ClanTrails::Finish(TribeContext& ctx, TribeMember& m, const std::string& job)
	{
		if (job != "pave") return false;
		TrailState& t = m_Trails;
		TrailState::Stretch& s = t.Paving;
		if (!s.Active() || !m.Body) return true;   // (given up while it was on its way: it keeps what it carries for the next deposit)
		Inventory& bag = m.Body->Bag();
		const int cells = std::min(static_cast<int>(s.Cells.size()), ctx.Config.Trails.Pave.CellsPerTrip);
		// how far along it got: the last cell of the trip it stands on (a failed trip stopped at the cell after it, which it cannot reach)
		const glm::vec2 pos = ctx.Do.Where(m);
		int reached = -1;
		for (int i = 0; i < cells; ++i)
			if (glm::distance(pos, t.Centre(s.Cells[static_cast<size_t>(i)])) <= 1.25f * t.Cell()) reached = i;
		const bool failed = ctx.Do.HasFailed(m);
		int done = std::min(reached + 1, bag.Count(s.Item) / std::max(1, s.PerCell));
		if (done < 0) done = 0;
		for (int i = 0; i < done; ++i)
		{
			bag.Remove(s.Item, s.PerCell);
			t.SetPaved(s.Cells[static_cast<size_t>(i)], ctx.Config.Trails);
			++t.CellsPaved;
		}
		s.Cells.erase(s.Cells.begin(), s.Cells.begin() + done);
		if (failed && !s.Cells.empty())   // the next cell could not be got to: it is left out of the stretch
		{
			ctx.Do.Say(m, "cannot get to the next cell of the path; it is left as it is");
			s.Cells.erase(s.Cells.begin());
		}
		if (done > 0)
		{
			s.Since = ctx.Time;
			ctx.Do.Practise(m, "build", "build", static_cast<float>(done));   // paving trains building
			ctx.Do.Say(m, "paves " + std::to_string(done) + " cells of the path with " + s.Item);
		}
		if (s.Cells.empty())
		{
			++t.StretchesDone;
			ctx.TrailDo->TrailNote("finishes paving a stretch of path");
			s = TrailState::Stretch();
		}
		return true;
	}

	std::string ClanTrails::Report(const TribeContext& ctx) const
	{
		const TrailRules& r = ctx.Config.Trails;
		const TrailState& t = m_Trails;
		char line[512];
		if (!t.Ready()) return std::string("trails ") + (r.Enabled ? "on" : "off") + ": no grid yet";
		float paceSum = 0.0f;
		int walkers = 0;
		for (const TribeMember& m : ctx.Members)
			if (!m.Dead && m.Body) { paceSum += Pace(ctx, ctx.Do.Where(m)); ++walkers; }
		std::snprintf(line, sizeof line,
			"trails %s: grid %dx%d of %.1f m round (%.0f, %.0f); cells: %d trail, %d worn, %d paved; most worn %.1f passes; %lld cell passes walked; "
			"members on paths now: mean pace %.2f of %d; paving: %d stretches marked, %d done, %d given up, %d trips, %d cells paved",
			r.Enabled ? "on" : "off", t.Side(), t.Side(), static_cast<double>(t.Cell()), static_cast<double>(t.Origin().x + 0.5f * static_cast<float>(t.Side()) * t.Cell()),
			static_cast<double>(t.Origin().y + 0.5f * static_cast<float>(t.Side()) * t.Cell()), t.Counts(TrailTier::Trail, r), t.Counts(TrailTier::Worn, r), t.Counts(TrailTier::Paved, r),
			static_cast<double>(t.MaxWearNow()), t.Passes, walkers ? static_cast<double>(paceSum / static_cast<float>(walkers)) : 1.0, walkers,
			t.StretchesMarked, t.StretchesDone, t.StretchesDropped, t.PaveTrips, t.CellsPaved);
		std::string s = line;
		if (t.Paving.Active())
		{
			const glm::vec2 a = t.Centre(t.Paving.Cells.front());
			std::snprintf(line, sizeof line, "\n  stretch to pave: %zu cells with %s from (%.0f, %.0f), store has %d (%d to spare)", t.Paving.Cells.size(), t.Paving.Item.c_str(),
				static_cast<double>(a.x), static_cast<double>(a.y), ctx.Store.Count(t.Paving.Item), PaveSurplus(ctx, t.Paving.Item));
			s += line;
		}
		else
			for (const PaveMaterial& mat : r.Pave.Materials)
			{
				std::snprintf(line, sizeof line, "\n  %s: store %d, to spare %d (a stretch needs %d)", mat.Item.c_str(), ctx.Store.Count(mat.Item), PaveSurplus(ctx, mat.Item), mat.PerCell * r.Pave.MinCells);
				s += line;
			}
		return s;
	}
}
