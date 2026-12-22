#include "GB/Visual/TextureGraph.h"
#include "GB/Visual/TextureRelief.h"
#include "GB/Core/Jobs.h"
#include "GB/Visual/ProcMesh.h"
#include "GB/Visual/ProcTexture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <nlohmann/json.hpp>
#include <set>

namespace GB
{
	namespace
	{
		using Json = nlohmann::json;
		using Op = TextureGraph::Op;
		using Node = TextureGraph::Node;
		using Arg = TextureGraph::Arg;

		constexpr float kTau = 6.28318530718f;

		int Wrap(int a, int period) { const int r = a % period; return r < 0 ? r + period : r; }
		float Fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
		float SmoothUnit(float t) { return t * t * (3.0f - 2.0f * t); }
		float ToLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
		float ToSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }
		uint8_t Byte(float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

		// The hash of a lattice cell: the pattern's own (cheaper than VisualHash: the noises ask for it several times a texel).
		uint32_t CellHash(int x, int y, uint32_t seed)
		{
			uint32_t h = seed ^ (static_cast<uint32_t>(x) * 0x8DA6B343u) ^ (static_cast<uint32_t>(y) * 0xD8163841u);
			h ^= h >> 15; h *= 0x2C1B3C6Du;
			h ^= h >> 12; h *= 0x297A2D39u;
			return h ^ (h >> 15);
		}
		float CellUnit(int x, int y, uint32_t seed) { return HashUnit(CellHash(x, y, seed)); }

		// A node's result: Channels planes of size x size.
		struct Field
		{
			int Channels = 1;
			std::vector<float> D;
		};

		struct Baker
		{
			uint32_t Size;
			bool Parallel;
			size_t Texels() const { return static_cast<size_t>(Size) * Size; }

			template <class F> void Rows(F&& f) const
			{
				if (Parallel) Jobs::ForEach(Size, [&](size_t y) { f(static_cast<uint32_t>(y)); }, 8);
				else for (uint32_t y = 0; y < Size; ++y) f(y);
			}
			// every texel: f(index, u, v)
			template <class F> void Each(F&& f) const
			{
				const float inv = 1.0f / static_cast<float>(Size);
				Rows([&](uint32_t y)
				{
					const float v = (static_cast<float>(y) + 0.5f) * inv;
					size_t i = static_cast<size_t>(y) * Size;
					for (uint32_t x = 0; x < Size; ++x, ++i) f(i, (static_cast<float>(x) + 0.5f) * inv, v);
				});
			}

			// The gaussian of a plane, wrapped: three box blurs of radii (fractions of the tile) along each axis.
			void Blur(const float* in, float* out, const glm::vec2& radius) const
			{
				const int n = static_cast<int>(Size);
				std::vector<float> a(in, in + Texels()), b(Texels());
				auto pass = [&](bool alongU, float r)
				{
					// a box with fractional ends, so the blur is the same at every size
					const float half = std::min(r * static_cast<float>(n), static_cast<float>(n) * 0.5f - 1.0f);
					if (half < 0.05f) return;
					const int whole = static_cast<int>(half);
					const float part = half - static_cast<float>(whole), norm = 1.0f / (2.0f * half + 1.0f);
					Rows([&](uint32_t line)
					{
						auto at = [&](int k) -> float
						{
							const size_t w = static_cast<size_t>(Wrap(k, n));
							return alongU ? a[static_cast<size_t>(line) * Size + w] : a[w * Size + line];
						};
						double sum = 0.0;
						for (int k = -whole; k <= whole; ++k) sum += at(k);
						for (int i = 0; i < n; ++i)
						{
							const float value = (static_cast<float>(sum) + part * (at(i - whole - 1) + at(i + whole + 1))) * norm;
							b[alongU ? static_cast<size_t>(line) * Size + static_cast<size_t>(i) : static_cast<size_t>(i) * Size + line] = value;
							sum += static_cast<double>(at(i + whole + 1)) - static_cast<double>(at(i - whole));
						}
					});
					std::swap(a, b);
				};
				for (int k = 0; k < 3; ++k) { pass(true, radius.x * 0.6f); pass(false, radius.y * 0.6f); }
				std::copy(a.begin(), a.end(), out);
			}
		};

		// Periodic gradient noise, -1..1 (about).
		float Perlin(float x, float y, int px, int py, uint32_t seed)
		{
			static const std::array<glm::vec2, 32> kGradients = []
			{
				std::array<glm::vec2, 32> g;
				for (size_t i = 0; i < g.size(); ++i) { const float a = kTau * (static_cast<float>(i) + 0.5f) / 32.0f; g[i] = { std::cos(a), std::sin(a) }; }
				return g;
			}();
			const float fx = std::floor(x), fy = std::floor(y);
			const int ix = Wrap(static_cast<int>(fx), px), iy = Wrap(static_cast<int>(fy), py);
			const int jx = ix + 1 == px ? 0 : ix + 1, jy = iy + 1 == py ? 0 : iy + 1;
			const float tx = x - fx, ty = y - fy;
			auto corner = [&](int cx, int cy, float dx, float dy) { const glm::vec2& g = kGradients[CellHash(cx, cy, seed) >> 27]; return g.x * dx + g.y * dy; };
			const float a = corner(ix, iy, tx, ty), b = corner(jx, iy, tx - 1.0f, ty), c = corner(ix, jy, tx, ty - 1.0f), d = corner(jx, jy, tx - 1.0f, ty - 1.0f);
			const float sx = Fade(tx), sy = Fade(ty);
			const float top = a + (b - a) * sx, bottom = c + (d - c) * sx;
			return (top + (bottom - top) * sy) * 1.5f;
		}

		float ValueNoise(float x, float y, int px, int py, uint32_t seed)
		{
			const float fx = std::floor(x), fy = std::floor(y);
			const int ix = Wrap(static_cast<int>(fx), px), iy = Wrap(static_cast<int>(fy), py);
			const int jx = ix + 1 == px ? 0 : ix + 1, jy = iy + 1 == py ? 0 : iy + 1;
			const float sx = Fade(x - fx), sy = Fade(y - fy);
			const float a = CellUnit(ix, iy, seed), b = CellUnit(jx, iy, seed), c = CellUnit(ix, jy, seed), d = CellUnit(jx, jy, seed);
			const float top = a + (b - a) * sx, bottom = c + (d - c) * sx;
			return (top + (bottom - top) * sy) * 2.0f - 1.0f;
		}

		void Noise(const Node& n, const Baker& bake, uint32_t seed, Field& out)
		{
			const bool value = n.Mode == "value", ridged = n.Mode == "ridged", billow = n.Mode == "billow";
			// the octaves the image can hold (at least two texels a cell), each fading out before it aliases
			struct Octave { int X, Y; float Weight; uint32_t Seed; float U, V; };
			std::vector<Octave> octaves;
			float weight = 1.0f, total = 0.0f;
			for (int o = 0; o < n.Octaves; ++o, weight *= n.Gain)
			{
				const int x = n.Count.x << o, y = n.Count.y << o;
				total += weight;   // (the missing octaves count: the picture keeps its contrast at every size)
				const float cells = static_cast<float>(std::max(x, y)) * 2.0f / static_cast<float>(bake.Size);
				const float keep = std::clamp(2.0f - cells, 0.0f, 1.0f);
				// (each octave's lattice is moved its own part of a cell: a gradient noise is 0 at its corners, and laid on one another every octave would be 0
				// at the first one's, a grid the eye finds)
				const uint32_t s = seed + static_cast<uint32_t>(o) * 0x9E3779B9u;
				if (keep > 0.0f) octaves.push_back({ x, y, weight * keep, s, o ? CellUnit(o, 17, s) : 0.0f, o ? CellUnit(o, 71, s) : 0.0f });
			}
			// (a ridge or a billow that is left out counts at its mean, or a small image would be darker)
			const float mean = ridged ? 0.62f : billow ? 0.38f : 0.0f;
			bake.Each([&](size_t i, float u, float v)
			{
				float sum = 0.0f, used = 0.0f;
				for (const Octave& o : octaves)
				{
					const float x = u * static_cast<float>(o.X) + o.U, y = v * static_cast<float>(o.Y) + o.V;
					float s = value ? ValueNoise(x, y, o.X, o.Y, o.Seed) : Perlin(x, y, o.X, o.Y, o.Seed);
					if (ridged) { s = 1.0f - std::fabs(s); s *= s; }
					else if (billow) s = std::fabs(s);
					sum += s * o.Weight;
					used += o.Weight;
				}
				sum = (sum + mean * (total - used)) / total;
				out.D[i] = std::clamp(ridged || billow ? sum : 0.5f + 0.5f * sum, 0.0f, 1.0f);
			});
		}

		void Cells(const Node& n, const Baker& bake, uint32_t seed, Field& out)
		{
			// `edge` and `distance` in cells, 0..1; the point nearest over the 3x3 cells round it, then the nearest border over 5x5
			const int px = n.Count.x, py = n.Count.y;
			auto point = [&](int cx, int cy)
			{
				const uint32_t h = CellHash(Wrap(cx, px), Wrap(cy, py), seed);
				return glm::vec2(static_cast<float>(cx) + 0.5f + (HashUnit(h) - 0.5f) * n.Jitter, static_cast<float>(cy) + 0.5f + (HashUnit(h * 0x9E3779B1u + 0x7F4A7C15u) - 0.5f) * n.Jitter);
			};
			const bool edge = n.Mode == "edge", id = n.Mode == "id", id2 = n.Mode == "id2", facet = n.Mode == "facet";
			// `sizes`: each point has a weight and the borders move toward the lighter one (a power diagram: still straight), so stones of many
			// sizes fit together; some are left with no cell at all. (a wider search: a heavy point reaches further)
			const bool weighted = n.Sizes > 0.0f;
			const int near = weighted ? 2 : 1;
			auto weight = [&](int cx, int cy)
			{
				if (!weighted) return 0.0f;
				const float h = HashUnit(CellHash(Wrap(cx, px), Wrap(cy, py), seed ^ 0x38B34AE5u));
				return n.Sizes * 0.7f * h * h;
			};
			bake.Each([&](size_t i, float u, float v)
			{
				const glm::vec2 p(u * static_cast<float>(px), v * static_cast<float>(py));
				const int ix = static_cast<int>(std::floor(p.x)), iy = static_cast<int>(std::floor(p.y));
				float best = 1e9f;
				glm::vec2 at(0.0f);
				int bx = 0, by = 0;
				for (int dy = -near; dy <= near; ++dy)
					for (int dx = -near; dx <= near; ++dx)
					{
						const glm::vec2 q = point(ix + dx, iy + dy), d = q - p;
						const float d2 = d.x * d.x + d.y * d.y - weight(ix + dx, iy + dy);
						if (d2 < best) { best = d2; at = q; bx = ix + dx; by = iy + dy; }
					}
				if (id || id2) { out.D[i] = HashUnit(CellHash(Wrap(bx, px), Wrap(by, py), seed ^ (id ? 0x5BD1E995u : 0x1B873593u))); return; }
				if (facet)   // each cell a plane tilted its own way, 0.5 at its point
				{
					const float a = kTau * HashUnit(CellHash(Wrap(bx, px), Wrap(by, py), seed ^ 0x5BD1E995u));
					out.D[i] = std::clamp(0.5f + 0.6f * ((p.x - at.x) * std::cos(a) + (p.y - at.y) * std::sin(a)), 0.0f, 1.0f);
					return;
				}
				if (!edge) { out.D[i] = std::min(std::sqrt(std::max(best + weight(bx, by), 0.0f)), 1.0f); return; }
				float border = 1e9f, corners = 0.0f;
				const float own = weight(bx, by), soft = n.Round * 0.12f;
				for (int dy = -2; dy <= 2; ++dy)
					for (int dx = -2; dx <= 2; ++dx)
					{
						if (bx + dx == bx && by + dy == by) continue;
						const glm::vec2 q = point(bx + dx, by + dy), between = q - at;
						const float len = std::sqrt(between.x * between.x + between.y * between.y);
						if (len < 1e-5f) continue;
						const glm::vec2 mid = (at + q) * 0.5f - p;
						const float d = (mid.x * between.x + mid.y * between.y) / len + (own - weight(bx + dx, by + dy)) * 0.5f / len;
						border = std::min(border, d);
						if (soft > 0.0f) corners += std::exp(-std::max(d, -1.0f) / soft);
					}
				// (`round`: a soft minimum, less than the true one where two borders are near: the corners are cut round)
				if (soft > 0.0f && corners > 0.0f) border = std::min(border, -soft * std::log(corners));
				out.D[i] = std::clamp(border * 2.0f, 0.0f, 1.0f);
			});
		}

		// Waves that run side by side in a direction of their own at each place (procedural phasor noise, Tricard et al. 2019): kernels of a wave
		// each, one or two in every cell, added as complex numbers; the angle of the sum is where in the wave the place is, so the profile keeps its
		// contrast however the kernels meet, and the lines fork and end as grain and furrows do. The direction is read at each kernel's middle:
		// `turn` (0.5: `angle` as it is), or down the slope of `slope` (furrows that water cuts).
		void Flow(const Node& n, const Baker& bake, uint32_t seed, const std::function<float(size_t)>& turn, const float* slope, Field& out)
		{
			const int px = n.Count.x, py = n.Count.y, side = static_cast<int>(bake.Size);
			constexpr int kEach = 2;
			struct Kernel { glm::vec2 At, Wave; float Phase; };
			std::vector<Kernel> kernels(static_cast<size_t>(px) * static_cast<size_t>(py) * kEach);
			for (int cy = 0; cy < py; ++cy)
				for (int cx = 0; cx < px; ++cx)
					for (int k = 0; k < kEach; ++k)
					{
						const uint32_t h = CellHash(cx, cy, seed + static_cast<uint32_t>(k) * 0x9E3779B9u);
						Kernel& at = kernels[(static_cast<size_t>(cy) * static_cast<size_t>(px) + static_cast<size_t>(cx)) * kEach + static_cast<size_t>(k)];
						at.At = { static_cast<float>(cx) + HashUnit(h), static_cast<float>(cy) + HashUnit(h * 0x9E3779B1u + 0x7F4A7C15u) };
						const int x = std::min(static_cast<int>(at.At.x / static_cast<float>(px) * static_cast<float>(side)), side - 1), y = std::min(static_cast<int>(at.At.y / static_cast<float>(py) * static_cast<float>(side)), side - 1);
						float angle = (n.Angle + (turn(static_cast<size_t>(y) * bake.Size + static_cast<size_t>(x)) - 0.5f) * n.Amount) * kTau / 360.0f;
						if (slope)
						{
							// (over a part of the cell, so the grain of the height does not turn it)
							const int r = std::max(1, side / (std::max(px, py) * 3));
							auto h2 = [&](int ax, int ay) { return slope[static_cast<size_t>(Wrap(ay, side)) * bake.Size + static_cast<size_t>(Wrap(ax, side))]; };
							const float gx = h2(x + r, y) - h2(x - r, y), gy = h2(x, y + r) - h2(x, y - r);
							if (gx * gx + gy * gy > 1e-10f) angle += std::atan2(gy, gx) + kTau * 0.25f;
						}
						at.Wave = glm::vec2(std::cos(angle), std::sin(angle)) * (n.Waves * kTau);
						at.Phase = kTau * HashUnit(h * 0x85EBCA77u + 0x27D4EB2Fu);
					}
			// (waves finer than two texels are left out)
			const float keep = std::clamp(2.0f - n.Waves * 4.0f / static_cast<float>(side), 0.0f, 1.0f);
			const bool crest = n.Mode == "crest", saw = n.Mode == "saw";
			bake.Each([&](size_t i, float u, float v)
			{
				const glm::vec2 p(u * static_cast<float>(px), v * static_cast<float>(py));
				const int ix = static_cast<int>(p.x), iy = static_cast<int>(p.y);
				float re = 0.0f, im = 0.0f, all = 0.0f;
				for (int dy = -1; dy <= 1; ++dy)
					for (int dx = -1; dx <= 1; ++dx)
					{
						const int cx = Wrap(ix + dx, px), cy = Wrap(iy + dy, py);
						const glm::vec2 lap(static_cast<float>(ix + dx - cx), static_cast<float>(iy + dy - cy));
						for (int k = 0; k < kEach; ++k)
						{
							const Kernel& at = kernels[(static_cast<size_t>(cy) * static_cast<size_t>(px) + static_cast<size_t>(cx)) * kEach + static_cast<size_t>(k)];
							const glm::vec2 d = p - at.At - lap;
							const float d2 = d.x * d.x + d.y * d.y;
							if (d2 >= 1.0f) continue;
							const float w = (1.0f - d2) * (1.0f - d2) * (1.0f - d2);   // (0 a cell away: the next cells are enough)
							const float t = d.x / static_cast<float>(px) * at.Wave.x + d.y / static_cast<float>(py) * at.Wave.y + at.Phase;
							re += w * std::cos(t);
							im += w * std::sin(t);
							all += w;
						}
					}
				float t = std::atan2(im, re) / kTau;
				t -= std::floor(t);
				const float wave = crest ? 1.0f - std::fabs(t * 2.0f - 1.0f) : saw ? t : 0.5f + 0.5f * std::cos(t * kTau);
				// (where the kernels cancel the phase jumps: the wave fades out there)
				const float sure = all > 1e-5f ? SmoothUnit(std::clamp(std::sqrt(re * re + im * im) / all * 3.0f, 0.0f, 1.0f)) : 0.0f;
				out.D[i] = 0.5f + (wave - 0.5f) * sure * keep;
			});
		}

		void Bricks(const Node& n, const Baker& bake, uint32_t seed, Field& out)
		{
			const int columns = n.Count.x, rows = n.Count.y;
			const bool id = n.Mode == "id", id2 = n.Mode == "id2", along = n.Mode == "along", across = n.Mode == "across";
			const float aspect = static_cast<float>(rows) / static_cast<float>(columns);   // a brick's length over its height
			bake.Each([&](size_t i, float u, float v)
			{
				const float y = v * static_cast<float>(rows);
				const int row = std::min(static_cast<int>(y), rows - 1);
				const float shift = static_cast<float>(row % 2) * n.Offset + (n.Jitter > 0.0f ? CellUnit(row, 7, seed) * n.Jitter : 0.0f);
				const float x = u * static_cast<float>(columns) + shift;
				int col = static_cast<int>(std::floor(x));
				// the joint before each brick moved by its own amount, so the bricks of a row differ in length
				auto joint = [&](int c) { return static_cast<float>(c) + (CellUnit(Wrap(c, columns), row, seed ^ 0x3C6EF372u) - 0.5f) * n.Amount; };
				if (x < joint(col)) --col;
				else if (x >= joint(col + 1)) ++col;
				const float x0 = joint(col), x1 = joint(col + 1);
				if (id || id2) { out.D[i] = CellUnit(Wrap(col, columns), row, seed ^ (id ? 0x5BD1E995u : 0x1B873593u)); return; }
				if (along) { out.D[i] = std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f); return; }
				if (across) { out.D[i] = std::clamp(y - static_cast<float>(row), 0.0f, 1.0f); return; }
				// the distance to the joint, in rows, round at the corners: 0 in it, 0.5 at most in the middle of a brick (given as 0..1)
				const glm::vec2 half((x1 - x0) * 0.5f * aspect - n.Gap * 0.5f, 0.5f - n.Gap * 0.5f);
				const glm::vec2 p(std::fabs(x - (x0 + x1) * 0.5f) * aspect, std::fabs(y - static_cast<float>(row) - 0.5f));
				const float r = std::min(n.Round, std::min(half.x, half.y));
				const glm::vec2 q = p - half + r;
				const float outside = std::sqrt(std::max(q.x, 0.0f) * std::max(q.x, 0.0f) + std::max(q.y, 0.0f) * std::max(q.y, 0.0f));
				const float d = outside + std::min(std::max(q.x, q.y), 0.0f) - r;
				out.D[i] = std::clamp(-d * 2.0f, 0.0f, 1.0f);
			});
		}

