#include "GB/Game/NomadMap.h"
#include "GB/World/Plan/WorldPlanImage.h"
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
			for (size_t k = 1; k < b.Trail.size(); ++k)
			{
				const glm::vec2 a = toPixel(b.Trail[k - 1]), c = toPixel(b.Trail[k]);
				Line(im, a.x, a.y, c.x, c.y, r, g, bl);
			}
			for (const glm::vec2& c : b.CampSites)
			{
				const glm::vec2 p = toPixel(c);
				DrawDisc(im, p.x, p.y, 1.5f, r, g, bl);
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
				Line(im, p.x, p.y, q.x, q.y, war ? 220 : 60, war ? 30 : 200, war ? 30 : 60);
			}
		for (const Band& b : world.Bands())
		{
			if (b.Bandit && !b.Alive()) continue;
			uint8_t r, g, bl;
			BandColour(b.Bandit ? 9 : b.Id, r, g, bl);
			const glm::vec2 p = toPixel(b.Position);
			if (b.State == BandState::Settled)
			{
				DrawDisc(im, p.x, p.y, 7.0f, 255, 255, 255);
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
}
