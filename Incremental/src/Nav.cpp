#include "Nav.h"
#include "IslandShape.h"
#include <algorithm>
#include <cmath>
#include <queue>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kSpacing = 2.0f;   // metres between the graph's points along a path
		constexpr float kMerge = 0.6f;     // points nearer than this are one
		constexpr float kJoin = 2.5f;      // a path's end this near another path joins it
		constexpr float kStep = 0.5f;      // the straight check's sampling
		constexpr float kMask = 0.25f;     // metres between the samples of the ground taken by solids
		constexpr float kBody = 0.3f;      // a bot's radius
		constexpr float kStepOver = 0.4f, kHead = 1.5f;
		constexpr float kGrid = 3.0f;
		constexpr float kNear = 4.0f;      // a target no point sees straight: the way ends this near it
	}

	void IslandNav::Build(const IslandDesc& desc)
	{
		m_Desc = &desc;
		m_Ground = std::make_shared<Heightmap>(BuildIslandHeightmap(desc));
		m_Taken.clear();
		BuildGraph();
	}

	void IslandNav::SetSolids(const std::vector<SolidObstacle>& solids)
	{
		if (!m_Desc || !m_Ground) return;
		const glm::vec2 lo = m_Ground->GetMin(), size = m_Ground->GetMax() - lo;
		m_TakenX = static_cast<int>(size.x / kMask) + 1;
		m_TakenZ = static_cast<int>(size.y / kMask) + 1;
		m_Taken.assign(static_cast<size_t>(m_TakenX) * static_cast<size_t>(m_TakenZ), 0);
		for (const SolidObstacle& s : solids)
		{
			const glm::vec2 ax(std::cos(s.Yaw), -std::sin(s.Yaw)), az(std::sin(s.Yaw), std::cos(s.Yaw));
			const float reach = (s.Round ? s.HalfSize.x : glm::length(s.HalfSize)) + kBody;
			const glm::ivec2 a = glm::max(glm::ivec2(glm::floor((s.Center - reach - lo) / kMask)), glm::ivec2(0));
			const glm::ivec2 b = glm::min(glm::ivec2(glm::ceil((s.Center + reach - lo) / kMask)), glm::ivec2(m_TakenX - 1, m_TakenZ - 1));
			for (int j = a.y; j <= b.y; ++j)
				for (int i = a.x; i <= b.x; ++i)
				{
					const glm::vec2 q = lo + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * kMask, d = q - s.Center;
					const glm::vec2 local(glm::dot(d, ax), glm::dot(d, az));
					const float away = s.Round ? glm::length(d) - s.HalfSize.x : glm::length(glm::max(glm::abs(local) - s.HalfSize, glm::vec2(0.0f)));
					if (away >= kBody) continue;
					const float h = m_Ground->GetHeight(q.x, q.y);
					if (s.Top > h + kStepOver && s.Bottom < h + kHead) m_Taken[static_cast<size_t>(j) * static_cast<size_t>(m_TakenX) + static_cast<size_t>(i)] = 1;
				}
		}
		BuildGraph();
	}

	bool IslandNav::InSolid(glm::vec2 at) const
	{
		if (m_Taken.empty()) return false;
		const glm::ivec2 c(glm::round((at - m_Ground->GetMin()) / kMask));
		return c.x >= 0 && c.y >= 0 && c.x < m_TakenX && c.y < m_TakenZ && m_Taken[static_cast<size_t>(c.y) * static_cast<size_t>(m_TakenX) + static_cast<size_t>(c.x)] != 0;
	}

	void IslandNav::BuildGraph()
	{
		const IslandDesc& desc = *m_Desc;
		Points.clear();
		Edges.clear();
		m_Access.clear();
		const auto add = [&](glm::vec2 w)
		{
			for (size_t i = 0; i < Points.size(); ++i)
				if (glm::length(Points[i] - w) < kMerge) return static_cast<int>(i);
			Points.push_back(w);
			Edges.emplace_back();
			return static_cast<int>(Points.size()) - 1;
		};
		// the paths, every ~2 m, and the ends of each
		std::vector<std::pair<int, int>> ends;   // (point, path)
		std::vector<std::vector<int>> pathPoints;
		for (size_t pi = 0; pi < desc.Paths.size(); ++pi)
		{
			const Path& path = desc.Paths[pi];
			std::vector<int> pts;
			for (size_t i = 0; i < path.Points.size(); ++i)
			{
				const glm::vec2 a = PlanToWorld(path.Points[i].At);
				if (i > 0)
				{
					const glm::vec2 prev = PlanToWorld(path.Points[i - 1].At);
					const int n = std::max(1, static_cast<int>(std::ceil(glm::length(a - prev) / kSpacing)));
					for (int k = 1; k < n; ++k) pts.push_back(add(prev + (a - prev) * (static_cast<float>(k) / static_cast<float>(n))));
				}
				pts.push_back(add(a));
			}
			for (size_t i = 1; i < pts.size(); ++i)
			{
				// (a rock on the edge of a path: that stretch is walked round, over the ground beside it)
				const glm::vec2 a = Points[static_cast<size_t>(pts[i - 1])], b = Points[static_cast<size_t>(pts[i])];
				bool clear = true;
				for (float t = 0.0f; t <= 1.0f && clear; t += 0.1f) clear = !InSolid(a + (b - a) * t);
				if (clear) Link(pts[i - 1], pts[i], path.Opens);
			}
			if (!pts.empty())
			{
				ends.push_back({ pts.front(), static_cast<int>(pi) });
				ends.push_back({ pts.back(), static_cast<int>(pi) });
			}
			pathPoints.push_back(std::move(pts));
		}
		// a path's end on another path joins it there
		for (const auto& [e, pi] : ends)
		{
			int best = -1;
			float bestD = kJoin;
			for (size_t pj = 0; pj < pathPoints.size(); ++pj)
			{
				if (static_cast<int>(pj) == pi) continue;
				for (int q : pathPoints[pj])
					if (q != e && glm::length(Points[static_cast<size_t>(q)] - Points[static_cast<size_t>(e)]) < bestD) { bestD = glm::length(Points[static_cast<size_t>(q)] - Points[static_cast<size_t>(e)]); best = q; }
			}
			if (best >= 0) Link(e, best, desc.Paths[static_cast<size_t>(pi)].Opens);
		}
		// the walkable ground between the paths: a grid every kGrid metres over the land, each point linked to its eight neighbours where the
		// ground between them is no steeper than the paths (the terraces, the quarry, the pines...; never down a wall or a cliff)
		const size_t pathCount = m_PathPoints = Points.size();
		glm::vec2 lo(1e9f), hi(-1e9f);
		for (const glm::vec2& c : desc.Coast) { lo = glm::min(lo, PlanToWorld(c)); hi = glm::max(hi, PlanToWorld(c)); }
		const int nx = static_cast<int>((hi.x - lo.x) / kGrid) + 1, nz = static_cast<int>((hi.y - lo.y) / kGrid) + 1;
		std::vector<int> cell(static_cast<size_t>(nx) * static_cast<size_t>(nz), -1);
		std::vector<std::string> gate;
		for (int j = 0; j < nz; ++j)
			for (int i = 0; i < nx; ++i)
			{
				const glm::vec2 w = lo + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * kGrid;
				if (!m_Ground->Contains(w.x, w.y) || m_Ground->GetHeight(w.x, w.y) < desc.SeaLevel + 0.3f || InSolid(w)) continue;
				cell[static_cast<size_t>(j) * static_cast<size_t>(nx) + static_cast<size_t>(i)] = static_cast<int>(Points.size());
				Points.push_back(w);
				Edges.emplace_back();
			}
		gate.resize(Points.size());
		for (size_t k = pathCount; k < Points.size(); ++k) gate[k] = GateAt(Points[k]);
		const auto edgeGate = [&](int a, int b) { return !gate[static_cast<size_t>(a)].empty() ? gate[static_cast<size_t>(a)] : gate[static_cast<size_t>(b)]; };
		for (int j = 0; j < nz; ++j)
			for (int i = 0; i < nx; ++i)
			{
				const int a = cell[static_cast<size_t>(j) * static_cast<size_t>(nx) + static_cast<size_t>(i)];
				if (a < 0) continue;
				for (const auto& [di, dj] : { std::pair<int, int>{ 1, 0 }, { 0, 1 }, { 1, 1 }, { -1, 1 } })
				{
					const int ii = i + di, jj = j + dj;
					if (ii < 0 || ii >= nx || jj >= nz) continue;
					const int b = cell[static_cast<size_t>(jj) * static_cast<size_t>(nx) + static_cast<size_t>(ii)];
					if (b >= 0 && Straight(Points[static_cast<size_t>(a)], Points[static_cast<size_t>(b)])) Link(a, b, edgeGate(a, b));
				}
			}
		// the paths joined to the ground beside them
		for (size_t k = 0; k < pathCount; ++k)
		{
			const glm::vec2 p = Points[k];
			const int i0 = static_cast<int>(std::floor((p.x - lo.x) / kGrid)), j0 = static_cast<int>(std::floor((p.y - lo.y) / kGrid));
			for (int j = j0 - 1; j <= j0 + 2; ++j)
				for (int i = i0 - 1; i <= i0 + 2; ++i)
				{
					if (i < 0 || j < 0 || i >= nx || j >= nz) continue;
					const int b = cell[static_cast<size_t>(j) * static_cast<size_t>(nx) + static_cast<size_t>(i)];
					if (b >= 0 && Straight(p, Points[static_cast<size_t>(b)])) Link(static_cast<int>(k), b, gate[static_cast<size_t>(b)]);
				}
		}
	}

	std::string IslandNav::GateAt(glm::vec2 w) const
	{
		// a closed zone (its hito or goal) and the rubble of a closed pass
		const glm::vec2 p = WorldToPlan(w.x, w.y);
		for (const Feature& pass : m_Desc->Passes)
			if (glm::length(p - pass.At) < 5.0f) return pass.Id;
		for (const Zone& z : m_Desc->Zones)
			if (!z.Opens.empty() && z.Inside(p) > -1.5f) return z.Opens;
		return "";
	}

	void IslandNav::Link(int a, int b, const std::string& gate)
	{
		if (a == b) return;
		for (const Edge& e : Edges[static_cast<size_t>(a)]) if (e.To == b) return;
		const float len = glm::length(Points[static_cast<size_t>(a)] - Points[static_cast<size_t>(b)]);
		Edges[static_cast<size_t>(a)].push_back({ b, len, gate });
		Edges[static_cast<size_t>(b)].push_back({ a, len, gate });
	}

	bool IslandNav::Straight(glm::vec2 a, glm::vec2 b) const
	{
		if (!m_Desc || !m_Ground) return false;
		// on the real ground every half metre: never steeper over a metre than the paths are made (maxGrade), never into the sea
		const float len = glm::length(b - a);
		const int n = std::max(2, static_cast<int>(std::ceil(len / kStep)));
		float h2 = 0.0f, h1 = 0.0f;
		for (int k = 0; k <= n; ++k)
		{
			const glm::vec2 q = a + (b - a) * (static_cast<float>(k) / static_cast<float>(n));
			const float h = m_Ground->GetHeight(q.x, q.y);
			if (h < m_Desc->SeaLevel + 0.05f) return false;
			const float step = len / static_cast<float>(n);
			if (k >= 1 && std::fabs(h - h1) > m_Desc->MaxGrade * step + 0.005f) return false;
			if (k >= 2 && std::fabs(h - h2) > m_Desc->MaxGrade * 2.0f * step + 0.005f) return false;
			h2 = h1;
			h1 = h;
		}
		// through nothing solid; out of the one it starts in or against, and up to the one that is worked, it may
		if (!m_Taken.empty())
		{
			const int m = std::max(1, static_cast<int>(std::ceil(len / kMask)));
			bool left = false, in = false;
			for (int k = 0; k <= m; ++k)
			{
				const bool taken = InSolid(a + (b - a) * (static_cast<float>(k) / static_cast<float>(m)));
				if (!taken && in) return false;   // (it went in and came out: through it)
				left = left || !taken;
				in = taken && left;
			}
		}
		return true;
	}

	int IslandNav::Access(glm::vec2 at) const
	{
		const std::pair<int, int> key{ static_cast<int>(std::lround(at.x * 4.0f)), static_cast<int>(std::lround(at.y * 4.0f)) };
		if (const auto it = m_Access.find(key); it != m_Access.end()) return it->second;
		std::vector<std::pair<float, int>> near;
		for (size_t i = 0; i < Points.size(); ++i) near.push_back({ glm::length(Points[i] - at), static_cast<int>(i) });
		std::sort(near.begin(), near.end());
		int found = -1;
		for (size_t i = 0; i < near.size() && near[i].first < 60.0f; ++i)
			if (!Edges[static_cast<size_t>(near[i].second)].empty() && (near[i].first < 0.05f || Straight(at, Points[static_cast<size_t>(near[i].second)]))) { found = near[i].second; break; }
		m_Access[key] = found;
		return found;
	}

	bool IslandNav::GatesOpen(glm::vec2 a, glm::vec2 b, const GateFn& open) const
	{
		if (!m_Desc) return false;
		const int n = std::max(1, static_cast<int>(std::ceil(glm::length(b - a) / kStep)));
		std::string last;   // (consecutive samples share their gate: asked once)
		for (int k = 0; k <= n; ++k)
		{
			const std::string g = GateAt(a + (b - a) * (static_cast<float>(k) / static_cast<float>(n)));
			if (g.empty() || g == last) continue;
			if (!(open && open(g))) return false;
			last = g;
		}
		return true;
	}

	int IslandNav::AccessOpen(glm::vec2 at, const GateFn& open) const
	{
		std::vector<std::pair<float, int>> near;
		for (size_t i = 0; i < Points.size(); ++i) near.push_back({ glm::length(Points[i] - at), static_cast<int>(i) });
		std::sort(near.begin(), near.end());
		for (size_t i = 0; i < near.size() && near[i].first < 60.0f; ++i)
		{
			const glm::vec2 p = Points[static_cast<size_t>(near[i].second)];
			if ((near[i].first < 0.05f || Straight(at, p)) && GatesOpen(at, p, open)) return near[i].second;
		}
		return -1;
	}

	std::vector<float> IslandNav::Distances(glm::vec2 from, const GateFn& open, int* access) const
	{
		std::vector<float> dist(Points.size(), 1e9f);
		const int a = Access(from);
		if (access) *access = a;
		if (a < 0) return dist;
		using Item = std::pair<float, int>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> heap;
		dist[static_cast<size_t>(a)] = glm::length(Points[static_cast<size_t>(a)] - from);
		heap.push({ dist[static_cast<size_t>(a)], a });
		while (!heap.empty())
		{
			const auto [d, i] = heap.top();
			heap.pop();
			if (d > dist[static_cast<size_t>(i)]) continue;
			for (const Edge& e : Edges[static_cast<size_t>(i)])
			{
				if (!e.Gate.empty() && !(open && open(e.Gate))) continue;
				const float nd = d + e.Length;
				if (nd < dist[static_cast<size_t>(e.To)]) { dist[static_cast<size_t>(e.To)] = nd; heap.push({ nd, e.To }); }
			}
		}
		return dist;
	}

	float IslandNav::Via(const std::vector<float>& dist, glm::vec2 to) const
	{
		const int b = Access(to);
		if (b < 0 || dist[static_cast<size_t>(b)] >= 1e8f) return 1e9f;
		return dist[static_cast<size_t>(b)] + glm::length(Points[static_cast<size_t>(b)] - to);
	}

	std::vector<int> IslandNav::ShortestPath(int from, int to, const GateFn& open) const
	{
		std::vector<float> dist(Points.size(), 1e9f);
		std::vector<int> prev(Points.size(), -1);
		using Item = std::pair<float, int>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> heap;
		dist[static_cast<size_t>(from)] = 0.0f;
		heap.push({ 0.0f, from });
		while (!heap.empty())
		{
			const auto [d, i] = heap.top();
			heap.pop();
			if (i == to) break;
			if (d > dist[static_cast<size_t>(i)]) continue;
			for (const Edge& e : Edges[static_cast<size_t>(i)])
			{
				if (!e.Gate.empty() && !(open && open(e.Gate))) continue;
				const float nd = d + e.Length;
				if (nd < dist[static_cast<size_t>(e.To)]) { dist[static_cast<size_t>(e.To)] = nd; prev[static_cast<size_t>(e.To)] = i; heap.push({ nd, e.To }); }
			}
		}
		std::vector<int> path;
		if (dist[static_cast<size_t>(to)] >= 1e8f) return path;
		for (int i = to; i >= 0; i = prev[static_cast<size_t>(i)]) path.push_back(i);
		std::reverse(path.begin(), path.end());
		return path;
	}

	bool IslandNav::Route(glm::vec2 from, glm::vec2 to, const GateFn& open, std::vector<glm::vec2>& route, float* length) const
	{
		route.clear();
		if (length) *length = 0.0f;
		if (glm::length(to - from) < 0.05f) { route.push_back(to); return true; }
		// one flat zone: straight there, unless the stretch crosses a closed gate (a pass's rubble, a zone not open yet: 2026-12-22, a bot by a
		// closed pass walked straight through it)
		if (glm::length(to - from) < 30.0f && Straight(from, to) && GatesOpen(from, to, open))
		{
			route.push_back(to);
			if (length) *length = glm::length(to - from);
			return true;
		}
		int a = Access(from);
		int b = Access(to);
		// the nearest point reached straight may lie beyond a closed gate: then the nearest one this side of it
		if (a >= 0 && !GatesOpen(from, Points[static_cast<size_t>(a)], open)) a = AccessOpen(from, open);
		if (b >= 0 && !GatesOpen(Points[static_cast<size_t>(b)], to, open)) b = AccessOpen(to, open);
		bool short_ = false;   // the target stands on a slope (a chute's mouth on the ledge's edge): the way ends at the nearest point beside it
		if (b < 0)
		{
			float best = kNear;
			for (size_t i = 0; i < Points.size(); ++i)
				if (glm::length(Points[i] - to) < best) { best = glm::length(Points[i] - to); b = static_cast<int>(i); }
			short_ = true;
		}
		if (a < 0 || b < 0) return false;
		const std::vector<int> path = ShortestPath(a, b, open);
		if (path.empty()) return false;
		glm::vec2 at = from;
		float total = 0.0f;
		for (int i : path)
		{
			const glm::vec2 p = Points[static_cast<size_t>(i)];
			if (glm::length(p - at) < 0.05f) continue;
			total += glm::length(p - at);
			route.push_back(p);
			at = p;
		}
		if (!short_)
		{
			total += glm::length(to - at);
			route.push_back(to);
		}
		else if (route.empty()) route.push_back(at);
		if (length) *length = total;
		return true;
	}
}
