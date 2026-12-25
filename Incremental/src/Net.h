#pragma once
#include "Coop.h"
#include <cstdint>
#include <memory>
#include <string>

// The line of a shared game (Coop.h): UDP by ENet, one of its programs the server and the others its clients; and the way in to the server from
// outside: its address, and the port that its router lets through (UPnP). Nothing goes through a computer of nobody else's; only to know its own
// address from outside does the host ask a public STUN server (it sends it nothing). What is sent is not encrypted.
namespace GB::Incremental
{
	class CoopNet
	{
	public:
		enum class State { Listening, Connecting, Connected, Failed };
		// The server, at `port` or, if it is taken, one of the nine after it. Null: none is free (or there is no network).
		static std::unique_ptr<CoopNet> Listen(uint16_t port);
		// A client, by the address in their house and by the one outside at once: whichever answers.
		static std::unique_ptr<CoopNet> Connect(const Invite& to);
		~CoopNet();
		// What came to `side`, and what it has to say on its way. `wait`: milliseconds, for what is to come.
		void Pump(CoopSide& side, uint32_t wait = 0);
		State Now() const;
		uint16_t Port() const;
		float RoundTrip() const;       // seconds, of a client's (0: not connected)
		void Goodbye();                // what was said last leaves, and the lines are cut (at most a moment)
		static inline float Patience = 25.0f;   // seconds a line may be silent (somebody's disk or window held) before it is cut
	private:
		struct Impl;
		explicit CoopNet(std::unique_ptr<Impl> impl);
		std::unique_ptr<Impl> m_Impl;
	};

	// How to come to this computer: found out by another thread (a few seconds), and the port left open in the router until this goes.
	struct WayIn
	{
		bool Done = false;
		uint32_t Home = 0, Address = 0;   // in the house, from outside (0: not known)
		bool Opened = false;              // the router opens the port
		bool Shared = false;              // the router has no address of its own (its company shares one among many): nobody can come in from outside
	};
	class Doorway
	{
	public:
		// `outside`: ask the router and the STUN server; false: only the address in the house.
		explicit Doorway(uint16_t port, bool outside = true);
		~Doorway();                       // the port is closed again
		Doorway(const Doorway&) = delete;
		Doorway& operator=(const Doorway&) = delete;
		WayIn Now() const;
	private:
		struct Impl;
		std::shared_ptr<Impl> m_Impl;
	};

	bool PrivateAddress(uint32_t address);    // of a house or of a shared line: it means nothing outside
	std::string AddressText(uint32_t address);
	// STUN (RFC 5389): what is asked, and the address in the answer (0: it is not one).
	std::string StunQuestion(const uint8_t (&id)[12]);
	uint32_t StunAnswer(const std::string& bytes, const uint8_t (&id)[12]);
	uint32_t NewKey();                        // of a game: nobody guesses it
}
