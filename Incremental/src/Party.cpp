#include "Party.h"
#include <algorithm>

namespace GB::Incremental
{
	bool Party::Open(Game& game, uint64_t content, uint16_t port, bool outside)
	{
		Close();
		m_Net = CoopNet::Listen(port);
		if (!m_Net) return false;
		m_Key = NewKey();
		m_Door = std::make_unique<Doorway>(m_Net->Port(), outside);
		m_Host = std::make_unique<CoopHost>(game, content, m_Key);
		return true;
	}

	bool Party::Join(Game& game, Game blank, uint64_t content, const Invite& to, const std::string& name)
	{
		Close();
		m_Net = CoopNet::Connect(to);
		if (!m_Net) return false;
		m_Guest = std::make_unique<CoopGuest>(game, std::move(blank), content, to.Key, name);
		return true;
	}

	void Party::Update(float dt, const CoopPose& mine)
	{
		Events.clear();
		CoopSide* side = Side();
		if (!side) return;
		if (m_Guest) m_Guest->Lag(m_Net->RoundTrip());
		side->Update(dt, mine);
		const bool knocking = Knocking();
		m_Net->Pump(*side);
		Events.swap(side->Events);
		// nobody answered at the address
		if (knocking && Knocking() && m_Net->Now() == CoopNet::State::Failed && Events.empty()) Events.push_back({ CoopEvent::Kind::Refused, 0, {}, "silent" });
		for (int i = 0; i < kPlayersMost; ++i)
		{
			const size_t k = static_cast<size_t>(i);
			m_Known[k] = i != side->Me() && side->Track(i).Any();
			if (m_Known[k]) m_Seen[k] = side->Track(i).Update(dt);
		}
	}

	void Party::Close()
	{
		if (CoopSide* side = Side())
		{
			if (m_Host) m_Host->Close();
			else m_Guest->Close();
			m_Net->Pump(*side);
			m_Net->Goodbye();
		}
		m_Host.reset();
		m_Guest.reset();
		m_Net.reset();
		m_Door.reset();
		m_Known.assign(m_Known.size(), false);
	}

	std::string Party::Code() const
	{
		const WayIn way = Way();
		if (!m_Host || !way.Done || (!way.Home && !way.Address)) return "";
		Invite i;
		i.Home = way.Home;
		i.Address = way.Address;
		i.Port = m_Net->Port();
		i.Key = m_Key;
		return i.Code();
	}
}
