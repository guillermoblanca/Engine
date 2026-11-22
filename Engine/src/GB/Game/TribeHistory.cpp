#include "GB/Game/Tribe.h"

// V1 (docs/VISION_MUNDO_VIVO.md): the clan writes what it lives through into the world's history (GB/Game/History.h), and its members remember
// what they did, suffered or saw. The events are read off the lines the clan already says (Say, TellClan, the society's events): one place
// that knows which lines are events, and no change to what anybody decides, so a run is the same with a history or without one.
namespace GB
{
	int Tribe::Happen(const std::string& kind, const std::string& who, const std::string& whom, const std::string& text, const glm::vec2* where) { return m_Journal.Happen(*this, kind, who, whom, text, where); }

	void Tribe::Chronicled(const TribeMember& m, const std::string& text) { m_Journal.Chronicled(*this, m, text); }

	void Tribe::Gossip(const TribeMember& a, const TribeMember& b, const std::string& kind, const std::string& about) { m_Journal.Gossip(*this, a, b, kind, about); }
}
