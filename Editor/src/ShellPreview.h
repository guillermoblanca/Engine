// D55 (documentation/01_diseno/NIVELES.md): the map of the new game's page before the game is played. The start the form holds is evaluated
// on threads, as the Terrain Graph panel's quick preview does (TerrainGraphUi::UpdateQuick): its terrain graph at 257 samples for the picture
// (fast), and -- a start with a graph -- again at the preset's full resolution (1025) for the settlement sites, because at 257 the sites are
// not the ones the game gets. The camps marked are GraphStartCamps of those sites (the player's on Rank 0, as `village` seats them) and the
// verdict is StartSitesViability's; a seed the menu drew that the graph refuses is replaced by another, up to SearchTries. Nothing here decides
// the game: the page draws what this holds, and `shell preview` prints it.
// T463: a start without a graph (a biome's generated world, a site of a plan) has no sites: the whole world is generated on a thread at the
// game's own resolution, its picture painted from it, and the player's camp is the one ShellNew gives `village` (OpenStartOf: the best site for
// the start's needs over the wild nodes the game plants), measured and judged as the nomad start is (StartViability's rules, no search).
#pragma once
#include "GB/Game/StartSites.h"
#include "GB/Gameplay/WorldResources.h"
#include "GB/Scene/Image.h"
#include "GB/World/Settle.h"
#include "GB/World/WorldGen.h"
#include <glm/glm.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GB
{
	class Texture2D;
}

namespace GB::Editor
{
	class Lang;

	// The player's words for why a start is hard (an English key of Lang): the reason of StartSitesViability or StartViability, "" for none.
	std::string HardSeedText(const std::string& verdict);

	// T463: the start of a world without graph sites. Its wild nodes as `resources world` plants them (the same ground, nature and seed), the
	// player's camp at the best site for what the start asks near (StartViabilityRules' food, branches, stone and flint, and the water), and that
	// camp measured and judged with the rules (only the player's: the other clans choose theirs in the game). Pure CPU and deterministic, so the
	// preview's thread and ShellNew find the same camp on the same world.
	struct OpenStart
	{
		bool Found = false;           // a site fits (else Camp is the middle of the map and nothing is measured)
		glm::vec2 Camp{ 0.0f };
		StartReach Reach;
		// drinkable water within the rules' WaterMax of the camp. Most maps of a plan have no lake or river near (D118): the game then gives the
		// band its well, so the verdict below is judged without the water and says what else is hard.
		bool Water = false;
		std::string Verdict;          // JudgeStarts of the camp (without the water when Water is false): "" playable
		std::vector<ResourceSpot> Nodes;
	};
	OpenStart OpenStartOf(const GeneratedWorld& world, const std::map<std::string, ResourceNodeDef>& nodeDefs, const NatureConfig& nature, const StartViabilityRules& rules);

	class ShellPreview
	{
	public:
		static constexpr uint32_t MapResolution = 257;
		static constexpr int MapPixels = 256;
		static constexpr int SearchTries = 10;

		ShellPreview();
		~ShellPreview();
		ShellPreview(const ShellPreview&) = delete;
		ShellPreview& operator=(const ShellPreview&) = delete;

