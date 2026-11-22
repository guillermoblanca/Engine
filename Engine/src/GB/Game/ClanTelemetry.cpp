#include "GB/Game/ClanTelemetry.h"
#include "GB/Game/Tribe.h"
#include "GB/Telemetry/TelemetrySink.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		// A map of numbers as the JSON object the analysis reads (rounded: the sink is for series, not for the last bit of a float).
		std::string NumbersJson(const std::map<std::string, float>& values)
		{
			Json j = Json::object();
			for (const auto& [k, v] : values) j[k] = std::round(static_cast<double>(v) * 1000.0) / 1000.0;
			return j.dump();
		}
	}

	void ClanTelemetry::Set(TelemetrySink* sink, int clanId, double every, double now)
	{
		m_Telemetry = sink;
		m_TelemetryClan = clanId;
		m_TelemetryEvery = every > 1.0 ? every : 1.0;
		m_TelemetryKnown.clear();
		m_TelemetryNext = now;   // the first rows are written at once
		m_TelemetryRelationsNext = now;
	}

	void ClanTelemetry::Clear()
	{
		m_TelemetryKnown.clear();
		m_TelemetryNext = 0.0;
	}

	void ClanTelemetry::Event(const Tribe& t, const char* kind, const std::string& who, const std::string& other, const std::string& result, const std::string& text)
	{
		if (!m_Telemetry) return;
		TelemetryEvent e;
		e.Clan = m_TelemetryClan;
		e.Time = t.WorldSeconds();   // (the world's clock: a clan founded later starts its own at 0)
		e.Kind = kind;
		e.Who = who;
		e.Other = other;
		e.Result = result;
		e.Text = text;
		m_Telemetry->Event(e);
	}

	// A decision is written when what a member does changes (another kind or target than the last one it wrote), with the best six options it weighed.
	void ClanTelemetry::Decision(const Tribe& t, const TribeMember& m, const std::vector<UtilityOption>& options, const UtilityOption& chosen)
	{
		const std::string now = chosen.Kind + "|" + chosen.Target;
		std::string& last = m_TelemetryLast[m.Name];
		if (last == now) return;
		TelemetryDecision d;
		d.Clan = m_TelemetryClan;
		d.Time = t.WorldSeconds();
		d.Member = m.Name;
		d.Chosen = chosen.Kind;
		d.Target = chosen.Target;
		d.Previous = last;
		last = now;
		std::vector<const UtilityOption*> best;
		for (const UtilityOption& o : options) best.push_back(&o);
		std::sort(best.begin(), best.end(), [](const UtilityOption* a, const UtilityOption* b) { return a->Score > b->Score; });
		if (best.size() > 6) best.resize(6);
		Json list = Json::array();
		for (const UtilityOption* o : best)
		{
			Json factors = Json::object();
			for (const ScoreFactor& f : o->Factors) factors[f.Name] = std::round(static_cast<double>(f.Value) * 1000.0) / 1000.0;
			list.push_back({ { "kind", o->Kind }, { "target", o->Target }, { "score", std::round(static_cast<double>(o->Score) * 1000.0) / 1000.0 }, { "factors", factors } });
		}
		d.Options = list.dump();
		m_Telemetry->Decision(d);
	}

	// One row per member (and its sheet the first time it is seen) and one for the clan. Only reads the simulation, never changes it.
	void ClanTelemetry::Row(const Tribe& t)
	{
		m_TelemetryNext = t.Time() + m_TelemetryEvery;
		const double day = std::max(1.0, static_cast<double>(t.Config.Needs.DaySeconds));
		const int dayNo = static_cast<int>((t.WorldSeconds() / day) + static_cast<double>(t.Config.Needs.StartHour) / 24.0) + 1;
		const double hour = static_cast<double>(t.Hour());

		TelemetryClanSample clan;
		clan.Clan = m_TelemetryClan;
		clan.Time = t.WorldSeconds();
		clan.Day = dayNo;
		clan.Hour = hour;
		clan.Tier = t.MaslowTier();
		clan.FoodDays = static_cast<double>(t.FoodDays());
		clan.Fire = t.FireBurning();
		clan.Beds = t.Beds();
		clan.Buildings = t.BuildingCount();
		Json store = Json::object();
		for (const std::string& id : t.Items()->Ids())
			if (const int n = t.Store().Count(id)) store[id] = n;

		for (const TribeMember& m : t.Members())
		{
			const Person* person = t.People().Find(m.Name);
			if (m_TelemetryKnown.insert(m.Name).second)
			{
				TelemetryIndividual who;
				who.Clan = m_TelemetryClan;
				who.Member = m.Name;
				who.Role = m.Role;
				who.Joined = t.Time();
				if (person)
				{
					who.Female = person->Female;
					who.Mother = person->Mother;
					who.Father = person->Father;
					who.Generation = person->Generation;
					who.Genes = NumbersJson(person->Genes);
					who.Traits = NumbersJson(person->Traits);
				}
				m_Telemetry->Individual(who);
			}
			TelemetrySample s;
			s.Clan = m_TelemetryClan;
			s.Member = m.Name;
			s.Role = m.Role;
			s.Job = m.Job;
			s.Detail = m.Detail;
			s.Time = t.WorldSeconds();
			s.Day = dayNo;
			s.Hour = hour;
			s.Alive = !m.Dead;
			(m.Dead ? clan.Dead : clan.Alive) += 1;
			if (m.Body)
			{
				const glm::vec2 at = t.Position(m);
				s.X = static_cast<double>(at.x);
				s.Z = static_cast<double>(at.y);
				if (t.Regions()) s.Region = t.Regions()->RegionAt(at);
				std::map<std::string, float> bag;
				for (const ItemSlot& slot : m.Body->Bag().Stacks()) bag[slot.Id] += static_cast<float>(slot.Count);
				s.Bag = NumbersJson(bag);
			}
			const std::map<std::string, float> needs = t.NeedLevels(m);
			auto level = [&](const char* n) { const auto it = needs.find(n); return it == needs.end() ? -1.0 : static_cast<double>(it->second); };
			s.Hunger = level(NeedName::Hunger);
			s.Thirst = level(NeedName::Thirst);
			s.Rest = level(NeedName::Rest);
			s.Warmth = level(NeedName::Warmth);
			s.Health = level(NeedName::Health);
			if (person) s.Age = static_cast<double>(person->Age);
			s.Skills = NumbersJson(m.Skills);
			m_Telemetry->Sample(s);
		}
		if (t.Time() >= m_TelemetryRelationsNext)   // the bonds that matter (|bond| over 0.05), each pair once
		{
			m_TelemetryRelationsNext = t.Time() + day;
			{
				TelemetryClanDay d;
				d.Clan = m_TelemetryClan;
				d.Time = t.WorldSeconds();
				d.Day = dayNo;
				d.Members = clan.Alive;
				d.Buildings = clan.Buildings;
				Json techs = Json::array();
				for (const std::string& tech : t.Knowledge().Clan()) techs.push_back(tech);
				d.Techs = techs.dump();
				d.Beliefs = t.BeliefReport();
				d.Rites = t.RiteReport();
				double mood = 0.0;
				int n = 0;
				for (const TribeMember& m : t.Members()) if (!m.Dead) { mood += static_cast<double>(t.Mood(m.Name)); ++n; }
				d.Mood = n ? mood / n : 0.0;
				m_Telemetry->ClanDay(d);
			}
			for (const TribeMember& m : t.Members())
				for (const auto& [other, bond] : t.People().BondsOf(m.Name))
				{
					if (m.Name >= other || std::fabs(bond) < 0.05f) continue;
					TelemetryRelation r;
					r.Clan = m_TelemetryClan;
					r.Time = t.WorldSeconds();
					r.A = m.Name;
					r.B = other;
					r.Kin = t.People().Kin(m.Name, other);
					r.Bond = static_cast<double>(bond);
					r.Affinity = static_cast<double>(t.People().Affinity(t.Config.Society, m.Name, other));
					m_Telemetry->Relation(r);
				}
		}
		clan.Store = store.dump();
		m_Telemetry->ClanSample(clan);
	}
}
