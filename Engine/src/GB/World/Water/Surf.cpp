#include "GB/World/Water/Surf.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace GB
{
	namespace
	{
		float Smooth(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		// The squared distance to the nearest zero of `f` along one line (Felzenszwalb and Huttenlocher), and which one it was.
		void Transform(const std::vector<double>& f, std::vector<double>& d, std::vector<int>& from)
		{
			const int n = static_cast<int>(f.size());
			std::vector<int> v(static_cast<size_t>(n));
			std::vector<double> z(static_cast<size_t>(n) + 1);
			int k = 0;
			v[0] = 0;
			z[0] = -std::numeric_limits<double>::infinity();
			z[1] = std::numeric_limits<double>::infinity();
			const auto meet = [&](int q, int p) { return ((f[static_cast<size_t>(q)] + double(q) * q) - (f[static_cast<size_t>(p)] + double(p) * p)) / (2.0 * q - 2.0 * p); };
			for (int q = 1; q < n; ++q)
			{
				double s = meet(q, v[static_cast<size_t>(k)]);
				while (s <= z[static_cast<size_t>(k)]) s = meet(q, v[static_cast<size_t>(--k)]);
				v[static_cast<size_t>(++k)] = q;
				z[static_cast<size_t>(k)] = s;
				z[static_cast<size_t>(k) + 1] = std::numeric_limits<double>::infinity();
			}
			k = 0;
			for (int q = 0; q < n; ++q)
			{
				while (z[static_cast<size_t>(k) + 1] < q) ++k;
				const int p = v[static_cast<size_t>(k)];
				d[static_cast<size_t>(q)] = double(q - p) * (q - p) + f[static_cast<size_t>(p)];
				from[static_cast<size_t>(q)] = p;
			}
		}
	}

	ShoreField::ShoreField(const std::function<float(float, float)>& ground, float level, glm::vec2 min, glm::vec2 max, float cell)
		: m_Min(min), m_Cell(cell), m_Width(std::max(static_cast<int>(std::ceil((max.x - min.x) / cell)) + 1, 2)), m_Height(std::max(static_cast<int>(std::ceil((max.y - min.y) / cell)) + 1, 2))
	{
		const size_t w = static_cast<size_t>(m_Width), h = static_cast<size_t>(m_Height), count = w * h;
		std::vector<float> height(count);
		for (size_t j = 0; j < h; ++j)
			for (size_t i = 0; i < w; ++i) height[j * w + i] = ground(min.x + cell * static_cast<float>(i), min.y + cell * static_cast<float>(j)) - level;

		// how steep the ground is about each point, over some metres
		std::vector<float> steep(count);
		const int reach = std::max(static_cast<int>(std::lround(3.0f / cell)), 1);
		for (int j = 0; j < m_Height; ++j)
			for (int i = 0; i < m_Width; ++i)
			{
				const auto at = [&](int x, int y) { return height[static_cast<size_t>(std::clamp(y, 0, m_Height - 1)) * w + static_cast<size_t>(std::clamp(x, 0, m_Width - 1))]; };
				const glm::vec2 g(at(i + reach, j) - at(i - reach, j), at(i, j + reach) - at(i, j - reach));
				steep[static_cast<size_t>(j) * w + static_cast<size_t>(i)] = glm::length(g) / (2.0f * static_cast<float>(reach) * cell);
			}

		// the distance to the other side of the waterline, from both sides, and the point of it that is nearest
		std::vector<float> distance(count, 0.0f), beach(count, 0.0f);
		for (const bool wet : { true, false })
		{
			constexpr double far = 1e12;
			std::vector<double> field(count);
			std::vector<int> column(count), row(count);
			bool any = false;
			for (size_t k = 0; k < count; ++k) { const bool other = (height[k] < 0.0f) != wet; field[k] = other ? 0.0 : far; any = any || other; }
			if (!any) { if (wet) std::fill(distance.begin(), distance.end(), 1000.0f); continue; }
			std::vector<double> f(h), d(h);
			std::vector<int> from(h);
			for (size_t i = 0; i < w; ++i)
			{
				for (size_t j = 0; j < h; ++j) f[j] = field[j * w + i];
				Transform(f, d, from);
				for (size_t j = 0; j < h; ++j) { field[j * w + i] = d[j]; row[j * w + i] = from[j]; }
			}
			f.resize(w); d.resize(w); from.resize(w);
			for (size_t j = 0; j < h; ++j)
			{
				for (size_t i = 0; i < w; ++i) f[i] = field[j * w + i];
				Transform(f, d, from);
				for (size_t i = 0; i < w; ++i) { field[j * w + i] = d[i]; column[j * w + i] = from[i]; }
			}
			for (size_t j = 0; j < h; ++j)
				for (size_t i = 0; i < w; ++i)
				{
					const size_t k = j * w + i;
					if ((height[k] < 0.0f) != wet) continue;
					const size_t x = static_cast<size_t>(column[k]), y = static_cast<size_t>(row[j * w + x]);
					distance[k] = (wet ? 1.0f : -1.0f) * std::max(static_cast<float>(std::sqrt(field[k])) - 0.5f, 0.0f) * cell;
					beach[k] = 1.0f - Smooth(0.28f, 0.6f, steep[y * w + x]);
				}
		}
		// smoothed over some metres, so a front has the curve of the shore and not its steps
		const auto blur = [&](std::vector<float>& v, int r)
		{
			std::vector<float> out(count);
			for (const bool across : { true, false })
			{
				for (int j = 0; j < m_Height; ++j)
					for (int i = 0; i < m_Width; ++i)
					{
						float sum = 0.0f;
						for (int o = -r; o <= r; ++o)
							sum += v[static_cast<size_t>(std::clamp(across ? j : j + o, 0, m_Height - 1)) * w + static_cast<size_t>(std::clamp(across ? i + o : i, 0, m_Width - 1))];
						out[static_cast<size_t>(j) * w + static_cast<size_t>(i)] = sum / static_cast<float>(2 * r + 1);
					}
				v.swap(out);
			}
		};
		const int r = std::max(static_cast<int>(std::lround(1.5f / cell)), 1);
		blur(distance, r);
		blur(distance, r);
		blur(beach, 3 * r);
		m_Samples.resize(count);
		for (int j = 0; j < m_Height; ++j)
			for (int i = 0; i < m_Width; ++i)
			{
				const auto at = [&](int x, int y) { return distance[static_cast<size_t>(std::clamp(y, 0, m_Height - 1)) * w + static_cast<size_t>(std::clamp(x, 0, m_Width - 1))]; };
				const glm::vec2 g(at(i + 1, j) - at(i - 1, j), at(i, j + 1) - at(i, j - 1));
				const size_t k = static_cast<size_t>(j) * w + static_cast<size_t>(i);
				m_Samples[k] = { distance[k], beach[k], glm::length(g) > 1e-4f ? glm::normalize(g) : glm::vec2(0.0f) };
			}
	}

	ShoreSample ShoreField::At(float x, float z) const
	{
		const glm::vec2 p = (glm::vec2(x, z) - m_Min) / m_Cell;
		const glm::vec2 q = glm::clamp(p, glm::vec2(0.0f), glm::vec2(static_cast<float>(m_Width - 1), static_cast<float>(m_Height - 1)) - 0.001f);
		const int i = static_cast<int>(q.x), j = static_cast<int>(q.y);
		const float u = q.x - static_cast<float>(i), v = q.y - static_cast<float>(j);
		const auto at = [&](int a, int b) -> const ShoreSample& { return m_Samples[static_cast<size_t>(b) * static_cast<size_t>(m_Width) + static_cast<size_t>(a)]; };
		const auto mix = [&](auto get) { return (get(at(i, j)) * (1.0f - u) + get(at(i + 1, j)) * u) * (1.0f - v) + (get(at(i, j + 1)) * (1.0f - u) + get(at(i + 1, j + 1)) * u) * v; };
		ShoreSample s;
		s.Distance = mix([](const ShoreSample& a) { return a.Distance; }) + glm::length(p - q) * m_Cell;
		s.Beach = mix([](const ShoreSample& a) { return a.Beach; });
		s.Away = mix([](const ShoreSample& a) { return a.Away; });
		return s;
	}

	// (lib/water_waves has the same, line by line)
	SurfPoint SurfAt(const ShoreSample& shore, glm::vec2 q, float t, float height)
	{
		constexpr float kLength = 5.0f, kPeriod = 6.5f;   // metres between two crests at the waterline, seconds between two arrivals
		const float d = shore.Distance, sea = std::max(d, 0.0f), beach = shore.Beach;
		if (height <= 0.0f || d > 60.0f || d < -10.0f) return {};
		// where in its train a point is: the crests are closer together the shallower the water; no front is straight
		const float along = 0.34f * std::sin(q.x * 0.11f + 1.3f) + 0.28f * std::sin(q.y * 0.13f + q.x * 0.05f) + 0.07f * std::sin(q.x * 0.47f - q.y * 0.39f);
		const float s = 6.0f * std::log(1.0f + sea / 6.0f) / kLength + t / kPeriod + along;
		const float k = std::floor(s + 0.5f), m = (s - k) * kLength * (1.0f + sea / 6.0f);   // m: metres behind the crest (< 0: before it)
		const float big = (0.68f + 0.32f * std::sin(k * 2.4f)) * (0.82f + 0.18f * std::sin(q.x * 0.21f + q.y * 0.17f + k * 1.7f));
		const float rise = Smooth(42.0f, 11.0f, d) * glm::mix(0.35f, 1.0f, beach), spent = glm::mix(1.0f, 0.28f, beach * Smooth(6.0f, 0.5f, d));
		const float steep = Smooth(18.0f, 5.0f, d) * beach;
		const float w = m < 0.0f ? glm::mix(2.6f, 0.75f, steep) : glm::mix(3.0f, 2.1f, steep);
		SurfPoint p;
		p.Height = height * big * rise * spent * (std::exp(-(m / w) * (m / w)) - 0.18f) * Smooth(-0.5f, 1.5f, d);
		// the roller, and the white water it leaves behind it
		const float breaks = Smooth(9.5f, 5.0f, d) * beach * Smooth(0.35f, 0.75f, big);
		p.Foam = breaks * std::max(std::exp(-std::pow((m + 0.25f) / 0.75f, 2.0f)), m > 0.0f ? 0.62f * std::exp(-m / 2.2f) : 0.0f) * Smooth(-1.0f, 1.0f, d);
		// the swash: up the sand as the wave ends, and slowly back
		const float s0 = t / kPeriod + along, n = std::floor(s0), since = s0 - n;
		const float last = 0.68f + 0.32f * std::sin(n * 2.4f);
		const float up = last * Smooth(0.0f, 0.2f, since) * (1.0f - Smooth(0.2f, 0.95f, since));
		const float near = Smooth(4.0f, 0.0f, d) * Smooth(-9.0f, -6.0f, d);
		p.Height += height * near * beach * (0.85f * up - 0.10f);
		p.Foam = std::max(p.Foam, near * beach * 0.75f * last * Smooth(0.0f, 0.08f, since) * (1.0f - Smooth(0.18f, 0.6f, since)));
		// against a cliff: a slap of foam at its foot
		p.Foam = std::max(p.Foam, (1.0f - beach) * 0.8f * Smooth(2.6f, 0.3f, d) * Smooth(0.0f, 0.06f, since) * (1.0f - Smooth(0.1f, 0.5f, since)));
		return p;
	}
}