		void Spots(const Node& n, const Baker& bake, uint32_t seed, Field& out)
		{
			// one disc in some of the cells, of a radius between Radius.x and Radius.y cells (0.5 at most, so it stays in the cells round its own)
			const int px = n.Count.x, py = n.Count.y;
			const bool id = n.Mode == "id";
			bake.Each([&](size_t i, float u, float v)
			{
				const glm::vec2 p(u * static_cast<float>(px), v * static_cast<float>(py));
				const int ix = static_cast<int>(std::floor(p.x)), iy = static_cast<int>(std::floor(p.y));
				float best = 0.0f, which = 0.0f;
				for (int dy = -1; dy <= 1; ++dy)
					for (int dx = -1; dx <= 1; ++dx)
					{
						const int cx = ix + dx, cy = iy + dy;
						const uint32_t h = CellHash(Wrap(cx, px), Wrap(cy, py), seed);
						if (HashUnit(h * 0xC2B2AE35u + 0x165667B1u) >= n.Chance) continue;
						const glm::vec2 q(static_cast<float>(cx) + HashUnit(h), static_cast<float>(cy) + HashUnit(h * 0x9E3779B1u + 0x7F4A7C15u));
						const float r = n.Radius.x + (n.Radius.y - n.Radius.x) * HashUnit(h * 0x85EBCA77u + 0x27D4EB2Fu);
						const float d2 = ((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y)) / (r * r);
						const float dome = d2 < 1.0f ? std::sqrt(1.0f - d2) : 0.0f;
						if (dome > best) { best = dome; which = HashUnit(h * 0x27D4EB2Fu + 0x9E3779B1u); }
					}
				out.D[i] = id ? which : best;
			});
		}

