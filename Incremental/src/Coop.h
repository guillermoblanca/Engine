#pragma once
#include "Game.h"
#include "People.h"
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// A shared game: one opens their island (the host) and up to three come to it with its code (README «Multijugador»). CPU only and without
// sockets: these say what goes to whom, and Net.h takes it there; the test incremental_coop takes it by hand, late and lost.
//
// Every copy of the game goes on by itself (the same rules), so what one does is seen at once in their own. What each one does goes as an order
// (Orders.h): a guest's to the host, who does it and passes it on to the rest. The host's game is the true one: every few seconds its state goes
// to the guests (only the blocks that changed), who take it and do again on it what the host had not heard of yet. Where everybody is and what
// they are doing goes apart, many times a second, and may be lost.
namespace GB::Incremental
{
	constexpr int kCoopProtocol = 2;
	constexpr int kCoopPort = 27315;                 // UDP; the next ones if it is taken
	constexpr float kPoseEvery = 1.0f / 20.0f;       // seconds
	constexpr float kSyncEvery = 3.0f;
	constexpr size_t kCoopLargest = 4u << 20;        // bytes of a message

	// The code: where the host is (from outside and in their own house) and the key of this game. 24 letters and digits, in groups of six.
	struct Invite
	{
		uint32_t Address = 0, Home = 0;              // IPv4, a.b.c.d = a << 24 | ... ; 0 none
		uint16_t Port = 0;
		uint32_t Key = 0;
		std::string Code() const;
		static bool Read(std::string_view code, Invite& out);   // spaces, dashes and small letters do not matter; false: a letter is wrong
		bool operator==(const Invite&) const = default;
	};

	// What the game is made of (its data files): two that differ do not play together.
	uint64_t ContentMark(const std::string& contentDir);

	// A name as it can be shown and sent: up to 24 bytes of Latin-1 letters in UTF-8, without spaces around.
	std::string CleanName(const std::string& s);

	// How somebody is seen.
	struct CoopPose
	{
		PersonState State;
		std::string Tool;       // the element in the right hand ("" none)
		std::string Load;       // the resource in the arms ("" none)
		float Clock = 0.0f;     // when, by the clock of the one it is of
	};

	// The poses of somebody else, as they come: seen a moment late, so that there is always one before and one after.
	class PoseTrack
	{
	public:
		void Add(const CoopPose& pose);
		bool Any() const { return !m_Poses.empty(); }
		const CoopPose& Update(float dt);
	private:
		std::deque<CoopPose> m_Poses;
		CoopPose m_Now;
		float m_Clock = 0.0f;
	};

	struct CoopPacket { int To = 0; bool Reliable = true; std::string Bytes; };
	struct CoopEvent
	{
		enum class Kind { Joined, Left, Did, Welcome, Refused, Closed } What = Kind::Did;
		int Player = 0;
		Order Done;             // Did: what they did, just done in this copy
		std::string Name;       // Joined, Left; Refused: why ("key", "version", "full", "name")
	};

	// What the host and a guest have in common.
	class CoopSide
	{
	public:
		virtual ~CoopSide() = default;
		CoopSide(const CoopSide&) = delete;
		CoopSide& operator=(const CoopSide&) = delete;
		virtual void Receive(int from, std::string_view bytes) = 0;
		virtual void Gone(int from) = 0;             // the line with them is cut
		virtual void Update(float dt, const CoopPose& mine) = 0;
		virtual int Me() const = 0;
		PoseTrack& Track(int player) { return m_Tracks[player]; }
		std::vector<CoopPacket> Out;                 // to be sent (and emptied) by whoever takes them
		std::vector<int> Cut;                        // the lines to be cut, once that is sent
		std::vector<CoopEvent> Events;               // what the application shows (and empties)
	protected:
		explicit CoopSide(Game& game) : m_Game(game) {}
		Game& m_Game;
		std::map<int, PoseTrack> m_Tracks;
		float m_Clock = 0.0f, m_PoseWait = 0.0f;
	};

	class CoopHost : public CoopSide
	{
	public:
		// The game's OnOrder is taken for as long as this lives.
		CoopHost(Game& game, uint64_t content, uint32_t key);
		~CoopHost() override;                        // everybody leaves (their loads stay on the pile)
		void Receive(int from, std::string_view bytes) override;
		void Gone(int from) override;
		void Update(float dt, const CoopPose& mine) override;
		int Me() const override { return 0; }
		void SyncNow() { m_SyncWait = 0.0f; }        // (another round began: what they have is another island)
		void Close();                                // says goodbye to all
		int Guests() const;
		size_t SyncBytes() const { return m_SyncBytes; }   // of the last one
	private:
		struct Guest { int Player = -1; uint32_t Heard = 0; float Silent = 0.0f; std::map<std::string, std::string> Has; int Wrong = 0; };
		void Send(int to, std::string bytes, bool reliable = true) { Out.push_back({ to, reliable, std::move(bytes) }); }
		void Refuse(int to, const char* why);
		void Pass(const Order& order, int but);
		void Sync(Guest& g, int to, const std::map<std::string, std::string>& blocks);
		std::map<int, Guest> m_Guests;               // by line
		uint64_t m_Content;
		uint32_t m_Key;
		float m_SyncWait = kSyncEvery;
		size_t m_SyncBytes = 0;
	};

	class CoopGuest : public CoopSide
	{
	public:
		// `blank`: the same island just started (Game::Start), on which each state is read.
		CoopGuest(Game& game, Game blank, uint64_t content, uint32_t key, const std::string& name);
		~CoopGuest() override;
		void Receive(int from, std::string_view bytes) override;
		void Gone(int from) override;
		void Update(float dt, const CoopPose& mine) override;
		int Me() const override { return m_Me; }
		bool In() const { return m_In; }             // the island is the host's now
		void Close();
		void Lag(float seconds) { m_Lag = seconds; } // there and back
		int Syncs() const { return m_Syncs; }
	private:
		void Take(std::string_view bytes);
		void Send(std::string bytes, bool reliable = true) { Out.push_back({ 0, reliable, std::move(bytes) }); }
		Game m_Blank;
		uint32_t m_Said = 0;
		std::deque<std::pair<uint32_t, Order>> m_Unheard;   // done here, and not yet in a state of the host's
		std::map<std::string, std::string> m_Blocks;
		int m_Me = -1, m_Syncs = 0;
		bool m_In = false, m_Over = false;
		float m_Lag = 0.0f;
	};
}
