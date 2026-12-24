#include "TextureCompression.h"
#include "GB/Core/Jobs.h"
#include "GB/Log.h"
#include <algorithm>
#include <array>
#include <bc7enc.h>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <glm/glm.hpp>
#include <mutex>

namespace GB
{
	namespace
	{
		constexpr uint32_t kMagic = 0x58544247;   // "GBTX"
		constexpr uint32_t kVersion = 1;          // up when the blocks of the same texels change
		constexpr uint32_t kPartitions = 8;       // (of 64: 0.1 dB below them all, at twice the speed)

		struct State
		{
			bool On = false;
			std::string Folder;
			TextureCompression::Stats Stats;
		};
		State& TheState() { static State s; return s; }

		const std::array<float, 256>& LinearOf()
		{
			static const std::array<float, 256> table = []
			{
				std::array<float, 256> t{};
				for (size_t i = 0; i < t.size(); ++i)
				{
					const float c = static_cast<float>(i) / 255.0f;
					t[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
				}
				return t;
			}();
			return table;
		}
		uint8_t Byte(float v) { return static_cast<uint8_t>(std::clamp(v * 255.0f + 0.5f, 0.0f, 255.0f)); }
		uint8_t SrgbByte(float v) { return Byte(v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f); }

		Image Half(const Image& from, TextureUse use, bool srgb)
		{
			Image to;
			to.Width = std::max(1u, from.Width / 2);
			to.Height = std::max(1u, from.Height / 2);
			to.Pixels.resize(static_cast<size_t>(to.Width) * to.Height * 4);
			const std::array<float, 256>& linear = LinearOf();
			Jobs::ForEach(to.Height, [&](size_t y)
			{
				const size_t y0 = std::min<size_t>(y * 2, from.Height - 1), y1 = std::min<size_t>(y * 2 + 1, from.Height - 1);
				for (size_t x = 0; x < to.Width; ++x)
				{
					const size_t x0 = std::min<size_t>(x * 2, from.Width - 1), x1 = std::min<size_t>(x * 2 + 1, from.Width - 1);
					glm::vec4 sum(0.0f);
					for (const size_t at : { y0 * from.Width + x0, y0 * from.Width + x1, y1 * from.Width + x0, y1 * from.Width + x1 })
					{
						const uint8_t* p = &from.Pixels[at * 4];
						for (int c = 0; c < 4; ++c) sum[c] += srgb && c < 3 ? linear[p[c]] : static_cast<float>(p[c]) / 255.0f;
					}
					sum *= 0.25f;
					if (use == TextureUse::Normals)
					{
						const glm::vec3 n = glm::vec3(sum) * 2.0f - 1.0f;
						const float len = glm::length(n);
						if (len > 1e-4f) sum = glm::vec4(n / len * 0.5f + 0.5f, sum.a);
					}
					uint8_t* out = &to.Pixels[(y * to.Width + x) * 4];
					for (int c = 0; c < 4; ++c) out[c] = srgb && c < 3 ? SrgbByte(sum[c]) : Byte(sum[c]);
				}
			}, 16);
			return to;
		}

		std::vector<uint8_t> Encode(const Image& image, TextureUse use)
		{
			const size_t bw = (image.Width + 3) / 4, bh = (image.Height + 3) / 4;
			std::vector<uint8_t> out(bw * bh * 16);
			bc7enc_compress_block_params params;
			bc7enc_compress_block_params_init(&params);
			bc7enc_compress_block_params_init_linear_weights(&params);
			params.m_max_partitions = kPartitions;
			Jobs::ForEach(bh, [&](size_t by)
			{
				for (size_t bx = 0; bx < bw; ++bx)
				{
					uint8_t texels[64];
					for (size_t j = 0; j < 4; ++j)
						for (size_t i = 0; i < 4; ++i)   // (past the edge, the edge again)
							std::memcpy(&texels[(j * 4 + i) * 4], &image.Pixels[(std::min<size_t>(by * 4 + j, image.Height - 1) * image.Width + std::min<size_t>(bx * 4 + i, image.Width - 1)) * 4], 4);
					uint8_t* block = &out[(by * bw + bx) * 16];
					if (use == TextureUse::Normals)
						for (size_t c = 0; c < 2; ++c)
						{
							uint8_t one[16];
							for (size_t i = 0; i < 16; ++i) one[i] = texels[i * 4 + c];
							EncodeBC4(one, block + c * 8);
						}
					else bc7enc_compress_block(block, texels, &params);
				}
			}, 4);
			return out;
		}

		// Two 64-bit hashes of the texels, eight bytes at a time.
		std::string NameOf(const Image& image, TextureUse use, bool srgb)
		{
			uint64_t a = 0x9E3779B97F4A7C15ull ^ (static_cast<uint64_t>(image.Width) << 32 | image.Height);
			uint64_t b = 0xC2B2AE3D27D4EB4Full + (static_cast<uint64_t>(use) << 8 | (srgb ? 1u : 0u));
			const uint8_t* p = image.Pixels.data();
			for (size_t i = 0; i + 8 <= image.Pixels.size(); i += 8)
			{
				uint64_t v;
				std::memcpy(&v, p + i, 8);
				a = (a ^ v) * 0x100000001B3ull;
				a ^= a >> 29;
				b = (b + v) * 0xFF51AFD7ED558CCDull;
				b ^= b >> 32;
			}
			if (image.Pixels.size() % 8) { uint32_t v; std::memcpy(&v, p + image.Pixels.size() - 4, 4); a = (a ^ v) * 0x100000001B3ull; b = (b + v) * 0xFF51AFD7ED558CCDull; }
			char name[48];
			std::snprintf(name, sizeof(name), "%016llx%016llx.gbtex", static_cast<unsigned long long>(a), static_cast<unsigned long long>(b));
			return name;
		}

		RHI::Format FormatOf(TextureUse use, bool srgb) { return use == TextureUse::Normals ? RHI::Format::BC5 : srgb ? RHI::Format::BC7SRGB : RHI::Format::BC7; }

		// (header: magic, version, format, width, height, levels; then the levels, whose sizes follow from it)
		bool Read(const std::filesystem::path& file, const Image& image, RHI::Format format, CompressedImage& out)
		{
			std::ifstream in(file, std::ios::binary);
			uint32_t head[6] = {};
			if (!in || !in.read(reinterpret_cast<char*>(head), sizeof(head))) return false;
			const uint32_t levels = RHI::FullMipLevels(image.Width, image.Height);
			if (head[0] != kMagic || head[1] != kVersion || head[2] != static_cast<uint32_t>(format) || head[3] != image.Width || head[4] != image.Height || head[5] != levels) return false;
			CompressedImage c;
			c.Fmt = format;
			c.Width = image.Width;
			c.Height = image.Height;
			for (uint32_t l = 0; l < levels; ++l)
			{
				c.Levels.emplace_back(RHI::CompressedBytes(format, std::max(1u, image.Width >> l), std::max(1u, image.Height >> l)));
				if (!in.read(reinterpret_cast<char*>(c.Levels.back().data()), static_cast<std::streamsize>(c.Levels.back().size()))) return false;   // (cut short: made again)
			}
			out = std::move(c);
			return true;
		}

		void Write(const std::filesystem::path& file, const CompressedImage& c)
		{
			std::error_code ec;
			std::filesystem::create_directories(file.parent_path(), ec);
			std::filesystem::path part = file;
			part += ".part";
			{
				std::ofstream out(part, std::ios::binary | std::ios::trunc);
				const uint32_t head[6] = { kMagic, kVersion, static_cast<uint32_t>(c.Fmt), c.Width, c.Height, static_cast<uint32_t>(c.Levels.size()) };
				out.write(reinterpret_cast<const char*>(head), sizeof(head));
				for (const auto& l : c.Levels) out.write(reinterpret_cast<const char*>(l.data()), static_cast<std::streamsize>(l.size()));
				if (!out) { out.close(); std::filesystem::remove(part, ec); return; }
			}
			std::filesystem::rename(part, file, ec);   // (whole or not at all)
			if (ec) std::filesystem::remove(part, ec);
		}
	}