		void Wave(const Node& n, const Baker& bake, const std::function<float(size_t)>& phase, Field& out)
		{
			const bool triangle = n.Mode == "triangle", saw = n.Mode == "saw";
			bake.Each([&](size_t i, float u, float v)
			{
				float t = u * static_cast<float>(n.Count.x) + v * static_cast<float>(n.Count.y) + (phase(i) - 0.5f) * n.Amount + n.Offset;
				t -= std::floor(t);
				out.D[i] = triangle ? 1.0f - std::fabs(t * 2.0f - 1.0f) : saw ? t : 0.5f - 0.5f * std::cos(t * kTau);
			});
		}

		// ---- reading a recipe

		struct OpInfo
		{
			const char* Name;
			Op Kind;
			std::vector<const char*> Inputs;      // the keys of what it reads, in the order of Node::In
			std::vector<const char*> Optional;    // (of the inputs: those that may be missing)
			std::vector<const char*> Keys;        // its parameters
			std::vector<const char*> Modes;       // what "kind", "shape" or "out" may be (the first is the default)
			const char* ModeKey = nullptr;
		};
		const std::vector<OpInfo>& Infos()
		{
			static const std::vector<OpInfo> infos = {
				{ "add", Op::Add, { "a", "b" }, {}, {}, {}, nullptr },
				{ "blur", Op::Blur, { "in" }, {}, { "radius" }, {}, nullptr },
				{ "bricks", Op::Bricks, {}, {}, { "cells", "seed", "gap", "round", "offset", "vary", "jitter" }, { "edge", "id", "id2", "along", "across" }, "out" },
				{ "cells", Op::Cells, {}, {}, { "cells", "seed", "jitter", "sizes", "round" }, { "distance", "edge", "id", "id2", "facet" }, "out" },
				{ "flow", Op::Flow, { "turn", "slope" }, { "turn", "slope" }, { "cells", "seed", "waves", "angle", "amount" }, { "sine", "crest", "saw" }, "shape" },
				{ "gradient", Op::Gradient, {}, {}, {}, { "u", "v" }, "axis" },
				{ "highpass", Op::Highpass, { "in" }, {}, { "radius", "gain" }, {}, nullptr },
				{ "levels", Op::Levels, { "in" }, {}, { "from", "to", "gamma", "smooth" }, {}, nullptr },
				{ "max", Op::Max, { "a", "b" }, {}, {}, {}, nullptr },
				{ "min", Op::Min, { "a", "b" }, {}, {}, {}, nullptr },
				{ "mix", Op::Mix, { "a", "b", "t" }, {}, {}, {}, nullptr },
				{ "multiply", Op::Multiply, { "a", "b" }, {}, {}, {}, nullptr },
				{ "noise", Op::Noise, {}, {}, { "cells", "seed", "octaves", "gain" }, { "perlin", "value", "ridged", "billow" }, "kind" },
				{ "pattern", Op::Pattern, {}, {}, { "pattern", "seed" }, { "albedo", "height", "roughness" }, "out" },
				{ "ramp", Op::Ramp, { "in" }, {}, { "stops" }, {}, nullptr },
				{ "spots", Op::Spots, {}, {}, { "cells", "seed", "chance", "radius" }, { "dome", "id" }, "out" },
				{ "subtract", Op::Subtract, { "a", "b" }, {}, {}, {}, nullptr },
				{ "warp", Op::Warp, { "in", "u", "v" }, { "u", "v" }, { "amount" }, {}, nullptr },
				{ "wave", Op::Wave, { "phase" }, { "phase" }, { "cells", "amount", "offset" }, { "sine", "triangle", "saw" }, "shape" },
			};
			return infos;
		}
		bool Has(const std::vector<const char*>& list, const std::string& key) { return std::any_of(list.begin(), list.end(), [&](const char* s) { return key == s; }); }

