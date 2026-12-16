#pragma once
// The kinds of stone (assets/data/stones.json): what a building built of each one gives besides its own provisions. The world's rocks are of
// several stones (rocks.json "geology": limestone and sandstone, granite, marble, quartz, basalt, slate), a rock quarried gives its stone
// (Quarrying.h: the nodes of each stone, "spawn.stone", with their "hardness"), every phase that needs stone takes any of them
// ("substitutes"), and a site remembers every unit brought to it ("Built.<item>", GB/Gameplay/Buildings.h). The stone a standing building is
// built of most gives what its kind gives, times its share of the building's stone (half granite, half plain stone: half the granite's):
//   defense  added to the clan's (Tribe::Defense): a granite wall
//   warmth   to who sleeps under its roof: basalt keeps the heat
//   rest     to who sleeps under its roof: a tight slate roof
//   culture  company to whoever is within reach of it (its radius and 3 m): a marble hall
//   healing  wounds heal (1 + this) times as fast within reach of it: quartz
//   storeCap more units of each item in the clan's store, from a store built of it
//   keep     the store's food goes off x this, from a store built of it (the lowest)
//   mood     where everyone's mood returns to, x this (the product of all)
// Its look follows too (VisualMaterial::Masonry, SceneVisuals). Generic: no code names a stone. CPU only, deterministic, headless.
#include "GB/Game/Ensembles.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	struct TribeContext;
	class AbilitySystemComponent;

	struct StoneKind
	{
		std::string Id;          // "granite"
		std::string Name;        // "Granite"
		std::string Item;        // the item a rock of it gives ("granite"; plain stones: "stone")
		EnsembleGives Gives;     // what a building of it gives (EnsembleGives: the same generic keys)
		bool operator==(const StoneKind&) const = default;
	};

	// A refined material set into a building's walls or roof ("fittings" of stones.json): glass windows, an iron sheet roof. A building that
	// took `Full` units of its item ("Built.<item>") gives all of `Gives`, less in proportion, besides its stone's.
	struct Fitting
	{
		std::string Id;          // "glass"
		std::string Name;
		std::string Item;        // "glass"
		float Full = 1.0f;       // the units that give all of it
		EnsembleGives Gives;
		bool operator==(const Fitting&) const = default;
	};

	struct MasonryRules
	{
		std::map<std::string, StoneKind> Kinds;   // by id
		std::map<std::string, Fitting> Fittings;  // by id
		// The kind whose item is `item` and gives something (null: plain stone, or not a stone)
		const StoneKind* ByItem(const std::string& item) const;
	};

	// The "stones" and "fittings" sections over `rules`: "" or why it is wrong (then nothing changed). A kind or fitting is added or replaced
	// whole, by id.
	//   { "stones": { "<id>": { "name": ..., "item": ..., "gives": { "defense": d, ... } } },
	//     "fittings": { "<id>": { "name": ..., "item": ..., "full": units, "gives": { ... } } } }
	std::string LoadMasonryRules(const std::string& json, MasonryRules& rules);
	const MasonryRules& DefaultMasonryRules();

	// The stone of a building: of its "Built.<item>" units, the kind with most (ties: its id), and its share of all the stone it was built with
	// (the kinds' items and plain "stone"). `built` reads the units of an item ("Built.<item>"); Kind null = no kind of stone in it.
	struct BuildingStone
	{
		const StoneKind* Kind = nullptr;
		float Share = 0.0f;      // 0..1
		int Units = 0;           // all its stone
	};
	BuildingStone StoneOfBuilding(const MasonryRules& rules, const std::function<float(const std::string& item)>& built);
	BuildingStone StoneOfBuilding(const MasonryRules& rules, const AbilitySystemComponent& building);
	// What a kind gives at a share: the sums times the share, the factors from 1 to theirs.
	EnsembleGives GivesAt(const EnsembleGives& g, float share);
	// Both together: the sums added, the factors multiplied.
	EnsembleGives Combined(const EnsembleGives& a, const EnsembleGives& b);
	// The fittings of a building: each one it took any of, and its share of `Full` (0..1). `built` reads "Built.<item>".
	std::vector<std::pair<const Fitting*, float>> FittingsOfBuilding(const MasonryRules& rules, const std::function<float(const std::string& item)>& built);

	// The clan's buildings and their stone (a slot of the colony, ColonyState::Masonry, like ClanEnsembles: read from the buildings, not saved).
	class ClanMasonry
	{
	public:
		struct Piece
		{
			std::string Name;        // the building ("Hut 2")
			std::string Building;    // its def id
			glm::vec2 Pos{ 0.0f };
			float Reach = 0.0f;      // its radius and 3 m: culture and healing reach this far
			bool Store = false;      // a store (its keep and storeCap count)
			BuildingStone Stone;
			std::vector<std::pair<const Fitting*, float>> Fitted;   // its glass, its iron sheet... and their shares (FittingsOfBuilding)
			EnsembleGives Gives;     // GivesAt(its kind, its share), Combined with each fitting's
		};
		void Set(const MasonryRules* rules) { m_Rules = rules; m_At = -1.0; }
		const MasonryRules& Rules() const;   // the ones Set gave, or the shipped ones (DefaultMasonryRules)
		// The standing buildings built of a kind of stone or with a fitting (looked at again every second of the clan's time)
		const std::vector<Piece>& Pieces(const TribeContext& ctx) const;
		// What they give the whole clan: defense, storeCap (stores), keep (stores: the lowest), mood (the product)
		EnsembleGives Bonus(const TribeContext& ctx) const;
		// The building `name` if it is of a kind of stone (null otherwise)
		const Piece* Of(const TribeContext& ctx, const std::string& name) const;
		// One line per building of a kind of stone ("Hut 2 (hut): granite 75% - defense +0.30"), then the clan's total
		std::string Report(const TribeContext& ctx) const;
		void Forget() { m_At = -1.0; m_Cache.clear(); }

	private:
		const MasonryRules* m_Rules = nullptr;
		mutable std::vector<Piece> m_Cache;
		mutable double m_At = -1.0;
	};
}