	void DecodeBC4(const uint8_t block[8], float values[16])
	{
		const float a = block[0], b = block[1];
		float table[8] = { a, b };
		if (block[0] > block[1]) for (int i = 1; i < 7; ++i) table[i + 1] = (a * static_cast<float>(7 - i) + b * static_cast<float>(i)) / 7.0f;
		else
		{
			for (int i = 1; i < 5; ++i) table[i + 1] = (a * static_cast<float>(5 - i) + b * static_cast<float>(i)) / 5.0f;
			table[6] = 0.0f;
			table[7] = 255.0f;
		}
		uint64_t bits = 0;
		for (int i = 0; i < 6; ++i) bits |= static_cast<uint64_t>(block[2 + i]) << (8 * i);
		for (int i = 0; i < 16; ++i) values[i] = table[(bits >> (3 * i)) & 7];
	}

	void EncodeBC4(const uint8_t values[16], uint8_t block[8])
	{
		const auto [least, most] = std::minmax_element(values, values + 16);
		int lo = *least, hi = *most;
		std::memset(block, 0, 8);
		if (lo == hi) { block[0] = block[1] = static_cast<uint8_t>(lo); return; }
		// eight steps from hi to lo: the ends that leave the least error, starting at the extremes and moved by least squares
		const auto fit = [&](int h, int l, int steps[16])
		{
			float error = 0.0f;
			for (int i = 0; i < 16; ++i)
			{
				const float t = static_cast<float>(h - values[i]) * 7.0f / static_cast<float>(h - l);
				steps[i] = std::clamp(static_cast<int>(t + 0.5f), 0, 7);
				const float d = static_cast<float>(h) + static_cast<float>(l - h) * static_cast<float>(steps[i]) / 7.0f - static_cast<float>(values[i]);
				error += d * d;
			}
			return error;
		};
		int steps[16], best[16];
		float bestError = fit(hi, lo, best);
		int bestHi = hi, bestLo = lo;
		for (int pass = 0; pass < 3 && bestError > 0.0f; ++pass)
		{
			float aa = 0.0f, ab = 0.0f, bb = 0.0f, av = 0.0f, bv = 0.0f;
			for (int i = 0; i < 16; ++i)
			{
				const float b = static_cast<float>(best[i]) / 7.0f, a = 1.0f - b, v = values[i];
				aa += a * a; ab += a * b; bb += b * b; av += a * v; bv += b * v;
			}
			const float det = aa * bb - ab * ab;
			if (std::fabs(det) < 1e-6f) break;
			const int h0 = static_cast<int>(std::lround((av * bb - bv * ab) / det)), l0 = static_cast<int>(std::lround((bv * aa - av * ab) / det));
			const float before = bestError;
			for (int dh = -1; dh <= 1; ++dh)
				for (int dl = -1; dl <= 1; ++dl)
				{
					const int h = std::clamp(h0 + dh, 0, 255), l = std::clamp(l0 + dl, 0, 255);
					if (h <= l) continue;
					if (const float e = fit(h, l, steps); e < bestError)
					{
						bestError = e;
						bestHi = h;
						bestLo = l;
						std::copy(steps, steps + 16, best);
					}
				}
			if (bestError >= before) break;
		}
		block[0] = static_cast<uint8_t>(bestHi);
		block[1] = static_cast<uint8_t>(bestLo);
		uint64_t bits = 0;
		for (int i = 0; i < 16; ++i) bits |= static_cast<uint64_t>(best[i] == 0 ? 0 : best[i] == 7 ? 1 : best[i] + 1) << (3 * i);
		for (int i = 0; i < 6; ++i) block[2 + i] = static_cast<uint8_t>(bits >> (8 * i));
	}