		// The parser's error: thrown inside Parse, never out of it.
		struct Mistake { std::string What; };
		[[noreturn]] void Fail(const std::string& what) { throw Mistake{ what }; }

		float Number(const Json& j, const char* key, float fallback, float lo, float hi, const std::string& where)
		{
			const auto it = j.find(key);
			if (it == j.end()) return fallback;
			if (!it->is_number()) Fail(where + key + " is a number");
			const float v = it->get<float>();
			if (!(v >= lo && v <= hi)) Fail(where + key + " is " + Json(lo).dump() + ".." + Json(hi).dump());
			return v;
		}
		// One number for both axes, or [u, v].
		glm::vec2 Pair(const Json& j, const char* key, const glm::vec2& fallback, float lo, float hi, const std::string& where)
		{
			const auto it = j.find(key);
			if (it == j.end()) return fallback;
			glm::vec2 v(0.0f);
			if (it->is_number()) v = glm::vec2(it->get<float>());
			else if (it->is_array() && it->size() == 2 && (*it)[0].is_number() && (*it)[1].is_number()) v = { (*it)[0].get<float>(), (*it)[1].get<float>() };
			else Fail(where + key + " is a number or two");
			if (!(v.x >= lo && v.x <= hi && v.y >= lo && v.y <= hi)) Fail(where + key + " is " + Json(lo).dump() + ".." + Json(hi).dump());
			return v;
		}
		bool Colour(const Json& j, glm::vec3& out)
		{
			if (!j.is_array() || j.size() != 3) return false;
			for (int c = 0; c < 3; ++c)
			{
				if (!j[static_cast<size_t>(c)].is_number()) return false;
				out[c] = j[static_cast<size_t>(c)].get<float>();
			}
			return true;
		}
		glm::ivec2 CellCount(const Json& j, const std::string& where, int least)
		{
			const auto it = j.find("cells");
			if (it == j.end()) return glm::ivec2(4);
			glm::ivec2 v(0);
			if (it->is_number_integer()) v = glm::ivec2(it->get<int>());
			else if (it->is_array() && it->size() == 2 && (*it)[0].is_number_integer() && (*it)[1].is_number_integer()) v = { (*it)[0].get<int>(), (*it)[1].get<int>() };
			else Fail(where + "cells is a whole number or two (cells over the tile, so it repeats)");
			if (v.x < least || v.y < least || v.x > 1024 || v.y > 1024) Fail(where + "cells is " + std::to_string(least) + "..1024");
			return v;
		}

