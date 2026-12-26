#include "Options.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace GB::Incremental
{
	namespace
	{
		struct Picture { const char* Name; int Samples, Shadows; bool Lanterns, Sky, Shafts, Relief; float Scale; const char* Grass; };
		constexpr Picture kPictures[] = {
			{ "low", 2, 1024, false, false, false, false, 0.75f, "low" },
			{ "medium", 4, 2048, false, true, true, true, 1.0f, "medium" },
			{ "high", 4, 4096, true, true, true, true, 1.0f, "medium" },
			{ "ultra", 8, 4096, true, true, true, true, 1.0f, "ultra" } };

		std::string Grass(const Settings& s) { return s.GrassQuality.empty() ? "medium" : s.GrassQuality; }
		std::string Percent(float v) { return std::to_string(static_cast<int>(std::lround(100.0f * v))) + " %"; }

		// a value among a few: the one `step` places on, round and round
		template <class T, size_t N> T Next(const std::array<T, N>& all, const T& now, int step)
		{
			size_t at = 0;
			for (size_t i = 0; i < N; ++i) if (all[i] <= now) at = i;   // (all of them in order)
			return all[(at + N + static_cast<size_t>(step + static_cast<int>(N))) % N];
		}
		std::string NextWord(std::initializer_list<const char*> all, const std::string& now, int step)
		{
			const int n = static_cast<int>(all.size());
			int at = step > 0 ? -1 : 0;   // (one that is none of them goes to the first or the last)
			for (int i = 0; i < n; ++i) if (now == all.begin()[i]) at = i;
			return all.begin()[(at + step + n) % n];
		}

		struct SlideDef { const char* Id; float Settings::* Value; float Low, High, Step; };
		constexpr SlideDef kSlides[] = {
			{ "volume", &Settings::Volume, 0.0f, 1.0f, 0.05f }, { "effects", &Settings::Effects, 0.0f, 1.0f, 0.05f },
			{ "ambience", &Settings::Ambience, 0.0f, 1.0f, 0.05f }, { "interface", &Settings::Interface, 0.0f, 1.0f, 0.05f },
			{ "mouse", &Settings::Mouse, 0.2f, 3.0f, 0.1f }, { "fov", &Settings::Fov, 50.0f, 85.0f, 1.0f },
			{ "renderScale", &Settings::RenderScale, 0.5f, 1.0f, 0.05f }, { "shake", &Settings::Shake, 0.0f, 1.0f, 0.1f } };
		const SlideDef* FindSlide(const std::string& id)
		{
			for (const SlideDef& s : kSlides) if (id == s.Id) return &s;
			return nullptr;
		}

		struct Switch { const char* Id; bool Settings::* Value; };
		constexpr Switch kSwitches[] = { { "invertY", &Settings::InvertY }, { "lanternShadows", &Settings::LanternShadows }, { "skyShade", &Settings::SkyShade },
			{ "sunShafts", &Settings::SunShafts }, { "relief", &Settings::Relief }, { "vsync", &Settings::VSync }, { "fullscreen", &Settings::Fullscreen }, { "telemetry", &Settings::Telemetry }, { "hudLag", &Settings::HudLag } };
	}

	const char* OptionTabName(OptionTab tab)
	{
		constexpr const char* names[kOptionTabs] = { "Sound", "Controls", "Graphics", "Interface" };
		return names[std::clamp(static_cast<int>(tab), 0, kOptionTabs - 1)];
	}

	OptionTab ParseOptionTab(const std::string& name)
	{
		return name == "controls" ? OptionTab::Controls : name == "graphics" ? OptionTab::Graphics : name == "interface" ? OptionTab::Interface : OptionTab::Sound;
	}

	std::string PictureOf(const Settings& s)
	{
		for (const Picture& p : kPictures)
			if (s.Samples == p.Samples && s.ShadowSize == p.Shadows && s.LanternShadows == p.Lanterns && s.SkyShade == p.Sky && s.SunShafts == p.Shafts && s.Relief == p.Relief &&
				std::fabs(s.RenderScale - p.Scale) < 0.01f && Grass(s) == p.Grass) return p.Name;
		return "custom";
	}

	void SetPicture(Settings& s, const std::string& name)
	{
		for (const Picture& p : kPictures)
			if (name == p.Name)
			{
				s.Samples = p.Samples;
				s.ShadowSize = p.Shadows;
				s.LanternShadows = p.Lanterns;
				s.SkyShade = p.Sky;
				s.SunShafts = p.Shafts;
				s.Relief = p.Relief;
				s.RenderScale = p.Scale;
				s.GrassQuality = p.Grass;
			}
	}

	std::vector<OptionRow> OptionRows(OptionTab tab, const Settings& s, const KeyMap& keys)
	{
		std::vector<OptionRow> rows;
		int line = 0;
		const auto slider = [&](const char* id, const char* label, const std::string& value, const char* note = "")
		{
			const SlideDef* f = FindSlide(id);
			OptionRow r{ id, label, OptionRow::Kind::Slider, value };
			r.Share = std::clamp((s.*(f->Value) - f->Low) / (f->High - f->Low), 0.0f, 1.0f);
			r.Note = note;
			r.Line = line++;
			rows.push_back(r);
		};
		const auto choice = [&](const char* id, const char* label, const std::string& value, bool word, const char* note = "")
		{
			OptionRow r{ id, label, OptionRow::Kind::Choice, value, word };
			r.Note = note;
			r.Line = line++;
			rows.push_back(r);
		};
		const auto onOff = [&](const char* id, const char* label, bool on, const char* note = "") { choice(id, label, on ? "yes" : "no", true, note); };
		const auto level = [&](const char* id, const char* label, float v) { slider(id, label, Percent(v)); };
		switch (tab)
		{
		case OptionTab::Sound:
			level("volume", "General volume", s.Volume);
			level("effects", "Effects", s.Effects);
			level("ambience", "Sea, wind and animals", s.Ambience);
			level("interface", "Interface sounds", s.Interface);
			break;
		case OptionTab::Controls:
			slider("mouse", "Mouse speed", Percent(s.Mouse));
			onOff("invertY", "Mouse up looks down", s.InvertY);
			for (size_t i = 0; i < GameKeys().size(); ++i)
			{
				OptionRow r{ std::string("key:") + GameKeys()[i].Id, GameKeys()[i].Label, OptionRow::Kind::Key };
				r.On = keys.Of(std::string(GameKeys()[i].Id));
				r.Note = "Enter or click, and press the new key. If another action has it, they swap";
				r.Line = line + static_cast<int>(i) / 2;
				r.Column = static_cast<int>(i) % 2;
				rows.push_back(r);
			}
			line += static_cast<int>(GameKeys().size() + 1) / 2;
			break;
		case OptionTab::Graphics:
			choice("picture", "Quality", PictureOf(s), true, "Sets all the ones down to the grass at once");
			slider("renderScale", "Resolution of the island", Percent(s.RenderScale), "Lower is much faster and less sharp; the interface stays sharp");
			choice("samples", "Smooth edges", s.Samples <= 1 ? "off" : std::to_string(s.Samples) + "x", s.Samples <= 1);
			choice("shadowSize", "Shadows", s.ShadowSize >= 4096 ? "high" : s.ShadowSize >= 2048 ? "medium" : "low", true, "How fine their edge is");
			onOff("lanternShadows", "Lanterns throw shadows", s.LanternShadows);
			onOff("skyShade", "Shade in the corners", s.SkyShade);
			onOff("sunShafts", "Sun shafts and mist", s.SunShafts, "The light is seen in the air, and the dust that floats in it");
			onOff("relief", "Deep surfaces", s.Relief, "Joints, cracks and bark have depth from close by");
			choice("grass", "Grass", Grass(s), true, "How thick it is and how far it grows");
			slider("fov", "Field of view", std::to_string(static_cast<int>(std::lround(s.Fov))) + "\xC2\xB0", "Wider shows more of the island and draws more");
			onOff("vsync", "Vertical sync", s.VSync, "Off: more frames, and the picture may tear");
			onOff("fullscreen", "Full screen", s.Fullscreen);
			onOff("telemetry", "Measure performance", s.Telemetry, "Writes what each frame costs to files. F9 marks a spot that goes badly");
			break;
		case OptionTab::Interface:
			choice("uiScale", "Size", Percent(s.UiScale), false);
			choice("hud", "Look", s.Hud == "hologram" ? "all in hologram" : s.Hud == "flat" ? "all flat" : "flat, with holograms in the island", true);
			onOff("hudLag", "The holograms lag as you turn", s.HudLag);
			slider("shake", "Camera shake", Percent(s.Shake), "Take it off if it makes you dizzy");
			break;
		}
		for (const char* id : { "reset", "back" })
		{
			OptionRow r{ id, id[0] == 'r' ? "As the game brings it" : "Back", OptionRow::Kind::Press };
			r.Line = line;
			r.Column = id[0] == 'r' ? 0 : 1;
			rows.push_back(r);
		}
		return rows;
	}

	bool NudgeOption(Settings& s, const std::string& id, int step)
	{
		if (const SlideDef* f = FindSlide(id))
		{
			// (on the marks of its step, however it was left)
			const float mark = std::round((s.*(f->Value) - f->Low) / f->Step) + static_cast<float>(step);
			s.*(f->Value) = std::clamp(f->Low + mark * f->Step, f->Low, f->High);
			return true;
		}
		for (const Switch& w : kSwitches) if (id == w.Id) { s.*(w.Value) = !(s.*(w.Value)); return true; }
		if (id == "picture") SetPicture(s, NextWord({ "low", "medium", "high", "ultra" }, PictureOf(s), step));
		else if (id == "samples") s.Samples = Next(std::array{ 1, 2, 4, 8 }, s.Samples, step);
		else if (id == "shadowSize") s.ShadowSize = Next(std::array{ 1024, 2048, 4096 }, s.ShadowSize, step);
		else if (id == "grass") s.GrassQuality = NextWord({ "off", "low", "medium", "high", "ultra" }, Grass(s), step);
		else if (id == "uiScale") s.UiScale = Next(std::array{ 0.8f, 0.9f, 1.0f, 1.15f, 1.3f }, s.UiScale + 0.01f, step);
		else if (id == "hud") s.Hud = NextWord({ "mixed", "hologram", "flat" }, s.Hud, step);
		else return false;
		return true;
	}

	bool SlideOption(Settings& s, const std::string& id, float share)
	{
		const SlideDef* f = FindSlide(id);
		if (!f) return false;
		const float mark = std::round(std::clamp(share, 0.0f, 1.0f) * (f->High - f->Low) / f->Step);
		s.*(f->Value) = std::clamp(f->Low + mark * f->Step, f->Low, f->High);
		return true;
	}

	void ResetOptions(Settings& s, OptionTab tab)
	{
		const Settings born;
		switch (tab)
		{
		case OptionTab::Sound: s.Volume = born.Volume; s.Effects = born.Effects; s.Ambience = born.Ambience; s.Interface = born.Interface; break;
		case OptionTab::Controls: s.Mouse = born.Mouse; s.InvertY = born.InvertY; s.Keys.clear(); break;
		case OptionTab::Graphics:
			SetPicture(s, "high");
			s.GrassQuality.clear();
			s.Fov = born.Fov;
			s.VSync = born.VSync;
			s.Fullscreen = born.Fullscreen;
			s.Telemetry = born.Telemetry;
			break;
		case OptionTab::Interface: s.UiScale = born.UiScale; s.Hud = born.Hud; s.HudLag = born.HudLag; s.Shake = born.Shake; break;
		}
	}

	int StepRow(const std::vector<OptionRow>& rows, int from, int down, int across)
	{
		if (rows.empty()) return 0;
		from = std::clamp(from, 0, static_cast<int>(rows.size()) - 1);
		const OptionRow& at = rows[static_cast<size_t>(from)];
		const int lines = rows.back().Line + 1, line = (at.Line + down + lines) % lines, column = at.Column + across;
		int best = from;
		for (int i = 0; i < static_cast<int>(rows.size()); ++i)
		{
			const OptionRow& r = rows[static_cast<size_t>(i)];
			if (r.Line != line) continue;
			if (rows[static_cast<size_t>(best)].Line != line || r.Column == column) best = i;
		}
		return best;
	}
}
