#include "Controls.h"
#include "GB/Input/InputActions.h"
#include <algorithm>
#include <cctype>

namespace GB::Incremental
{
	using GB::Key;

	const std::vector<GameKey>& GameKeys()
	{
		static const std::vector<GameKey> keys = {
			{ "forward", "Forward", Key::W }, { "back", "Backward", Key::S }, { "left", "Left", Key::A }, { "right", "Right", Key::D },
			{ "run", "Run", Key::LeftShift }, { "jump", "Jump", Key::Space }, { "use", "Use", Key::E }, { "upgrades", "Upgrades", Key::Tab },
			{ "look", "Look round", Key::F }, { "eat", "Eat", Key::Q }, { "crop", "Another crop, remake a tool", Key::R }, { "bench", "Place the workbench", Key::B },
			{ "sweep", "Sweeping blow", Key::Z }, { "whistle", "Whistle", Key::X }, { "eye", "Stonecutter's eye", Key::C }, { "lantern", "Hand lantern", Key::V } };
		return keys;
	}

	std::array<Key, 16> KeyMap::Born()
	{
		std::array<Key, 16> born{};
		for (size_t i = 0; i < born.size(); ++i) born[i] = GameKeys().at(i).Born;
		return born;
	}

	bool KeyMap::Free(Key key)
	{
		return key != Key::Escape && key != Key::Enter && key != Key::LeftSuper && key != Key::RightSuper && !(key >= Key::D0 && key <= Key::D9) && *GB::KeyName(key) != 0;
	}

	void KeyMap::Read(const std::map<std::string, std::string>& moved)
	{
		m_Now = Born();
		std::array<Key, 16> next = m_Now;
		for (size_t i = 0; i < next.size(); ++i)
			if (const auto it = moved.find(GameKeys()[i].Id); it != moved.end())
				if (Key key; GB::FindKey(it->second, key) && Free(key)) next[i] = key;
		std::array<Key, 16> sorted = next;
		std::sort(sorted.begin(), sorted.end());
		if (std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end()) m_Now = next;
		m_Moved = m_Now != Born();
	}

	std::map<std::string, std::string> KeyMap::Written() const
	{
		std::map<std::string, std::string> out;
		for (size_t i = 0; i < m_Now.size(); ++i)
			if (m_Now[i] != GameKeys()[i].Born) out[GameKeys()[i].Id] = GB::KeyName(m_Now[i]);
		return out;
	}

	Key KeyMap::Of(Key born) const
	{
		if (m_Moved)
			for (size_t i = 0; i < m_Now.size(); ++i) if (GameKeys()[i].Born == born) return m_Now[i];
		return born;
	}

	Key KeyMap::Of(const std::string& id) const
	{
		for (size_t i = 0; i < m_Now.size(); ++i) if (id == GameKeys()[i].Id) return m_Now[i];
		return Key::Escape;
	}

	KeyMap::Bound KeyMap::Bind(const std::string& id, Key key)
	{
		if (!Free(key)) return Bound::No;
		size_t mine = 0;
		while (mine < m_Now.size() && id != GameKeys()[mine].Id) ++mine;
		if (mine == m_Now.size()) return Bound::No;
		Bound result = Bound::Yes;
		for (size_t i = 0; i < m_Now.size(); ++i)
			if (i != mine && m_Now[i] == key) { m_Now[i] = m_Now[mine]; result = Bound::Swapped; }
		m_Now[mine] = key;
		m_Moved = m_Now != Born();
		return result;
	}

	std::string KeyMap::Retell(const std::string& text, const std::function<std::string(Key)>& name) const
	{
		if (!m_Moved) return text;
		// one walk over the text, so a key that takes another's letter is not told twice
		const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || static_cast<unsigned char>(c) >= 0x80; };
		std::string out;
		out.reserve(text.size() + 8);
		for (size_t i = 0; i < text.size();)
		{
			if (text.compare(i, 3, "Tab") == 0 && (i == 0 || !letter(text[i - 1])) && (i + 3 >= text.size() || !letter(text[i + 3])))
			{
				out += name(Of(Key::Tab));
				i += 3;
				continue;
			}
			const char c = text[i], open = i > 0 ? text[i - 1] : ' ', close = i + 1 < text.size() ? text[i + 1] : ' ';
			if (c >= 'A' && c <= 'Z' && ((open == '[' && close == ']') || (open == '(' && close == ')'))) out += name(Of(static_cast<Key>(c)));
			else out += c;
			++i;
		}
		return out;
	}

	void MenuKeys::Read(const GB::IInputSource& input, float dt)
	{
		const std::array<bool, 6> now = { input.IsKeyDown(Key::Up), input.IsKeyDown(Key::Down), input.IsKeyDown(Key::Left), input.IsKeyDown(Key::Right), input.IsKeyDown(Key::Enter), input.IsKeyDown(Key::Tab) };
		bool arrow = false, fresh = false;
		for (size_t i = 0; i < 4; ++i) { arrow |= now[i] && m_Was[i]; fresh |= now[i] && !m_Was[i]; }
		m_Held = arrow && !fresh ? m_Held + std::min(dt, 0.1f) : 0.0f;
		const bool again = m_Held > 0.42f;
		if (again) m_Held -= 0.09f;
		const auto step = [&](size_t i) { return now[i] && (!m_Was[i] || again) ? 1 : 0; };
		m_DownStep += step(1) - step(0);
		m_AcrossStep += step(3) - step(2);
		m_Accept |= now[4] && !m_Was[4];
		m_Tab |= now[5] && !m_Was[5];
		m_Was = now;

		constexpr int kLast = static_cast<int>(Key::RightSuper);
		m_AllWas.resize(static_cast<size_t>(kLast) + 1, true);
		m_HasAny = false;
		for (int k = static_cast<int>(Key::Space); k <= kLast; ++k)
		{
			const Key key = static_cast<Key>(k);
			if (*GB::KeyName(key) == 0) continue;
			const bool down = input.IsKeyDown(key);
			if (down && !m_AllWas[static_cast<size_t>(k)]) { m_HasAny = true; m_AnyKey = key; }
			m_AllWas[static_cast<size_t>(k)] = down;
		}
	}

	void MenuKeys::Swallow()
	{
		m_Was.fill(true);
		m_AllWas.assign(m_AllWas.size(), true);
		m_DownStep = m_AcrossStep = 0;
		m_Held = 0.0f;
		m_Accept = m_Tab = m_HasAny = false;
	}

	bool MenuKeys::Any(Key& key)
	{
		if (!m_HasAny) return false;
		m_HasAny = false;
		key = m_AnyKey;
		return true;
	}
}
