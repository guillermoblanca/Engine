#include "LightField.h"
#include "GB/Core/Jobs.h"
#include "GB/Renderer/Texture.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		constexpr float kPi = 3.14159265f;
		constexpr int kLayers = 3;        // of the texture, by level
		constexpr uint32_t kMostCells = 6000000u;
		const glm::vec3 kWater(0.04f, 0.07f, 0.08f);
	}

	LightVolume::LightVolume(const Desc& desc) : m_Desc(desc)
	{
		const glm::vec2 size = glm::max(desc.Max - desc.Min, glm::vec2(desc.Cube));
		m_X = static_cast<int>(std::ceil(size.x / desc.Cube));
		m_Z = static_cast<int>(std::ceil(size.y / desc.Cube));
		m_Ground.resize(static_cast<size_t>(m_X) * static_cast<size_t>(m_Z));
		Jobs::ForEach(static_cast<size_t>(m_Z), [&](size_t z)
		{
			for (size_t x = 0; x < static_cast<size_t>(m_X); ++x)
				m_Ground[z * static_cast<size_t>(m_X) + x] = std::max(desc.Height(desc.Min.x + (static_cast<float>(x) + 0.5f) * desc.Cube, desc.Min.y + (static_cast<float>(z) + 0.5f) * desc.Cube), desc.SeaLevel);
		}, 8);
		const auto [low, high] = std::minmax_element(m_Ground.begin(), m_Ground.end());
		m_Low = *low - desc.Cube;
		m_Y = static_cast<int>(std::ceil((*high - m_Low + 24.0f) / desc.Cube));   // (24 m over the highest ground)
		m_Index.assign(static_cast<size_t>(m_X) * static_cast<size_t>(m_Y) * static_cast<size_t>(m_Z), 0u);
	}

	void LightVolume::Add(const glm::vec3& at, const glm::vec3& normal, float area, const glm::vec3& albedo, bool solid)
	{
		const glm::vec3 g = (at - glm::vec3(m_Desc.Min.x, m_Low, m_Desc.Min.y)) / m_Desc.Cube;
		const glm::ivec3 c(glm::floor(g));
		if (c.x < 0 || c.y < 0 || c.z < 0 || c.x >= m_X || c.y >= m_Y || c.z >= m_Z) return;
		uint32_t& index = m_Index[(static_cast<size_t>(c.y) * static_cast<size_t>(m_Z) + static_cast<size_t>(c.z)) * static_cast<size_t>(m_X) + static_cast<size_t>(c.x)];
		if (index == 0)
		{
			if (m_Cells.size() >= kMostCells) return;
			m_Cells.emplace_back();
			index = static_cast<uint32_t>(m_Cells.size());
		}
		Cell& cell = m_Cells[index - 1];
		cell.Colour += albedo * area;
		cell.Normal += normal * area;
		cell.Area += area;
		cell.Stops += area * (solid ? 2.0f : 0.22f) / (m_Desc.Cube * m_Desc.Cube);
	}

	void LightVolume::Add(const RenderObject& o)
	{
		if (!o.MeshPtr || o.Mat.Alpha == AlphaMode::Blend || o.Mat.Opacity < 0.99f || o.MinDistance > 0.0f || (o.MaxDistance > 0.0f && o.MaxDistance < 30.0f)) return;
		const std::vector<SurfaceSample>& surface = o.MeshPtr->Surface();
		if (surface.empty()) return;
		const bool solid = o.Mat.Alpha != AlphaMode::Mask;
		const glm::vec4 mean = o.Mat.AlbedoMap ? o.Mat.AlbedoMap->GetMean() : glm::vec4(1.0f);
		const glm::vec3 colour = glm::clamp(o.Mat.Albedo * glm::vec3(mean), glm::vec3(0.0f), glm::vec3(0.9f));
		const glm::mat3 turn(o.Transform);
		const float scale = std::cbrt(std::fabs(glm::determinant(turn)));
		const float share = scale * scale * (solid ? 1.0f : mean.a);
		for (const SurfaceSample& s : surface)
		{
			const glm::vec3 n = turn * s.Normal;
			const float len = glm::length(n);
			Add(glm::vec3(o.Transform * glm::vec4(s.Position, 1.0f)), len > 1e-6f ? n / len : glm::vec3(0.0f), s.Area * share, colour, solid);
		}
	}

	struct LightFieldBaker
	{
		const LightVolume& V;
		const LightFieldSettings& S;
		glm::vec3 ToSun;
		std::vector<float> GroundSun, CellSun;   // the share of the sun that reaches each column of ground, each cell
		std::vector<float> CellOpen;             // and of the sky each cell sees
		std::vector<glm::vec3> Dirs;
		const LightFieldData* Open = nullptr;    // the sky of the first round

		void Each(size_t count, const std::function<void(size_t)>& body, size_t grain) const
		{
			if (S.Parallel) Jobs::ForEach(count, body, grain);
			else for (size_t i = 0; i < count; ++i) body(i);
		}

		glm::vec3 Grid(const glm::vec3& p) const { return (p - glm::vec3(V.m_Desc.Min.x, V.m_Low, V.m_Desc.Min.y)) / V.m_Desc.Cube; }
		const LightVolume::Cell* CellAt(const glm::ivec3& c, uint32_t* index = nullptr) const
		{
			const uint32_t i = V.m_Index[(static_cast<size_t>(c.y) * static_cast<size_t>(V.m_Z) + static_cast<size_t>(c.z)) * static_cast<size_t>(V.m_X) + static_cast<size_t>(c.x)];
			if (index) *index = i;
			return i ? &V.m_Cells[i - 1] : nullptr;
		}
		float GroundOf(int x, int z) const { return V.m_Ground[static_cast<size_t>(z) * static_cast<size_t>(V.m_X) + static_cast<size_t>(x)]; }

		// How much of the sun comes to a point (`skip` metres from it are not looked at: its own surface).
		float SunTo(const glm::vec3& from, float skip) const
		{
			const float step = V.m_Desc.Cube;
			glm::vec3 g = Grid(from + ToSun * skip);
			float through = 1.0f;
			for (int k = 0; k < 160 && through > 0.02f; ++k, g += ToSun)
			{
				const glm::ivec3 c(glm::floor(g));
				if (c.x < 0 || c.z < 0 || c.x >= V.m_X || c.z >= V.m_Z || c.y >= V.m_Y || c.y < 0) break;
				if (V.m_Low + g.y * step < GroundOf(c.x, c.z) - 0.3f) return 0.0f;
				if (const LightVolume::Cell* cell = CellAt(c)) through *= std::exp(-cell->Stops);
			}
			return through > 0.02f ? through : 0.0f;
		}

		glm::vec3 GroundNormal(int x, int z) const
		{
			const int x0 = std::max(x - 1, 0), x1 = std::min(x + 1, V.m_X - 1), z0 = std::max(z - 1, 0), z1 = std::min(z + 1, V.m_Z - 1);
			return glm::normalize(glm::vec3((GroundOf(x0, z) - GroundOf(x1, z)) / (V.m_Desc.Cube * static_cast<float>(std::max(x1 - x0, 1))), 1.0f,
				(GroundOf(x, z0) - GroundOf(x, z1)) / (V.m_Desc.Cube * static_cast<float>(std::max(z1 - z0, 1)))));
		}

		LightFieldData::Point Gather(const glm::vec3& from, int rays, float turn) const
		{
			const float step = V.m_Desc.Cube;
			glm::vec3 light(0.0f), way(0.0f), skyWay(0.0f);
			float sky = 0.0f;
			const glm::mat2 spin(std::cos(turn), std::sin(turn), -std::sin(turn), std::cos(turn));
			const int stride = std::max(1, static_cast<int>(Dirs.size()) / rays);
			int cast = 0;
			for (size_t r = 0; r < Dirs.size(); r += static_cast<size_t>(stride), ++cast)
			{
				const glm::vec2 xz = spin * glm::vec2(Dirs[r].x, Dirs[r].z);
				const glm::vec3 d(xz.x, Dirs[r].y, xz.y);
				glm::vec3 g = Grid(from) + d * 0.7f;
				float through = 1.0f, seen = 0.0f;
				glm::vec3 got(0.0f);
				const int steps = static_cast<int>(S.Reach / step);
				int k = 0;
				for (; k < steps && through > 0.03f; ++k, g += d)
				{
					const glm::ivec3 c(glm::floor(g));
					if (c.x < 0 || c.z < 0 || c.x >= V.m_X || c.z >= V.m_Z || c.y >= V.m_Y || c.y < 0) break;
					const float ground = GroundOf(c.x, c.z);
					if (V.m_Low + g.y * step < ground)
					{
						// the ground: the sun off it, and what the map of the sky has there already, as far as that ground sees the sky
						const size_t column = static_cast<size_t>(c.z) * static_cast<size_t>(V.m_X) + static_cast<size_t>(c.x);
						const glm::vec2 at = V.m_Desc.Min + (glm::vec2(c.x, c.z) + 0.5f) * step;
						const glm::vec3 albedo = ground <= V.m_Desc.SeaLevel ? kWater : V.m_Desc.Colour(at.x, at.y);
						const glm::vec3 up = GroundNormal(c.x, c.z);
						got += through * albedo * S.Sun / kPi * std::max(glm::dot(up, ToSun), 0.0f) * GroundSun[column];
						const float open = Open ? Open->SkyAt({ at.x, ground, at.y }, up) : 1.0f;
						seen += through * open;
						through = 0.0f;
						break;
					}
					uint32_t index = 0;
					if (const LightVolume::Cell* cell = CellAt(c, &index))
					{
						const float stop = 1.0f - std::exp(-cell->Stops);
						if (Open)
						{
							// (a wall is lit on the side it faces; leaves, every way, a little on both)
							const glm::vec3 n = cell->Normal / cell->Area;
							const float one = std::min(glm::length(n), 1.0f);
							const float lit = std::max(glm::dot(n, ToSun), 0.0f) + 0.25f * (1.0f - one);
							const float facing = std::clamp(1.0f - 2.0f * std::max(glm::dot(d, n), 0.0f), 0.0f, 1.0f);
							got += through * stop * cell->Colour / cell->Area * (S.Sun / kPi * lit * facing * CellSun[index - 1] + S.Sky * CellOpen[index - 1]);
						}
						through *= 1.0f - stop;
					}
				}
				if (through > 0.03f)   // it got away: the sky, or beyond the reach the far ground, that is in the sky's map
					seen += through;
				sky += seen;
				skyWay += d * seen;
				light += got;
				way += d * (got.r + got.g + got.b);
			}
			const float inv = 1.0f / static_cast<float>(std::max(cast, 1));
			LightFieldData::Point p;
			p.Bounce = light * inv;
			p.Sky = sky * inv;
			p.SkyWay = skyWay * inv;
			const float sum = light.r + light.g + light.b;
			p.Way = sum > 1e-6f ? way / sum : glm::vec3(0.0f);
			return p;
		}

		void Fill(LightFieldData& out, int rays) const
		{
			std::vector<unsigned char> bad(out.Points.size(), 0);
			const glm::vec2 cell = out.Size / glm::vec2(out.Width, out.Depth);
			Each(static_cast<size_t>(out.Depth), [&](size_t z)
			{
				for (int x = 0; x < out.Width; ++x)
				{
					const glm::vec2 at = out.Min + (glm::vec2(x, z) + 0.5f) * cell;
					const glm::ivec2 c = glm::clamp(glm::ivec2(glm::floor((at - V.m_Desc.Min) / V.m_Desc.Cube)), glm::ivec2(0), glm::ivec2(V.m_X - 1, V.m_Z - 1));
					const float ground = std::max(V.m_Desc.Height(at.x, at.y), V.m_Desc.SeaLevel);
					for (int l = 0; l < LightFieldData::kLevels; ++l)
					{
						const size_t i = (static_cast<size_t>(l * out.Depth) + z) * static_cast<size_t>(out.Width) + static_cast<size_t>(x);
						const glm::vec3 from(at.x, std::max(ground, GroundOf(c.x, c.y)) + LightFieldData::kHeights[l], at.y);
						const glm::ivec3 in(glm::floor(Grid(from)));
						if (in.y >= 0 && in.y < V.m_Y)
							if (const LightVolume::Cell* cube = CellAt({ c.x, in.y, c.y }); cube && cube->Stops > 1.0f) bad[i] = 1;   // (in a wall or a rock)
						LightFieldData::Point& p = out.Points[i];
						if (!bad[i]) p = Gather(from, rays, static_cast<float>((x * 7 + static_cast<int>(z) * 13 + l * 5) % 16) * 0.3927f);
						p.Ground = ground;
					}
				}
			}, 1);
			// what stands in something takes the light of the places beside it
			for (int pass = 0; pass < 4; ++pass)
			{
				const std::vector<unsigned char> was = bad;
				for (int l = 0; l < LightFieldData::kLevels; ++l)
					for (int z = 0; z < out.Depth; ++z)
						for (int x = 0; x < out.Width; ++x)
						{
							const size_t i = static_cast<size_t>((l * out.Depth + z) * out.Width + x);
							if (!was[i]) continue;
							LightFieldData::Point sum;
							sum.Sky = 0.0f;
							float n = 0.0f;
							for (const glm::ivec3& to : { glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 1, 0), glm::ivec3(0, -1, 0), glm::ivec3(0, 0, 1) })
							{
								const int dx = to.x, dz = to.y, dl = to.z;
								if (x + dx < 0 || z + dz < 0 || x + dx >= out.Width || z + dz >= out.Depth || l + dl >= LightFieldData::kLevels) continue;
								const size_t j = static_cast<size_t>(((l + dl) * out.Depth + z + dz) * out.Width + x + dx);
								if (was[j]) continue;
								const LightFieldData::Point& q = out.Points[j];
								sum.Bounce += q.Bounce; sum.Sky += q.Sky; sum.Way += q.Way; sum.SkyWay += q.SkyWay;
								n += 1.0f;
							}
							if (n == 0.0f) continue;
							LightFieldData::Point& p = out.Points[i];
							p.Bounce = sum.Bounce / n; p.Sky = sum.Sky / n; p.Way = sum.Way / n; p.SkyWay = sum.SkyWay / n;
							bad[i] = 0;
						}
			}
		}
	};

	LightFieldData BakeLightField(const LightVolume& volume, const LightFieldSettings& settings)
	{
		LightFieldBaker b{ volume, settings, -glm::normalize(settings.SunWay), {}, {}, {}, {}, nullptr };
		// directions spread evenly over the ball
		for (int i = 0; i < settings.Rays; ++i)
		{
			const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(settings.Rays), a = 2.3999632f * static_cast<float>(i), r = std::sqrt(std::max(0.0f, 1.0f - y * y));
			b.Dirs.push_back({ r * std::cos(a), y, r * std::sin(a) });
		}
		LightFieldData out;
		out.Min = volume.m_Desc.Min;
		out.Size = volume.m_Desc.Max - volume.m_Desc.Min;
		out.Width = std::max(2, static_cast<int>(std::ceil(out.Size.x / settings.Spacing)));
		out.Depth = std::max(2, static_cast<int>(std::ceil(out.Size.y / settings.Spacing)));
		out.Sun = settings.Sun;
		out.Points.resize(static_cast<size_t>(out.Width) * static_cast<size_t>(out.Depth) * LightFieldData::kLevels);

		const float cube = volume.m_Desc.Cube;
		b.GroundSun.resize(volume.m_Ground.size());
		b.Each(static_cast<size_t>(volume.m_Z), [&](size_t z)
		{
			for (int x = 0; x < volume.m_X; ++x)
				b.GroundSun[z * static_cast<size_t>(volume.m_X) + static_cast<size_t>(x)] = b.SunTo({ volume.m_Desc.Min.x + (static_cast<float>(x) + 0.5f) * cube, b.GroundOf(x, static_cast<int>(z)) + 0.2f,
					volume.m_Desc.Min.y + (static_cast<float>(z) + 0.5f) * cube }, cube);
		}, 4);
		b.Fill(out, std::max(settings.Rays / 3, 8));   // first only what each place sees of the sky
		const LightFieldData open = out;
		b.Open = &open;
		b.CellSun.resize(volume.m_Cells.size());
		b.CellOpen.resize(volume.m_Cells.size());
		b.Each(static_cast<size_t>(volume.m_Y), [&](size_t y)
		{
			for (int z = 0; z < volume.m_Z; ++z)
				for (int x = 0; x < volume.m_X; ++x)
				{
					uint32_t index = 0;
					const LightVolume::Cell* cell = b.CellAt({ x, static_cast<int>(y), z }, &index);
					if (!cell) continue;
					const glm::vec3 at(volume.m_Desc.Min.x + (static_cast<float>(x) + 0.5f) * cube, volume.m_Low + (static_cast<float>(y) + 0.5f) * cube, volume.m_Desc.Min.y + (static_cast<float>(z) + 0.5f) * cube);
					b.CellSun[index - 1] = b.SunTo(at, 1.8f * cube);
					const glm::vec3 n = cell->Normal / cell->Area;
					b.CellOpen[index - 1] = open.SkyAt(at + n * cube, n);
				}
		}, 1);
		b.Fill(out, settings.Rays);
		return out;
	}

	LightFieldData::Point LightFieldData::Between(const glm::vec3& p) const
	{
		Point out;
		if (Points.empty()) return out;
		const glm::vec2 g = glm::clamp((glm::vec2(p.x, p.z) - Min) / Size * glm::vec2(Width, Depth) - 0.5f, glm::vec2(0.0f), glm::vec2(static_cast<float>(Width - 1), static_cast<float>(Depth - 1)));
		const glm::ivec2 c = glm::min(glm::ivec2(g), glm::ivec2(Width - 2, Depth - 2));
		const glm::vec2 f = g - glm::vec2(c);
		const float w[4] = { (1 - f.x) * (1 - f.y), f.x * (1 - f.y), (1 - f.x) * f.y, f.x * f.y };
		const glm::ivec2 corner[4] = { c, c + glm::ivec2(1, 0), c + glm::ivec2(0, 1), c + glm::ivec2(1, 1) };
		float ground = 0.0f;
		for (int i = 0; i < 4; ++i) ground += w[i] * At(corner[i].x, corner[i].y, 0).Ground;
		const float h = std::clamp(p.y - ground, kHeights[0], kHeights[kLevels - 1]);
		int l = 0;
		while (l < kLevels - 2 && h > kHeights[l + 1]) ++l;
		const float t = (h - kHeights[l]) / (kHeights[l + 1] - kHeights[l]);
		out.Sky = 0.0f;
		for (int k = 0; k < 2; ++k)
			for (int i = 0; i < 4; ++i)
			{
				const Point& q = At(corner[i].x, corner[i].y, l + k);
				const float s = w[i] * (k ? t : 1.0f - t);
				out.Bounce += s * q.Bounce; out.Sky += s * q.Sky; out.Way += s * q.Way; out.SkyWay += s * q.SkyWay;
			}
		return out;
	}
	float LightFieldData::SkyAt(const glm::vec3& p, const glm::vec3& n) const { const Point q = Between(p); return std::clamp(q.Sky + 2.0f * glm::dot(q.SkyWay, n), 0.0f, 1.0f); }
	glm::vec3 LightFieldData::BounceAt(const glm::vec3& p, const glm::vec3& n) const { const Point q = Between(p); return q.Bounce * std::max(1.0f + 2.0f * glm::dot(q.Way, n), 0.0f); }

	// ---- the texture -------------------------------------------------------------------------------------------------------------------
	LightField::~LightField()
	{
		if (m_Texture) RHI::GetDevice().DestroyTexture(m_Texture);
	}

	void LightField::Show(LightFieldData data, float seconds)
	{
		if (data.Points.empty()) return;
		const bool same = data.Width == m_Data.Width && data.Depth == m_Data.Depth && IsValid();
		if (!same)
		{
			RHI::Device& device = RHI::GetDevice();
			if (m_Texture) device.DestroyTexture(m_Texture);
			RHI::TextureDesc desc;
			desc.Width = static_cast<uint32_t>(data.Width);
			desc.Height = static_cast<uint32_t>(data.Depth);
			desc.Levels = 1;
			desc.Fmt = RHI::Format::RGBA16F;
			desc.Layers = kLayers * LightFieldData::kLevels;
			desc.Array = true;
			m_Texture = device.CreateTexture(desc);
			RHI::SamplerDesc sampler;
			sampler.Min = sampler.Mag = RHI::Filter::Linear;
			sampler.WrapS = sampler.WrapT = RHI::Wrap::ClampToEdge;
			device.SetSampler(m_Texture, sampler);
		}
		if (!same || seconds <= 0.0f) { m_Data = std::move(data); m_Left = 0.0f; Upload(); return; }
		m_From = m_Data;
		m_To = std::move(data);
		m_Seconds = m_Left = seconds;
	}

	void LightField::Step(float dt)
	{
		if (m_Left <= 0.0f || dt <= 0.0f) return;
		m_Left = std::max(m_Left - dt, 0.0f);
		if (m_Left == 0.0f) { m_Data = std::move(m_To); m_From = {}; Upload(); return; }
		const float t = 1.0f - m_Left / m_Seconds;
		for (size_t i = 0; i < m_Data.Points.size(); ++i)
		{
			const LightFieldData::Point &a = m_From.Points[i], &b = m_To.Points[i];
			LightFieldData::Point& p = m_Data.Points[i];
			p.Bounce = glm::mix(a.Bounce, b.Bounce, t);
			p.Sky = glm::mix(a.Sky, b.Sky, t);
			p.Way = glm::mix(a.Way, b.Way, t);
			p.SkyWay = glm::mix(a.SkyWay, b.SkyWay, t);
		}
		Upload();
	}

	void LightField::Upload()
	{
		static_assert(sizeof(LightFieldData::Point) == kLayers * sizeof(glm::vec4));
		const size_t count = static_cast<size_t>(m_Data.Width) * static_cast<size_t>(m_Data.Depth);
		std::vector<glm::vec4> texels(count);
		for (int l = 0; l < LightFieldData::kLevels; ++l)
			for (int k = 0; k < kLayers; ++k)
			{
				for (size_t i = 0; i < count; ++i)
				{
					const LightFieldData::Point& p = m_Data.Points[static_cast<size_t>(l) * count + i];
					texels[i] = k == 0 ? glm::vec4(p.Bounce, p.Sky) : k == 1 ? glm::vec4(p.Way, p.Ground) : glm::vec4(p.SkyWay, 0.0f);
				}
				RHI::GetDevice().UploadTextureLayer(m_Texture, 0, static_cast<uint32_t>(l * kLayers + k), 0, 0, static_cast<uint32_t>(m_Data.Width), static_cast<uint32_t>(m_Data.Depth), RHI::PixelData::RGBAFloat, texels.data());
			}
	}
}
