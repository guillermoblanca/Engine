#pragma once
// T432 (documentation/01_diseno/PROPUESTA_INVESTIGACION_2026-12-17.md R5): how fast a technology is being learnt, for the Knowledge sheet and
// the study card ("at this pace: ~6 h") and each person's part of it ("Ana: 3 tries, +45 %").
//
// - PEOPLE: every living member with a record of the technology (ClanKnowledge's ResearchLedger: the tries it made) or some understanding of it
//   (AgentKnowledge::Progress): its tries and its share (0..1), the furthest on first. Each person works a technology out on its own (the clan
//   learns it when the first one gets there), so the shares do not add up.
// - THE PACE: an estimate, not a record (nothing here is saved). For each one who works on it (it tried it, it is at it now, or it holds the
//   researcher post or a research seat while the technology is the queue's current one): the tries it still needs on average, its failures and
//   its understanding going on as ClanKnowledge::Experiment does (the chance grows with each failure, a failed try adds its chance x
//   ExperimentProgress x its curiosity, UseLearning::Pace), times one cycle: a try (Discovery.Seconds, longer at the camp with no research seat:
//   ResearchSeats::Seconds) and the wait before the next one (none for a researcher on its hours or an assigned seat, PostDuty::NoWait and
//   D103). The soonest of them is the pace. Nobody on it: no pace ("no pace yet: nobody has tried it").
//
// Plain functions over the tribe's context (TribeContext.h), read only. CPU only, deterministic.
#include <string>
#include <vector>

namespace GB
{
	class Tribe;
	struct TribeContext;

	class ResearchPace
	{
	public:
		struct Person
		{
			std::string Member;
			int Tries = 0;          // the tries it made at it (its ledger)
			float Share = 0.0f;     // its own understanding, 0..1
			bool On = false;        // it is at a try of it now
			double Seconds = -1.0;  // what it still needs at its pace (seconds of game; -1 = it is not working on it)
		};
		struct Estimate
		{
			bool Known = false;            // the clan knows it already (or there is no such technology): nothing to say
			std::vector<Person> People;    // those with a try or some understanding, the furthest on first (then by name)
			double Seconds = -1.0;         // the soonest of them (seconds of game); -1 = no pace yet
			float HourSeconds = 50.0f;     // seconds of game in an hour of its day (TribeConfig::Needs.DaySeconds / 24)
			bool Paced() const { return Seconds >= 0.0; }
		};
		static Estimate Of(const TribeContext& ctx, const std::string& tech);
		static Estimate Of(const Tribe& t, const std::string& tech);
		// "~40 min", "~6 h", "~3 days" (English: the commands' answers and the tests read it; the UI says it with Lang)
		static std::string Span(double seconds, float hourSeconds);
		// "at this pace: ~6 h" / "no pace yet: nobody has tried it" (English)
		static std::string Text(const Estimate& e);
	};
}