		void ReadParameters(const Json& j, const OpInfo& info, Node& n, const std::string& where)
		{
			if (info.ModeKey)
			{
				const auto it = j.find(info.ModeKey);
				n.Mode = it == j.end() ? info.Modes[0] : it->is_string() ? it->get<std::string>() : "";
				if (!Has(info.Modes, n.Mode))
				{
					std::string all;
					for (const char* m : info.Modes) all += (all.empty() ? "" : ", ") + std::string(m);
					Fail(where + info.ModeKey + " is one of " + all);
				}
			}
			n.Seed = static_cast<uint32_t>(Number(j, "seed", 0.0f, 0.0f, 1e6f, where));
			switch (n.Kind)
			{
			case Op::Noise:
				n.Count = CellCount(j, where, 1);
				n.Octaves = static_cast<int>(Number(j, "octaves", 1.0f, 1.0f, 10.0f, where));
				n.Gain = Number(j, "gain", 0.5f, 0.05f, 1.0f, where);
				break;
			case Op::Cells:
				n.Count = CellCount(j, where, 2);
				n.Jitter = Number(j, "jitter", 1.0f, 0.0f, 1.0f, where);
				n.Sizes = Number(j, "sizes", 0.0f, 0.0f, 1.0f, where);
				n.Round = Number(j, "round", 0.0f, 0.0f, 1.0f, where);
				break;
			case Op::Flow:
				n.Count = CellCount(j, where, 3);
				n.Waves = Number(j, "waves", 24.0f, 1.0f, 512.0f, where);
				n.Angle = Number(j, "angle", 0.0f, -360.0f, 360.0f, where);
				n.Amount = Number(j, "amount", 180.0f, 0.0f, 720.0f, where);
				break;
			case Op::Bricks:
				n.Count = CellCount(j, where, 1);
				n.Gap = Number(j, "gap", 0.05f, 0.0f, 0.9f, where);
				n.Round = Number(j, "round", 0.1f, 0.0f, 0.5f, where);
				n.Offset = Number(j, "offset", 0.5f, 0.0f, 1.0f, where);
				n.Amount = Number(j, "vary", 0.0f, 0.0f, 0.8f, where);
				n.Jitter = Number(j, "jitter", 0.0f, 0.0f, 1.0f, where);
				if (n.Offset != 0.0f && n.Count.y % 2 != 0) Fail(where + "an odd number of rows does not repeat with an offset (make them even, or offset 0)");
				break;
			case Op::Spots:
				n.Count = CellCount(j, where, 2);
				n.Chance = Number(j, "chance", 1.0f, 0.0f, 1.0f, where);
				n.Radius = Pair(j, "radius", { 0.2f, 0.4f }, 0.01f, 1.0f, where);
				break;
			case Op::Wave:
				n.Count = CellCount(j, where, -1024);
				n.Amount = Number(j, "amount", 0.0f, 0.0f, 64.0f, where);
				n.Offset = Number(j, "offset", 0.0f, 0.0f, 1.0f, where);
				break;
			case Op::Pattern:
				n.Text = j.contains("pattern") && j["pattern"].is_string() ? j["pattern"].get<std::string>() : "";
				if (!ProcTexture::Known(n.Text)) Fail(where + "unknown pattern '" + n.Text + "' (a kind of ProcTexture)");
				break;
			case Op::Warp: n.Amount = Number(j, "amount", 0.02f, 0.0f, 1.0f, where); break;
			case Op::Blur: n.Radius = Pair(j, "radius", glm::vec2(0.01f), 0.0f, 0.5f, where); break;
			case Op::Highpass:
				n.Radius = Pair(j, "radius", glm::vec2(0.03f), 0.0f, 0.5f, where);
				n.Gain = Number(j, "gain", 1.0f, 0.0f, 50.0f, where);
				break;
			case Op::Levels:
				n.From = Pair(j, "from", { 0.0f, 1.0f }, -10.0f, 10.0f, where);
				n.To = Pair(j, "to", { 0.0f, 1.0f }, -10.0f, 10.0f, where);
				if (n.From.x == n.From.y) Fail(where + "from needs two different values");
				n.Gain = Number(j, "gamma", 1.0f, 0.05f, 20.0f, where);
				if (const auto s = j.find("smooth"); s != j.end()) { if (!s->is_boolean()) Fail(where + "smooth is true or false"); n.Smooth = s->get<bool>(); }
				break;
			case Op::Ramp:
			{
				const auto stops = j.find("stops");
				if (stops == j.end() || !stops->is_array() || stops->size() < 2) Fail(where + "stops is a list of two or more [at, value or [r, g, b]]");
				size_t colours = 0;
				for (const Json& s : *stops)
				{
					glm::vec3 c(0.0f);
					if (!s.is_array() || s.size() != 2 || !s[0].is_number()) Fail(where + "a stop is [at, value or [r, g, b]]");
					if (s[1].is_number()) c = glm::vec3(s[1].get<float>());
					else if (Colour(s[1], c)) ++colours;
					else Fail(where + "a stop is [at, value or [r, g, b]]");
					if (!n.Stops.empty() && s[0].get<float>() <= n.Stops.back().first) Fail(where + "the stops go up");
					n.Stops.emplace_back(s[0].get<float>(), c);
				}
				if (colours != 0 && colours != n.Stops.size()) Fail(where + "the stops are all values or all colours");
				n.Channels = colours ? 3 : 1;
				break;
			}
			default: break;
			}
		}
	}

	std::vector<std::string> TextureGraph::Operations()
	{
		std::vector<std::string> out;
		for (const OpInfo& i : Infos()) out.push_back(i.Name);
		return out;
	}

	std::shared_ptr<const TextureGraph> TextureGraph::Parse(const std::string& text, std::string& error)
	{
		error.clear();
		try
		{
			const Json j = Json::parse(text);
			if (!j.is_object()) Fail("a recipe is an object");
			static const std::set<std::string> kKeys = { "note", "extends", "seed", "detail", "scatter", "relief", "mean", "nodes", "albedo", "height", "roughness", "metallic", "occlusion", "cavity" };
			for (const auto& [key, value] : j.items())
				if (!kKeys.count(key)) Fail("unknown key '" + key + "'");
			auto graph = std::make_shared<TextureGraph>();
			const Json none = Json::object();
			const Json& nodes = j.contains("nodes") ? j["nodes"] : none;
			if (!nodes.is_object()) Fail("nodes is { \"<name>\": { \"op\": ... } }");

			// depth first from the outputs: a node is added after everything it reads, and one nobody reads is checked and left out
			std::map<std::string, int> made;
			std::set<std::string> open;
			std::function<int(const std::string&, const std::string&)> build;
			auto arg = [&](const Json& v, const std::string& where) -> Arg
			{
				Arg a;
				if (v.is_number()) { a.Value = glm::vec3(v.get<float>()); return a; }
				if (Colour(v, a.Value)) { a.Channels = 3; return a; }
				if (!v.is_string()) Fail(where + " is a node's name, a number or [r, g, b]");
				a.Node = build(v.get<std::string>(), where);
				a.Channels = graph->m_Nodes[static_cast<size_t>(a.Node)].Channels;
				return a;
			};
			build = [&](const std::string& id, const std::string& from) -> int
			{
				if (const auto it = made.find(id); it != made.end()) return it->second;
				const auto found = nodes.find(id);
				if (found == nodes.end()) Fail(from + ": there is no node '" + id + "'");
				if (!open.insert(id).second) Fail("node '" + id + "' reads itself (a loop)");
				const Json& d = *found;
				const std::string where = "node '" + id + "': ";
				if (!d.is_object() || !d.contains("op") || !d["op"].is_string()) Fail(where + "needs an \"op\"");
				const std::string op = d["op"].get<std::string>();
				const auto& infos = Infos();
				const auto info = std::find_if(infos.begin(), infos.end(), [&](const OpInfo& i) { return op == i.Name; });
				if (info == infos.end()) Fail(where + "unknown op '" + op + "'");
				for (const auto& [key, value] : d.items())
					if (key != "op" && key != "note" && !(info->ModeKey && key == info->ModeKey) && !Has(info->Inputs, key) && !Has(info->Keys, key)) Fail(where + op + " has no '" + key + "'");
				Node n;
				n.Id = id;
				n.Kind = info->Kind;
				ReadParameters(d, *info, n, where);
				for (const char* key : info->Inputs)
				{
					Arg a;
					a.Value = glm::vec3(0.5f);
					if (d.contains(key)) a = arg(d[key], where + key);
					else if (!Has(info->Optional, key)) Fail(where + op + " needs '" + key + "'");
					n.In.push_back(a);
				}
				auto one = [&](size_t i) { if (n.In[i].Channels != 1) Fail(where + info->Inputs[i] + " is a value, not a colour"); };
				switch (n.Kind)
				{
				case Op::Ramp: one(0); break;
				case Op::Wave: one(0); break;
				case Op::Flow: one(0); one(1); break;
				case Op::Warp: one(1); one(2); n.Channels = n.In[0].Channels; break;
				case Op::Mix: one(2); n.Channels = std::max(n.In[0].Channels, n.In[1].Channels); break;
				case Op::Pattern: n.Channels = n.Mode == "albedo" ? 3 : 1; break;
				default: for (const Arg& a : n.In) n.Channels = std::max(n.Channels, a.Channels); break;
				}
				open.erase(id);
				graph->m_Nodes.push_back(std::move(n));
				return made[id] = static_cast<int>(graph->m_Nodes.size()) - 1;
			};

			if (!j.contains("albedo")) Fail("albedo is needed (a node or a colour)");
			graph->m_Albedo = arg(j["albedo"], "albedo");
			auto value = [&](const char* key, float fallback)
			{
				Arg a;
				a.Value = glm::vec3(fallback);
				if (j.contains(key)) a = arg(j[key], key);
				if (a.Channels != 1) Fail(std::string(key) + " is a value, not a colour");
				return a;
			};
			graph->m_Height = value("height", 0.5f);
			graph->m_HasHeight = graph->m_Height.Node >= 0;
			graph->m_Roughness = value("roughness", 1.0f);
			graph->m_Metallic = value("metallic", 1.0f);
			graph->m_Occlusion = value("occlusion", 1.0f);
			graph->m_HasOcclusion = j.contains("occlusion");
			graph->m_Seed = static_cast<uint32_t>(Number(j, "seed", 0.0f, 0.0f, 1e6f, ""));
			graph->m_Detail = Number(j, "detail", 1.0f, 0.25f, 4.0f, "");
			if (const auto how = j.find("scatter"); how != j.end())
			{
				if (*how == "shift") graph->m_Scatter = TextureScatter::Shift;
				else if (*how == "turn") graph->m_Scatter = TextureScatter::Turn;
				else if (*how != "none") Fail("scatter is \"shift\", \"turn\" or \"none\"");
			}
			graph->m_Relief = Number(j, "relief", 0.01f, 0.0f, 0.5f, "");
			if (const auto c = j.find("cavity"); c != j.end())
			{
				if (!c->is_object()) Fail("cavity is { \"strength\", \"radius\" }");
				for (const auto& [key, v] : c->items()) if (key != "strength" && key != "radius") Fail("cavity has no '" + key + "'");
				graph->m_CavityStrength = Number(*c, "strength", 1.0f, 0.0f, 10.0f, "cavity: ");
				graph->m_CavityRadius = Number(*c, "radius", kCavityRadius, 0.001f, 0.25f, "cavity: ");
			}
			if (const auto m = j.find("mean"); m != j.end())
			{
				if (!Colour(*m, graph->m_Mean)) Fail("mean is [r, g, b]");
				for (int c = 0; c < 3; ++c) if (!(graph->m_Mean[c] > 0.0f && graph->m_Mean[c] < 1.0f)) Fail("mean is between 0 and 1");
				graph->m_HasMean = true;
			}
			// the nodes nobody reads: a mistake in one is still a mistake (it would show the day somebody reads it)
			const size_t needed = graph->m_Nodes.size();
			for (const auto& [id, d] : nodes.items()) build(id, "nodes");
			graph->m_Nodes.resize(needed);
			return graph;
		}
		catch (const Mistake& m) { error = m.What; }
		catch (const std::exception& e) { error = e.what(); }
		return nullptr;
	}

	TextureMaps TextureGraph::Bake(uint32_t size, uint32_t seed, bool parallel) const
	{
		size = std::clamp(size, kMinSize, kMaxSize);
		const Baker bake{ size, parallel };
		const size_t texels = bake.Texels();
		std::vector<Field> fields(m_Nodes.size());
		// how many times each result is still read: its memory goes when nobody will
		std::vector<int> readers(m_Nodes.size(), 0);
		auto count = [&](const Arg& a) { if (a.Node >= 0) ++readers[static_cast<size_t>(a.Node)]; };
		for (const Node& n : m_Nodes) for (const Arg& a : n.In) count(a);
		for (const Arg* a : { &m_Albedo, &m_Height, &m_Roughness, &m_Metallic, &m_Occlusion }) count(*a);
		auto plane = [&](const Arg& a, int c) -> const float*
		{
			if (a.Node < 0) return nullptr;
			const Field& f = fields[static_cast<size_t>(a.Node)];
			return f.D.data() + texels * static_cast<size_t>(f.Channels == 3 ? c : 0);
		};
		auto read = [](const float* p, const Arg& a, int c, size_t i) { return p ? p[i] : a.Value[c]; };

		for (size_t k = 0; k < m_Nodes.size(); ++k)
		{
			const Node& n = m_Nodes[k];
			Field& out = fields[k];
			out.Channels = n.Channels;
			out.D.resize(texels * static_cast<size_t>(n.Channels));
			// (by the node's own name and seed: adding a node does not change the others)
			const uint32_t s = VisualHash(n.Id.c_str(), VisualHash(m_Seed + n.Seed * 7919u, seed));
			switch (n.Kind)
			{
			case Op::Noise: Noise(n, bake, s, out); break;
			case Op::Cells:
			{
				// (the same cells for every "out": seeded by the count and the node's seed, not its name)
				Cells(n, bake, VisualHash("cells", VisualHash(m_Seed + n.Seed * 7919u, seed)), out);
				break;
			}
			case Op::Flow:
			{
				const float* turn = plane(n.In[0], 0);
				Flow(n, bake, s, [&](size_t i) { return read(turn, n.In[0], 0, i); }, plane(n.In[1], 0), out);
				break;
			}
			case Op::Bricks: Bricks(n, bake, VisualHash("bricks", VisualHash(m_Seed + n.Seed * 7919u, seed)), out); break;
			case Op::Spots: Spots(n, bake, VisualHash("spots", VisualHash(m_Seed + n.Seed * 7919u, seed)), out); break;
			case Op::Wave:
			{
				const float* p = plane(n.In[0], 0);
				Wave(n, bake, [&](size_t i) { return read(p, n.In[0], 0, i); }, out);
				break;
			}
			case Op::Gradient:
			{
				const bool alongU = n.Mode == "u";
				bake.Each([&](size_t i, float u, float v) { out.D[i] = alongU ? u : v; });
				break;
			}
			case Op::Pattern:
			{
				const ProcTexture::Relief r = ProcTexture::GenerateRelief(n.Text, size, m_Seed + n.Seed + seed, parallel);
				if (n.Mode == "height") out.D = r.Height;
				else if (n.Mode == "roughness") out.D = r.Rough;
				else for (int c = 0; c < 3; ++c) for (size_t i = 0; i < texels; ++i) out.D[texels * static_cast<size_t>(c) + i] = r.Albedo[i][c];
				break;
			}
			case Op::Warp:
			{
				const float* du = plane(n.In[1], 0);
				const float* dv = plane(n.In[2], 0);
				const float side = static_cast<float>(size), reach = 2.0f * n.Amount * side;
				for (int c = 0; c < n.Channels; ++c)
				{
					const float* in = plane(n.In[0], c);
					float* to = out.D.data() + texels * static_cast<size_t>(c);
					bake.Rows([&](uint32_t y)
					{
						for (uint32_t x = 0; x < size; ++x)
						{
							const size_t i = static_cast<size_t>(y) * size + x;
							if (!in) { to[i] = n.In[0].Value[c]; continue; }
							const float px = static_cast<float>(x) + (read(du, n.In[1], 0, i) - 0.5f) * reach, py = static_cast<float>(y) + (read(dv, n.In[2], 0, i) - 0.5f) * reach;
							const float fx = std::floor(px), fy = std::floor(py), tx = px - fx, ty = py - fy;
							const size_t x0 = static_cast<size_t>(Wrap(static_cast<int>(fx), static_cast<int>(size))), y0 = static_cast<size_t>(Wrap(static_cast<int>(fy), static_cast<int>(size)));
							const size_t x1 = x0 + 1 == size ? 0 : x0 + 1, y1 = y0 + 1 == size ? 0 : y0 + 1;
							const float a = in[y0 * size + x0], b = in[y0 * size + x1], d = in[y1 * size + x0], e = in[y1 * size + x1];
							to[i] = (a + (b - a) * tx) * (1.0f - ty) + (d + (e - d) * tx) * ty;
						}
					});
				}
				break;
			}
			case Op::Blur:
			case Op::Highpass:
				for (int c = 0; c < n.Channels; ++c)
				{
					const float* in = plane(n.In[0], c);
					float* to = out.D.data() + texels * static_cast<size_t>(c);
					if (!in) { std::fill(to, to + texels, n.Kind == Op::Blur ? n.In[0].Value[c] : 0.5f); continue; }
					bake.Blur(in, to, n.Radius);
					if (n.Kind == Op::Highpass) bake.Each([&](size_t i, float, float) { to[i] = std::clamp(0.5f + (in[i] - to[i]) * n.Gain, 0.0f, 1.0f); });
				}
				break;
			case Op::Ramp:
			{
				const float* in = plane(n.In[0], 0);
				bake.Each([&](size_t i, float, float)
				{
					const float x = read(in, n.In[0], 0, i);
					size_t hi = 0;
					while (hi < n.Stops.size() && n.Stops[hi].first < x) ++hi;
					glm::vec3 v;
					if (hi == 0) v = n.Stops.front().second;
					else if (hi == n.Stops.size()) v = n.Stops.back().second;
					else
					{
						const auto& a = n.Stops[hi - 1];
						const auto& b = n.Stops[hi];
						v = a.second + (b.second - a.second) * ((x - a.first) / (b.first - a.first));
					}
					for (int c = 0; c < n.Channels; ++c) out.D[texels * static_cast<size_t>(c) + i] = v[c];
				});
				break;
			}
			case Op::Levels:
			case Op::Mix:
			case Op::Add:
			case Op::Subtract:
			case Op::Multiply:
			case Op::Min:
			case Op::Max:
				for (int c = 0; c < n.Channels; ++c)
				{
					const Arg& a = n.In[0];
					const float* pa = plane(a, c);
					float* to = out.D.data() + texels * static_cast<size_t>(c);
					if (n.Kind == Op::Levels)
					{
						const float inv = 1.0f / (n.From.y - n.From.x);
						bake.Each([&](size_t i, float, float)
						{
							float t = std::clamp((read(pa, a, c, i) - n.From.x) * inv, 0.0f, 1.0f);
							if (n.Smooth) t = SmoothUnit(t);
							if (n.Gain != 1.0f) t = std::pow(t, n.Gain);
							to[i] = n.To.x + (n.To.y - n.To.x) * t;
						});
						continue;
					}
					const Arg& b = n.In[1];
					const float* pb = plane(b, c);
					if (n.Kind == Op::Mix)
					{
						const float* pt = plane(n.In[2], 0);
						bake.Each([&](size_t i, float, float) { const float x = read(pa, a, c, i); to[i] = x + (read(pb, b, c, i) - x) * std::clamp(read(pt, n.In[2], 0, i), 0.0f, 1.0f); });
					}
					else
						bake.Each([&](size_t i, float, float)
						{
							const float x = read(pa, a, c, i), y = read(pb, b, c, i);
							to[i] = n.Kind == Op::Add ? x + y : n.Kind == Op::Subtract ? x - y : n.Kind == Op::Multiply ? x * y : n.Kind == Op::Min ? std::min(x, y) : std::max(x, y);
						});
				}
				break;
			}
			for (const Arg& a : n.In)
				if (a.Node >= 0 && --readers[static_cast<size_t>(a.Node)] == 0) std::vector<float>().swap(fields[static_cast<size_t>(a.Node)].D);
		}

		TextureMaps maps;
		auto blank = [&](Image& img) { img.Width = img.Height = size; img.Pixels.assign(texels * 4, 255); };
		blank(maps.Albedo);
		// ---- the albedo, scaled in linear light to its mean (a few turns: what is over white is lost)
		glm::vec3 scale(1.0f);
		if (m_HasMean)
		{
			for (int c = 0; c < 3; ++c)
			{
				const float* p = plane(m_Albedo, c);
				// (over a histogram: the powers are the cost)
				std::array<double, 1024> bins{};
				for (size_t i = 0; i < texels; ++i) bins[static_cast<size_t>(std::clamp(read(p, m_Albedo, c, i), 0.0f, 1.0f) * 1023.0f + 0.5f)] += 1.0;
				const double target = ToLinear(m_Mean[c]);
				for (int turn = 0; turn < 6; ++turn)
				{
					double sum = 0.0;
					for (size_t b = 0; b < bins.size(); ++b) if (bins[b] > 0.0) sum += bins[b] * std::min(1.0f, ToLinear(static_cast<float>(b) / 1023.0f) * scale[c]);
					sum /= static_cast<double>(texels);
					if (sum > 1e-6) scale[c] *= static_cast<float>(target / sum);
				}
			}
		}
		std::array<std::vector<uint8_t>, 3> encode;   // sRGB in (12 bits) -> the byte of the scaled colour
		for (int c = 0; c < 3; ++c)
		{
			encode[static_cast<size_t>(c)].resize(4096);
			for (size_t b = 0; b < 4096; ++b)
			{
				const float x = static_cast<float>(b) / 4095.0f;
				encode[static_cast<size_t>(c)][b] = Byte(m_HasMean ? ToSrgb(std::min(1.0f, ToLinear(x) * scale[c])) : x);
			}
		}
		for (int c = 0; c < 3; ++c)
		{
			const float* p = plane(m_Albedo, c);
			const std::vector<uint8_t>& table = encode[static_cast<size_t>(c)];
			bake.Each([&](size_t i, float, float) { maps.Albedo.Pixels[i * 4 + static_cast<size_t>(c)] = table[static_cast<size_t>(std::clamp(read(p, m_Albedo, c, i), 0.0f, 1.0f) * 4095.0f + 0.5f)]; });
		}

		// ---- the relief: its normals, and the sky that its hollows do not see
		std::vector<float> open;
		if (m_HasHeight)
		{
			const float* h = plane(m_Height, 0);
			maps.Height.assign(h, h + texels);
			for (float& v : maps.Height) v = std::clamp(v, 0.0f, 1.0f);
			maps.Normal = ProcTexture::NormalFromHeight(maps.Height, size, m_Relief, parallel);
			open = HeightOcclusion(maps.Height, size, m_Relief * m_CavityStrength, m_CavityRadius, parallel);
		}
		blank(maps.Surface);
		const float* rough = plane(m_Roughness, 0);
		const float* metal = plane(m_Metallic, 0);
		const float* occlusion = plane(m_Occlusion, 0);
		bake.Each([&](size_t i, float, float)
		{
			uint8_t* p = &maps.Surface.Pixels[i * 4];
			p[0] = Byte((m_HasOcclusion ? std::clamp(read(occlusion, m_Occlusion, 0, i), 0.0f, 1.0f) : 1.0f) * (open.empty() ? 1.0f : open[i]));
			p[1] = Byte(read(rough, m_Roughness, 0, i));
			p[2] = Byte(read(metal, m_Metallic, 0, i));
		});
		maps.SurfaceMips = SurfaceMips(maps.Normal, maps.Surface);
		return maps;
	}

	std::string LoadTextureRecipes(const std::string& text, TextureRecipes& recipes)
	{
		const Json j = Json::parse(text, nullptr, false);
		if (!j.is_object()) return "textures must be an object";
		// the recipe with everything it extends under it (the nearest wins)
		auto source = [&](const std::string& id) -> Json
		{
			if (const auto it = j.find(id); it != j.end()) return *it;
			if (const auto it = recipes.find(id); it != recipes.end()) return Json::parse(it->second.Source);
			return Json();
		};
		TextureRecipes next = recipes;
		for (const auto& [id, own] : j.items())
		{
			const std::string where = "texture '" + id + "': ";
			if (!own.is_object()) return where + "a recipe is an object";
			std::vector<Json> chain{ own };
			std::set<std::string> seen{ id };
			while (chain.back().contains("extends"))
			{
				const Json& base = chain.back()["extends"];
				if (!base.is_string()) return where + "extends is a texture's name";
				const std::string name = base.get<std::string>();
				if (!seen.insert(name).second) return where + "it extends itself ('" + name + "')";
				Json from = source(name);
				if (!from.is_object()) return where + "it extends '" + name + "', which is not a recipe";
				chain.push_back(std::move(from));
			}
			Json merged = Json::object();
			for (size_t i = chain.size(); i-- > 0;) merged.merge_patch(chain[i]);
			TextureRecipe r;
			r.Source = own.dump();
			std::string error;
			r.Graph = TextureGraph::Parse(merged.dump(), error);
			if (!r.Graph) return where + error;
			next[id] = std::move(r);
		}
		recipes = std::move(next);
		return "";
	}

	bool TextureKnown(const TextureRecipes& recipes, const std::string& kind) { return recipes.count(kind) != 0 || ProcTexture::Known(kind); }

	TextureMaps BakeTexture(const TextureGraph* graph, const std::string& kind, uint32_t size, uint32_t seed, bool parallel)
	{
		if (graph) return graph->Bake(size, seed, parallel);
		TextureMaps maps;
		size = std::clamp(size, TextureGraph::kMinSize, TextureGraph::kMaxSize);
		if (!ProcTexture::HasRelief(kind)) { maps.Albedo = ProcTexture::Generate(kind, size, seed); return maps; }
		ProcTexture::Relief r = ProcTexture::GenerateRelief(kind, size, seed, parallel);
		const size_t texels = r.Albedo.size();
		const std::vector<float> open = HeightOcclusion(r.Height, size, r.Depth, TextureGraph::kCavityRadius, parallel);
		for (Image* img : { &maps.Albedo, &maps.Surface }) { img->Width = img->Height = size; img->Pixels.assign(texels * 4, 255); }
		for (size_t i = 0; i < texels; ++i)
		{
			for (int c = 0; c < 3; ++c) maps.Albedo.Pixels[i * 4 + static_cast<size_t>(c)] = Byte(r.Albedo[i][c]);
			maps.Surface.Pixels[i * 4] = Byte(open[i]);
			maps.Surface.Pixels[i * 4 + 1] = Byte(r.Rough[i]);
		}
		maps.Normal = ProcTexture::NormalFromHeight(r.Height, size, r.Depth, parallel);
		maps.SurfaceMips = SurfaceMips(maps.Normal, maps.Surface);
		maps.Height = std::move(r.Height);
		return maps;
	}

	TextureMaps BakeTexture(const TextureRecipes& recipes, const std::string& kind, uint32_t size, uint32_t seed, bool parallel)
	{
		const auto it = recipes.find(kind);
		return BakeTexture(it == recipes.end() ? nullptr : it->second.Graph.get(), kind, size, seed, parallel);
	}
}
