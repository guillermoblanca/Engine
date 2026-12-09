#include "GB/Game/WorldLab.h"
#include "GB/Core/Seed.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace GB
{
	namespace
	{
		constexpr float kTwoPi = 6.28318530718f;
		constexpr float kPlantDays = 30.0f, kGameDays = 150.0f, kFishDays = 120.0f, kWoodDays = 1500.0f;

		// A uniform number in [0, 1) from the seed and three keys: every draw of the laboratory is a pure function of where and when it is.
		float Uniform(uint64_t seed, uint64_t a, uint64_t b, uint64_t c)
		{
			const uint64_t h = SplitMix64(SplitMix64(SplitMix64(seed ^ a) ^ b) ^ c);
			return static_cast<float>(h >> 40) / static_cast<float>(1ull << 24);
		}

		float Mean(const SeasonValues& v) { return (v[0] + v[1] + v[2] + v[3]) * 0.25f; }

		uint64_t PairKey(int a, int b)
		{
			const uint64_t lo = static_cast<uint64_t>(std::min(a, b)), hi = static_cast<uint64_t>(std::max(a, b));
			return (lo << 32) | hi;
		}

		void Fnv(uint64_t& h, const void* data, size_t bytes)
		{
			const auto* p = static_cast<const unsigned char*>(data);
			for (size_t k = 0; k < bytes; ++k) { h ^= p[k]; h *= 1099511628211ull; }
		}
	}

	WorldLab::WorldLab(const WorldSummary& world, const WorldBiomeCatalog& catalog, const WorldLabParams& params)
		: m_World(world), m_Catalog(catalog), m_Params(params)
	{
		const size_t nb = catalog.Biomes.size();
		m_SatSum.assign(nb, 0.0);
		m_SatCount.assign(nb, 0);
		m_Fights.assign(nb, 0);
		m_TradesBy.assign(nb, 0);
		m_MovesBy.assign(nb, 0);
		m_TribeSteps.assign(nb, 0.0);

		Aggregate();
		// the cells' stocks: a cell no tribe has touched is full (Full); it is copied out the first time a tribe gathers there (Touch) and only
		// the touched ones regrow, step by step
		m_Stocks.assign(static_cast<size_t>(m_N) * m_N, Stock{});
		m_IsTouched.assign(static_cast<size_t>(m_N) * m_N, 0);

		const float cell = m_Cell;
		const int reach = static_cast<int>(std::ceil(m_Params.MaxForageRadius / cell));
		for (int dj = -reach; dj <= reach; ++dj)
			for (int di = -reach; di <= reach; ++di)
			{
				const float d = std::sqrt(static_cast<float>(di * di + dj * dj)) * cell;
				if (d <= m_Params.MaxForageRadius) m_Offsets.push_back({ di, dj, d });
			}
		std::stable_sort(m_Offsets.begin(), m_Offsets.end(), [](const Offset& a, const Offset& b) { return a.Distance < b.Distance; });
		Place();
		RecordYear();
	}

	// The tribes' grid: GridScale x GridScale cells of the summary in one (about ForageCell metres), what a camp and a day's gathering are
	// counted in. Yields add up; the climate is the mean of the land; the biome is the commonest; a cell under water for the most part is water.
	void WorldLab::Aggregate()
	{
		const uint32_t k = std::max(1u, static_cast<uint32_t>(std::lround(m_Params.ForageCell / m_World.Cell())));
		m_Scale = k;
		m_N = m_World.N() / k;
		m_Cell = m_World.Cell() * static_cast<float>(k);
		const size_t nb = m_Catalog.Biomes.size();
		m_Grid.assign(static_cast<size_t>(m_N) * m_N, SummaryCell{});
		std::vector<int> counts(nb + 1);
		for (uint32_t gj = 0; gj < m_N; ++gj)
			for (uint32_t gi = 0; gi < m_N; ++gi)
			{
				SummaryCell& g = m_Grid[Index(gi, gj)];
				std::fill(counts.begin(), counts.end(), 0);
				int land = 0, lakes = 0;
				bool river = false;
				float fresh = 1e30f;
				for (uint32_t dj = 0; dj < k; ++dj)
					for (uint32_t di = 0; di < k; ++di)
					{
						const SummaryCell& c = m_World.At(gi * k + di, gj * k + dj);
						if (!c.Land()) { lakes += c.Water == WorldWater::Lake ? 1 : 0; continue; }
						++land;
						++counts[c.Biome < nb ? c.Biome : nb];
						river = river || c.Water == WorldWater::River;
						fresh = std::min(fresh, c.FreshWater);
						g.Height += c.Height;
						g.Temperature += c.Temperature;
						g.SeasonAmplitude += c.SeasonAmplitude;
						g.Precipitation += c.Precipitation;
						g.Travel += c.Travel;
						for (size_t r = 0; r < kWorldResourceCount; ++r)
							for (size_t q = 0; q < kWorldSeasonCount; ++q) g.Yield[r][q] += c.Yield[r][q];
					}
				const float inv = land > 0 ? 1.0f / static_cast<float>(land) : 0.0f;
				g.Height *= inv; g.Temperature *= inv; g.SeasonAmplitude *= inv; g.Precipitation *= inv;
				if (land * 3 < static_cast<int>(k * k))
				{
					// mostly water: not a camp, not a crossing (what land it has still feeds the cells beside it through their shores)
					g.Travel = 0.0f;
					g.Water = lakes > 0 ? WorldWater::Lake : WorldWater::Ocean;
					g.Biome = g.Biome2 = kNoBiome;
					for (auto& r : g.Yield) r.fill(0.0f);
					continue;
				}
				g.Travel *= inv;
				g.FreshWater = fresh;
				g.Water = river ? WorldWater::River : WorldWater::None;
				int b1 = -1, b2 = -1;
				for (size_t b = 0; b < nb; ++b)
				{
					if (counts[b] == 0) continue;
					if (b1 < 0 || counts[b] > counts[static_cast<size_t>(b1)]) { b2 = b1; b1 = static_cast<int>(b); }
					else if (b2 < 0 || counts[b] > counts[static_cast<size_t>(b2)]) b2 = static_cast<int>(b);
				}
				g.Biome = b1 >= 0 ? static_cast<uint8_t>(b1) : kNoBiome;
				g.Biome2 = b2 >= 0 ? static_cast<uint8_t>(b2) : g.Biome;
				const int c1 = b1 >= 0 ? counts[static_cast<size_t>(b1)] : 1, c2 = b2 >= 0 ? counts[static_cast<size_t>(b2)] : 0;
				g.BiomeWeight = static_cast<uint8_t>(std::lround(255.0f * static_cast<float>(c1) / static_cast<float>(c1 + c2)));
			}
	}

	WorldLab::Stock WorldLab::Full(const SummaryCell& c, int season)
	{
		Stock s;
		s.Plants = c.Yield[static_cast<size_t>(WorldResource::Plants)][static_cast<size_t>(season)] * kPlantDays;
		s.Game = Mean(c.Yield[static_cast<size_t>(WorldResource::Game)]) * kGameDays;
		s.Fish = Mean(c.Yield[static_cast<size_t>(WorldResource::Fish)]) * kFishDays;
		s.Wood = c.Yield[static_cast<size_t>(WorldResource::Wood)][0] * kWoodDays;
		return s;
	}

	WorldLab::Stock& WorldLab::Touch(size_t k)
	{
		if (!m_IsTouched[k])
		{
			m_IsTouched[k] = 1;
			m_Stocks[k] = Full(m_Grid[k], Season());
			m_Touched.push_back(static_cast<uint32_t>(k));
		}
		return m_Stocks[k];
	}

	WorldLab::Stock WorldLab::Peek(size_t k) const
	{
		return m_IsTouched[k] ? m_Stocks[k] : Full(m_Grid[k], Season());
	}

	int WorldLab::Season() const
	{
		const int day = (m_Step * m_Params.StepDays) % 365;
		return std::min(3, static_cast<int>(static_cast<float>(day) / 91.25f));
	}

	float WorldLab::ForageRadius(float people) const
	{
		return std::clamp(m_Params.ForageRadius * std::sqrt(std::max(people, 1.0f) / m_Params.StartPopulation), 3000.0f, m_Params.MaxForageRadius);
	}

	int WorldLab::AliveCount() const
	{
		int n = 0;
		for (const LabTribe& t : m_Tribes) n += t.Alive() ? 1 : 0;
		return n;
	}

	float WorldLab::People() const
	{
		float p = 0.0f;
		for (const LabTribe& t : m_Tribes)
			if (t.Alive()) p += t.Population;
		return p;
	}

	// ---------------------------------------------------------------------------------------------------------------------------------------
	// The first tribes: every biome with room gets MinPerBiome, the rest go by what each biome can feed; inside a biome, places with water
	// and food, drawn by the seed, at least MinSpacing apart (less if the biome is too small for that).
	void WorldLab::Place()
	{
		// A cell of the tribes' grid is a place for a biome where a third of its land, or more, is of that biome (measured on the summary's
		// finer cells, so the narrow biomes -- a wetland along a river, a mangrove on a coast -- still have places), it has water near, and
		// the biome feeds people at all (a glacier does not).
		const size_t nb = m_Catalog.Biomes.size();
		std::vector<std::vector<uint32_t>> candidates(nb);
		std::vector<double> capacity(nb, 0.0), area(nb, 0.0), meanFood(nb, 0.0);
		std::vector<int> cells(nb, 0);
		std::vector<bool> habitable(nb);
		for (size_t b = 0; b < nb; ++b)
		{
			const WorldBiomeDef& d = m_Catalog.Biomes[b];
			habitable[b] = Mean(d.Plants) + Mean(d.Game) >= 0.05f;
		}
		for (uint32_t j = 0; j < m_World.N(); ++j)
			for (uint32_t i = 0; i < m_World.N(); ++i)
			{
				const SummaryCell& c = m_World.At(i, j);
				if (c.Land() && c.Biome < nb) area[c.Biome] += m_World.CellArea();
			}
		std::vector<int> share(nb);
		const int k = static_cast<int>(m_Scale);
		auto shares = [&](uint32_t gi, uint32_t gj, int& land)
		{
			std::fill(share.begin(), share.end(), 0);
			land = 0;
			for (int dj = 0; dj < k; ++dj)
				for (int di = 0; di < k; ++di)
				{
					const SummaryCell& c = m_World.At(gi * m_Scale + static_cast<uint32_t>(di), gj * m_Scale + static_cast<uint32_t>(dj));
					if (!c.Land() || c.Biome >= nb) continue;
					++land;
					++share[c.Biome];
				}
		};
		for (int pass = 0; pass < 2; ++pass)
		{
			if (pass == 1)
				for (size_t b = 0; b < nb; ++b) meanFood[b] = cells[b] > 0 ? meanFood[b] / cells[b] : 0.0;
			for (uint32_t j = 0; j < m_N; ++j)
				for (uint32_t i = 0; i < m_N; ++i)
				{
					const SummaryCell& g = GridAt(i, j);
					if (!g.Land() || (g.FreshWater > 3000.0f && g.Precipitation < 600.0f)) continue;
					int land = 0;
					shares(i, j, land);
					for (size_t b = 0; b < nb; ++b)
					{
						if (!habitable[b] || land == 0 || share[b] * 3 < land) continue;
						if (pass == 0) { meanFood[b] += g.MeanFood(); ++cells[b]; continue; }
						if (g.MeanFood() < 0.5 * meanFood[b]) continue;
						candidates[b].push_back(static_cast<uint32_t>(Index(i, j)));
						capacity[b] += g.MeanFood() * share[b] / land;
					}
				}
		}

		// the quotas
		std::vector<int> quota(nb, 0);
		int given = 0;
		for (size_t b = 0; b < nb; ++b)
			if (area[b] >= m_Params.MinBiomeArea && !candidates[b].empty()) { quota[b] = m_Params.MinPerBiome; given += quota[b]; }
		const double totalCap = std::accumulate(capacity.begin(), capacity.end(), 0.0);
		const int rest = std::max(0, m_Params.Tribes - given);
		if (totalCap > 0.0 && rest > 0)
		{
			std::vector<std::pair<double, size_t>> fractions;
			int handed = 0;
			for (size_t b = 0; b < nb; ++b)
			{
				const double exact = rest * capacity[b] / totalCap;
				quota[b] += static_cast<int>(exact);
				handed += static_cast<int>(exact);
				fractions.push_back({ exact - std::floor(exact), b });
			}
			std::stable_sort(fractions.begin(), fractions.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
			for (size_t f = 0; handed < rest && f < fractions.size(); ++f, ++handed) ++quota[fractions[f].second];
		}

		// rare biomes first, so their few good places are not taken by the spacing of their neighbours
		std::vector<size_t> order(nb);
		std::iota(order.begin(), order.end(), size_t{ 0 });
		std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return candidates[a].size() < candidates[b].size(); });
		const float cell = m_Cell;
		for (const size_t b : order)
		{
			std::vector<uint32_t>& list = candidates[b];
			std::vector<std::pair<uint64_t, uint32_t>> keyed;
			keyed.reserve(list.size());
			for (const uint32_t spot : list) keyed.push_back({ DeriveSeed(m_Params.Seed, "world_lab_place", spot), spot });
			std::sort(keyed.begin(), keyed.end());
			int placed = 0;
			float spacing = m_Params.MinSpacing;
			for (int round = 0; round < 4 && placed < quota[b]; ++round, spacing *= 0.7f)
				for (const auto& [key, spot] : keyed)
				{
					if (placed >= quota[b]) break;
					const uint32_t i = spot % m_N, j = spot / m_N;
					bool clear = true;
					for (const LabTribe& t : m_Tribes)
					{
						const float dx = (static_cast<float>(t.I) - static_cast<float>(i)) * cell, dz = (static_cast<float>(t.J) - static_cast<float>(j)) * cell;
						if (dx * dx + dz * dz < spacing * spacing) { clear = false; break; }
					}
					if (!clear) continue;
					LabTribe t;
					t.Id = static_cast<int>(m_Tribes.size());
					t.I = i; t.J = j;
					t.Population = std::round(m_Params.StartPopulation * (0.8f + 0.4f * Uniform(m_Params.Seed, 11, spot, 0)));
					t.FirstPopulation = t.Population;
					t.Stores = t.Population * 10.0f;
					t.Lineage = t.Biome = static_cast<uint8_t>(b);
					m_Tribes.push_back(t);
					++placed;
				}
		}
	}

	// ---------------------------------------------------------------------------------------------------------------------------------------
	void WorldLab::Regrow()
	{
		const int s = Season();
		const float dt = static_cast<float>(m_Params.StepDays);
		for (const uint32_t k : m_Touched)
		{
			const SummaryCell& c = m_Grid[k];
			Stock& st = m_Stocks[k];
			const SeasonValues& p = c.Yield[static_cast<size_t>(WorldResource::Plants)];
			const float kp = p[static_cast<size_t>(s)] * kPlantDays;
			st.Plants = std::min(kp, st.Plants + p[static_cast<size_t>(s)] * dt);
			auto animals = [&](float& stock, const SeasonValues& y, float days)
			{
				const float mean = Mean(y);
				if (mean <= 0.0f) return;
				const float cap = mean * days, r = 4.0f / days;
				const float season = y[static_cast<size_t>(s)] / mean;
				stock = std::min(cap, stock + r * stock * (1.0f - stock / cap) * dt * season + 0.01f * cap);
			};
			animals(st.Game, c.Yield[static_cast<size_t>(WorldResource::Game)], kGameDays);
			animals(st.Fish, c.Yield[static_cast<size_t>(WorldResource::Fish)], kFishDays);
			const float w = c.Yield[static_cast<size_t>(WorldResource::Wood)][0];
			st.Wood = std::min(w * kWoodDays, st.Wood + w * dt);
		}
	}

	void WorldLab::Gather(LabTribe& t)
	{
		const float dt = static_cast<float>(m_Params.StepDays);
		const int s = Season();
		const SummaryCell& camp = GridAt(t.I, t.J);
		const float need = t.Population * dt;
		const float coldness = std::clamp((8.0f - camp.SeasonTemperature(s)) / 18.0f, 0.0f, 1.5f);
		const float fuelNeed = t.Population * dt * coldness * 0.5f;
		// Cold lands keep more and it spoils less (meat caches in the frost); the tribe gathers its need plus what its store lacks, at most
		// 60% more than its need in a step.
		const float winterT = camp.SeasonTemperature(3);
		const float storeDays = std::min(150.0f, m_Params.StoreDays + 4.0f * std::max(0.0f, -winterT));
		const float decay = m_Params.StoreDecay * (winterT < 0.0f ? 0.5f : 1.0f);
		const float room = std::max(0.0f, t.Population * storeDays - t.Stores);
		const float want = need + std::min(room, need * 0.6f);
		// It fills its store over its usual ground (which grows with its people); only for what it needs to eat does it walk farther, to
		// MaxForageRadius, for less
		const float usual = ForageRadius(t.Population);
		float got = 0.0f, fuel = 0.0f;
		for (const Offset& o : m_Offsets)
		{
			if (got >= want && fuel >= fuelNeed) break;
			if (o.Distance > usual && got >= need && fuel >= fuelNeed) break;
			const int ii = static_cast<int>(t.I) + o.Di, jj = static_cast<int>(t.J) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			const SummaryCell& c = m_Grid[Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj))];
			if (!c.Land()) continue;
			Stock& st = Touch(Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj)));
			const float e = std::clamp((1.0f - 0.5f * o.Distance / m_Params.MaxForageRadius) / std::sqrt(c.Travel), 0.25f, 1.0f);
			if (got < (o.Distance > usual ? need : want))
			{
				// Plants are the season's: half of what stands can be picked. Game and fish are hunted down to PreyFloor of what the cell
				// holds at most and no further (a hunter moves on when the returns fall: the herds and the shoals are kept near their most
				// productive size, and give their yield year after year).
				const float floor = m_Params.PreyFloor;
				const float plants = 0.5f * st.Plants;
				const float game = std::max(0.0f, st.Game - floor * Mean(c.Yield[static_cast<size_t>(WorldResource::Game)]) * kGameDays);
				const float fish = std::max(0.0f, st.Fish - floor * Mean(c.Yield[static_cast<size_t>(WorldResource::Fish)]) * kFishDays);
				const float avail = plants + game + fish;
				if (avail > 0.0f)
				{
					const float take = std::min(avail, ((o.Distance > usual ? need : want) - got) / e);
					const float f = take / avail;
					st.Plants -= plants * f; st.Game -= game * f; st.Fish -= fish * f;
					got += take * e;
				}
			}
			if (fuel < fuelNeed && st.Wood > 0.0f)
			{
				const float take = std::min(0.5f * st.Wood, (fuelNeed - fuel) / e);
				st.Wood -= take;
				fuel += take * e;
			}
		}
		const bool thirsty = camp.FreshWater > ForageRadius(t.Population) && camp.Precipitation < 500.0f;
		const float total = got + t.Stores;
		const float eaten = std::min(need, total);
		t.Stores = std::min(t.Population * storeDays, total - eaten) * (1.0f - decay);
		const float sat = need > 0.0f ? (eaten / need) * (thirsty ? 0.7f : 1.0f) : 1.0f;
		const float warmth = fuelNeed > 0.0f ? std::min(1.0f, fuel / fuelNeed) : 1.0f;
		const float years = dt / 365.0f;
		// Births follow how well the tribe ate over the last year (a lean spring does not stop them); deaths come with real hunger (below
		// 80% of the need: a little less food is thinner people, not dead ones) and with the cold without firewood.
		const float yearWeight = std::min(1.0f, dt / 365.0f * 1.5f);
		t.YearSatisfaction = (1.0f - yearWeight) * t.YearSatisfaction + yearWeight * sat;
		const float hunger = std::max(0.0f, 0.8f - sat) / 0.8f;
		const float births = t.Population * m_Params.BirthRate * years * t.YearSatisfaction * t.YearSatisfaction;
		const float deaths = t.Population * years *
			(m_Params.DeathRate + m_Params.Starvation * hunger * hunger + m_Params.Cold * (1.0f - warmth) * std::min(coldness, 1.0f));
		t.Population = std::max(0.0f, t.Population + births - deaths);
		t.Satisfaction = 0.7f * t.Satisfaction + 0.3f * sat;
	}

	// ---------------------------------------------------------------------------------------------------------------------------------------
	// Neighbours: two tribes whose gathering grounds overlap meet every step. Hunger and old grudges make them fight (the loser loses people
	// and half its store, and goes); full bellies make them trade, and a friend in plenty gives to a friend in want.
	void WorldLab::Meet()
	{
		const float cell = m_Cell;
		const float bucket = 2.0f * m_Params.MaxForageRadius;
		const int nbk = std::max(1, static_cast<int>(std::ceil(static_cast<float>(m_N) * cell / bucket)));
		std::vector<std::vector<int>> grid(static_cast<size_t>(nbk) * nbk);
		auto bucketOf = [&](const LabTribe& t, int& bx, int& bz)
		{
			bx = std::min(nbk - 1, static_cast<int>(static_cast<float>(t.I) * cell / bucket));
			bz = std::min(nbk - 1, static_cast<int>(static_cast<float>(t.J) * cell / bucket));
		};
		for (size_t k = 0; k < m_Tribes.size(); ++k)
		{
			if (!m_Tribes[k].Alive()) continue;
			int bx, bz;
			bucketOf(m_Tribes[k], bx, bz);
			grid[static_cast<size_t>(bz) * nbk + static_cast<size_t>(bx)].push_back(static_cast<int>(k));
		}
		const size_t nb = m_Catalog.Biomes.size();
		for (size_t ka = 0; ka < m_Tribes.size(); ++ka)
		{
			LabTribe& a = m_Tribes[ka];
			if (!a.Alive()) continue;
			int bx, bz;
			bucketOf(a, bx, bz);
			for (int dz = -1; dz <= 1; ++dz)
				for (int dx = -1; dx <= 1; ++dx)
				{
					const int x = bx + dx, z = bz + dz;
					if (x < 0 || z < 0 || x >= nbk || z >= nbk) continue;
					for (const int kb : grid[static_cast<size_t>(z) * nbk + static_cast<size_t>(x)])
					{
						if (kb <= static_cast<int>(ka)) continue;
						LabTribe& b = m_Tribes[static_cast<size_t>(kb)];
						const float ddx = (static_cast<float>(a.I) - static_cast<float>(b.I)) * cell, ddz = (static_cast<float>(a.J) - static_cast<float>(b.J)) * cell;
						const float reach = 0.8f * (ForageRadius(a.Population) + ForageRadius(b.Population));
						if (ddx * ddx + ddz * ddz > reach * reach) continue;
						const uint64_t key = PairKey(a.Id, b.Id);
						float& rel = m_Relations[key];
						const float tension = 1.0f - std::min(a.Satisfaction, b.Satisfaction);
						float p = m_Params.ConflictBase + m_Params.ConflictHunger * tension * tension;
						p *= (1.0f - 0.6f * std::max(rel, 0.0f)) * (1.0f + std::max(-rel, 0.0f));
						if (Uniform(m_Params.Seed, static_cast<uint64_t>(m_Step), key, 1) < p)
						{
							const float sa = a.Population * (0.75f + 0.5f * Uniform(m_Params.Seed, static_cast<uint64_t>(m_Step), key, 2));
							const float sb = b.Population * (0.75f + 0.5f * Uniform(m_Params.Seed, static_cast<uint64_t>(m_Step), key, 3));
							LabTribe& win = sa >= sb ? a : b;
							LabTribe& lose = sa >= sb ? b : a;
							lose.Population *= 0.93f;
							win.Population *= 0.98f;
							win.Stores += 0.5f * lose.Stores;
							lose.Stores *= 0.5f;
							lose.Satisfaction = std::min(lose.Satisfaction, 0.5f);   // it goes
							lose.Cooldown = 0;
							++win.Fought; ++lose.Fought; ++win.Won;
							rel = std::max(-1.0f, rel - 0.35f);
							if (a.Lineage < nb) ++m_Fights[a.Lineage];
							if (b.Lineage < nb) ++m_Fights[b.Lineage];
						}
						else if (std::min(a.Satisfaction, b.Satisfaction) > 0.85f && Uniform(m_Params.Seed, static_cast<uint64_t>(m_Step), key, 4) < m_Params.TradeChance)
						{
							rel = std::min(1.0f, rel + 0.02f);
							++a.Trades; ++b.Trades;
							if (a.Lineage < nb) ++m_TradesBy[a.Lineage];
							if (b.Lineage < nb) ++m_TradesBy[b.Lineage];
						}
						else if (rel > 0.1f)
						{
							LabTribe& rich = a.Satisfaction > b.Satisfaction ? a : b;
							LabTribe& poor = a.Satisfaction > b.Satisfaction ? b : a;
							if (rich.Satisfaction > 0.95f && poor.Satisfaction < 0.7f)
							{
								const float gift = 0.2f * rich.Stores;
								rich.Stores -= gift;
								poor.Stores += gift;
								rel = std::min(1.0f, rel + 0.05f);
							}
						}
					}
				}
		}
	}

	// ---------------------------------------------------------------------------------------------------------------------------------------
	float WorldLab::CampScore(uint32_t i, uint32_t j, int self) const
	{
		const SummaryCell& camp = GridAt(i, j);
		if (!camp.Land() || (camp.FreshWater > 4000.0f && camp.Precipitation < 500.0f)) return 0.0f;
		const float cell = m_Cell;
		const float radius = m_Params.ForageRadius * 1.2f;
		float food = 0.0f;
		for (const Offset& o : m_Offsets)
		{
			if (o.Distance > radius) break;
			const int ii = static_cast<int>(i) + o.Di, jj = static_cast<int>(j) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			const SummaryCell& c = m_Grid[Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj))];
			if (!c.Land()) continue;
			const Stock st = Peek(Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj)));
			food += (st.Plants + st.Game + st.Fish + c.MeanFood() * 20.0f) / std::sqrt(c.Travel);
		}
		float crowd = 0.0f;
		const float near2 = 10000.0f * 10000.0f;
		for (const LabTribe& t : m_Tribes)
		{
			if (!t.Alive() || t.Id == self) continue;
			const float dx = (static_cast<float>(t.I) - static_cast<float>(i)) * cell, dz = (static_cast<float>(t.J) - static_cast<float>(j)) * cell;
			if (dx * dx + dz * dz < near2) crowd += t.Population;
		}
		return food / (1.0f + crowd / 50.0f);
	}

	bool WorldLab::Reachable(uint32_t i0, uint32_t j0, uint32_t i1, uint32_t j1) const
	{
		const int steps = std::max(std::abs(static_cast<int>(i1) - static_cast<int>(i0)), std::abs(static_cast<int>(j1) - static_cast<int>(j0)));
		for (int s = 1; s <= steps; ++s)
		{
			const float f = static_cast<float>(s) / static_cast<float>(steps);
			const uint32_t i = static_cast<uint32_t>(std::lround(static_cast<float>(i0) + f * (static_cast<float>(i1) - static_cast<float>(i0))));
			const uint32_t j = static_cast<uint32_t>(std::lround(static_cast<float>(j0) + f * (static_cast<float>(j1) - static_cast<float>(j0))));
			if (!m_Grid[Index(i, j)].Land()) return false;
		}
		return true;
	}

	bool WorldLab::FindCamp(const LabTribe& t, float minRange, float maxRange, uint64_t salt, uint32_t& outI, uint32_t& outJ, float& outScore) const
	{
		const float cell = m_Cell;
		outScore = 0.0f;
		bool found = false;
		for (int k = 0; k < 16; ++k)
		{
			const float a = kTwoPi * (static_cast<float>(k) + Uniform(m_Params.Seed, static_cast<uint64_t>(m_Step), static_cast<uint64_t>(t.Id) * 64 + static_cast<uint64_t>(k), salt)) / 16.0f;
			const float d = minRange + (maxRange - minRange) * Uniform(m_Params.Seed, static_cast<uint64_t>(m_Step), static_cast<uint64_t>(t.Id) * 64 + static_cast<uint64_t>(k), salt + 1);
			const int i = static_cast<int>(t.I) + static_cast<int>(std::lround(std::cos(a) * d / cell));
			const int j = static_cast<int>(t.J) + static_cast<int>(std::lround(std::sin(a) * d / cell));
			if (i < 0 || j < 0 || i >= static_cast<int>(m_N) || j >= static_cast<int>(m_N)) continue;
			const float score = CampScore(static_cast<uint32_t>(i), static_cast<uint32_t>(j), t.Id);
			if (score <= outScore || !Reachable(t.I, t.J, static_cast<uint32_t>(i), static_cast<uint32_t>(j))) continue;
			outScore = score;
			outI = static_cast<uint32_t>(i);
			outJ = static_cast<uint32_t>(j);
			found = true;
		}
		return found;
	}

	void WorldLab::MoveOrSplit(LabTribe& t)
	{
		const size_t nb = m_Catalog.Biomes.size();
		if (t.Cooldown > 0) --t.Cooldown;
		else if (t.Satisfaction < m_Params.MigrateBelow)
		{
			uint32_t i = 0, j = 0;
			float score = 0.0f;
			if (FindCamp(t, 6000.0f, m_Params.MigrateRange, 100, i, j, score) && score > 1.25f * CampScore(t.I, t.J, t.Id))
			{
				t.I = i; t.J = j;
				t.Stores *= 0.6f;
				t.Population *= 0.98f;
				++t.Migrations;
				if (t.Lineage < nb) ++m_MovesBy[t.Lineage];
				t.Cooldown = 6;
			}
			else t.Cooldown = 3;
		}
		if (t.Population >= m_Params.FissionAt && static_cast<int>(m_Tribes.size()) < m_Params.MaxTribes)
		{
			uint32_t i = 0, j = 0;
			float score = 0.0f;
			if (FindCamp(t, 9000.0f, 25000.0f, 200, i, j, score))
			{
				LabTribe d;
				d.Id = static_cast<int>(m_Tribes.size());
				d.Parent = t.Id;
				d.I = i; d.J = j;
				d.Population = d.FirstPopulation = 0.4f * t.Population;
				d.Stores = 0.3f * t.Stores;
				d.Satisfaction = t.Satisfaction;
				d.Lineage = t.Lineage;
				d.Biome = GridAt(i, j).Biome;
				d.Born = m_Step;
				d.Cooldown = 6;
				t.Population *= 0.6f;
				t.Stores *= 0.7f;
				++t.Daughters;
				m_Tribes.push_back(d);   // (t may move: the caller does not use it after this)
			}
		}
	}

	// ---------------------------------------------------------------------------------------------------------------------------------------
	float WorldLab::MeanSatisfaction() const
	{
		double sum = 0.0;
		int n = 0;
		for (const LabTribe& t : m_Tribes)
			if (t.Alive()) { sum += t.Satisfaction; ++n; }
		return n > 0 ? static_cast<float>(sum / n) : 0.0f;
	}

	void WorldLab::Step()
	{
		using Clock = std::chrono::steady_clock;
		auto lap = [](Clock::time_point& t0) { const auto t1 = Clock::now(); const double s = std::chrono::duration<double>(t1 - t0).count(); t0 = t1; return s; };
		Clock::time_point t0 = Clock::now();
		Regrow();
		m_Times.Regrow += lap(t0);
		std::vector<std::pair<uint64_t, int>> order;
		for (const LabTribe& t : m_Tribes)
			if (t.Alive()) order.push_back({ DeriveSeed(m_Params.Seed, "world_lab_order", (static_cast<uint64_t>(m_Step) << 32) | static_cast<uint64_t>(t.Id)), t.Id });
		std::sort(order.begin(), order.end());
		for (const auto& [key, id] : order) Gather(m_Tribes[static_cast<size_t>(id)]);
		m_Times.Gather += lap(t0);
		Meet();
		m_Times.Meet += lap(t0);
		for (const auto& [key, id] : order)
		{
			if (m_Tribes[static_cast<size_t>(id)].Population < m_Params.DieBelow) continue;
			MoveOrSplit(m_Tribes[static_cast<size_t>(id)]);
		}
		m_Times.Move += lap(t0);
		const size_t nb = m_Catalog.Biomes.size();
		for (LabTribe& t : m_Tribes)
		{
			if (!t.Alive()) continue;
			if (t.Population < m_Params.DieBelow) { t.Died = m_Step; continue; }
			t.Biome = GridAt(t.I, t.J).Biome;
			if (t.Biome < nb) { m_SatSum[t.Biome] += t.Satisfaction; ++m_SatCount[t.Biome]; }
			if (t.Lineage < nb) m_TribeSteps[t.Lineage] += 1.0;
		}
		const int yearBefore = (m_Step * m_Params.StepDays) / 365;
		++m_Step;
		if ((m_Step * m_Params.StepDays) / 365 != yearBefore) RecordYear();
	}

	void WorldLab::RunYears(float years)
	{
		const int steps = static_cast<int>(std::ceil(years * 365.0f / static_cast<float>(m_Params.StepDays)));
		for (int k = 0; k < steps; ++k) Step();
	}

	void WorldLab::RecordYear()
	{
		if (m_Csv.empty()) m_Csv = "year,biome,tribes,people,satisfaction\n";
		const size_t nb = m_Catalog.Biomes.size();
		std::vector<int> tribes(nb, 0);
		std::vector<double> people(nb, 0.0), sat(nb, 0.0);
		for (const LabTribe& t : m_Tribes)
		{
			if (!t.Alive() || t.Biome >= nb) continue;
			++tribes[t.Biome];
			people[t.Biome] += t.Population;
			sat[t.Biome] += t.Satisfaction;
		}
		char line[160];
		for (size_t b = 0; b < nb; ++b)
		{
			std::snprintf(line, sizeof line, "%d,%s,%d,%.0f,%.3f\n", (m_Step * m_Params.StepDays) / 365, m_Catalog.Biomes[b].Id.c_str(), tribes[b], people[b],
				tribes[b] > 0 ? sat[b] / tribes[b] : 0.0);
			m_Csv += line;
		}
	}

	std::vector<LabBiomeRow> WorldLab::ByBiome() const
	{
		const size_t nb = m_Catalog.Biomes.size();
		std::vector<LabBiomeRow> rows(nb);
		for (size_t b = 0; b < nb; ++b) rows[b].Biome = static_cast<int>(b);
		for (uint32_t j = 0; j < m_World.N(); ++j)
			for (uint32_t i = 0; i < m_World.N(); ++i)
			{
				const SummaryCell& c = m_World.At(i, j);
				if (c.Land() && c.Biome < nb) rows[c.Biome].AreaKm2 += m_World.CellArea();
			}
		for (const LabTribe& t : m_Tribes)
		{
			if (t.Lineage < nb)
			{
				LabBiomeRow& r = rows[t.Lineage];
				if (t.Parent < 0 && t.Born == 0) ++r.Founded;
				if (t.Alive()) { ++r.LineTribes; r.LineEnd += t.Population; }
				else ++r.Extinct;
				r.Daughters += t.Daughters;
			}
			if (t.Alive() && t.Biome < nb) { ++rows[t.Biome].LivingTribes; rows[t.Biome].LivingPeople += t.Population; }
		}
		for (size_t b = 0; b < nb; ++b)
		{
			rows[b].Satisfaction = m_SatCount[b] > 0 ? static_cast<float>(m_SatSum[b] / m_SatCount[b]) : 0.0f;
			rows[b].Fights = m_Fights[b];
			rows[b].Trades = m_TradesBy[b];
			rows[b].Migrations = m_MovesBy[b];
			rows[b].TribeYears = static_cast<float>(m_TribeSteps[b] * m_Params.StepDays / 365.0);
		}
		for (const LabTribe& t : m_Tribes)
			if (t.Parent < 0 && t.Born == 0 && t.Lineage < nb) rows[t.Lineage].LineStart += t.FirstPopulation;
		return rows;
	}

	std::string WorldLab::ReportMarkdown() const
	{
		const std::vector<LabBiomeRow> rows = ByBiome();
		std::string out;
		char line[512];
		std::snprintf(line, sizeof line, "# Laboratorio de mundo: %d tribus, %.0f años\n\n", static_cast<int>(std::count_if(m_Tribes.begin(), m_Tribes.end(),
			[](const LabTribe& t) { return t.Parent < 0 && t.Born == 0; })), Years());
		out += line;
		std::snprintf(line, sizeof line, "Mundo de %.0f km de lado (%u celdas de %.0f m; las tribus viven en una rejilla de %.0f m). Al final: %d tribus vivas, %.0f personas (%zu tribus en total, contando las "
			"hijas y las extinguidas).\n\n", static_cast<float>(m_World.N()) * m_World.Cell() / 1000.0f, m_World.N(), m_World.Cell(), m_Cell, AliveCount(), People(), m_Tribes.size());
		out += line;
		out += "## Por linaje (bioma donde se fundó la primera tribu de cada línea)\n\n";
		out += "Migraciones, luchas y tratos: por tribu y año (una lucha o un trato cuenta para las dos tribus).\n\n";
		out += "| Bioma | Área km² | Fundadas | Vivas al final | Personas inicio → fin | Crec. %/año | Extinguidas | Hijas | Migraciones | Luchas | Tratos |\n";
		out += "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n";
		const float years = std::max(Years(), 1e-3f);
		for (const LabBiomeRow& r : rows)
		{
			if (r.Founded == 0) continue;
			const float growth = r.LineStart > 0.0f && r.LineEnd > 0.0f ? 100.0f * (std::pow(r.LineEnd / r.LineStart, 1.0f / years) - 1.0f) : -100.0f;
			const float ty = std::max(r.TribeYears, 1e-3f);
			std::snprintf(line, sizeof line, "| %s | %.0f | %d | %d | %.0f → %.0f | %+.2f | %d | %d | %.3f | %.3f | %.2f |\n", m_Catalog.Biomes[static_cast<size_t>(r.Biome)].Name.c_str(),
				r.AreaKm2, r.Founded, r.LineTribes, r.LineStart, r.LineEnd, growth, r.Extinct, r.Daughters, r.Migrations / ty, r.Fights / ty, r.Trades / ty);
			out += line;
		}
		out += "\n## Por ocupación (bioma del campamento al final)\n\n";
		out += "| Bioma | Tribus | Personas | Densidad hab/km² | Satisfacción media |\n|---|---:|---:|---:|---:|\n";
		for (const LabBiomeRow& r : rows)
		{
			if (r.AreaKm2 <= 0.0f) continue;
			std::snprintf(line, sizeof line, "| %s | %d | %.0f | %.3f | %.2f |\n", m_Catalog.Biomes[static_cast<size_t>(r.Biome)].Name.c_str(), r.LivingTribes, r.LivingPeople,
				r.LivingPeople / r.AreaKm2, r.Satisfaction);
			out += line;
		}
		return out;
	}

	uint64_t WorldLab::Hash() const
	{
		uint64_t h = 14695981039346656037ull;
		for (const LabTribe& t : m_Tribes)
		{
			Fnv(h, &t.Id, sizeof t.Id);
			Fnv(h, &t.I, sizeof t.I);
			Fnv(h, &t.J, sizeof t.J);
			Fnv(h, &t.Population, sizeof t.Population);
			Fnv(h, &t.Stores, sizeof t.Stores);
			Fnv(h, &t.Died, sizeof t.Died);
		}
		return h;
	}
}
