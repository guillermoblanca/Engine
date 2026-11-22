#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GB
{
	class TelemetrySink;
	class Tribe;
	struct TribeMember;
	struct UtilityOption;

	// T10 K2: the telemetry of a clan (GB/Telemetry/TelemetrySink.h), out of Tribe: a row per member and per clan every `every` simulation seconds,
	// the sheet of each individual when it is first seen, the decisions and every event. An observer: it only reads the tribe (its public API,
	// given at each call) and writes to the sink, which belongs to the host and nothing reads back. It keeps no reference to the tribe.
	class ClanTelemetry
	{
	public:
		void Set(TelemetrySink* sink, int clanId, double every, double now);   // (Tribe::SetTelemetry; `now`: the tribe's time)
		void Clear();   // the sheets written and the next row (Tribe::Clear); the sink, the clan and the rest stay
		explicit operator bool() const { return m_Telemetry != nullptr; }
		TelemetrySink* Sink() const { return m_Telemetry; }
		int Clan() const { return m_TelemetryClan; }
		// The rows are due at the tribe's time `now`.
		bool Due(double now) const { return m_Telemetry && now + 1e-6 >= m_TelemetryNext; }
		// One row per member (and its sheet the first time it is seen) and one for the clan.
		void Row(const Tribe& t);
		void Decision(const Tribe& t, const TribeMember& m, const std::vector<UtilityOption>& options, const UtilityOption& chosen);
		void Event(const Tribe& t, const char* kind, const std::string& who, const std::string& other, const std::string& result, const std::string& text);

	private:
		TelemetrySink* m_Telemetry = nullptr;   // not owned
		int m_TelemetryClan = 0;
		double m_TelemetryEvery = 60.0, m_TelemetryNext = 0.0;
		double m_TelemetryRelationsNext = 0.0;   // the bonds are written about once a day
		std::map<std::string, std::string> m_TelemetryLast;   // what each member last decided (kind + target): a decision is written when it changes
		std::set<std::string> m_TelemetryKnown;   // the members whose sheet is written
	};
}
