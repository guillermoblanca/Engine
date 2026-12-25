// The day of the incremental game: its clock, the way of the sun and the moon, the light by the hour, the skies that follow one another, and the
// hour of the game. CPU only.
#include "Day.h"
#include "Game.h"
#include "Look.h"
#include <cmath>
#include <cstdio>
#include <glm/gtc/constants.hpp>
#include <string>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}
	bool Near(float a, float b, float by) { return std::fabs(a - b) <= by; }
	float High(const glm::vec3& way) { return glm::degrees(std::asin(way.y)); }
}

int GBTest_incremental_day(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	std::string error = content.Load(dir);
	Check(error.empty(), error);
	Look look;
	error = LoadLook(dir, "real", look);
	Check(error.empty(), error);
	if (failures) return 1;
	ApplyLookGround(look, content);
	const DayClock& clock = content.Hand.Day;
	const DayLook& day = look.Day;
	Check(day.Has(), "the look has its day");
	if (!day.Has()) return 1;

	// the clock: 24 minutes, shared out as it was agreed, there and back
	Check(clock.Length() == 1440.0f, "a day is 24 minutes");
	Check(Near(clock.Seconds(11.0f) - clock.Seconds(6.0f), 360.0f, 0.1f) && Near(clock.Seconds(20.0f) - clock.Seconds(15.0f), 360.0f, 0.1f), "six minutes of morning and six of afternoon");
	Check(Near(clock.Seconds(5.999f) - clock.Seconds(21.0f), 300.0f, 0.5f), "five minutes of night");
	for (float s = 0.0f; s < clock.Length(); s += 7.3f) Check(Near(clock.Seconds(clock.Hour(s)), s, 0.05f), "seconds to an hour and back");

	// the picture's hour is the look as it is written
	{
		const DayLook::State s = day.At(clock, clock.Seconds(18.0f));
		const glm::vec3 look_ = look.SunColor * look.SunIntensity;
		const float az = glm::radians(look.SunAzimuth), el = glm::radians(look.SunElevation);
		const glm::vec3 at(std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el));
		Check(glm::distance(s.Colour, look_) < 0.02f, "at 18 h, the look's own sun");
		Check(glm::dot(s.Way, at) > std::cos(glm::radians(2.0f)), "and where it has it");
		Check(glm::distance(s.Light.FogColor, look.FogColor) < 1e-3f && Near(s.Light.Fog, look.FogDensity, 1e-5f) && Near(s.Light.Shafts, look.SunShafts, 1e-3f), "its haze and its rays");
		Check(glm::distance(s.Light.SeaShallow, look.SeaShallow) < 1e-3f && glm::distance(s.Light.SeaDeep, look.SeaDeep) < 1e-3f, "its sea");
		Check(day.Skies[static_cast<size_t>(s.To)].Map == look.SkyMap && s.Blend == 1.0f, "and its sky alone");
	}

	// all day long: nothing jumps, the sky is never without its light, and the light is of the body that is up
	const float step = 0.1f;
	DayLook::State last = day.At(clock, clock.Length() - step);
	float turned = 0.0f, jumped = 0.0f, noon = 0.0f, dark = 9.0f;
	bool swap = true, under = true, sky = true;
	for (float t = 0.0f; t < clock.Length(); t += step)
	{
		const DayLook::State s = day.At(clock, t);
		if (s.Night == last.Night) turned = std::max(turned, std::acos(std::min(glm::dot(s.Way, last.Way), 1.0f)));
		else swap = swap && glm::length(s.Colour) + glm::length(last.Colour) < 0.03f;
		jumped = std::max({ jumped, glm::distance(s.Colour, last.Colour), std::fabs(s.Light.Level - last.Light.Level) * 4.0f, glm::distance(s.Light.FogColor, last.Light.FogColor) });
		if (s.To == last.To) jumped = std::max(jumped, std::fabs(s.Blend - last.Blend));
		else sky = sky && last.Blend > 0.99f && s.Blend < 0.01f && s.From == last.To;
		under = under && s.Way.y > std::sin(glm::radians(3.9f)) && (glm::length(s.Colour) < 0.05f || High(s.Night ? s.MoonWay : s.SunWay) > -1.0f);
		noon = std::max(noon, High(s.SunWay));
		dark = std::min(dark, s.Light.Level);
		last = s;
	}
	std::fprintf(stderr, "day: the light turns %.5f rad at most in %.1f s, changes %.4f; the sun %.1f degrees high at its height; the darkest sky %.3f\n", turned, step, jumped, noon, dark);
	Check(turned < 0.002f, "the light goes round slowly");
	Check(jumped < 0.03f, "and changes without a jump");
	Check(swap, "the sun and the moon change over with no light");
	Check(sky, "one sky is all there before the next comes in");
	Check(under, "the light never comes from under the ground");
	Check(noon > 50.0f && noon < 60.0f, "the midday sun is high");
	Check(dark > 0.03f, "the night is not black");
	Check(High(day.At(clock, clock.Seconds(0.5f)).MoonWay) > 40.0f && High(day.At(clock, clock.Seconds(0.5f)).SunWay) < -20.0f, "the moon high at midnight, the sun under");

	// each sky's light is under its body: the map's column that the body shows is its glow (EnvUV, lib/sky)
	for (float h = 0.0f; h < 24.0f; h += 0.7f)
	{
		const DayLook::State s = day.At(clock, clock.Seconds(h));
		const DayLook::Sky& k = day.Skies[static_cast<size_t>(s.To)];
		const glm::vec3 way = k.Moon ? s.MoonWay : s.SunWay;
		const float u = std::atan2(way.z, way.x) / glm::two_pi<float>() + 0.5f + DayLook::Turn(k, s), off = u - k.Glow;
		Check(std::fabs(off - std::round(off)) < 1e-4f, "the glow of " + k.Map + " is under its light");
	}

	// the lanterns: out by day, all lit by night, one after another between; and what lives keeps its hours, past midnight too
	for (const float turn : { 0.0f, 0.5f, 1.0f })
	{
		for (const float h : { 8.0f, 12.0f, 18.0f }) Check(!day.Lit(h, turn), "no lantern burns by day");
		for (const float h : { 20.5f, 23.0f, 0.0f, 4.0f }) Check(day.Lit(h, turn), "they all burn by night");
	}
	const float dusk = 0.5f * (day.LampsOn.x + day.LampsOn.y);
	Check(day.Lit(dusk, 0.0f) && !day.Lit(dusk, 1.0f), "they are lit one after another");
	Check(day.Lit(18.0f, 1.0f, 2.6f), "one that is early burns before the others");
	Check(Near(HoursShare(1.0f, { 20.0f, 5.0f }), 1.0f, 1e-4f) && HoursShare(12.0f, { 20.0f, 5.0f }) == 0.0f && HoursShare(12.0f, glm::vec2(0.0f)) == 1.0f, "hours go past midnight; none are all");
	size_t own = 0, porch = 0;
	for (const LookLight& l : look.Lights) { own += l.Hours != glm::vec2(0.0f); porch += !l.Needs.empty(); if (l.Needs.rfind("village:", 0) != 0) Check(l.Needs.empty() || content.Econ.FindGoal(l.Needs) != nullptr, "a light waits for a goal there is: " + l.Needs); }
	Check(own > 0 && porch >= 3, "the empty house's light has hours of its own, and the house's wait for the house");
	for (const DecorPiece& p : look.Pieces)
	{
		if (!look.Lanterns.count(p.Model)) continue;
		bool lit = false;
		for (const LookLight& l : look.Lights) lit = lit || (glm::length(l.At - p.At) < 1.0f && l.Needs == p.Needs);
		Check(lit, "the glass of " + p.Model + " has its light beside it, there when it is");
	}
	for (const float h : day.Bounce) Check(High(day.At(clock, clock.Seconds(h)).SunWay) > 0.0f, "the bounced light is worked out for hours with the sun up");

	// the game's: it goes on with the play, sleeping ends in the morning, and it is saved
	std::vector<Placement> placements = content.Layout;
	for (const Placement& p : FeaturePlacements(content)) placements.push_back(p);
	Game game;
	game.Start(content, placements);
	Check(Near(game.Hour(), clock.Start, 0.01f), "a new game starts at its hour");
	const float before = game.DayTime;
	for (int i = 0; i < 100; ++i) game.Tick(0.1f);
	Check(Near(game.DayTime - before, 10.0f, 0.05f), "the hours go by with the play");
	game.DayTime = clock.Length() - 0.05f;
	game.Tick(0.1f);
	Check(game.DayTime < 0.1f, "and a day follows another");
	game.DayTime = clock.Seconds(23.0f);
	if (game.CanSleep()) { game.Sleep(); Check(Near(game.Hour(), clock.Wake, 0.01f), "sleeping goes on to the morning"); }
	else Check(false, "there is a bed from the start");

	std::fprintf(stderr, failures ? "FAILED\n" : "incremental day: ok\n");
	return failures ? 1 : 0;
}
