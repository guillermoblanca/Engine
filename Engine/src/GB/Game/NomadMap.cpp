#include "GB/Game/NomadMap.h"
#include "GB/Game/PlanWorld.h"
#include "GB/World/Plan/PlanChunks.h"
#include "GB/World/Plan/WorldPlanImage.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		void Put(Image& im, int x, int y, uint8_t r, uint8_t g, uint8_t b)
		{
			if (x < 0 || y < 0 || x >= static_cast<int>(im.Width) || y >= static_cast<int>(im.Height)) return;
			uint8_t* p = &im.Pixels[(static_cast<size_t>(y) * im.Width + static_cast<size_t>(x)) * 4];
			p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
		}

		// A pixel `a` of the way from what is there to the colour (0 leaves it, 1 paints it).
		void Blend(Image& im, int x, int y, uint8_t r, uint8_t g, uint8_t b, float a)
		{
			if (x < 0 || y < 0 || x >= static_cast<int>(im.Width) || y >= static_cast<int>(im.Height)) return;
			uint8_t* p = &im.Pixels[(static_cast<size_t>(y) * im.Width + static_cast<size_t>(x)) * 4];
			const uint8_t c[3] = { r, g, b };
			for (int k = 0; k < 3; ++k) p[k] = static_cast<uint8_t>(std::lround(static_cast<float>(p[k]) + (static_cast<float>(c[k]) - static_cast<float>(p[k])) * a));
		}

		void FadedLine(Image& im, float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b, float a, int dash = 0)
		{
			const float len = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
			const int steps = std::max(1, static_cast<int>(std::ceil(len)));
			for (int s = 0; s <= steps; ++s)
			{
				if (dash > 0 && (s / dash) % 2 == 1) continue;
				const float t = static_cast<float>(s) / static_cast<float>(steps);
				Blend(im, static_cast<int>(std::lround(x0 + (x1 - x0) * t)), static_cast<int>(std::lround(y0 + (y1 - y0) * t)), r, g, b, a);
			}
		}

		void Line(Image& im, float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b)
		{
			const float len = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
			const int steps = std::max(1, static_cast<int>(std::ceil(len)));
			for (int s = 0; s <= steps; ++s)
			{
				const float t = static_cast<float>(s) / static_cast<float>(steps);
				Put(im, static_cast<int>(std::lround(x0 + (x1 - x0) * t)), static_cast<int>(std::lround(y0 + (y1 - y0) * t)), r, g, b);
			}
		}

		void MaterialColour(int m, uint8_t& r, uint8_t& g, uint8_t& b)
		{
			static const uint8_t c[][3] = { { 200, 110, 60 }, { 40, 40, 50 }, { 150, 150, 150 }, { 250, 250, 250 }, { 120, 170, 60 }, { 240, 220, 150 },
				{ 60, 200, 170 }, { 170, 170, 210 }, { 150, 60, 40 }, { 20, 20, 20 }, { 250, 200, 40 } };
			r = c[m][0]; g = c[m][1]; b = c[m][2];
		}
	}

	void AgeColour(const std::string& age, uint8_t& r, uint8_t& g, uint8_t& b)
	{
		// the colour of what each age works: grey flint, fired clay, green copper, gold bronze; the later ones pale
		if (age == "stone") { r = 120; g = 120; b = 125; }
		else if (age == "clay") { r = 200; g = 105; b = 55; }
		else if (age == "copper") { r = 40; g = 190; b = 160; }
		else if (age == "bronze") { r = 235; g = 185; b = 40; }
		else if (age.empty() || age == "-") { r = 255; g = 255; b = 255; }
		else { r = 230; g = 230; b = 240; }
	}

	void BandColour(int band, uint8_t& r, uint8_t& g, uint8_t& b)
	{
		static const uint8_t c[][3] = { { 230, 40, 40 }, { 40, 110, 240 }, { 250, 200, 30 }, { 170, 60, 220 }, { 30, 210, 210 }, { 250, 130, 30 },
			{ 240, 90, 180 }, { 250, 250, 250 }, { 120, 230, 60 }, { 120, 80, 40 } };
		const auto& k = c[static_cast<size_t>(std::max(0, band)) % 10];
		r = k[0]; g = k[1]; b = k[2];
	}

	Image RenderNomadMap(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const NomadWorld& world, int fogBand, uint32_t step, bool materials,
		uint32_t scale)
	{
		step = std::max(1u, step);
		scale = std::max(1u, scale);
		const Image base = RenderWorldPlan(plan, catalog, step);
		Image im;
		im.Width = base.Width * scale;
		im.Height = base.Height * scale;
		im.Pixels.resize(static_cast<size_t>(im.Width) * im.Height * 4);
		for (uint32_t y = 0; y < im.Height; ++y)
			for (uint32_t x = 0; x < im.Width; ++x)
			{
				const uint32_t bx = x / scale, by = y / scale;
				const uint8_t* s = &base.Pixels[(static_cast<size_t>(by) * base.Width + bx) * 4];
				uint8_t* d = &im.Pixels[(static_cast<size_t>(y) * im.Width + x) * 4];
				const bool seen = fogBand < 0 || world.Explored(fogBand, std::min(plan.N - 1, bx * step), std::min(plan.N - 1, by * step));
				for (int c = 0; c < 3; ++c) d[c] = seen ? s[c] : static_cast<uint8_t>(40 + s[c] / 5);
				d[3] = 255;
			}
		const float px = static_cast<float>(scale) / (plan.Desc.Cell * static_cast<float>(step));
		auto toPixel = [&](glm::vec2 p) { return (p - plan.Min) * px; };
		if (materials)
		{
			MaterialMask seenMask = 0xffff;
			if (const Band* b = world.Find(fogBand)) seenMask = b->Seen;
			for (uint32_t j = 0; j < plan.N; j += step)
				for (uint32_t i = 0; i < plan.N; i += step)
				{
					if (fogBand >= 0 && !world.Explored(fogBand, i, j)) continue;
					const MaterialMask m = static_cast<MaterialMask>(plan.Materials.empty() ? 0 : plan.Materials[plan.Index(i, j)] & seenMask);
					// One mark a cell, of the rarest material it holds (ores over clay over stone): the common ones would hide the rest.
					static const int order[] = { 6, 7, 8, 9, 3, 1, 10, 0, 4 };
					for (const int k : order)
						if (m & MaterialBit(static_cast<WorldMaterial>(k)))
						{
							uint8_t r, g, b;
							MaterialColour(k, r, g, b);
							const glm::vec2 c = toPixel(plan.CellCentre(i, j));
							Put(im, static_cast<int>(c.x), static_cast<int>(c.y), r, g, b);
							break;
						}
				}
		}
		for (const Band& b : world.Bands())
		{
			uint8_t r, g, bl;
			BandColour(b.Bandit ? 9 : b.Id, r, g, bl);
			// 2026-12-16: the trail fades with its age (full over the last two years, a ghost after eight), and a village's wanderings before it
			// settled are history: faint, under its roads and its fields
			for (size_t k = 1; k < b.Trail.size(); ++k)
			{
				const int day = k < b.TrailDay.size() ? b.TrailDay[k] : world.Day();
				const float years = static_cast<float>(world.Day() - day) / 365.0f;
				float alpha = 0.9f - 0.75f * std::clamp((years - 2.0f) / 6.0f, 0.0f, 1.0f);
				if (b.State == BandState::Settled || !b.Alive()) alpha = std::min(alpha, 0.3f);
				const glm::vec2 a = toPixel(b.Trail[k - 1]), c = toPixel(b.Trail[k]);
				FadedLine(im, a.x, a.y, c.x, c.y, r, g, bl, alpha);
			}
			if (b.State != BandState::Settled && b.Alive())
				for (const glm::vec2& c : b.CampSites)
				{
					const glm::vec2 p = toPixel(c);
					DrawDisc(im, p.x, p.y, 1.5f, r, g, bl);
				}
			// where its last expedition dug (a dashed line to the deposit)
			if (b.Alive() && b.LastExpeditionDay >= 0)
			{
				const glm::vec2 p = toPixel(b.Position), q = toPixel(b.LastExpedition);
				FadedLine(im, p.x, p.y, q.x, q.y, 255, 255, 255, 0.8f, 3);
				DrawDisc(im, q.x, q.y, 2.0f, 40, 190, 160);
			}
		}
		// Roads (H5): darker the more worn; then the bonds between villages (allies green, at war red).
		for (uint32_t j = 0; j < plan.N; j += step)
			for (uint32_t i = 0; i < plan.N; i += step)
			{
				const float w = world.RoadAt(i, j);
				if (w <= 0.0f) continue;
				const glm::vec2 c = toPixel(plan.CellCentre(i, j));
				const auto v = static_cast<uint8_t>(150.0f - 90.0f * w);
				const int half = static_cast<int>(scale / 2);
				for (int dy = -half; dy <= half; ++dy)
					for (int dx = -half; dx <= half; ++dx) Put(im, static_cast<int>(c.x) + dx, static_cast<int>(c.y) + dy, v, static_cast<uint8_t>(v * 0.8f), static_cast<uint8_t>(v * 0.55f));
			}
		const auto& bands = world.Bands();
		for (size_t a = 0; a < bands.size(); ++a)
			for (size_t c = a + 1; c < bands.size(); ++c)
			{
				const Band& x = bands[a];
				const Band& y = bands[c];
				if (!x.Alive() || !y.Alive() || x.State != BandState::Settled || y.State != BandState::Settled) continue;
				const bool allies = world.Allied(x.Id, y.Id), war = world.AtWar(x.Id, y.Id);
				if (!allies && !war) continue;
				const glm::vec2 p = toPixel(x.Position), q = toPixel(y.Position);
				FadedLine(im, p.x, p.y, q.x, q.y, war ? 220 : 60, war ? 30 : 200, war ? 30 : 60, war ? 0.9f : 0.45f);   // (alliances half seen: they cross the map)
			}
		for (const Band& b : world.Bands())
		{
			if (b.Bandit && !b.Alive()) continue;
			uint8_t r, g, bl;
			BandColour(b.Bandit ? 9 : b.Id, r, g, bl);
			const glm::vec2 p = toPixel(b.Position);
			if (b.State == BandState::Settled)
			{
				// the ring is its age of the material (AgeColour): white with no ladder
				uint8_t ar, ag, ab;
				AgeColour(world.AgeName(b), ar, ag, ab);
				DrawDisc(im, p.x, p.y, 8.0f, ar, ag, ab);
				DrawDisc(im, p.x, p.y, 5.0f, r, g, bl);
			}
			else if (b.Bandit)
			{
				Line(im, p.x - 4.0f, p.y - 4.0f, p.x + 4.0f, p.y + 4.0f, 0, 0, 0);
				Line(im, p.x - 4.0f, p.y + 4.0f, p.x + 4.0f, p.y - 4.0f, 0, 0, 0);
				DrawDisc(im, p.x, p.y, 2.0f, 200, 20, 20);
			}
			else
			{
				DrawDisc(im, p.x, p.y, 4.0f, 0, 0, 0);
				DrawDisc(im, p.x, p.y, 3.0f, r, g, bl);
			}
		}
		return im;
	}

	namespace
	{
		uint64_t PhotoMix(uint64_t x)
		{
			x += 0x9E3779B97F4A7C15ull;
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
			return x ^ (x >> 31);
		}
		float PhotoUnit(uint64_t a, uint64_t b) { return static_cast<float>(PhotoMix(a * 0x100000001B3ull ^ PhotoMix(b)) >> 40) / static_cast<float>(1ull << 24); }

		float Smoothstep01(float x)
		{
			const float t = std::clamp(x, 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}
		void Rect(Image& im, float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b)
		{
			for (int y = static_cast<int>(std::floor(y0)); y <= static_cast<int>(std::floor(y1)); ++y)
				for (int x = static_cast<int>(std::floor(x0)); x <= static_cast<int>(std::floor(x1)); ++x) Put(im, x, y, r, g, b);
		}
		// A disc with no rim (DrawDisc rims its discs: a small one would be all rim).
		void Fill(Image& im, float x, float y, float radius, uint8_t r, uint8_t g, uint8_t b)
		{
			radius = std::max(radius, 0.5f);
			for (int py = static_cast<int>(std::floor(y - radius)); py <= static_cast<int>(std::ceil(y + radius)); ++py)
				for (int px = static_cast<int>(std::floor(x - radius)); px <= static_cast<int>(std::ceil(x + radius)); ++px)
				{
					const float dx = static_cast<float>(px) + 0.5f - x, dy = static_cast<float>(py) + 0.5f - y;
					if (dx * dx + dy * dy <= radius * radius) Put(im, px, py, r, g, b);
				}
		}
		void Thick(Image& im, glm::vec2 a, glm::vec2 c, float width, uint8_t r, uint8_t g, uint8_t b)
		{
			const float len = glm::length(c - a);
			const int steps = std::max(1, static_cast<int>(std::ceil(len)));
			for (int s = 0; s <= steps; ++s)
			{
				const glm::vec2 p = a + (c - a) * (static_cast<float>(s) / static_cast<float>(steps));
				Fill(im, p.x, p.y, width * 0.5f, r, g, b);
			}
		}
	}

	bool VillagePlot::Inside(glm::vec2 p, float margin) const
	{
		float area = 0.0f;   // (twice the signed area: which way round the corners go)
		for (size_t k = 0; k < 4; ++k) area += Corners[k].x * Corners[(k + 1) % 4].y - Corners[(k + 1) % 4].x * Corners[k].y;
		const float sign = area < 0.0f ? -1.0f : 1.0f;
		for (size_t k = 0; k < 4; ++k)
		{
			const glm::vec2 a = Corners[k], e = Corners[(k + 1) % 4] - a;
			const float len = glm::length(e);
			if (len < 1e-4f) continue;
			if (sign * (e.x * (p.y - a.y) - e.y * (p.x - a.x)) / len < -margin) return false;
		}
		return true;
	}

	void MarkVillageGround(const VillageLayout& v, PlanVillageGround& out)
	{
		if (!v.Settled) return;
		out.Clearings.push_back({ v.Centre, v.Cleared, 0.6f * v.Cleared + 40.0f });
		for (const VillagePlot& f : v.Plots) out.Fields.push_back(f.Corners);
		for (const auto& path : v.Paths)
			for (size_t k = 1; k < path.size(); ++k) out.Tracks.push_back({ path[k - 1], path[k], 4.0f });
		for (const glm::vec2& h : v.Huts) out.Yards.push_back({ h, 7.0f, 0.7f });
		out.Yards.push_back({ v.Centre, 0.55f * v.Hamlet, 0.45f });
	}

	void MarkRoads(const NomadWorld& world, const WorldPlan& plan, glm::vec2 near, float radius, const VillageGround& dry, PlanVillageGround& out)
	{
		for (const NomadRoute& r : world.Routes())
		{
			const Band* ra = world.Find(r.A);
			const Band* rb = world.Find(r.B);
			if (!ra || !rb) continue;
			const uint32_t n = plan.N;
			std::vector<glm::vec2> pts{ ra->Position };
			std::vector<float> wear{ 0.0f };
			for (const uint32_t cell : r.Cells) { pts.push_back(plan.CellCentre(cell % n, cell / n)); wear.push_back(world.RoadAt(cell % n, cell / n)); }
			pts.push_back(rb->Position);
			wear.push_back(0.0f);
			for (size_t k = 0; k + 1 < pts.size(); ++k)
			{
				const glm::vec2 p0 = pts[k == 0 ? 0 : k - 1], p1 = pts[k], p2 = pts[k + 1], p3 = pts[std::min(pts.size() - 1, k + 2)];
				if (glm::length(p1 - near) > radius + 600.0f && glm::length(p2 - near) > radius + 600.0f) continue;
				const float width = 3.0f + 4.0f * std::max(wear[k], wear[k + 1]);
				glm::vec2 last = p1;
				const int steps = std::max(2, static_cast<int>(glm::length(p2 - p1) / 12.0f));
				for (int t = 1; t <= steps; ++t)
				{
					const float u = static_cast<float>(t) / static_cast<float>(steps), u2 = u * u, u3 = u2 * u;
					const glm::vec2 p = 0.5f * (2.0f * p1 + (p2 - p0) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 + (3.0f * p1 - p0 - 3.0f * p2 + p3) * u3);
					if (dry(p, nullptr) && dry(last, nullptr) && glm::length(p - near) < radius) out.Tracks.push_back({ last, p, width });
					last = p;
				}
			}
		}
	}

	float VillageFieldsFor(ClimateZone zone, float people)
	{
		switch (zone)
		{
		case ClimateZone::Tundra: return 0.0f;
		case ClimateZone::Taiga: return 0.2f * people;
		case ClimateZone::Desert: return 0.25f * people;
		case ClimateZone::Steppe: return 0.45f * people;
		case ClimateZone::Wetland: return 0.4f * people;
		default: return 0.5f * people;
		}
	}

	VillageLayout LayVillage(const NomadWorld& world, int band, const VillageGround& dry, float size, ClimateZone zone)
	{
		const Band* v = world.Find(band);
		if (!v) return VillageLayout();
		if (v->State != BandState::Settled)
		{
			VillageLayout lay;
			lay.Band = band;
			lay.Centre = v->Position;
			lay.People = static_cast<int>(std::round(v->Population));
			lay.Zone = zone;
			return lay;
		}
		VillageSpec spec;
		spec.Zone = zone;
		spec.Band = band;
		spec.Centre = v->Position;
		spec.People = v->Population;
		spec.Years = static_cast<float>(world.Day() - v->SettledDay) / 365.0f;
		spec.Fields = v->Fields;
		spec.Fought = v->Fights > 0;
		spec.Pottery = v->Knows(BandSkill::Pottery);
		spec.Smelting = v->Knows(BandSkill::Smelting);
		spec.Bronze = world.KnowsTech(*v, "alloying");
		return LayVillage(spec, dry, size);
	}

	VillageLayout LayVillage(const VillageSpec& spec, const VillageGround& dry, float size)
	{
		VillageLayout lay;
		const int band = spec.Band;
		const uint64_t seed = static_cast<uint64_t>(static_cast<uint32_t>(band));
		auto U = [&](uint64_t salt, uint64_t i) { return PhotoUnit(seed * 0x9E37ull + salt, i); };
		const glm::vec2 centre = spec.Centre;
		auto dir = [](float a) { return glm::vec2(std::cos(a), std::sin(a)); };
		lay.Band = band;
		lay.Centre = centre;
		lay.Zone = spec.Zone;
		lay.Settled = true;
		lay.People = static_cast<int>(std::round(spec.People));
		lay.Cleared = 60.0f + 5.5f * std::sqrt(std::max(spec.People, 0.0f) * std::max(1.0f, spec.Years));
		auto nearWater = [&](glm::vec2 p, float r)
		{
			for (int k = 0; k < 8; ++k)
				if (!dry(p + dir(0.785398f * static_cast<float>(k)) * r, nullptr)) return true;
			return !dry(p, nullptr);
		};
		// The huts: one a family, at least 16 m apart, in a hamlet that is longer one way than the other (along a turn of its own), not a disc.
		const int huts = std::max(1, static_cast<int>(std::ceil(spec.People / 5.0f)));
		const float hamlet = 14.0f + 9.0f * std::sqrt(static_cast<float>(huts));
		lay.Hamlet = hamlet;
		const float along = 6.2831853f * U(1, 0), stretch = 1.25f + 0.5f * U(1, 1);
		const glm::vec2 ax = dir(along), az(-ax.y, ax.x);
		for (int k = 0, tries = 0; k < huts && tries < huts * 80; ++tries)
		{
			const float a = 6.2831853f * U(2, static_cast<uint64_t>(tries) * 2);
			const float r = hamlet * std::sqrt(U(2, static_cast<uint64_t>(tries) * 2 + 1));
			const glm::vec2 p = centre + ax * (std::cos(a) * r * stretch) + az * (std::sin(a) * r / stretch);
			float steep = 0.0f;
			if (!dry(p, &steep) || steep > 0.3f || glm::length(p - centre) < 9.0f) continue;   // (the granary stands in the middle; no hut on a cliff)
			bool room = true;
			for (const glm::vec2& q : lay.Huts) room = room && glm::length(q - p) > 12.0f;
			if (!room) continue;
			lay.Huts.push_back(p);
			++k;
		}
		// The fields: a patchwork of blocks round the hamlet, nearest first (a ragged edge where they end): a grid of some 80 m turned its own
		// way whose corners wander a third of a block (neighbours share them: no gaps but the balks), each block cut into strips of 12-30 m
		// along one of its sides or the other, a balk of grass between any two strips, now and then a block or a strip left as meadow; on dry,
		// gentle ground it can walk to, until they make the hectares it works.
		const float reach = size * 0.5f, inner = hamlet * stretch + 14.0f;
		const float want = std::max(spec.Fields, 0.0f) * 1e4f;
		float worked = 0.0f;
		const float cell = 72.0f + 20.0f * U(20, 0), grid = 6.2831853f * U(20, 1);
		const glm::vec2 gx = dir(grid), gz(-gx.y, gx.x);
		const int span = static_cast<int>(reach / cell) + 1;
		auto corner = [&](int i, int j)
		{
			const uint64_t key = static_cast<uint64_t>(i + 4096) * 8192 + static_cast<uint64_t>(j + 4096);
			const glm::vec2 g = (glm::vec2(static_cast<float>(i), static_cast<float>(j)) + 0.66f * glm::vec2(U(21, key) - 0.5f, U(22, key) - 0.5f) - 0.5f) * cell;
			return centre + gx * g.x + gz * g.y;
		};
		struct Spot { float D; int I, J; };
		std::vector<Spot> spots;
		for (int j = -span; j < span; ++j)
			for (int i = -span; i < span; ++i)
			{
				const glm::vec2 mid = 0.25f * (corner(i, j) + corner(i + 1, j) + corner(i + 1, j + 1) + corner(i, j + 1));
				const uint64_t key = static_cast<uint64_t>(i + 4096) * 8192 + static_cast<uint64_t>(j + 4096);
				spots.push_back({ glm::length(mid - centre) * (0.85f + 0.3f * U(23, key)), i, j });
			}
		std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.D < b.D || (a.D == b.D && (a.I < b.I || (a.I == b.I && a.J < b.J))); });
		auto quadArea = [](const std::array<glm::vec2, 4>& c)
		{
			float s = 0.0f;
			for (size_t e = 0; e < 4; ++e) s += c[e].x * c[(e + 1) % 4].y - c[(e + 1) % 4].x * c[e].y;
			return 0.5f * std::abs(s);
		};
		for (const Spot& spot : spots)
		{
			if (worked >= want) break;
			const uint64_t id = static_cast<uint64_t>(spot.I + 4096) * 8192 + static_cast<uint64_t>(spot.J + 4096);
			std::array<glm::vec2, 4> b = { corner(spot.I, spot.J), corner(spot.I + 1, spot.J), corner(spot.I + 1, spot.J + 1), corner(spot.I, spot.J + 1) };
			bool off = false;
			for (const glm::vec2& q : b) off = off || glm::length(q - centre) < hamlet * stretch + 12.0f || glm::length(q - centre) > reach;   // (outside the palisade's line)
			off = off || glm::length(0.25f * (b[0] + b[1] + b[2] + b[3]) - centre) < inner + 10.0f;
			if (off || U(24, id) < 0.1f) continue;   // (over the hamlet or beyond; a pasture or a copse among the blocks)
			if (U(25, id) < 0.5f) b = { b[1], b[2], b[3], b[0] };   // (its strips along one side or the other)
			const float w = 0.5f * (glm::length(b[1] - b[0]) + glm::length(b[2] - b[3]));
			const int strips = std::max(1, static_cast<int>(std::round(w / (12.0f + 18.0f * U(26, id)))));
			std::vector<float> cuts(static_cast<size_t>(strips) + 1);
			for (int s = 0; s <= strips; ++s)
				cuts[static_cast<size_t>(s)] = s == 0 || s == strips ? static_cast<float>(s) / static_cast<float>(strips)
					: (static_cast<float>(s) + 0.3f * (U(27, id * 64 + static_cast<uint64_t>(s)) - 0.5f)) / static_cast<float>(strips);
			for (int s = 0; s < strips && worked < want; ++s)
			{
				const uint64_t sid = id * 64 + static_cast<uint64_t>(s);
				if (U(28, sid) < 0.08f) continue;   // (a strip of meadow)
				const float t0 = cuts[static_cast<size_t>(s)], t1 = cuts[static_cast<size_t>(s) + 1];
				VillagePlot f;
				f.Corners = { glm::mix(b[0], b[1], t0), glm::mix(b[0], b[1], t1), glm::mix(b[3], b[2], t1), glm::mix(b[3], b[2], t0) };
				glm::vec2 mean(0.0f);
				for (const glm::vec2& q : f.Corners) mean += 0.25f * q;
				for (glm::vec2& q : f.Corners)   // (the balk: each corner a little in)
				{
					const float len = glm::length(mean - q);
					if (len > 1e-3f) q += (mean - q) / len * std::min(1.6f, 0.25f * len);
				}
				f.Centre = mean;
				const float area = quadArea(f.Corners);
				f.Half = 0.5f * std::sqrt(area);
				const float crop = U(9, sid);
				f.Crop = crop < 0.45f ? 0 : (crop < 0.65f ? 1 : (crop < 0.82f ? 2 : 3));
				float slope = 0.0f;
				if (!dry(f.Centre, &slope) || slope > 0.25f || nearWater(f.Centre, std::min(f.Half * 1.1f, 25.0f))) continue;
				if (spec.Zone == ClimateZone::Desert && !nearWater(f.Centre, 90.0f) && !nearWater(f.Centre, 160.0f)) continue;   // (an oasis's fields: by the water)
				bool ok = true;
				for (const glm::vec2& q : f.Corners)
				{
					float steep = 0.0f;
					ok = ok && dry(q, &steep) && steep < 0.3f;
				}
				for (int k = 1; k < 12 && ok; ++k) ok = dry(glm::mix(centre, f.Centre, static_cast<float>(k) / 12.0f), nullptr);   // (none across a lake or a bay)
				if (!ok) continue;
				lay.Plots.push_back(f);
				worked += area;
			}
		}
		// The tracks: out along the hamlet's length both ways and one or two more, to the far edge of the fields that way, wandering a little.
		float farthest = hamlet * stretch + 30.0f;
		for (const VillagePlot& f : lay.Plots) farthest = std::max(farthest, glm::length(f.Centre - centre) + f.Half);
		std::vector<float> ways = { along, along + 3.14159265f };
		const int more = 1 + static_cast<int>(U(12, 0) * 2.0f);
		for (int k = 0; k < more; ++k) ways.push_back(along + 1.5707963f * (k % 2 ? -1.0f : 1.0f) + 0.6f * (U(12, static_cast<uint64_t>(k) + 1) - 0.5f));
		for (size_t w = 0; w < ways.size(); ++w)
		{
			std::vector<glm::vec2> path;
			const float phase = 6.2831853f * U(13, w);
			for (float d = 0.0f; d <= farthest; d += 12.0f)
			{
				const float a = ways[w] + 0.08f * std::sin(d / 70.0f + phase);
				const glm::vec2 p = centre + dir(a) * d;
				if (!dry(p, nullptr)) break;
				path.push_back(p);
			}
			if (path.size() > 2) lay.Paths.push_back(std::move(path));
		}
		// The palisade once it has fought: the outline of the huts (their convex hull, the granary's middle in it) grown by 9 m, a point every
		// 3 m, wobbling along it; a gate where each track leaves.
		if (spec.Fought)
		{
			lay.Palisade = true;
			std::vector<glm::vec2> pts = lay.Huts;
			pts.push_back(centre);
			if (pts.size() < 3) for (int k = 0; k < 3; ++k) pts.push_back(centre + dir(along + 2.0943951f * static_cast<float>(k)) * 10.0f);
			std::sort(pts.begin(), pts.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
			auto cross = [](glm::vec2 o, glm::vec2 a, glm::vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
			std::vector<glm::vec2> hull;   // (Andrew's monotone chain: counter-clockwise)
			for (int pass = 0; pass < 2; ++pass)
			{
				const size_t start = hull.size();
				for (size_t i = 0; i < pts.size(); ++i)
				{
					const glm::vec2 p = pass == 0 ? pts[i] : pts[pts.size() - 1 - i];
					while (hull.size() >= start + 2 && cross(hull[hull.size() - 2], hull.back(), p) <= 0.0f) hull.pop_back();
					hull.push_back(p);
				}
				hull.pop_back();
			}
			// grown by 9 m: each corner an arc between the outward normals of its two sides
			std::vector<glm::vec2> ring;
			const size_t hn = hull.size();
			for (size_t i = 0; i < hn; ++i)
			{
				const glm::vec2 prev = hull[(i + hn - 1) % hn], here = hull[i], next = hull[(i + 1) % hn];
				const glm::vec2 e0 = glm::normalize(here - prev + glm::vec2(1e-5f, 0.0f)), e1 = glm::normalize(next - here + glm::vec2(1e-5f, 0.0f));
				float a0 = std::atan2(e0.y, e0.x) - 1.5707963f, a1 = std::atan2(e1.y, e1.x) - 1.5707963f;   // (outward of a counter-clockwise hull: each side turned right)
				while (a1 < a0) a1 += 6.2831853f;
				const int steps = std::max(1, static_cast<int>((a1 - a0) / 0.3f));
				for (int s = 0; s <= steps; ++s) ring.push_back(here + dir(a0 + (a1 - a0) * static_cast<float>(s) / static_cast<float>(steps)) * 9.0f);
			}
			// a point every 3 m along it, moved along its normal by a slow wobble (and a little at random)
			float perimeter = 0.0f;
			for (size_t i = 0; i < ring.size(); ++i) perimeter += glm::length(ring[(i + 1) % ring.size()] - ring[i]);
			const int n = std::max(24, static_cast<int>(perimeter / 3.0f));
			const float phase0 = 6.2831853f * U(14, 0), phase1 = 6.2831853f * U(14, 1);
			size_t seg = 0;
			float segStart = 0.0f;
			for (int k = 0; k < n; ++k)
			{
				const float s = perimeter * static_cast<float>(k) / static_cast<float>(n);
				float segLen = glm::length(ring[(seg + 1) % ring.size()] - ring[seg]);
				while (s > segStart + segLen && seg + 1 < ring.size()) { segStart += segLen; ++seg; segLen = glm::length(ring[(seg + 1) % ring.size()] - ring[seg]); }
				const glm::vec2 a = ring[seg], b = ring[(seg + 1) % ring.size()];
				const glm::vec2 p = glm::mix(a, b, segLen > 1e-4f ? (s - segStart) / segLen : 0.0f);
				const glm::vec2 t = glm::normalize(b - a + glm::vec2(1e-5f, 0.0f)), normal(t.y, -t.x);
				const float wobble = 1.8f * std::sin(s / 23.0f + phase0) + 1.0f * std::sin(s / 9.0f + phase1) + 0.6f * (U(15, static_cast<uint64_t>(k)) - 0.5f);
				lay.Wall.push_back(p + normal * wobble);
			}
			for (int pass = 0; pass < 2; ++pass)
			{
				std::vector<glm::vec2> sm(lay.Wall.size());
				for (size_t k = 0; k < sm.size(); ++k)
					sm[k] = 0.25f * lay.Wall[(k + sm.size() - 1) % sm.size()] + 0.5f * lay.Wall[k] + 0.25f * lay.Wall[(k + 1) % sm.size()];
				lay.Wall = std::move(sm);
			}
			for (const std::vector<glm::vec2>& path : lay.Paths)
			{
				const glm::vec2 way = path.back() - centre;
				int best = 0;
				float most = -2.0f;
				for (size_t k = 0; k < lay.Wall.size(); ++k)
				{
					const float c = glm::dot(glm::normalize(lay.Wall[k] - centre), glm::normalize(way));
					if (c > most) { most = c; best = static_cast<int>(k); }
				}
				lay.Gates.push_back(best);
			}
		}
		lay.Granary = spec.Pottery ? 7.0f : 5.0f;
		lay.Kiln = spec.Pottery;
		lay.Furnace = spec.Smelting;
		lay.Bronze = spec.Bronze;
		return lay;
	}

	Villager VillagerAt(const VillageLayout& village, int index, int day, float hour)
	{
		Villager out;
		const uint64_t who = static_cast<uint64_t>(village.Band) * 1000003ull + static_cast<uint64_t>(index);
		out.Child = PhotoUnit(who, 1) < 0.3f;
		const glm::vec2 home = village.Huts.empty() ? village.Centre : village.Huts[static_cast<size_t>(index) % village.Huts.size()];
		// by day each goes to a field (most of the grown ones), the granary or round the huts (the children), a new one most days
		const uint64_t today = who * 31ull + static_cast<uint64_t>(std::max(day, 0));
		glm::vec2 work = village.Centre + glm::vec2(PhotoUnit(today, 2) - 0.5f, PhotoUnit(today, 3) - 0.5f) * (village.Hamlet * 1.4f);
		if (!out.Child && !village.Plots.empty() && PhotoUnit(today, 4) < 0.7f)
		{
			const VillagePlot& f = village.Plots[static_cast<size_t>(PhotoUnit(today, 5) * static_cast<float>(village.Plots.size())) % village.Plots.size()];
			work = f.Centre + glm::vec2(PhotoUnit(today, 6) - 0.5f, PhotoUnit(today, 7) - 0.5f) * (1.6f * f.Half);
		}
		const float leave = 6.0f + 1.5f * PhotoUnit(today, 8), back = 18.0f + 2.0f * PhotoUnit(today, 9);   // (the hours each sets out and comes home)
		const float walk = std::max(0.15f, glm::length(work - home) / 1.1f / 3600.0f);   // hours on the way (1.1 m/s)
		const float h = std::fmod(std::max(hour, 0.0f), 24.0f);
		glm::vec2 from = home, to = home;
		float t = 0.0f;
		if (h < leave || h >= back + walk) { out.Visible = h >= leave - 0.5f && h < back + walk + 0.5f; from = to = home + glm::vec2(PhotoUnit(today, 10) - 0.5f, PhotoUnit(today, 11) - 0.5f) * 6.0f; }
		else if (h < leave + walk) { from = home; to = work; t = (h - leave) / walk; }
		else if (h >= back) { from = work; to = home; t = (h - back) / walk; }
		else
		{
			// at work: a few steps about it now and then (a new spot every quarter of an hour)
			const uint64_t slot = static_cast<uint64_t>(h * 4.0f);
			from = to = work + glm::vec2(PhotoUnit(today ^ slot, 12) - 0.5f, PhotoUnit(today ^ slot, 13) - 0.5f) * 4.0f;
		}
		out.Position = glm::mix(from, to, std::clamp(t, 0.0f, 1.0f));
		const glm::vec2 d = to - from;
		out.Yaw = glm::length(d) > 0.01f ? std::atan2(d.x, d.y) : 6.2831853f * PhotoUnit(today, 14);
		return out;
	}

	Image RenderVillage(const WorldPlan& plan, const WorldBiomeCatalog& catalog, const NomadWorld& world, int band, float size, float metresPerPixel)
	{
		const Band* v = world.Find(band);
		if (!v) return Image();
		const glm::vec2 centre = v->Position;
		ChunkStreamer chunks(plan);
		ChunkStreamConfig config;
		config.LoadRadius = size * 0.75f;
		config.DropRadius = size;
		config.MaxBuilds = 4096;
		config.MaxResident = 4096;
		chunks.Update({ centre }, config);
		Image im = RenderChunkGround(chunks, catalog, centre, size, metresPerPixel);
		const glm::vec2 min = centre - size * 0.5f;
		auto px = [&](glm::vec2 p) { return (p - min) / metresPerPixel; };
		auto dry = [&](glm::vec2 p, float* slope = nullptr)
		{
			const WorldChunk* c = chunks.At(p);
			if (!c) return false;
			const float s = c->Spacing();
			const uint32_t i = std::min(c->Samples - 2, static_cast<uint32_t>(std::max(0.0f, (p.x - c->Min.x) / s)));
			const uint32_t j = std::min(c->Samples - 2, static_cast<uint32_t>(std::max(0.0f, (p.y - c->Min.y) / s)));
			if (c->Water[c->Index(i, j)] != 0) return false;
			if (slope)
			{
				const float h = c->Height[c->Index(i, j)];
				*slope = std::max(std::abs(c->Height[c->Index(i + 1, j)] - h), std::abs(c->Height[c->Index(i, j + 1)] - h)) / s;
			}
			return true;
		};

		// The trees of the biome (as many as its wood allows, in groves), cut back around the village: the clearing grows with its people and
		// the years it has burnt wood (the photo of a village a century old shows the woods gone far around it).
		{
			float maxWood = 0.001f;
			for (const WorldBiomeDef& b : catalog.Biomes) maxWood = std::max(maxWood, b.Wood);
			const float years = v->State == BandState::Settled ? static_cast<float>(world.Day() - v->SettledDay) / 365.0f : 0.0f;
			const float cleared = v->State == BandState::Settled ? 60.0f + 5.5f * std::sqrt(v->Population * std::max(1.0f, years)) : 25.0f;
			const float stepT = 7.0f;
			const int cells = static_cast<int>(size / stepT);
			for (int j = 0; j <= cells; ++j)
				for (int i = 0; i <= cells; ++i)
				{
					const uint64_t key = static_cast<uint64_t>(static_cast<int64_t>(std::floor((min.x) / stepT)) + i) * 1000003ull ^ static_cast<uint64_t>(static_cast<int64_t>(std::floor(min.y / stepT)) + j);
					const glm::vec2 p = glm::vec2(std::floor(min.x / stepT) + static_cast<float>(i), std::floor(min.y / stepT) + static_cast<float>(j)) * stepT +
						glm::vec2(PhotoUnit(key, 1), PhotoUnit(key, 2)) * stepT;
					const WorldChunk* c = chunks.At(p);
					if (!c) continue;
					const float sp = c->Spacing();
					const uint32_t si = std::min(c->Samples - 1, static_cast<uint32_t>(std::max(0.0f, (p.x - c->Min.x) / sp)));
					const uint32_t sj = std::min(c->Samples - 1, static_cast<uint32_t>(std::max(0.0f, (p.y - c->Min.y) / sp)));
					const size_t k = c->Index(si, sj);
					if (c->Water[k] != 0 || c->Biome[k] >= catalog.Biomes.size()) continue;
					const float wood = catalog.Biomes[c->Biome[k]].Wood / maxWood;
					const float grove = std::clamp((GB::TerrainNoise::Fbm(p.x / 140.0f, p.y / 140.0f, 3, 977u) - 0.35f) * 2.5f, 0.0f, 1.0f);
					float keep = wood * (0.25f + 0.75f * grove);
					const float d = glm::length(p - centre);
					keep *= Smoothstep01((d - cleared) / (0.6f * cleared + 40.0f));
					if (PhotoUnit(key, 3) >= keep) continue;
					const glm::vec2 q = px(p);
					const float r = (2.2f + 1.8f * PhotoUnit(key, 4)) / metresPerPixel;
					const auto& col = catalog.Biomes[c->Biome[k]].Color;
					Fill(im, q.x + 0.6f, q.y + 0.8f, r, static_cast<uint8_t>(col[0] * 0.25f), static_cast<uint8_t>(col[1] * 0.3f), static_cast<uint8_t>(col[2] * 0.25f));
					Fill(im, q.x, q.y, r * 0.9f, static_cast<uint8_t>(30 + col[0] * 0.2f), static_cast<uint8_t>(60 + col[1] * 0.25f), static_cast<uint8_t>(25 + col[2] * 0.15f));
					Fill(im, q.x - r * 0.25f, q.y - r * 0.3f, r * 0.45f, static_cast<uint8_t>(60 + col[0] * 0.25f), static_cast<uint8_t>(95 + col[1] * 0.25f), static_cast<uint8_t>(45 + col[2] * 0.15f));
				}
		}

		// The roads: earth tracks from village to village, a smooth curve through the centres of their cells, wider the more worn.
		for (const NomadRoute& r : world.Routes())
		{
			const Band* ra = world.Find(r.A);
			const Band* rb = world.Find(r.B);
			if (!ra || !rb) continue;
			const uint32_t n = plan.N;
			std::vector<glm::vec2> pts{ ra->Position };
			std::vector<float> wear{ 0.0f };
			for (const uint32_t cell : r.Cells) { pts.push_back(plan.CellCentre(cell % n, cell / n)); wear.push_back(world.RoadAt(cell % n, cell / n)); }
			pts.push_back(rb->Position);
			wear.push_back(0.0f);
			for (size_t k = 0; k + 1 < pts.size(); ++k)
			{
				const glm::vec2 p0 = pts[k == 0 ? 0 : k - 1], p1 = pts[k], p2 = pts[k + 1], p3 = pts[std::min(pts.size() - 1, k + 2)];
				if (glm::length(p1 - centre) > size && glm::length(p2 - centre) > size) continue;
				const float w = std::max(wear[k], wear[k + 1]);
				const float width = (2.5f + 4.0f * w) / metresPerPixel;
				glm::vec2 last = px(p1);
				for (int t = 1; t <= 16; ++t)
				{
					const float u = static_cast<float>(t) / 16.0f, u2 = u * u, u3 = u2 * u;
					const glm::vec2 p = 0.5f * (2.0f * p1 + (p2 - p0) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 + (3.0f * p1 - p0 - 3.0f * p2 + p3) * u3);
					const glm::vec2 q = px(p);
					if (dry(p))   // over water the track stops (a ford, a ferry): no road drawn across a lake
					{
						Thick(im, last, q, width + 1.5f, 120, 95, 60);
						Thick(im, last, q, width, 196, 170, 120);
					}
					last = q;
				}
			}
		}

		// The village's things (LayVillage, as the editor's 3D view lays them): the fields, the palisade, the huts, the granary.
		const VillageLayout lay = LayVillage(world, band, dry, size);
		for (const std::vector<glm::vec2>& path : lay.Paths)   // (the tracks: trodden earth)
			for (size_t k = 1; k < path.size(); ++k) Thick(im, px(path[k - 1]), px(path[k]), std::max(1.0f, 3.0f / metresPerPixel), 150, 125, 90);
		for (const VillagePlot& f : lay.Plots)
		{
			// grain gold, barley pale, pulses green, fallow earth; furrows along the field's first side
			static const uint8_t crops[][3] = { { 212, 180, 90 }, { 222, 205, 140 }, { 150, 170, 80 }, { 140, 105, 70 } };
			const auto& cc = crops[std::clamp(f.Crop, 0, 3)];
			glm::vec2 lo(1e9f), hi(-1e9f);
			for (const glm::vec2& q : f.Corners) { lo = glm::min(lo, px(q)); hi = glm::max(hi, px(q)); }
			const glm::vec2 along = glm::normalize(f.Corners[1] - f.Corners[0] + glm::vec2(1e-4f, 0.0f));
			for (int y = static_cast<int>(std::floor(lo.y)); y <= static_cast<int>(std::ceil(hi.y)); ++y)
				for (int x = static_cast<int>(std::floor(lo.x)); x <= static_cast<int>(std::ceil(hi.x)); ++x)
				{
					const glm::vec2 w = min + (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5f) * metresPerPixel;
					if (!f.Inside(w)) continue;
					const float furrow = std::fmod(std::abs(glm::dot(w, glm::vec2(-along.y, along.x))), 3.6f) < 1.2f ? 0.85f : 1.0f;
					Put(im, x, y, static_cast<uint8_t>(cc[0] * furrow), static_cast<uint8_t>(cc[1] * furrow), static_cast<uint8_t>(cc[2] * furrow));
				}
		}
		if (lay.Palisade)
			for (size_t k = 0; k < lay.Wall.size(); ++k)
			{
				bool gate = false;
				for (const int g : lay.Gates) gate = gate || k == static_cast<size_t>(g) || (k + 1) % lay.Wall.size() == static_cast<size_t>(g);
				if (!gate) Thick(im, px(lay.Wall[k]), px(lay.Wall[(k + 1) % lay.Wall.size()]), 1.0f, 90, 60, 30);
			}
		for (const glm::vec2& p : lay.Huts)
		{
			const glm::vec2 q = px(p);
			Fill(im, q.x + 1.5f, q.y + 1.8f, 6.0f / metresPerPixel, 35, 30, 20);
			Fill(im, q.x, q.y, 6.0f / metresPerPixel, 90, 55, 30);
			Fill(im, q.x - 0.8f, q.y - 0.8f, 4.4f / metresPerPixel, 185, 140, 80);
			Fill(im, q.x, q.y, 1.2f / metresPerPixel, 60, 40, 25);
		}
		if (lay.Granary > 0.0f)
		{
			const glm::vec2 q = px(centre);
			const float g = lay.Granary / metresPerPixel;
			Rect(im, q.x - g, q.y - g, q.x + g, q.y + g, 70, 50, 30);
			Rect(im, q.x - g + 1, q.y - g + 1, q.x + g - 1, q.y + g - 1, 185, 150, 95);
			if (lay.Kiln) Fill(im, q.x + g + 6.0f, q.y, 2.5f, 160, 70, 40);
			if (lay.Furnace) { Fill(im, q.x - g - 6.0f, q.y, 3.0f, 40, 40, 40); Fill(im, q.x - g - 6.0f, q.y, 1.5f, 240, 120, 30); }
			if (lay.Bronze) { Fill(im, q.x - g - 6.0f, q.y + 9.0f, 3.0f, 40, 40, 40); Fill(im, q.x - g - 6.0f, q.y + 9.0f, 1.5f, 235, 185, 40); }   // (a second hearth: the bronze smiths)
		}
		// The others nearby: villages as a ring, bands as a dot.
		for (const Band& o : world.Bands())
		{
			if (o.Id == band || !o.Alive()) continue;
			const glm::vec2 q = px(o.Position);
			if (q.x < -10.0f || q.y < -10.0f || q.x > static_cast<float>(im.Width) + 10.0f || q.y > static_cast<float>(im.Height) + 10.0f) continue;
			uint8_t r, g, b;
			BandColour(o.Bandit ? 9 : o.Id, r, g, b);
			DrawDisc(im, q.x, q.y, o.State == BandState::Settled ? 6.0f : 4.0f, r, g, b);
		}
		// its age of the material: a swatch in the corner (AgeColour)
		{
			uint8_t r, g, b;
			AgeColour(world.Find(band) ? world.AgeName(*world.Find(band)) : std::string("-"), r, g, b);
			Rect(im, 3.0f, 3.0f, 16.0f, 16.0f, 20, 20, 20);
			Rect(im, 5.0f, 5.0f, 14.0f, 14.0f, r, g, b);
		}
		return im;
	}
}
