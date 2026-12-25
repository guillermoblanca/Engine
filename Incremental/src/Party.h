#pragma once
#include "Net.h"
#include <memory>
#include <string>
#include <vector>

// A shared game as the application has it: what the rules of the party say (Coop.h) and the line that takes it (Net.h), together. Alone, neither.
namespace GB::Incremental
{
	class Party
	{
	public:
		enum class Kind { Alone, Host, Guest };
		// Opens the island of `game` to whoever has the code. False: there is no port for it.
		bool Open(Game& game, uint64_t content, uint16_t port = kCoopPort, bool outside = true);
		// Goes to somebody's island; `game` becomes it when they let one in (the event Welcome). False: there is no network.
		bool Join(Game& game, Game blank, uint64_t content, const Invite& to, const std::string& name);
		// Once a frame, before the game goes on. What happened stays in Events until the next one.
		void Update(float dt, const CoopPose& mine);
		void Close();                            // goodbye to everybody: alone again
		Kind What() const { return m_Host ? Kind::Host : m_Guest ? Kind::Guest : Kind::Alone; }
		bool Knocking() const { return m_Guest && !m_Guest->In(); }     // on the way to an island
		bool On() const { return m_Host || (m_Guest && m_Guest->In()); }
		bool Guest() const { return m_Guest && m_Guest->In(); }
		WayIn Way() const { return m_Door ? m_Door->Now() : WayIn{}; }
		std::string Code() const;                // the host's; "" while the address is being found out
		uint16_t Port() const { return m_Net ? m_Net->Port() : 0; }
		float RoundTrip() const { return m_Net ? m_Net->RoundTrip() : 0.0f; }
		int Others() const { return m_Host ? m_Host->Guests() : 0; }
		int Me() const { return Side() ? std::max(Side()->Me(), 0) : 0; }
		void SyncNow() { if (m_Host) m_Host->SyncNow(); }
		// Where somebody is seen now; null: nothing is known of them.
		const CoopPose* PoseOf(int player) const { return player >= 0 && player < static_cast<int>(m_Seen.size()) && m_Known[static_cast<size_t>(player)] ? &m_Seen[static_cast<size_t>(player)] : nullptr; }
		std::vector<CoopEvent> Events;

	private:
		CoopSide* Side() const { return m_Host ? static_cast<CoopSide*>(m_Host.get()) : m_Guest.get(); }
		std::unique_ptr<CoopHost> m_Host;
		std::unique_ptr<CoopGuest> m_Guest;
		std::unique_ptr<CoopNet> m_Net;
		std::unique_ptr<Doorway> m_Door;
		uint32_t m_Key = 0;
		std::vector<CoopPose> m_Seen = std::vector<CoopPose>(kPlayersMost);
		std::vector<bool> m_Known = std::vector<bool>(kPlayersMost);
	};
}
