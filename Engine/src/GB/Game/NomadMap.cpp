#include "GB/Game/NomadMap.h"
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

	VillageLayout LayVillage(const NomadWorld& world, int band, const VillageGround& dry, float size)
	{
		VillageLayout lay;
		const Band* v = world.Find(band);
		if (!v) return lay;
		const glm::vec2 centre = v->Position;
		lay.Band = band;
		lay.Centre = centre;
		lay.Settled = v->State == BandState::Settled;
		lay.People = static_cast<int>(std::round(v->Population));
		const float years = lay.Settled ? static_cast<float>(world.Day() - v->SettledDay) / 365.0f : 0.0f;
		lay.Cleared = lay.Settled ? 60.0f + 5.5f * std::sqrt(v->Population * std::max(1.0f, years)) : 25.0f;
		auto nearWater = [&](glm::vec2 p, float r)
		{
			for (int k = 0; k < 8; ++k)
			{
				const float a = 0.785398f * static_cast<float>(k);
				if (!dry(p + glm::vec2(std::cos(a), std::sin(a)) * r, nullptr)) return true;
			}
			return !dry(p, nullptr);
		};
		// The huts, then the fields around them (nearest first on a grid of plots, dry and not too steep).
		const int huts = lay.Settled ? std::max(1, static_cast<int>(std::ceil(v->Population / 5.0f))) : 0;
		const float hamlet = 24.0f + 13.0f * std::sqrt(static_cast<float>(huts));
		lay.Hamlet = hamlet;
		for (int k = 0, tries = 0; k < huts && tries < huts * 60; ++tries)
		{
			const float a = 6.2831853f * PhotoUnit(static_cast<uint64_t>(band) * 7919 + 1, static_cast<uint64_t>(tries) * 2);
			const float r = hamlet * std::sqrt(PhotoUnit(static_cast<uint64_t>(band) * 7919 + 1, static_cast<uint64_t>(tries) * 2 + 1));
			const glm::vec2 p = centre + glm::vec2(std::cos(a), std::sin(a)) * r;
			if (!dry(p, nullptr)) continue;
			bool room = true;
			for (const glm::vec2& q : lay.Huts) room = room && glm::length(q - p) > 16.0f;
			if (!room) continue;
			lay.Huts.push_back(p);
			++k;
		}
		const float plot = 40.0f, gap = 4.0f;   // 0.16 ha a plot
		int plots = lay.Settled ? static_cast<int>(std::round(v->Fields / (plot * plot * 1e-4f))) : 0;
		struct Plot { float D; glm::vec2 P; };
		std::vector<Plot> grid;
		const int reach = static_cast<int>(size * 0.5f / (plot + gap));
		for (int j = -reach; j <= reach && plots > 0; ++j)
			for (int i = -reach; i <= reach; ++i)
			{
				const glm::vec2 p = centre + glm::vec2(static_cast<float>(i), static_cast<float>(j)) * (plot + gap);
				const float d = glm::length(p - centre) * (0.85f + 0.3f * PhotoUnit(static_cast<uint64_t>(band) * 31 + 5, static_cast<uint64_t>((j + 512) * 1024 + i + 512)));
				if (glm::length(p - centre) < hamlet + plot) continue;
				grid.push_back({ d, p });
			}
		std::sort(grid.begin(), grid.end(), [](const Plot& a, const Plot& b) { return a.D < b.D || (a.D == b.D && (a.P.x < b.P.x || (a.P.x == b.P.x && a.P.y < b.P.y))); });
		for (const Plot& g : grid)
		{
			if (plots <= 0) break;
			float slope = 0.0f;
			if (!dry(g.P, &slope) || slope > 0.25f || nearWater(g.P, plot * 0.6f)) continue;
			bool reachable = true;   // a field the village walks to: none across a lake or a bay
			for (int k = 1; k < 12 && reachable; ++k) reachable = dry(glm::mix(centre, g.P, static_cast<float>(k) / 12.0f), nullptr);
			if (!reachable) continue;
			const float crop = PhotoUnit(static_cast<uint64_t>(band) * 131 + 9, static_cast<uint64_t>(g.P.x * 7.0f + g.P.y * 13.0f));
			VillagePlot f;
			f.Centre = g.P;
			f.Crop = crop < 0.45f ? 0 : (crop < 0.65f ? 1 : (crop < 0.82f ? 2 : 3));
			f.Half = plot * 0.5f * (0.82f + 0.18f * PhotoUnit(static_cast<uint64_t>(band) * 17 + 3, static_cast<uint64_t>(g.P.x * 3.0f + g.P.y * 5.0f)));
			lay.Plots.push_back(f);
			--plots;
		}
		// A palisade once the village has fought; the granary in the middle (bigger with pottery: jars), a kiln or a furnace with the skills.
		lay.Palisade = lay.Settled && v->Fights > 0;
		if (lay.Settled)
		{
			lay.Granary = v->Knows(BandSkill::Pottery) ? 7.0f : 5.0f;
			lay.Kiln = v->Knows(BandSkill::Pottery);
			lay.Furnace = v->Knows(BandSkill::Smelting);
		}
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
		for (const VillagePlot& f : lay.Plots)
		{
			// grain gold, barley pale, pulses green, fallow earth
			static const uint8_t crops[][3] = { { 212, 180, 90 }, { 222, 205, 140 }, { 150, 170, 80 }, { 140, 105, 70 } };
			const auto& cc = crops[std::clamp(f.Crop, 0, 3)];
			const uint8_t r = cc[0], gr = cc[1], b = cc[2];
			const glm::vec2 a = px(f.Centre - f.Half), c = px(f.Centre + f.Half);
			Rect(im, a.x, a.y, c.x, c.y, r, gr, b);
			// furrows
			for (float y = a.y + 1.0f; y < c.y; y += 3.0f) Line(im, a.x, y, c.x, y, static_cast<uint8_t>(r * 0.85f), static_cast<uint8_t>(gr * 0.85f), static_cast<uint8_t>(b * 0.85f));
		}
		if (lay.Palisade)
		{
			const glm::vec2 c = px(centre);
			const float r = (lay.Hamlet + 8.0f) / metresPerPixel;
			for (int k = 0; k < 720; ++k)
			{
				const float a = 6.2831853f * static_cast<float>(k) / 720.0f;
				Fill(im, c.x + std::cos(a) * r, c.y + std::sin(a) * r, 1.0f, 90, 60, 30);
			}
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
		return im;
	}
}