	CompressedImage CompressImage(const Image& image, TextureUse use, bool srgb)
	{
		CompressedImage out;
		if (!image.IsValid() || use == TextureUse::Exact) return out;
		static std::once_flag once;
		std::call_once(once, [] { bc7enc_compress_block_init(); });
		srgb = srgb && use == TextureUse::Picture;
		out.Fmt = FormatOf(use, srgb);
		out.Width = image.Width;
		out.Height = image.Height;
		out.Levels.push_back(Encode(image, use));
		Image level;
		for (uint32_t l = 1; l < RHI::FullMipLevels(image.Width, image.Height); ++l)
		{
			level = Half(l == 1 ? image : level, use, srgb);
			out.Levels.push_back(Encode(level, use));
		}
		return out;
	}

	namespace TextureCompression
	{
		void Enable(const std::string& folder) { TheState() = { true, folder, {} }; }
		void Disable() { TheState() = {}; }
		Stats GetStats() { return TheState().Stats; }
		bool Applies(const Image& image, TextureUse use)
		{
			return TheState().On && use != TextureUse::Exact && image.IsValid() && image.Width >= kLeast && image.Height >= kLeast;
		}

		CompressedImage Get(const Image& image, TextureUse use, bool srgb)
		{
			State& state = TheState();
			const auto start = std::chrono::steady_clock::now();
			srgb = srgb && use == TextureUse::Picture;
			CompressedImage out;
			std::filesystem::path file;
			if (!state.Folder.empty()) file = std::filesystem::path(state.Folder) / NameOf(image, use, srgb);
			if (!file.empty() && Read(file, image, FormatOf(use, srgb), out))
			{
				std::error_code ec;
				std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now(), ec);   // (Trim keeps what is used)
			}
			else
			{
				out = CompressImage(image, use, srgb);
				++state.Stats.Made;
				if (!file.empty() && out.IsValid()) Write(file, out);
			}
			++state.Stats.Textures;
			state.Stats.Bytes += out.Bytes();
			for (uint32_t l = 0; l < out.Levels.size(); ++l) state.Stats.Plain += static_cast<uint64_t>(std::max(1u, image.Width >> l)) * std::max(1u, image.Height >> l) * 4;
			state.Stats.Seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
			return out;
		}

		void Trim(uint64_t bytes)
		{
			namespace fs = std::filesystem;
			const State& state = TheState();
			if (state.Folder.empty()) return;
			struct Kept { fs::path Path; fs::file_time_type Used; uint64_t Bytes; };
			std::vector<Kept> kept;
			uint64_t total = 0;
			std::error_code ec;
			for (fs::directory_iterator it(state.Folder, ec), end; !ec && it != end; it.increment(ec))
			{
				std::error_code each;
				if (!it->is_regular_file(each) || it->path().extension() != ".gbtex") continue;
				const uint64_t size = it->file_size(each);
				const fs::file_time_type used = it->last_write_time(each);
				if (each) continue;
				kept.push_back({ it->path(), used, size });
				total += size;
			}
			std::sort(kept.begin(), kept.end(), [](const Kept& a, const Kept& b) { return a.Used < b.Used; });
			for (const Kept& k : kept)
			{
				if (total <= bytes) break;
				std::error_code each;
				if (fs::remove(k.Path, each)) total -= k.Bytes;
			}
		}
	}
}
