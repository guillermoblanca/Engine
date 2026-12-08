#pragma once
#include "GB/World/Plan/RegionSummary.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace GB
{
	// The world laboratory: hundreds of tribes living on a large world's regional summary (GB/World/Plan/RegionSummary.h), abstract (no
	// agents, no chunks, no terrain mesh), to see how they fare biome by biome with what each one gives. Every step (StepDays days) a tribe
	// gathers food from the cells around its camp (nearest first, while its need lasts; the farther and the harder the ground, the less a
	// day's walk brings back) and firewood when the season is cold, eats and stores, grows or dies; it moves its camp when it goes hungry,
	// splits when it grows too big, and meets its neighbours, who trade with it or fight it when food is short. The cells' stocks run down
	// under the gathering and come back with the seasons (plants) or slowly (game, fish), so a crowded land empties.
	//
	// Deterministic: the same summary, catalogue and parameters give the same history, bit for bit (Hash()).

	struct WorldLabParams
	{
		uint64_t Seed = 1;
		int Tribes = 300;
		int MinPerBiome = 8;             // tribes each biome gets at least, when it has room for them
		float MinBiomeArea = 150.0f;     // km2 a biome must have to get its minimum
		int StepDays = 10;
		float ForageCell = 1000.0f;      // metres of a cell of the tribes' grid (whole cells of the summary: 4 x 256 m)
		float StartPopulation = 30.0f;
		float ForageRadius = 5000.0f;    // metres of the usual ground of a tribe of StartPopulation (its water, its neighbours); it grows with the square root of its people
		float MaxForageRadius = 12000.0f; // metres it walks to gather in a lean season (the farther, the less a trip brings back)
		float BirthRate = 0.05f;         // a year, with full bellies
		float DeathRate = 0.025f;        // a year, with full bellies
		float Starvation = 0.9f;         // extra deaths a year with nothing to eat (it goes as the square of the hunger below 80% of the need)
		float Cold = 0.35f;              // extra deaths a year with no firewood in the hardest cold
		float PreyFloor = 0.45f;         // part of a cell's most game and fish that hunting leaves (near where they breed fastest)
		float StoreDays = 45.0f;         // days of food a tribe can keep
		float StoreDecay = 0.04f;        // part of the store that spoils each step
		float MigrateBelow = 0.8f;       // the tribe moves when its satisfaction (a running mean) falls below this
		float MigrateRange = 30000.0f;   // metres it looks for a new camp
		float FissionAt = 80.0f;         // people: the tribe splits in two
		float DieBelow = 4.0f;
		float MinSpacing = 12000.0f;     // metres between the camps of the first tribes
		float ConflictBase = 0.0015f;    // chance a step that two tribes that share land fight, with full bellies
		float ConflictHunger = 0.25f;    // added at (1 - satisfaction)^2 = 1
		float TradeChance = 0.12f;       // chance a step that two neighbours who both eat well trade (and grow friendlier)
		int MaxTribes = 4000;
	};

	struct LabTribe
	{
		int Id = 0, Parent = -1;
		uint32_t I = 0, J = 0;           // the cell of its camp, in the tribes' grid (WorldLab::GridScale cells of the summary a side)
		float Population = 0.0f, Stores = 0.0f;
		float FirstPopulation = 0.0f;    // the people it was founded or split off with
		float Satisfaction = 1.0f;       // running mean of food eaten over food needed (a few steps)
		float YearSatisfaction = 1.0f;   // the same over about a year (what its births follow)
		uint8_t Lineage = kNoBiome;      // the biome the first tribe of its line was founded in
		uint8_t Biome = kNoBiome;        // the biome of its camp now
		int Born = 0, Died = -1;         // steps
		int Migrations = 0, Fought = 0, Won = 0, Trades = 0, Daughters = 0;
		int Cooldown = 0;                // steps before it can move again
		bool Alive() const { return Died < 0; }
	};

	// How the tribes of one biome fared: those whose line began there (Lineage) and those living there at the end (Biome).
	struct LabBiomeRow
	{
		int Biome = 0;
		float AreaKm2 = 0.0f;
		int Founded = 0;                 // tribes placed there at the start
		int LineTribes = 0;              // tribes of those lines alive at the end
		float LineStart = 0.0f, LineEnd = 0.0f;   // people of those lines at the start and at the end
		int LivingTribes = 0;            // tribes whose camp is there at the end
		float LivingPeople = 0.0f;
		float Satisfaction = 0.0f;       // mean over the tribes living there, over the run
		int Extinct = 0, Migrations = 0, Fights = 0, Trades = 0, Daughters = 0;
		float TribeYears = 0.0f;         // years lived by the tribes of those lines, all together (what the counts above are per)
	};

	// Where a run's time went, in seconds.
	struct WorldLabTimes { double Regrow = 0.0, Gather = 0.0, Meet = 0.0, Move = 0.0; };

	class WorldLab
	{
	public:
		WorldLab(const WorldSummary& world, const WorldBiomeCatalog& catalog, const WorldLabParams& params);

		void Step();
		void RunYears(float years);
		int Steps() const { return m_Step; }
		float Years() const { return static_cast<float>(m_Step * m_Params.StepDays) / 365.0f; }
		int Season() const;                          // 0 spring .. 3 winter
		const std::vector<LabTribe>& Tribes() const { return m_Tribes; }
		int AliveCount() const;
		float People() const;
		std::vector<LabBiomeRow> ByBiome() const;
		// "year,biome,tribes,people,satisfaction" rows, one per biome per year so far (the biome of the camps).
		const std::string& YearsCsv() const { return m_Csv; }
		std::string ReportMarkdown() const;
		uint64_t Hash() const;
		const WorldLabTimes& Times() const { return m_Times; }
		uint32_t GridScale() const { return m_Scale; }   // cells of the summary a side of a cell of the tribes' grid
		uint32_t GridN() const { return m_N; }
		const SummaryCell& GridAt(uint32_t i, uint32_t j) const { return m_Grid[Index(i, j)]; }
		float MeanSatisfaction() const;              // over the living tribes, now

	private:
		struct Stock { float Plants = 0, Game = 0, Fish = 0, Wood = 0; };
		struct Offset { int Di, Dj; float Distance; };
		void Place();
		void Aggregate();
		float CellArea() const { return m_Cell * m_Cell * 1e-6f; }
		static Stock Full(const SummaryCell& c, int season);
		Stock& Touch(size_t k);
		Stock Peek(size_t k) const;
		void Regrow();
		void Gather(LabTribe& t);
		void Meet();
		void MoveOrSplit(LabTribe& t);
		float CampScore(uint32_t i, uint32_t j, int self) const;
		bool FindCamp(const LabTribe& t, float minRange, float maxRange, uint64_t salt, uint32_t& outI, uint32_t& outJ, float& outScore) const;
		bool Reachable(uint32_t i0, uint32_t j0, uint32_t i1, uint32_t j1) const;
		float ForageRadius(float people) const;
		void RecordYear();
		size_t Index(uint32_t i, uint32_t j) const { return static_cast<size_t>(j) * m_N + i; }

		const WorldSummary& m_World;
		const WorldBiomeCatalog& m_Catalog;
		WorldLabParams m_Params;
		uint32_t m_N = 0, m_Scale = 1;              // the tribes' grid: cells a side, cells of the summary per cell a side
		float m_Cell = 1000.0f;
		std::vector<SummaryCell> m_Grid;
		int m_Step = 0;
		std::vector<Stock> m_Stocks;                 // valid where m_IsTouched
		std::vector<uint8_t> m_IsTouched;
		std::vector<uint32_t> m_Touched;
		std::vector<Offset> m_Offsets;               // by distance, out to MaxForageRadius
		std::vector<LabTribe> m_Tribes;
		std::unordered_map<uint64_t, float> m_Relations;   // by pair of ids (low << 32 | high): -1 enemies .. 1 friends
		std::vector<double> m_SatSum;                // by biome: satisfaction of the tribes living there, summed over the steps
		std::vector<int> m_SatCount;
		std::vector<int> m_Fights, m_TradesBy, m_MovesBy;   // by lineage biome
		std::vector<double> m_TribeSteps;            // by lineage biome: steps lived by its tribes
		std::string m_Csv;
		WorldLabTimes m_Times;
	};
}
