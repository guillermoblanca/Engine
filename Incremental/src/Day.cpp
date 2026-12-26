#include "Day.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	namespace
	{
		using Json = nlohmann::json;
		glm::vec3 V3(const Json& j, const char* key, const glm::vec3& or_)
		{
			const auto it = j.find(key);
			return it == j.end() ? or_ : glm::vec3(it->at(0).get<float>(), it->at(1).get<float>(), it->at(2).get<float>());
		}
		float Smooth(float a, float b, float x) { return glm::smoothstep(a, b, x); }
		float Wrap(float x, float length) { x = std::fmod(x, length); return x < 0.0f ? x + length : x; }

		// Toward a body `turn` radians along its circle: 0 where it rises, pi/2 at its height, pi where it sets.
		glm::vec3 Along(const DayLook::Arc& arc, float turn)
		{
			const float az = glm::radians(arc.Azimuth), peak = glm::radians(arc.Peak);
			const glm::vec3 rise(std::sin(az + glm::half_pi<float>()), 0.0f, std::cos(az + glm::half_pi<float>()));
			const glm::vec3 top(std::sin(az) * std::cos(peak), std::sin(peak), std::cos(az) * std::cos(peak));
			return glm::normalize(rise * std::cos(turn) + top * std::sin(turn));
		}
	}

	bool DayClock::Valid() const
	{
		if (Points.size() < 2 || Points.front().x != 0.0f || std::fabs(Points.back().y - Points.front().y - 24.0f) > 1e-3f) return false;
		for (size_t i = 1; i < Points.size(); ++i) if (!(Points[i].x > Points[i - 1].x && Points[i].y > Points[i - 1].y)) return false;
		return true;
	}

	float DayClock::Hour(float seconds) const
	{
		seconds = Wrap(seconds, Length());
		size_t i = 1;
		while (i + 1 < Points.size() && seconds > Points[i].x) ++i;
		const glm::vec2 a = Points[i - 1], b = Points[i];
		return Wrap(a.y + (b.y - a.y) * (seconds - a.x) / (b.x - a.x), 24.0f);
	}

	float DayClock::Seconds(float hour) const
	{
		hour = Points.front().y + Wrap(hour - Points.front().y, 24.0f);
		size_t i = 1;
		while (i + 1 < Points.size() && hour > Points[i].y) ++i;
		const glm::vec2 a = Points[i - 1], b = Points[i];
		return Wrap(a.x + (b.x - a.x) * (hour - a.y) / (b.y - a.y), Length());
	}

	DayLook::State DayLook::At(const DayClock& clock, float seconds) const
	{
		State s;
		const float length = clock.Length();
		seconds = Wrap(seconds, length);
		// how far x is on from a going round the day, as a share of the way to b
		const auto along = [&](float a, float b) { const float way = Wrap(b - a, length); return way > 0.0f ? Wrap(seconds - a, length) / way : 0.0f; };

		// the light: between the two keys it is in, by the seconds (the hours are not all as long)
		size_t next = 0;
		float best = length + 1.0f;
		for (size_t i = 0; i < Keys.size(); ++i)
			if (const float to = Wrap(clock.Seconds(Keys[i].Hour) - seconds, length); to < best) { best = to; next = i; }
		const Key &b = Keys[next], &a = Keys[(next + Keys.size() - 1) % Keys.size()];
		const float t = Keys.size() < 2 ? 0.0f : std::clamp(along(clock.Seconds(a.Hour), clock.Seconds(b.Hour)), 0.0f, 1.0f);
		Key& k = s.Light;
		k.Hour = clock.Hour(seconds);
		// (brightness by its logarithm, as the eye has it: dusk falls evenly)
		k.Level = std::exp(glm::mix(std::log(std::max(a.Level, 1e-4f)), std::log(std::max(b.Level, 1e-4f)), t));
		k.Tint = glm::mix(a.Tint, b.Tint, t);
		k.Sun = glm::mix(a.Sun, b.Sun, t);
		for (float Key::* m : { &Key::SunLight, &Key::Moon, &Key::Stars, &Key::Fog, &Key::Shafts, &Key::Saturation, &Key::SplitTone, &Key::EyeMost, &Key::EyeLeast, &Key::EyeKey, &Key::Contrast, &Key::Mist }) k.*m = glm::mix(a.*m, b.*m, t);
		k.FogColor = glm::mix(a.FogColor, b.FogColor, t);
		k.SeaShallow = glm::mix(a.SeaShallow, b.SeaShallow, t);
		k.SeaDeep = glm::mix(a.SeaDeep, b.SeaDeep, t);

		// the sky: the last one that began to come in, over the one before
		best = length + 1.0f;
		for (size_t i = 0; i < Skies.size(); ++i)
			if (const float ago = Wrap(seconds - clock.Seconds(Skies[i].In), length); ago < best) { best = ago; s.To = static_cast<int>(i); }
		s.From = static_cast<int>((static_cast<size_t>(s.To) + Skies.size() - 1) % Skies.size());
		s.Blend = Skies.size() < 2 ? 1.0f : Smooth(0.0f, 1.0f, along(clock.Seconds(Skies[static_cast<size_t>(s.To)].In), clock.Seconds(Skies[static_cast<size_t>(s.To)].Full)));

		// the bodies: half a turn over the island, the rest of it under
		const auto turn = [&](const Arc& arc)
		{
			const float up = along(clock.Seconds(arc.Rise), clock.Seconds(arc.Set));
			if (up <= 1.0f) return up * glm::pi<float>();
			return glm::pi<float>() * (1.0f + along(clock.Seconds(arc.Set), clock.Seconds(arc.Rise)));
		};
		s.SunWay = Along(Sun, turn(Sun));
		s.MoonWay = Along(Moon, turn(Moon));
		const auto high = [](const glm::vec3& way) { return glm::degrees(std::asin(std::clamp(way.y, -1.0f, 1.0f))); };
		const float sun = k.SunLight * Smooth(-0.6f, 5.0f, high(s.SunWay));
		s.Night = high(s.SunWay) < -0.6f;
		const float moon = k.Moon * Smooth(3.0f, 12.0f, high(s.MoonWay)) * Smooth(-0.6f, -4.0f, high(s.SunWay));
		s.Colour = s.Night ? MoonColor * moon : k.Sun * sun;
		s.Way = s.Night ? s.MoonWay : s.SunWay;
		if (const float least = std::sin(glm::radians(4.0f)); s.Way.y < least)
		{
			const glm::vec2 flat = glm::normalize(glm::vec2(s.Way.x, s.Way.z)) * std::sqrt(1.0f - least * least);
			s.Way = { flat.x, least, flat.y };
		}
		return s;
	}

	bool DayLook::Lit(float hour, float turn, float early) const
	{
		if (LampsOn.y <= 0.0f) return true;
		return hour >= glm::mix(LampsOn.x, LampsOn.y, turn) - early || hour < glm::mix(LampsOff.x, LampsOff.y, turn);
	}

	float HoursShare(float hour, const glm::vec2& hours, float over)
	{
		const float length = Wrap(hours.y - hours.x, 24.0f), in = Wrap(hour - hours.x, 24.0f);
		if (length <= 0.0f) return 1.0f;
		if (in >= length) return 0.0f;
		over = std::min(over, 0.5f * length);
		return Smooth(0.0f, over, in) * Smooth(0.0f, over, length - in);
	}

	float DayLook::Turn(const Sky& sky, const State& state)
	{
		const glm::vec3& way = sky.Moon ? state.MoonWay : state.SunWay;
		return sky.Glow - 0.5f - std::atan2(way.z, way.x) / glm::two_pi<float>();   // (EnvUV, lib/sky)
	}

	std::string ReadDayClock(const Json& j, DayClock& clock)
	{
		clock.Points.clear();
		for (const Json& p : j.at("clock")) clock.Points.emplace_back(p.at(0).get<float>(), p.at(1).get<float>());
		clock.Start = j.value("start", clock.Points.empty() ? 6.0f : clock.Points.front().y);
		clock.Wake = j.value("wake", clock.Start);
		return clock.Valid() ? "" : "the clock's seconds and hours rise, from 0 s and over 24 hours";
	}

	std::string ReadDay(const Json& j, DayLook& day)
	{
		day = {};
		const auto arc = [&](const char* key, DayLook::Arc& a)
		{
			const Json& v = j.at(key);
			a = { v.at("peak").get<float>(), v.at("azimuth").get<float>(), v.at("rise").get<float>(), v.at("set").get<float>() };
			return a.Peak > 5.0f && a.Peak < 88.0f;
		};
		if (!arc("sun", day.Sun) || !arc("moon", day.Moon)) return "a body's peak is between 5 and 88 degrees";
		day.MoonColor = V3(j.at("moon"), "color", day.MoonColor);
		for (const Json& v : j.at("skies"))
			day.Skies.push_back({ v.at("map").get<std::string>(), v.at("in").get<float>(), v.at("full").get<float>(), v.value("glow", 0.5f), v.value("moon", false) });
		DayLook::Key k;
		for (const Json& v : j.at("keys"))   // (what a key does not say stays as in the one before)
		{
			const float before = day.Keys.empty() ? -1.0f : k.Hour;
			k.Hour = v.at("hour").get<float>();
			k.Level = v.value("level", k.Level);
			k.Tint = V3(v, "tint", k.Tint);
			k.Sun = V3(v, "sun", k.Sun);
			k.SunLight = v.value("sunLight", k.SunLight);
			k.Moon = v.value("moon", k.Moon);
			k.Stars = v.value("stars", k.Stars);
			k.Fog = v.value("fog", k.Fog);
			k.FogColor = V3(v, "fogColor", k.FogColor);
			k.Shafts = v.value("shafts", k.Shafts);
			k.Mist = v.value("mist", k.Mist);
			k.Saturation = v.value("saturation", k.Saturation);
			k.Contrast = v.value("contrast", k.Contrast);
			k.SplitTone = v.value("splitTone", k.SplitTone);
			k.EyeMost = v.value("eyeMost", k.EyeMost);
			k.EyeLeast = v.value("eyeLeast", k.EyeLeast);
			k.EyeKey = v.value("eyeKey", k.EyeKey);
			k.SeaShallow = V3(v, "seaShallow", k.SeaShallow);
			k.SeaDeep = V3(v, "seaDeep", k.SeaDeep);
			if (!(k.Hour > before && k.Hour < 24.0f)) return "the keys' hours rise, from 0 to 24";
			if (!(k.Level > 0.0f)) return "a key's level is over 0";
			day.Keys.push_back(k);
		}
		if (const auto it = j.find("lamps"); it != j.end())
		{
			day.LampsOn = { it->at("on").at(0).get<float>(), it->at("on").at(1).get<float>() };
			day.LampsOff = { it->at("off").at(0).get<float>(), it->at("off").at(1).get<float>() };
			if (!(day.LampsOff.x <= day.LampsOff.y && day.LampsOff.y < day.LampsOn.x && day.LampsOn.x <= day.LampsOn.y && day.LampsOn.y < 24.0f)) return "lamps: they go out in the morning and are lit in the evening";
		}
		if (const auto it = j.find("bounce"); it != j.end()) for (const Json& v : *it) day.Bounce.push_back(v.get<float>());
		for (const float h : day.Bounce) if (h <= day.Sun.Rise || h >= day.Sun.Set) return "bounce: hours of the day, with the sun up";
		return day.Has() ? "" : "it needs skies and keys";
	}
}
