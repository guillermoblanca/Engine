#pragma once
// T372 (documentation/01_diseno/HOGARES_Y_SABER.md B2, N7: "a person should make routes"): where each person went lately, as the last legs of its
// walks. A leg is written when the person takes up a new option (Tribe::Think, one line where its commitment changes) and the place is at least
// MinLeg metres away: from where it stood, to where the option is, the place's name (a building of the clan near it, else the node or thing
// the option is about, else the camp or "open ground"), why (the option's kind and target) and the game's time. Only presentation: nothing in the
// simulation reads it and it is not saved (a loaded game starts with no legs). Deterministic (it reads the simulation's own positions and clock).
//
//   game route <person>   its last legs, oldest first (English)
//   game route            where each person sleeps (its home and bed) and eats (its pantry), and whether it is in its bed now
//
// The UI that draws it (a later order) reads Of(): the points of the world in order (Leg::From of the first, then each Leg::To) and their labels.
// Direct orders of the colony (ColonyOrders) do not go through Think: what they send a person to do is not a leg here.
#include <glm/glm.hpp>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;
	struct TribeMember;
	struct UtilityOption;

	struct RouteLeg
	{
		glm::vec2 From{ 0.0f }, To{ 0.0f };   // the world's ground (x, z)
		std::string Place;                     // where it went: "Wattle hut 1", "Berry bush 3", "the camp", "open ground"
		std::string Why;                       // the option: "sleep", "gather Berry bush 3", "eat pantry", "deposit"
		double At = 0.0;                       // the game's seconds when it set out (Tribe::WorldSeconds)
		int Day = 1;                           // the day of the game it set out on (1 = the first)
		float Hour = 0.0f;                     // the hour of that day, 0..24
	};

	class Routes
	{
	public:
		static constexpr size_t kLegs = 8;      // legs kept per person
		static constexpr float MinLeg = 2.0f;   // metres: a nearer place (eating from the bag, resting where it stands) is no leg

		// Tribe::Think: `m` took up `o` standing at `from` (one line where its commitment changes).
		void Record(const TribeContext& ctx, const TribeMember& m, const glm::vec2& from, const UtilityOption& o);
		// The legs of `person`, oldest first (empty when none).
		const std::deque<RouteLeg>& Of(const std::string& person) const;
		// The points of the route in order (the first leg's From, then each To) and a label per point ("" for the first): what a UI draws.
		struct Path
		{
			std::vector<glm::vec2> Points;
			std::vector<std::string> Labels;
		};
		Path PathOf(const std::string& person) const;
		void Forget(const std::string& person) { m_Legs.erase(person); }
		void Clear() { m_Legs.clear(); }

		// `game route <person>` (English): "Ana: 5 legs, oldest first" and a line per leg; false when there is nobody living of that name.
		static bool Text(const TribeContext& ctx, const std::string& person, std::string& out);
		static bool Text(const Tribe& tribe, const std::string& person, std::string& out);
		// `game route` with no person: where each living person sleeps (its house, its bed) and where it is now; whether its house dines (T372) and
		// what its household's pantry holds.
		static std::string Beds(const TribeContext& ctx);
		static std::string Beds(const Tribe& tribe);

	private:
		std::map<std::string, std::deque<RouteLeg>> m_Legs;   // person -> its last legs
	};
}
