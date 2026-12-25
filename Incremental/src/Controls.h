#pragma once
#include "GB/Input/InputSource.h"
#include <array>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

// The game's keys and where the player has moved them (settings.json "keys"). The game goes on asking for the key an action was born with
// (E: use); BoundInput answers with the one it lies on now, so no code that reads a key knows it was moved. CPU only.
namespace GB::Incremental
{
	struct GameKey { const char* Id; const char* Label; GB::Key Born; };
	const std::vector<GameKey>& GameKeys();

	class KeyMap
	{
	public:
		enum class Bound { Yes, Swapped, No };   // Swapped: another action had it, and takes the one this leaves; No: a key that cannot be moved to

		// Written as { "use": "G" }: only what is moved. A name that is not one, or two actions on one key, leave the action where it was born.
		void Read(const std::map<std::string, std::string>& moved);
		std::map<std::string, std::string> Written() const;

		GB::Key Of(GB::Key born) const;                  // where the action born on that key lies now (another key: itself)
		GB::Key Of(const std::string& id) const;
		Bound Bind(const std::string& id, GB::Key key);
		static bool Free(GB::Key key);                   // Escape, Enter and the numbers of the tools stay as they are
		bool Moved() const { return m_Moved; }

		// A text of the game that names keys ("[E] sell", "(Tab)", "Tab: see it") with the ones they are now; `name` says a key as the player reads it.
		std::string Retell(const std::string& text, const std::function<std::string(GB::Key)>& name) const;

	private:
		std::array<GB::Key, 16> m_Now = Born();
		bool m_Moved = false;
		static std::array<GB::Key, 16> Born();
	};

	// The window's input through the map. The keys no action was born on, the mouse and the pads pass as they are.
	class BoundInput final : public GB::IInputSource
	{
	public:
		// `mute`: nothing is pressed (the island goes on under a menu).
		BoundInput(const GB::IInputSource& from, const KeyMap& keys, bool mute = false) : m_From(from), m_Keys(keys), m_Mute(mute) {}
		bool IsKeyDown(GB::Key key) const override { return !m_Mute && m_From.IsKeyDown(m_Keys.Of(key)); }
		bool IsMouseDown(GB::MouseButton button) const override { return !m_Mute && m_From.IsMouseDown(button); }
		std::pair<double, double> GetMousePosition() const override { return m_From.GetMousePosition(); }
		std::pair<double, double> GetMouseDelta() const override { return m_From.GetMouseDelta(); }
		float GetScrollDelta() const override { return m_Mute ? 0.0f : m_From.GetScrollDelta(); }
		bool IsGamepadConnected(int pad = 0) const override { return !m_Mute && m_From.IsGamepadConnected(pad); }
		bool IsGamepadButtonDown(GB::GamepadButton button, int pad = 0) const override { return !m_Mute && m_From.IsGamepadButtonDown(button, pad); }
		float GetGamepadAxis(GB::GamepadAxis axis, int pad = 0, float deadzone = 0.15f) const override { return m_Mute ? 0.0f : m_From.GetGamepadAxis(axis, pad, deadzone); }

	private:
		const GB::IInputSource& m_From;
		const KeyMap& m_Keys;
		bool m_Mute;
	};

	// The keys of a menu: the arrows (held, they repeat), Enter, and Tab from a tab to the next. Read once a frame; what is drawn takes them.
	class MenuKeys
	{
	public:
		void Read(const GB::IInputSource& input, float dt);
		void Swallow();                                  // what is down now does not count until it is let go
		int Down() { return std::exchange(m_DownStep, 0); }         // -1 up, 1 down
		int Across() { return std::exchange(m_AcrossStep, 0); }     // -1 left, 1 right
		bool Accept() { return std::exchange(m_Accept, false); }
		bool NextTab() { return std::exchange(m_Tab, false); }
		// A key pressed since the last frame, for an action that waits for its new one. False: none.
		bool Any(GB::Key& key);

	private:
		std::array<bool, 6> m_Was{};
		std::vector<bool> m_AllWas;
		float m_Held = 0.0f;
		int m_DownStep = 0, m_AcrossStep = 0;
		bool m_Accept = false, m_Tab = false, m_HasAny = false;
		GB::Key m_AnyKey = GB::Key::Space;
	};
}
