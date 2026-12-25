// A shared game (Coop.h): the code, the messages, the host's side and the guest's.
#include "Coop.h"
#include "Save.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace GB::Incremental
{
	using json = nlohmann::json;

	namespace
	{
		constexpr char kLetters[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";   // (Crockford's: none that looks like another)
		constexpr float kPoseDelay = 0.12f;      // seconds behind, how the others are seen
		constexpr float kWorldMost = 5000.0f;
		constexpr int kWrongMost = 40;           // messages that are not one, before the line is cut

		uint8_t Sum(const uint8_t* b, size_t n)
		{
			uint32_t h = 2166136261u;
			for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
			return static_cast<uint8_t>(h ^ (h >> 8) ^ (h >> 16) ^ (h >> 24));
		}

		// numbers and short words, one after another, the low byte first
		struct Writer
		{
			std::string Bytes;
			void U8(uint8_t v) { Bytes.push_back(static_cast<char>(v)); }
			void U32(uint32_t v) { for (int i = 0; i < 4; ++i) U8(static_cast<uint8_t>(v >> (8 * i))); }
			void F(float v) { uint32_t u; std::memcpy(&u, &v, 4); U32(u); }
			void Word(const std::string& s) { const size_t n = std::min<size_t>(s.size(), 60); U8(static_cast<uint8_t>(n)); Bytes.append(s, 0, n); }
			void Long(const std::string& s) { U32(static_cast<uint32_t>(s.size())); Bytes += s; }
		};
		struct Reader
		{
			std::string_view Bytes;
			bool Ok = true;
			uint8_t U8() { if (Bytes.empty()) { Ok = false; return 0; } const uint8_t v = static_cast<uint8_t>(Bytes[0]); Bytes.remove_prefix(1); return v; }
			uint32_t U32() { uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(U8()) << (8 * i); return v; }
			float F(float most) { const uint32_t u = U32(); float v; std::memcpy(&v, &u, 4); if (!std::isfinite(v) || std::fabs(v) > most) { Ok = false; return 0.0f; } return v; }
			std::string Take(size_t n) { if (n > Bytes.size()) { Ok = false; return {}; } std::string s(Bytes.substr(0, n)); Bytes.remove_prefix(n); return s; }
			std::string Word() { return Take(U8()); }
			std::string Long() { return Take(U32()); }
		};

		void WritePose(Writer& w, const CoopPose& p)
		{
			w.F(p.Clock);
			for (int k = 0; k < 3; ++k) w.F(p.State.At[k]);
			w.F(p.State.Yaw);
			for (int k = 0; k < 3; ++k) w.F(p.State.Velocity[k]);
			w.U8(static_cast<uint8_t>((p.State.Air ? 1 : 0) | (p.State.Grips ? 2 : 0) | (static_cast<int>(p.State.Hold) << 2)));
			w.U8(static_cast<uint8_t>(p.State.ActCount));
			w.F(p.State.ActSeconds);
			w.Word(p.State.Act);
			w.Word(p.Tool);
			w.Word(p.Load);
		}
		bool ReadPose(Reader& r, CoopPose& p)
		{
			p.Clock = r.F(1e8f);
			for (int k = 0; k < 3; ++k) p.State.At[k] = r.F(kWorldMost);
			p.State.Yaw = std::remainder(r.F(1e4f), 6.2831853f);
			for (int k = 0; k < 3; ++k) p.State.Velocity[k] = r.F(200.0f);
			const uint8_t bits = r.U8();
			p.State.Air = bits & 1;
			p.State.Grips = bits & 2;
			p.State.Hold = static_cast<Holding>(std::min((bits >> 2) & 3, 2));
			p.State.ActCount = r.U8();
			p.State.ActSeconds = r.F(60.0f);
			p.State.Act = r.Word();
			p.Tool = r.Word();
			p.Load = r.Word();
			return r.Ok;
		}

		// A name as it will be read: no more than 20 letters, none that breaks a line. (The type has the Latin letters: Lang.)

	}

	std::string Invite::Code() const
	{
		uint8_t b[15];
		const auto put = [&](int at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + i] = static_cast<uint8_t>(v >> (24 - 8 * i)); };
		put(0, Address);
		put(4, Home);
		put(8, Key);
		b[12] = static_cast<uint8_t>(Port >> 8);
		b[13] = static_cast<uint8_t>(Port);
		b[14] = Sum(b, 14);
		std::string out;
		for (int i = 0; i < 24; ++i)
		{
			int v = 0;
			for (int k = 0; k < 5; ++k) { const int bit = 5 * i + k; v = 2 * v + ((b[bit / 8] >> (7 - bit % 8)) & 1); }
			if (i > 0 && i % 6 == 0) out += '-';
			out += kLetters[v];
		}
		return out;
	}

	bool Invite::Read(std::string_view code, Invite& out)
	{
		uint8_t b[15] = {};
		int n = 0;
		for (char c : code)
		{
			if (c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
			if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
			if (c == 'O') c = '0';
			if (c == 'I' || c == 'L') c = '1';
			const char* at = c ? std::strchr(kLetters, c) : nullptr;
			if (!at || n >= 24) return false;
			const int v = static_cast<int>(at - kLetters);
			for (int k = 0; k < 5; ++k) if ((v >> (4 - k)) & 1) { const int bit = 5 * n + k; b[bit / 8] = static_cast<uint8_t>(b[bit / 8] | (1 << (7 - bit % 8))); }
			++n;
		}
		if (n != 24 || Sum(b, 14) != b[14]) return false;
		const auto get = [&](int at) { return static_cast<uint32_t>(b[at]) << 24 | static_cast<uint32_t>(b[at + 1]) << 16 | static_cast<uint32_t>(b[at + 2]) << 8 | b[at + 3]; };
		out.Address = get(0);
		out.Home = get(4);
		out.Key = get(8);
		out.Port = static_cast<uint16_t>(b[12] << 8 | b[13]);
		return out.Port != 0;
	}

	std::string CleanName(const std::string& s)
	{
		std::string out;
		for (size_t i = 0; i < s.size() && out.size() < 24;)
		{
			const unsigned char c = static_cast<unsigned char>(s[i]);
			if (c >= 0x20 && c < 0x7f) { out += s[i]; ++i; }
			else if ((c == 0xC2 || c == 0xC3) && i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) { out.append(s, i, 2); i += 2; }
			else ++i;
		}
		const size_t a = out.find_first_not_of(' '), b = out.find_last_not_of(' ');
		return a == std::string::npos ? std::string() : out.substr(a, b - a + 1);
	}
	uint64_t ContentMark(const std::string& contentDir)
	{
		std::vector<std::filesystem::path> files;
		std::error_code ec;
		for (const auto& f : std::filesystem::directory_iterator(contentDir, ec))
			if (f.path().extension() == ".json") files.push_back(f.path());
		std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.filename().string() < b.filename().string(); });
		uint64_t h = 14695981039346656037ull;
		const auto add = [&](char c) { h = (h ^ static_cast<uint8_t>(c)) * 1099511628211ull; };
		for (const auto& f : files)
		{
			for (const char c : f.filename().string()) add(c);
			std::ifstream in(f, std::ios::binary);
			for (std::istreambuf_iterator<char> i(in), end; i != end; ++i) if (*i != '\r') add(*i);   // (git writes the ends of the lines its own way on Windows)
		}
		return h;
	}

	// ---- how the others are seen

	void PoseTrack::Add(const CoopPose& pose)
	{
		if (!m_Poses.empty() && pose.Clock <= m_Poses.back().Clock)
		{
			if (pose.Clock > m_Poses.back().Clock - 5.0f) return;   // (an old one, late)
			m_Poses.clear();                                        // (their clock began again)
		}
		if (m_Poses.empty() || pose.Clock - m_Poses.back().Clock > 1.0f) { m_Clock = pose.Clock - kPoseDelay; if (m_Poses.empty()) m_Now = pose; }
		m_Poses.push_back(pose);
		while (m_Poses.size() > 60) m_Poses.pop_front();
	}

	const CoopPose& PoseTrack::Update(float dt)
	{
		if (m_Poses.empty()) return m_Now;
		// the clock goes at its pace, a little faster or slower toward where it should be
		const float want = m_Poses.back().Clock - kPoseDelay;
		m_Clock += dt;
		m_Clock += (want - m_Clock) * std::min(1.0f, (std::fabs(want - m_Clock) > 0.5f ? 8.0f : 0.8f) * dt);
		while (m_Poses.size() > 1 && m_Poses[1].Clock <= m_Clock) m_Poses.pop_front();
		const CoopPose& a = m_Poses.front();
		if (m_Poses.size() == 1)
		{
			// (nothing newer: they go on a moment as they went, and stop)
			m_Now = a;
			const float on = std::clamp(m_Clock - a.Clock, 0.0f, 0.25f);
			m_Now.State.At += a.State.Velocity * on;
			if (m_Clock - a.Clock > 0.4f) m_Now.State.Velocity = glm::vec3(0.0f);
			return m_Now;
		}
		const CoopPose& b = m_Poses[1];
		const float x = std::clamp((m_Clock - a.Clock) / std::max(b.Clock - a.Clock, 1e-4f), 0.0f, 1.0f);
		m_Now = a;
		if (glm::length(b.State.At - a.State.At) < 6.0f) m_Now.State.At = glm::mix(a.State.At, b.State.At, x);   // (farther: they went through a door)
		m_Now.State.Velocity = glm::mix(a.State.Velocity, b.State.Velocity, x);
		m_Now.State.Yaw = a.State.Yaw + std::remainder(b.State.Yaw - a.State.Yaw, 6.2831853f) * x;
		return m_Now;
	}

	// ---- the host

	CoopHost::CoopHost(Game& game, uint64_t content, uint32_t key) : CoopSide(game), m_Content(content), m_Key(key)
	{
		game.OnOrder = [this](const Order& o) { Pass(o, -1); };
	}

	CoopHost::~CoopHost()
	{
		m_Game.OnOrder = nullptr;
		for (const auto& [line, g] : m_Guests) if (g.Player > 0) m_Game.Leave(g.Player);
	}

	int CoopHost::Guests() const { return static_cast<int>(std::count_if(m_Guests.begin(), m_Guests.end(), [](const auto& g) { return g.second.Player > 0; })); }

	void CoopHost::Close()
	{
		for (const auto& [line, g] : m_Guests) { Send(line, "B"); Cut.push_back(line); }
	}

	void CoopHost::Refuse(int to, const char* why)
	{
		Send(to, std::string("N") + why);
		Cut.push_back(to);
	}

	void CoopHost::Pass(const Order& order, int but)
	{
		Writer w;
		w.U8('O');
		w.U8(static_cast<uint8_t>(order.Player));
		w.Bytes += Orders::ToText(order);
		for (const auto& [line, g] : m_Guests) if (g.Player > 0 && line != but) Send(line, w.Bytes);
	}

	void CoopHost::Sync(Guest& g, int to, const std::map<std::string, std::string>& blocks)
	{
		Writer w;
		w.U8('S');
		w.U8(static_cast<uint8_t>(g.Player));
		w.U32(g.Heard);
		for (const auto& [name, text] : blocks)
		{
			std::string& has = g.Has[name];
			if (has == text) continue;
			has = text;
			w.Word(name);
			w.Long(text);
		}
		m_SyncBytes = w.Bytes.size();
		Send(to, std::move(w.Bytes));
	}

	void CoopHost::Receive(int from, std::string_view bytes)
	{
		if (bytes.empty()) return;
		Guest& g = m_Guests[from];
		g.Silent = 0.0f;
		Reader r{ bytes.substr(1) };
		bool good = false;
		if (bytes[0] == 'H' && g.Player < 0 && bytes.size() < 1024)
		{
			const json j = json::parse(bytes.substr(1), nullptr, false);
			if (!j.is_object() || !j.contains("key") || !j["key"].is_number_unsigned() || j["key"].get<uint64_t>() != m_Key) return Refuse(from, "key");
			if (j.value("protocol", json()) != json(kCoopProtocol) || j.value("content", json()) != json(m_Content)) return Refuse(from, "version");
			std::string name = j.contains("name") && j["name"].is_string() ? CleanName(j["name"].get<std::string>()) : std::string();
			if (name.empty()) return Refuse(from, "name");
			// two who are here do not have the same name
			const auto taken = [&](const std::string& n) { return std::any_of(m_Game.Players.begin(), m_Game.Players.end(), [&](const PlayerState& p) { return p.Here && p.Name == n; }); };
			for (int k = 2; taken(name) && k < 9; ++k) if (!taken(name + " " + std::to_string(k))) name += " " + std::to_string(k);
			const int place = m_Game.Join(name);
			if (place < 0) return Refuse(from, "full");
			g.Player = place;
			m_Tracks.erase(place);
			Sync(g, from, ShareBlocks(m_Game));
			m_SyncWait = std::min(m_SyncWait, 0.2f);   // (the others hear of them)
			Events.push_back({ CoopEvent::Kind::Joined, place, {}, name });
			good = true;
		}
		else if (bytes[0] == 'O' && g.Player > 0)
		{
			const uint32_t number = r.U32();
			Order o;
			if (r.Ok && Orders::FromText(r.Bytes, o))
			{
				o.Player = g.Player;
				g.Heard = number;
				good = Orders::Do(m_Game, o);
				if (good) { Pass(o, from); Events.push_back({ CoopEvent::Kind::Did, g.Player, std::move(o), {} }); }
			}
		}
		else if (bytes[0] == 'P' && g.Player > 0)
		{
			CoopPose p;
			if ((good = ReadPose(r, p)))
			{
				m_Tracks[g.Player].Add(p);
				Writer w;
				w.U8('P');
				w.U8(static_cast<uint8_t>(g.Player));
				WritePose(w, p);
				for (const auto& [line, other] : m_Guests) if (other.Player > 0 && line != from) Send(line, w.Bytes, false);
			}
		}
		else if (bytes[0] == 'B') { Cut.push_back(from); return Gone(from); }
		if (!good && ++g.Wrong > kWrongMost) { Cut.push_back(from); Gone(from); }
	}

	void CoopHost::Gone(int from)
	{
		const auto it = m_Guests.find(from);
		if (it == m_Guests.end()) return;
		const int player = it->second.Player;
		m_Guests.erase(it);
		if (player <= 0) return;
		const std::string name = m_Game.Players[static_cast<size_t>(player)].Name;
		m_Game.Leave(player);
		m_Tracks.erase(player);
		m_SyncWait = 0.0f;
		Events.push_back({ CoopEvent::Kind::Left, player, {}, name });
	}

	void CoopHost::Update(float dt, const CoopPose& mine)
	{
		m_Clock += dt;
		// (a line that has not said who it is in a while)
		std::vector<int> mute;
		for (auto& [line, g] : m_Guests) if (g.Player < 0 && (g.Silent += dt) > 10.0f) mute.push_back(line);
		for (const int line : mute) { Cut.push_back(line); m_Guests.erase(line); }
		if (Guests() == 0) { m_SyncWait = kSyncEvery; return; }
		if ((m_PoseWait -= dt) <= 0.0f)
		{
			m_PoseWait = std::max(m_PoseWait + kPoseEvery, 0.0f);
			CoopPose p = mine;
			p.Clock = m_Clock;
			Writer w;
			w.U8('P');
			w.U8(0);
			WritePose(w, p);
			for (const auto& [line, g] : m_Guests) if (g.Player > 0) Send(line, w.Bytes, false);
		}
		if ((m_SyncWait -= dt) <= 0.0f)
		{
			m_SyncWait = kSyncEvery;
			const auto blocks = ShareBlocks(m_Game);
			for (auto& [line, g] : m_Guests) if (g.Player > 0) Sync(g, line, blocks);
		}
	}

	// ---- a guest

	CoopGuest::CoopGuest(Game& game, Game blank, uint64_t content, uint32_t key, const std::string& name) : CoopSide(game), m_Blank(std::move(blank))
	{
		m_Blank.OnOrder = nullptr;
		Send("H" + json{ { "protocol", kCoopProtocol }, { "content", content }, { "key", key }, { "name", CleanName(name) } }.dump());
	}

	CoopGuest::~CoopGuest() { m_Game.OnOrder = nullptr; }

	void CoopGuest::Close() { if (!m_Over) Send("B"); m_Over = true; }

	void CoopGuest::Receive(int, std::string_view bytes)
	{
		if (bytes.empty() || m_Over) return;
		Reader r{ bytes.substr(1) };
		switch (bytes[0])
		{
		case 'S': Take(bytes.substr(1)); break;
		case 'O':
		{
			if (!m_In) break;
			Order o;
			o.Player = r.U8();
			if (r.Ok && o.Player != m_Me && Orders::FromText(r.Bytes, o) && Orders::Do(m_Game, o)) Events.push_back({ CoopEvent::Kind::Did, o.Player, std::move(o), {} });
			break;
		}
		case 'P':
		{
			const int who = r.U8();
			CoopPose p;
			if (ReadPose(r, p) && who < kPlayersMost * 8) m_Tracks[who].Add(p);
			break;
		}
		case 'N':
			m_Over = true;
			Events.push_back({ CoopEvent::Kind::Refused, 0, {}, std::string(bytes.substr(1, 20)) });
			break;
		case 'B': Gone(0); break;
		default: break;
		}
	}

	void CoopGuest::Gone(int)
	{
		if (m_Over) return;
		m_Over = true;
		if (m_In) Events.push_back({ CoopEvent::Kind::Closed, 0, {}, {} });
		else Events.push_back({ CoopEvent::Kind::Refused, 0, {}, "silent" });
	}

	void CoopGuest::Take(std::string_view bytes)
	{
		Reader r{ bytes };
		const int me = r.U8();
		const uint32_t heard = r.U32();
		while (r.Ok && !r.Bytes.empty())
		{
			const std::string name = r.Word();
			std::string text = r.Long();
			if (r.Ok) m_Blocks[name] = std::move(text);
		}
		if (!r.Ok) return;
		Game next = m_Blank;
		if (!LoadShared(next, m_Blocks) || me <= 0 || me >= static_cast<int>(next.Players.size()) || !next.Players[static_cast<size_t>(me)].Here) return;
		next.Acting = me;

		// it left a moment ago: the island goes on until now, and what the host had not heard of is done again
		for (float left = std::min(0.5f * m_Lag, 0.5f); left > 0.001f; left -= 0.05f) next.Tick(std::min(left, 0.05f));
		while (!m_Unheard.empty() && m_Unheard.front().first <= heard) m_Unheard.pop_front();
		for (const auto& [number, order] : m_Unheard) Orders::Do(next, order);

		if (m_In)
		{
			// what is only of whoever has it in hand, and never left here
			PlayerState& mine = next.Me();
			PlayerState& was = m_Game.Me();
			mine.Crack = was.Crack;
			mine.Swaying = was.Swaying;
			mine.Streak = was.Streak;
			mine.Rod = was.Rod;
			mine.LastSale = was.LastSale;
			mine.LastGiven = was.LastGiven;
			next.Mine.Shake = m_Game.Mine.Shake;
			next.Mine.LastTip = m_Game.Mine.LastTip;
			for (size_t i = 0; i < next.Nodes.size() && i < m_Game.Nodes.size(); ++i) next.Nodes[i].Shake = m_Game.Nodes[i].Shake;
			// two copies that go on by themselves part a little: an automaton on the same errand stays where it was seen, and so does the train
			for (size_t i = 0; i < next.Bots.size() && i < m_Game.Bots.size(); ++i)
			{
				Bot& b = next.Bots[i];
				const Bot& a = m_Game.Bots[i];
				if (b.Kind == a.Kind && b.Task == a.Task && b.Target == a.Target && !b.Route.empty() && glm::length(b.At - a.At) < 1.0f) { b.At = a.At; b.Yaw = a.Yaw; }
			}
			MineState::TrainState& t = next.Mine.Train;
			const MineState::TrainState& s = m_Game.Mine.Train;
			if (t.Route == s.Route && std::fabs(t.S - s.S) < (m_Game.Riding() ? 4.0f : 0.8f)) { t.S = s.S; if (m_Game.Riding()) t.V = s.V; }
		}
		// who came and who went
		const auto here = [](const Game& g, size_t i) { return i < g.Players.size() && g.Players[i].Here; };
		if (m_In)
			for (size_t i = 0; i < std::max(next.Players.size(), m_Game.Players.size()); ++i)
			{
				if (static_cast<int>(i) == me || here(next, i) == here(m_Game, i)) continue;
				const bool came = here(next, i);
				if (!came) m_Tracks.erase(static_cast<int>(i));
				Events.push_back({ came ? CoopEvent::Kind::Joined : CoopEvent::Kind::Left, static_cast<int>(i), {}, (came ? next : m_Game).Players[i].Name });
			}
		next.OrderDepth = 0;
		next.OnOrder = [this](const Order& o)
		{
			Writer w;
			w.U8('O');
			w.U32(++m_Said);
			w.Bytes += Orders::ToText(o);
			Send(std::move(w.Bytes));
			m_Unheard.emplace_back(m_Said, o);
		};
		m_Game = std::move(next);
		m_Me = me;
		++m_Syncs;
		if (!m_In) { m_In = true; Events.push_back({ CoopEvent::Kind::Welcome, me, {}, m_Game.Players[static_cast<size_t>(me)].Name }); }
	}

	void CoopGuest::Update(float dt, const CoopPose& mine)
	{
		m_Clock += dt;
		if (!m_In || m_Over || (m_PoseWait -= dt) > 0.0f) return;
		m_PoseWait = std::max(m_PoseWait + kPoseEvery, 0.0f);
		CoopPose p = mine;
		p.Clock = m_Clock;
		Writer w;
		w.U8('P');
		WritePose(w, p);
		Send(std::move(w.Bytes), false);
	}
}
