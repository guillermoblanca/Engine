#include "GB/Game/Housing.h"

namespace GB
{
	const char* HousingKindName(HousingKind kind)
	{
		switch (kind)
		{
		case HousingKind::Common: return "common";
		case HousingKind::Barracks: return "barracks";
		default: return "family";
		}
	}

	bool ParseHousingKind(const std::string& name, HousingKind& out)
	{
		if (name.empty() || name == "family") { out = HousingKind::Family; return true; }
		if (name == "common") { out = HousingKind::Common; return true; }
		if (name == "barracks") { out = HousingKind::Barracks; return true; }
		return false;
	}

	const char* HousingStatusName(HousingStatus status)
	{
		switch (status)
		{
		case HousingStatus::Homeless: return "homeless";
		case HousingStatus::Beggar: return "beggar";
		case HousingStatus::Outskirts: return "outskirts";
		default: return "housed";
		}
	}

	bool HousingAdmits(HousingKind kind, bool adult, bool partnered, bool parent)
	{
		switch (kind)
		{
		case HousingKind::Barracks: return adult && !partnered && !parent;
		default: return true;
		}
	}

	void HousingLedger::Update(const std::map<std::string, bool>& inBed, bool village, double now, const HousingRules& rules)
	{
		m_Changes.clear();
		for (auto it = m_Entries.begin(); it != m_Entries.end();) it = inBed.count(it->first) ? std::next(it) : m_Entries.erase(it);
		for (const auto& [name, bed] : inBed)
		{
			Entry& e = m_Entries[name];
			const HousingStatus was = e.Status;
			if (bed || !village)
			{
				e.Since = -1.0;
				e.Status = HousingStatus::Housed;
				if (was == HousingStatus::Beggar || was == HousingStatus::Outskirts) m_Changes.push_back(name + " has a bed again");
				continue;
			}
			if (e.Since < 0.0) e.Since = now;
			const double out = now - e.Since;
			e.Status = out >= rules.OutskirtsAfter ? HousingStatus::Outskirts : (out >= rules.BeggarAfter ? HousingStatus::Beggar : HousingStatus::Homeless);
			if (e.Status != was)
			{
				if (e.Status == HousingStatus::Beggar) m_Changes.push_back(name + " has no bed and begs");
				else if (e.Status == HousingStatus::Outskirts) m_Changes.push_back(name + " lives on the outskirts");
			}
		}
	}

	HousingStatus HousingLedger::Of(const std::string& member) const
	{
		const auto it = m_Entries.find(member);
		return it == m_Entries.end() ? HousingStatus::Housed : it->second.Status;
	}

	double HousingLedger::OutSince(const std::string& member) const
	{
		const auto it = m_Entries.find(member);
		return it == m_Entries.end() ? -1.0 : it->second.Since;
	}

	int HousingLedger::Count(HousingStatus status) const
	{
		int n = 0;
		for (const auto& [name, e] : m_Entries) n += e.Status == status ? 1 : 0;
		return n;
	}

	std::vector<std::string> HousingLedger::Members(HousingStatus status) const
	{
		std::vector<std::string> out;
		for (const auto& [name, e] : m_Entries)
			if (e.Status == status) out.push_back(name);
		return out;
	}

	std::string HousingLedger::Summary() const
	{
		return "housed " + std::to_string(Count(HousingStatus::Housed)) + ", homeless " + std::to_string(Count(HousingStatus::Homeless)) + ", beggars " +
			std::to_string(Count(HousingStatus::Beggar)) + ", outskirts " + std::to_string(Count(HousingStatus::Outskirts));
	}
}
