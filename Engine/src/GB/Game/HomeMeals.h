#pragma once
// T372 (documentation/01_diseno/HOGARES_Y_SABER.md B2; decision Q2 of the director, 2026-11-20): a household whose house, or a standing module of its
// yard, gives "dining" (BuildingDef::Dining: the kitchen hearth, yard_hearth) keeps its own pantry and eats at home. It works as the property
// "household" of N1b already does (Tribe::ToPantry, EconomyState::Pantries, TribeConfig::Property, PantryPerMember): the food a member brings fills
// its household's pantry first, up to its cap, and the household eats from it in front of its house (MealLog source "pantry"). A household with no
// dining goes on with the clan's property (the clan's store when it is "communal"). With no dining standing anywhere nothing here changes a thing.
//
// Stateless: the pantries are the economy's (saved as always). The tribe calls it from one line each: ToPantry (the property a household follows),
// Eat ("eats at home"), UpdateHouseholds (Release: a communal clan's pantry whose dining came down goes back to the store). CPU only, deterministic.
#include <string>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct TribeMember;

	// T10 K12b: it talks to the tribe through the context (GB/Game/TribeContext.h); the Tribe& forms are for the hosts that hold a tribe (on
	// tribe.Context()).
	class HomeMeals
	{
	public:
		// The house `home` (a building's name) stands and gives dining, or a standing module of its yard does. False for "".
		static bool Dines(const TribeContext& ctx, const std::string& home);
		// The property the household of `member` follows: "household" when its house dines, else the clan's (Config.Economy.Property).
		static std::string PropertyOf(const TribeContext& ctx, const std::string& member);
		// What a member left in its household's pantry at a deposit: a line in the log when its house dines (the old "household" clans say nothing new).
		static void Stored(TribeContext& ctx, const TribeMember& m, const std::string& item, int count);
		// A meal taken from the household's pantry: "eats at home" in the log when its house dines.
		static void Ate(TribeContext& ctx, const TribeMember& m);
		static void Ate(Tribe& tribe, const TribeMember& m);
		// A clan whose property is "communal": the pantry of a household that no longer dines (its kitchen hearth pulled down, it moved out) goes
		// back to the clan's store, with a line in the log. Nothing in a clan of property "household" or "mixed", whose pantries are its own.
		static void Release(TribeContext& ctx);
		static void Release(Tribe& tribe);
	};
}
