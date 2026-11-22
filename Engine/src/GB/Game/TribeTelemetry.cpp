#include "GB/Game/Tribe.h"

namespace GB
{
	// T10 K2: the telemetry lives in ClanTelemetry (GB/Game/ClanTelemetry.h); these forward to it, so every call stays where it was.
	void Tribe::SetTelemetry(TelemetrySink* sink, int clanId, double every) { m_Telemetry.Set(sink, clanId, every, m_Time); }

	void Tribe::EmitEvent(const char* kind, const std::string& who, const std::string& other, const std::string& result, const std::string& text) { m_Telemetry.Event(*this, kind, who, other, result, text); }

	void Tribe::EmitDecision(const TribeMember& m, const std::vector<UtilityOption>& options, const UtilityOption& chosen) { m_Telemetry.Decision(*this, m, options, chosen); }

	void Tribe::EmitTelemetry() { m_Telemetry.Row(*this); }
}