		// The start the form holds now. `full` is the world the game builds (EditorApp::ShellWorldDesc: its resolution is the sites'); `graph`
		// whether that world comes from a terrain graph that publishes sites; `search` whether the seed was drawn by the menu, so a seed the graph
		// refuses may be replaced. A change is evaluated once the form has been still for a moment (kSettle).
		// T463: `openCamp`, a start without graph sites whose player's camp the game takes from OpenStartOf (the nomad band, `party`): the map marks
		// it and judges it; without it (the other presets) the clans choose their camps when the world is built, as before.
		void Want(const WorldDesc& full, bool graph, int clans, bool search, bool openCamp = false);
		// T463: what a start without graph sites needs to plant its nodes (the content's node definitions and the nature of `resources world`)
		void SetContent(const std::map<std::string, ResourceNodeDef>& nodeDefs, const NatureConfig& nature);
		// Each frame: takes what came back and uploads the picture; with `shown` (the page is drawn) launches what changed and gives the seed a
		// search chose instead of the one asked, once. Hidden, nothing new starts and a search running stops after its evaluation.
		std::optional<uint32_t> Update(bool shown);
		// The map, `side` pixels square, at the cursor: the ground, the camps (yours ochre, the others grey), the north and a scale.
		void Draw(const Lang& L, float side) const;
		// The line under it, in the player's words, and its colour (ImU32): generating, looking for a camp, the hard seed, the water near.
		std::pair<std::string, unsigned> Line(const Lang& L) const;
		// whether the map marks the camps: a start with a terrain graph, all of them (its sites); T463 one without, the player's only
		bool MarksCamps() const { return m_Wanted && (m_Graph || m_OpenCamp); }
		bool MarksOthers() const { return m_Wanted && m_Graph; }
		// `shell preview status`: the seed, the seconds of each evaluation, the sites and the verdict (English).
		std::string Status() const;

		StartViabilityRules Rules;    // assets/data/presets.json "viability" (the game's check after the world is built reads them too)

	private:
		struct MapOutcome
		{
			std::string Key;
			bool Ok = false;
			std::string Error;
			double Seconds = 0.0;
			Image Picture;
			glm::vec2 Min{ 0.0f };
			float Size = 1.0f;
		};
		struct SitesOutcome
		{
			std::string AskedKey, Key;    // the start asked, and the one found (another seed when the search replaced it)
			uint32_t Asked = 0, Seed = 0;
			bool Ok = false;
			std::string Error;
			double Seconds = 0.0, Total = 0.0;   // the last evaluation, and all of them
			int Tries = 0;
			bool Stopped = false;         // the search was stopped (its start no longer wanted) before it found a playable seed
			std::vector<std::pair<uint32_t, std::string>> Refused;   // the seeds the search threw away, and why
			std::vector<SettlementSite> Sites;
			std::vector<glm::vec2> Camps;
			std::string Verdict;          // StartSitesViability of the seed kept ("" playable)
			// T463: a start without graph sites (Open): its whole world was generated, its picture painted from it and the camp is OpenStartOf's
			bool Open = false;
			OpenStart Start;
			Image Picture;
			glm::vec2 Min{ 0.0f };
			float Size = 1.0f;
		};
		using Clock = std::chrono::steady_clock;

		static std::string KeyOf(const WorldDesc& d, int clans);
		static MapOutcome RunMap(WorldDesc desc, std::string key);
		static SitesOutcome RunOpen(WorldDesc desc, std::shared_ptr<const std::map<std::string, ResourceNodeDef>> nodeDefs, NatureConfig nature, StartViabilityRules rules, std::string key);
		static SitesOutcome RunSites(WorldDesc desc, int clans, bool search, StartViabilityRules rules, std::string key, uint32_t dice, std::shared_ptr<std::atomic<bool>> stop);

		// what the form wants
		WorldDesc m_Desc;
		bool m_Graph = false, m_Search = false, m_Wanted = false, m_OpenCamp = false;
		int m_Clans = 1;
		std::shared_ptr<const std::map<std::string, ResourceNodeDef>> m_NodeDefs;   // T463 (SetContent)
		NatureConfig m_Nature;
		std::string m_Key;            // graph or biome, seed, clans
		Clock::time_point m_Changed{};
		// the jobs: one of each kind at a time; a job whose start is no longer wanted is left to finish and its outcome dropped
		std::future<MapOutcome> m_MapJob;
		std::future<SitesOutcome> m_SitesJob;
		std::string m_MapLaunched, m_SitesLaunched;
		std::shared_ptr<std::atomic<bool>> m_SitesStop;
		// what came back
		MapOutcome m_Map;
		SitesOutcome m_Sites;
		std::unique_ptr<Texture2D> m_Texture;
		std::string m_TextureKey;
	};
}
