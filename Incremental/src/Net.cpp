// The line of a shared game (Net.h).
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#endif
#include "Net.h"
#include <enet/enet.h>
#include <miniupnpc.h>
#include <upnpcommands.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <thread>

namespace GB::Incremental
{
	namespace
	{
		constexpr size_t kLines = 8;              // at the server's (some of them still saying who they are)
		constexpr size_t kChannels = 2;           // 0 what must arrive, 1 what may be lost
		constexpr double kConnectSeconds = 9.0;
		constexpr size_t kFromGuest = 64u << 10;  // bytes of a message to the server
		constexpr int kLease = 3600;              // seconds the router keeps the port open, asked again in good time

		bool Started()
		{
			static const bool ok = enet_initialize() == 0;
			return ok;
		}
		using Clock = std::chrono::steady_clock;
		double Since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }
		uint32_t FromNet(enet_uint32 host) { return ENET_NET_TO_HOST_32(host); }
		uint32_t ReadAddress(const char* text)
		{
			unsigned long a[4];
			for (int i = 0; i < 4; ++i)
			{
				if (*text < '0' || *text > '9') return 0;
				char* end = nullptr;
				a[i] = std::strtoul(text, &end, 10);
				if (a[i] > 255 || (i < 3 && *end != '.')) return 0;
				text = end + (i < 3 ? 1 : 0);
			}
			return static_cast<uint32_t>(a[0] << 24 | a[1] << 16 | a[2] << 8 | a[3]);
		}
	}

	struct CoopNet::Impl
	{
		ENetHost* Host = nullptr;
		bool Server = false;
		State Is = State::Failed;
		ENetPeer* Line = nullptr;                 // a client's, once it answers
		Clock::time_point Last = Clock::now();
		double Waited = 0.0;                      // for an answer; a frame that takes long (the island loading) does not eat it
		intptr_t Next = 1;                        // the number of the next line (0 is the server's)
		~Impl() { if (Host) enet_host_destroy(Host); }
		static int Number(const ENetPeer* p) { return static_cast<int>(reinterpret_cast<intptr_t>(p->data)); }
		ENetPeer* Find(int line) const
		{
			if (!Server) return Line;
			for (size_t i = 0; i < Host->peerCount; ++i)
				if (ENetPeer* p = &Host->peers[i]; p->data && p->state == ENET_PEER_STATE_CONNECTED && Number(p) == line) return p;
			return nullptr;
		}
	};

	CoopNet::CoopNet(std::unique_ptr<Impl> impl) : m_Impl(std::move(impl)) {}
	CoopNet::~CoopNet() = default;
	CoopNet::State CoopNet::Now() const { return m_Impl->Is; }
	uint16_t CoopNet::Port() const { return m_Impl->Host ? m_Impl->Host->address.port : 0; }
	float CoopNet::RoundTrip() const { return m_Impl->Line ? static_cast<float>(m_Impl->Line->roundTripTime) / 1000.0f : 0.0f; }

	std::unique_ptr<CoopNet> CoopNet::Listen(uint16_t port)
	{
		if (!Started()) return nullptr;
		auto impl = std::make_unique<Impl>();
		impl->Server = true;
		for (int k = 0; k < 10 && !impl->Host; ++k)
		{
			ENetAddress at{};
			at.host = ENET_HOST_ANY;
			at.port = static_cast<enet_uint16>(port + k);
			impl->Host = enet_host_create(&at, kLines, kChannels, 0, 0);
		}
		if (!impl->Host) return nullptr;
		impl->Host->maximumPacketSize = kFromGuest;
		enet_host_compress_with_range_coder(impl->Host);
		impl->Is = State::Listening;
		return std::unique_ptr<CoopNet>(new CoopNet(std::move(impl)));
	}

	std::unique_ptr<CoopNet> CoopNet::Connect(const Invite& to)
	{
		if (!Started()) return nullptr;
		auto impl = std::make_unique<Impl>();
		impl->Host = enet_host_create(nullptr, 2, kChannels, 0, 0);
		if (!impl->Host) return nullptr;
		impl->Host->maximumPacketSize = kCoopLargest;
		enet_host_compress_with_range_coder(impl->Host);
		for (const uint32_t address : { to.Home, to.Address == to.Home ? 0u : to.Address })
		{
			if (!address) continue;
			ENetAddress at{};
			at.host = ENET_HOST_TO_NET_32(address);
			at.port = to.Port;
			enet_host_connect(impl->Host, &at, kChannels, 0);
		}
		impl->Is = State::Connecting;
		return std::unique_ptr<CoopNet>(new CoopNet(std::move(impl)));
	}

	void CoopNet::Pump(CoopSide& side, uint32_t wait)
	{
		Impl& n = *m_Impl;
		if (n.Is == State::Failed) return;
		const auto send = [&]
		{
			if (!n.Server && n.Is != State::Connected) return;   // (it waits until there is a line)
			for (const CoopPacket& p : side.Out)
				if (ENetPeer* line = n.Find(p.To))
				{
					ENetPacket* packet = enet_packet_create(p.Bytes.data(), p.Bytes.size(), p.Reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
					if (packet && enet_peer_send(line, p.Reliable ? 0 : 1, packet) != 0) enet_packet_destroy(packet);
				}
			side.Out.clear();
			for (const int line : side.Cut) if (ENetPeer* p = n.Find(line)) enet_peer_disconnect_later(p, 0);
			side.Cut.clear();
		};
		send();
		ENetEvent e;
		for (int k = 0; k < 2000 && enet_host_service(n.Host, &e, k == 0 ? wait : 0) > 0; ++k)
		{
			if (e.type == ENET_EVENT_TYPE_CONNECT)
			{
				if (!n.Server && n.Line) { enet_peer_disconnect_now(e.peer, 0); continue; }   // (the other address answered first)
				enet_peer_timeout(e.peer, 32, static_cast<enet_uint32>(500.0f * Patience), static_cast<enet_uint32>(1000.0f * Patience));
				if (n.Server) e.peer->data = reinterpret_cast<void*>(n.Next++);
				else { n.Line = e.peer; n.Is = State::Connected; }
			}
			else if (e.type == ENET_EVENT_TYPE_RECEIVE)
			{
				if (n.Server ? e.peer->data != nullptr : e.peer == n.Line)
					side.Receive(n.Server ? Impl::Number(e.peer) : 0, std::string_view(reinterpret_cast<const char*>(e.packet->data), e.packet->dataLength));
				enet_packet_destroy(e.packet);
			}
			else if (e.type == ENET_EVENT_TYPE_DISCONNECT)
			{
				if (n.Server) { if (e.peer->data) side.Gone(Impl::Number(e.peer)); e.peer->data = nullptr; }
				else if (e.peer == n.Line) { n.Line = nullptr; n.Is = State::Failed; side.Gone(0); return; }
			}
		}
		n.Waited += std::min(Since(n.Last), 0.25);
		n.Last = Clock::now();
		if (n.Is == State::Connecting && n.Waited > kConnectSeconds) { n.Is = State::Failed; return; }
		send();   // (what it had to answer)
		enet_host_flush(n.Host);
	}

	void CoopNet::Goodbye()
	{
		Impl& n = *m_Impl;
		if (!n.Host || n.Is == State::Failed) return;
		for (size_t i = 0; i < n.Host->peerCount; ++i) if (n.Host->peers[i].state == ENET_PEER_STATE_CONNECTED) enet_peer_disconnect_later(&n.Host->peers[i], 0);
		const auto from = Clock::now();
		ENetEvent e;
		while (n.Host->connectedPeers > 0 && Since(from) < 0.4)
			if (enet_host_service(n.Host, &e, 20) > 0 && e.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(e.packet);
		n.Is = State::Failed;
	}

	// ---- the way in

	bool PrivateAddress(uint32_t a)
	{
		return a == 0 || a >> 24 == 10 || a >> 24 == 127 || a >> 20 == 0xAC1 || a >> 16 == 0xC0A8 || a >> 16 == 0xA9FE || a >> 22 == (100u << 2 | 1u);   // (100.64/10: a shared line's)
	}

	std::string AddressText(uint32_t a)
	{
		return std::to_string(a >> 24) + "." + std::to_string((a >> 16) & 255) + "." + std::to_string((a >> 8) & 255) + "." + std::to_string(a & 255);
	}

	std::string StunQuestion(const uint8_t (&id)[12])
	{
		std::string q("\x00\x01\x00\x00\x21\x12\xA4\x42", 8);
		q.append(reinterpret_cast<const char*>(id), 12);
		return q;
	}

	uint32_t StunAnswer(const std::string& s, const uint8_t (&id)[12])
	{
		const auto at = [&](size_t i) { return static_cast<uint32_t>(static_cast<uint8_t>(s[i])); };
		if (s.size() < 20 || at(0) != 1 || at(1) != 1 || s.compare(4, 4, "\x21\x12\xA4\x42", 4) != 0 || std::memcmp(s.data() + 8, id, 12) != 0) return 0;
		for (size_t i = 20; i + 4 <= s.size();)
		{
			const uint32_t type = at(i) << 8 | at(i + 1), size = at(i + 2) << 8 | at(i + 3);
			if (i + 4 + size > s.size()) return 0;
			if ((type == 0x0020 || type == 0x0001) && size >= 8 && at(i + 5) == 1)
			{
				const uint32_t a = at(i + 8) << 24 | at(i + 9) << 16 | at(i + 10) << 8 | at(i + 11);
				return type == 0x0020 ? a ^ 0x2112A442u : a;
			}
			i += 4 + (size + 3) / 4 * 4;
		}
		return 0;
	}

	uint32_t NewKey()
	{
		std::random_device dice;
		return static_cast<uint32_t>(dice());
	}

	struct Doorway::Impl
	{
		std::mutex Lock;
		std::condition_variable Told;
		WayIn Way;
		bool Stop = false, Over = false;

		static uint32_t AddressAtHome()
		{
			// (the address this computer would go out by: nothing is sent)
			ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
			if (s == ENET_SOCKET_NULL) return 0;
			ENetAddress away{}, here{};   // (not "far": a macro of the Windows headers)
			away.host = ENET_HOST_TO_NET_32(0x08080808u);
			away.port = 53;
			const bool ok = enet_socket_connect(s, &away) == 0 && enet_socket_get_address(s, &here) == 0;
			enet_socket_destroy(s);
			return ok ? FromNet(here.host) : 0;
		}

		static uint32_t AskStun(const char* server, uint16_t port)
		{
			ENetAddress to{};
			if (enet_address_set_host(&to, server) != 0) return 0;
			to.port = port;
			ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
			if (s == ENET_SOCKET_NULL) return 0;
			std::random_device dice;
			uint8_t id[12];
			for (uint8_t& b : id) b = static_cast<uint8_t>(dice());
			std::string q = StunQuestion(id);
			uint32_t got = 0;
			for (int k = 0; k < 2 && !got; ++k)
			{
				ENetBuffer out;
				out.data = q.data();
				out.dataLength = q.size();
				if (enet_socket_send(s, &to, &out, 1) <= 0) break;
				enet_uint32 what = ENET_SOCKET_WAIT_RECEIVE;
				if (enet_socket_wait(s, &what, 700) != 0 || !(what & ENET_SOCKET_WAIT_RECEIVE)) continue;
				char bytes[512];
				ENetBuffer in;
				in.data = bytes;
				in.dataLength = sizeof bytes;
				ENetAddress from{};
				if (const int n = enet_socket_receive(s, &from, &in, 1); n > 0) got = StunAnswer(std::string(bytes, static_cast<size_t>(n)), id);
			}
			enet_socket_destroy(s);
			return got;
		}

		static void Run(std::shared_ptr<Impl> self, uint16_t port, bool outside)
		{
			WayIn way;
			way.Home = AddressAtHome();
			UPNPUrls urls{};
			IGDdatas data{};
			bool router = false;
			char home[64] = {}, wan[64] = {};
			const std::string text = std::to_string(port);
			std::string lease = std::to_string(kLease);
			const auto open = [&]
			{
				int r = UPNP_AddPortMapping(urls.controlURL, data.first.servicetype, text.c_str(), text.c_str(), home, "Cala Automata", "UDP", nullptr, lease.c_str());
				if (r != UPNPCOMMAND_SUCCESS && lease != "0")   // (there are routers that only know how to open it for good: it is closed at the end)
				{
					r = UPNP_AddPortMapping(urls.controlURL, data.first.servicetype, text.c_str(), text.c_str(), home, "Cala Automata", "UDP", nullptr, "0");
					if (r == UPNPCOMMAND_SUCCESS) lease = "0";
				}
				return r == UPNPCOMMAND_SUCCESS;
			};
			if (outside)
			{
				int error = 0;
				if (UPNPDev* found = upnpDiscover(1500, nullptr, nullptr, 0, 0, 2, &error))
				{
					const int kind = UPNP_GetValidIGD(found, &urls, &data, home, sizeof home, wan, sizeof wan);
					router = kind != UPNP_NO_IGD;
					if (kind == UPNP_CONNECTED_IGD || kind == UPNP_PRIVATEIP_IGD)
					{
						if (const uint32_t a = ReadAddress(home)) way.Home = a;
						way.Opened = open();
					}
					freeUPNPDevlist(found);
				}
				const uint32_t router_has = ReadAddress(wan);
				uint32_t seen = AskStun("stun.l.google.com", 19302);
				if (!seen) seen = AskStun("stun.cloudflare.com", 3478);
				way.Address = seen ? seen : PrivateAddress(router_has) ? 0 : router_has;
				way.Shared = router_has != 0 && (PrivateAddress(router_has) || (seen != 0 && seen != router_has));
				if (PrivateAddress(way.Address)) way.Address = 0;
			}
			way.Done = true;
			std::unique_lock lock(self->Lock);
			self->Way = way;
			// it stays open while the game does
			while (!self->Told.wait_for(lock, std::chrono::seconds(kLease / 2), [&] { return self->Stop; }))
			{
				lock.unlock();
				if (way.Opened) open();
				lock.lock();
			}
			lock.unlock();
			if (way.Opened) UPNP_DeletePortMapping(urls.controlURL, data.first.servicetype, text.c_str(), "UDP", nullptr);
			if (router) FreeUPNPUrls(&urls);
			lock.lock();
			self->Over = true;
			self->Told.notify_all();
		}
	};

	Doorway::Doorway(uint16_t port, bool outside) : m_Impl(std::make_shared<Impl>())
	{
		if (!Started()) { m_Impl->Way.Done = m_Impl->Over = true; return; }
		std::thread(Impl::Run, m_Impl, port, outside).detach();
	}

	Doorway::~Doorway()
	{
		std::unique_lock lock(m_Impl->Lock);
		m_Impl->Stop = true;
		m_Impl->Told.notify_all();
		m_Impl->Told.wait_for(lock, std::chrono::milliseconds(1500), [this] { return m_Impl->Over; });   // (a router that does not answer is not waited for)
	}

	WayIn Doorway::Now() const
	{
		std::lock_guard lock(m_Impl->Lock);
		return m_Impl->Way;
	}
}
