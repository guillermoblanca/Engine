#pragma once
#include "GB/Game/Chronicle.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB
{
	class ClanTelemetry;
	class Tribe;
	class WorldHistory;
	struct TribeMember;

	// T10 K3: the journal of a clan, out of Tribe: the log (a ring of lines), the chronicle, and the clan's part of the world's history (not owned).
	// A line goes out in one order: the ring, the chronicle, the telemetry, the history; then the ring is trimmed. It keeps no reference to the
	// tribe: what it needs (the tribe's public API, the time, the size of the ring, the telemetry, the clan's name) comes with each call.
	class ClanJournal
	{
	public:
		// The lines of the log (the tribe and its friends also write some straight in: those do not trim the ring).
		std::vector<std::string>& Lines() { return m_Log; }
		const std::vector<std::string>& Lines() const { return m_Log; }
		Chronicle& Record() { return m_Chronicle; }
		const Chronicle& Record() const { return m_Chronicle; }
		void SetHistory(WorldHistory* history, int clanId) { m_History = history; m_HistoryClan = clanId; }
		WorldHistory* History() const { return m_History; }
		int HistoryClan() const { return m_HistoryClan; }

		// A member says a line (Tribe::Say): `time` is the tribe's, `logLines` its Config.Simulation.LogLines.
		void Say(const Tribe& tribe, ClanTelemetry& telemetry, double time, int logLines, const TribeMember& m, const std::string& text);
		// The clan says a line (Tribe::TellClan): only the log and the history.
		void TellClan(const Tribe& tribe, double time, int logLines, const std::string& text);
		// A line of the clan about its paths (Tribe::TrailNote): TellClan, and its "say" event in the telemetry.
		void TrailNote(const Tribe& tribe, ClanTelemetry& telemetry, double time, int logLines, const std::string& clanName, const std::string& text);
		int Happen(const Tribe& tribe, const std::string& kind, const std::string& who, const std::string& whom, const std::string& text, const glm::vec2* where = nullptr);
		void Chronicled(const Tribe& tribe, const TribeMember& m, const std::string& text);
		void Gossip(const Tribe& tribe, const TribeMember& a, const TribeMember& b, const std::string& kind, const std::string& about);

	private:
		std::vector<std::string> m_Log;
		Chronicle m_Chronicle;
		WorldHistory* m_History = nullptr;      // V1: not owned (the clan world's)
		int m_HistoryClan = -1;
	};
}
