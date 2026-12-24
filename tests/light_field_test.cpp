// GB/Renderer/LightField.h without a window: on open ground nothing changes, under a roof the sky goes, and a sunny wall lights what is in the
// shade in front of it, with its colour and from its side. The same with one thread or several.
#include "GB/Renderer/LightField.h"
#include <cmath>
#include <cstdio>

using namespace GB;

namespace
{
	int g_Failures = 0;
	void Expect(bool ok, const char* what)
	{
		if (ok) return;
		std::printf("FAIL: %s\n", what);
		++g_Failures;
	}

	LightVolume Flat()
	{
		LightVolume::Desc d;
		d.Min = { -30.0f, -30.0f };
		d.Max = { 30.0f, 30.0f };
		d.Height = [](float, float) { return 2.0f; };
		d.Colour = [](float, float) { return glm::vec3(0.3f); };
		return LightVolume(d);
	}

	// A sheet of `side` metres by `up`, from a corner along two axes.
	void Sheet(LightVolume& v, glm::vec3 corner, glm::vec3 a, glm::vec3 b, float la, float lb, glm::vec3 normal, glm::vec3 colour)
	{
		constexpr float kStep = 0.25f;
		for (float s = 0.5f * kStep; s < la; s += kStep)
			for (float t = 0.5f * kStep; t < lb; t += kStep) v.Add(corner + a * s + b * t, normal, kStep * kStep, colour, true);
	}
}

int GBTest_light_field(int, char**)
{
	const glm::vec3 up(0, 1, 0), x(1, 0, 0), z(0, 0, 1);
	LightFieldSettings s;
	s.SunWay = glm::normalize(glm::vec3(1.0f, -1.0f, 0.0f));   // from -x, 45 degrees high
	s.Sun = glm::vec3(3.0f);
	s.Sky = glm::vec3(0.3f);

	// ---- open ground
	const LightFieldData open = BakeLightField(Flat(), s);
	for (const glm::vec3& n : { up, x, -x, z, -up }) Expect(open.SkyAt({ 3.0f, 3.5f, 1.0f }, n) > 0.97f, "open ground: all of the sky, whichever way one faces");
	Expect(open.BounceAt({ 0, 3, 0 }, -up).r > 3.0f * open.BounceAt({ 0, 3, 0 }, up).r + 0.02f, "open ground: the light off the ground comes from below");

	// ---- a roof 12 m a side, 3 m over the ground
	LightVolume roofed = Flat();
	Sheet(roofed, { -6.0f, 5.0f, -6.0f }, x, z, 12.0f, 12.0f, up, glm::vec3(0.5f));
	const LightFieldData roof = BakeLightField(roofed, s);
	const float under = roof.SkyAt({ 0.0f, 2.2f, 0.0f }, up), beside = roof.SkyAt({ 20.0f, 2.2f, 0.0f }, up);
	std::printf("sky: under a roof %.2f, twenty metres away %.2f\n", under, beside);
	Expect(under < 0.4f && beside > 0.9f, "under a roof the sky goes, away from it it does not");

	// ---- a red wall facing the sun, another behind which it is dark
	LightVolume walled = Flat();
	Sheet(walled, { 4.0f, 2.0f, -8.0f }, up, z, 5.0f, 16.0f, -x, { 0.8f, 0.1f, 0.1f });
	const LightFieldData wall = BakeLightField(walled, s);
	const glm::vec3 lit = wall.BounceAt({ 1.0f, 3.7f, 0.0f }, x), away = wall.BounceAt({ 1.0f, 3.7f, 0.0f }, -x), behind = wall.BounceAt({ 7.0f, 3.7f, 0.0f }, -x);
	std::printf("bounce: facing the red wall (%.3f %.3f), with its back to it (%.3f %.3f), behind it (%.3f %.3f)\n", lit.r, lit.g, away.r, away.g, behind.r, behind.g);
	Expect(lit.r > 2.0f * lit.g, "a red wall gives red light");
	Expect(lit.r > 1.5f * away.r, "to what faces it");
	Expect(behind.r < 0.5f * lit.r, "and not on its other side");

	// ---- the same every time
	s.Parallel = false;
	const LightFieldData alone = BakeLightField(walled, s);
	bool same = alone.Points.size() == wall.Points.size();
	for (size_t i = 0; same && i < wall.Points.size(); ++i) same = alone.Points[i].Bounce == wall.Points[i].Bounce && alone.Points[i].Sky == wall.Points[i].Sky;
	Expect(same, "the same on one thread");
	bool sane = true;
	for (const LightFieldData* f : { &open, &roof, &wall })
		for (const LightFieldData::Point& p : f->Points) sane = sane && std::isfinite(p.Bounce.r + p.Way.x + p.SkyWay.y) && p.Bounce.r >= 0.0f && p.Sky >= 0.0f && p.Sky <= 1.001f && glm::length(p.Way) <= 1.001f;
	Expect(sane, "every value is one the shader can use");

	if (g_Failures) std::printf("FAILED (%d failures)\n", g_Failures);
	else std::printf("OK\n");
	return g_Failures ? 1 : 0;
}
