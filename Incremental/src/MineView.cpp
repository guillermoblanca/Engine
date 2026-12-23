#include "MineView.h"
#include "GB/Scene/Image.h"
#include "GB/Renderer/Texture.h"
#include <algorithm>
#include <cmath>

namespace GB::Incremental
{
	void MineView::Prepare(const MineShape& shape, bool real)
	{
		if (m_Shape) return;
		m_Shape = &shape;
		m_Real = real;
		m_Making = std::async(std::launch::async, [&shape] { return Made{ shape.Meshes(0.25f), shape.Tint() }; });
	}

	void MineView::Upload(GB::VisualCache& visuals)
	{
		const MineDef& d = m_Shape->Def();
		const Made made = m_Making.get();
		{
			const MineShape::FloorTint& t = made.Tint;
			m_Tint = std::make_unique<GB::Texture2D>(GB::Image{ static_cast<uint32_t>(t.Width), static_cast<uint32_t>(t.Height), t.Rgba }, GB::TextureEncoding::Linear);
		}
		for (const MineShape::Part& p : made.Parts)
		{
			if ((p.Material == "mine_ivy" || p.Material == "mine_weed") && !m_Real) continue;   // (cards: only with their picture)
			Piece piece;
			glm::vec3 lo(1e9f), hi(-1e9f);
			for (const GB::Vertex& v : p.Mesh.Vertices) { lo = glm::min(lo, v.Position); hi = glm::max(hi, v.Position); }
			piece.Center = 0.5f * (lo + hi);
			piece.Radius = 0.5f * glm::length(hi - lo);
			piece.MeshPtr = std::make_unique<GB::Mesh>(p.Mesh.Vertices, p.Mesh.Indices);
			piece.Mat = visuals.MaterialFor(p.Material);
			if (p.Material == "mine_puddle") piece.Mat.AO = 0.35f;   // (it would mirror a sky that is not there)
			if (m_Real && p.Material == "mine_puddle")
			{
				// (a slow ripple, from the relief of the rock's picture: it draws the lanterns' light out over the water)
				const GB::Image ripple = GB::Image::Load(std::string(GB_ASSET_DIR) + "/realistic/tex/rockface_normal.jpg", false);
				if (ripple.IsValid())
				{
					m_Pictures.push_back(std::make_unique<GB::Texture2D>(ripple, GB::TextureEncoding::Linear));
					piece.Mat.NormalMap = m_Pictures.back().get();
					piece.Mat.NormalStrength = 0.22f;
					piece.Mat.UVScale = 0.45f;
				}
			}
			if (p.Material == "mine_floor")
			{
				piece.Mat.MacroMap = m_Tint.get();
				piece.Mat.MacroRect = made.Tint.Rect;
			}
			if (m_Real && (p.Material == "mine_ivy" || p.Material == "mine_weed"))
			{
				// (pictures of the pack that are not a set of maps)
				const GB::Image picture = GB::Image::Load(std::string(GB_ASSET_DIR) + (p.Material == "mine_ivy" ? "/realistic/tex/card_ivy.png" : "/realistic/tex/card_grass.png"), true);
				if (!picture.IsValid()) continue;
				m_Pictures.push_back(std::make_unique<GB::Texture2D>(picture, GB::TextureEncoding::SRGB));
				piece.Mat.AlbedoMap = m_Pictures.back().get();
				piece.Mat.FoliageNormals = true;
			}
			piece.Vein = p.Vein;
			piece.Barrier = p.Barrier;
			piece.Shadow = p.Shadow;
			m_Pieces.push_back(std::move(piece));
		}
		for (unsigned k = 0; k < 4; ++k)
		{
			const MeshData heap = MineHeap(k + 1, { 0.36f, 0.56f }, 0.3f, 26, 0.115f);
			m_Heaps.push_back(std::make_unique<GB::Mesh>(heap.Vertices, heap.Indices));
		}
		for (const auto& [id, ore] : d.Ores) m_OreMaterials[id] = visuals.MaterialFor(ore.Loose.empty() ? ore.Material : ore.Loose);

		// the light: hardly any from the sky (a cold blue in the depth), the sun only by the skylight, the lanterns
		GB::Environment& env = m_Scene.Env;
		env.SkyTop = { 0.13f, 0.24f, 0.46f };
		env.SkyHorizon = { 0.09f, 0.17f, 0.32f };
		env.SkyGround = { 0.06f, 0.07f, 0.10f };
		env.Intensity = 0.55f;
		env.FogColor = { 0.022f, 0.056f, 0.125f };
		env.FogDensity = 0.018f;
		env.Exposure = 1.0f;
		env.BloomThreshold = 1.2f;
		env.BloomIntensity = 0.45f;
		env.Vignette = 0.32f;
		env.CloudCover = 0.0f;
		const glm::vec3 mid = m_Shape->World({ d.ChamberAt.x, 38.0f }, 2.0f);
		env.ShadowCenter = mid;
		env.ShadowRadius = 46.0f;
		m_BeamDir = glm::normalize(glm::vec3(-0.20f, -1.0f, 0.10f));
		m_Scene.Sun.Direction = m_BeamDir;
		m_Scene.Sun.Color = { 1.0f, 0.86f, 0.62f };
		m_Scene.Sun.Intensity = 9.0f;
		m_Scene.Post.SSAO = true;
		m_Scene.Post.SSAORadius = 0.8f;
		m_Scene.Post.Contrast = 1.06f;
		m_Scene.Post.Saturation = 1.06f;
		m_SkyTop = m_Shape->World(d.SkyAt, d.SkyTo - 1.5f);
		m_BeamLength = (d.SkyTo - 1.5f) / -m_BeamDir.y;

		GB::ParticleEmitterDesc b;
		b.Shape = GB::ParticleShape::Point;
		b.Rate = 0.0f;
		b.MaxParticles = 900;
		b.Lifetime = { 7.0f, 11.0f };
		b.Speed = { 0.0f, 0.05f };
		b.ConeAngleDegrees = 180.0f;
		b.StartSize = { 1.7f, 3.0f };
		b.StartColor = glm::vec4(1.0f, 0.86f, 0.62f, 1.0f);
		b.EndColor = glm::vec4(1.0f, 0.86f, 0.62f, 0.0f);
		b.Intensity = 0.045f;
		b.FadeInFraction = 0.4f;
		b.SoftDistance = 2.5f;
		b.Seed = 5;
		m_Beam = std::make_unique<GB::ParticleSystem>(b);
		b.StartSize = { 0.012f, 0.03f };
		b.Intensity = 1.5f;
		b.SoftDistance = 0.0f;
		b.TurbulenceStrength = 0.05f;
		b.Seed = 6;
		m_Motes = std::make_unique<GB::ParticleSystem>(b);
		m_Scene.Particles.push_back(m_Beam.get());
		m_Scene.Particles.push_back(m_Motes.get());
		for (int k = 0; k < 330; ++k)   // (as if it had always been there)
		{
			const float t = Random(), a = 6.2831853f * Random(), r = d.SkyRadius * 0.75f * std::sqrt(Random());
			m_Beam->EmitAt(m_SkyTop + m_BeamDir * (t * m_BeamLength) + glm::vec3(r * std::cos(a), 0.0f, r * std::sin(a)), 1);
			m_Beam->Update(0.027f);
		}
	}

	glm::mat4 MineView::WagonMatrix(const Game& game, int k) const
	{
		const MineDef& d = m_Shape->Def();
		const float s = game.Mine.Train.S + d.WagonLength * static_cast<float>(k);
		const glm::vec2 dir = m_Shape->Track().Dir(s);
		const glm::vec3 at = m_Shape->World(m_Shape->Track().At(s), 0.0f), z(dir.x, 0.0f, -dir.y), x = glm::cross(glm::vec3(0, 1, 0), z);
		return glm::mat4(glm::vec4(x, 0), glm::vec4(0, 1, 0, 0), glm::vec4(z, 0), glm::vec4(at, 1));
	}

	// Ore in a wagon or a heap: four groups of lumps, each of the mineral its share asks for, higher as it fills.
	void MineView::AddLoad(const std::map<std::string, int>& load, int count, const glm::mat4& at, unsigned seed)
	{
		if (count <= 0) return;
		for (unsigned k = 0; k < 4; ++k)
		{
			const int nth = static_cast<int>((static_cast<float>((k + seed) % 4) + 0.5f) / 4.0f * static_cast<float>(count));
			std::string res;
			int seen = 0;
			for (const auto& [id, n] : load) { seen += n; if (nth < seen) { res = id; break; } }
			const auto mat = m_OreMaterials.find(res);
			if (mat == m_OreMaterials.end()) continue;
			GB::RenderObject o;
			o.MeshPtr = m_Heaps[k].get();
			o.Mat = mat->second;
			o.Transform = at;
			o.BoundingCenter = glm::vec3(0.0f, 0.2f, 0.0f);
			o.BoundingRadius = 1.0f;
			m_Scene.Objects.push_back(o);
		}
	}

	void MineView::Update(const Game& game, GB::VisualCache& visuals, float dt, float time)
	{
		if (!m_Shape) return;
		if (m_Pieces.empty()) Upload(visuals);
		const MineDef& d = m_Shape->Def();
		const MineState& m = game.Mine;
		m_Scene.Objects.clear();
		m_Scene.PointLights.clear();
		m_Scene.Env.Time = time;
		const bool open = game.MineLevel("shoring") > 0;
		for (const Piece& p : m_Pieces)
		{
			if (p.Barrier && open) continue;
			GB::RenderObject o;
			o.MeshPtr = p.MeshPtr.get();
			o.Mat = p.Mat;
			o.BoundingCenter = p.Center;
			o.BoundingRadius = p.Radius;
			o.CastsShadow = p.Shadow;
			if (p.Vein >= 0 && static_cast<size_t>(p.Vein) < m.Shake.size() && m.Shake[static_cast<size_t>(p.Vein)] > 0.0f)
			{
				const float k = m.Shake[static_cast<size_t>(p.Vein)] / 0.25f;
				o.Transform[3] = glm::vec4(m_Shape->Veins()[static_cast<size_t>(p.Vein)].Out * (0.012f * k * std::sin(time * 90.0f)), 1.0f);
			}
			m_Scene.Objects.push_back(o);
		}

		// the lanterns, each with its own flicker; the day at the mouth and under the skylight
		const std::vector<glm::vec3>& lamps = m_Shape->Lamps();
		const std::string& lamp = m_Real && !d.LampReal.empty() ? d.LampReal : d.LampModel;
		for (size_t i = 0; i < lamps.size(); ++i)
		{
			const glm::vec3 at = m_Shape->World({ lamps[i].x, lamps[i].y }, lamps[i].z);
			const float ph = 1.7f * static_cast<float>(i);
			const float flicker = 1.0f + 0.05f * std::sin(time * 9.0f + ph) + 0.04f * std::sin(time * 14.3f + 2.1f * ph) + 0.03f * std::sin(time * 3.1f + ph);
			// (its light a little into the hall: against its post it would burn the wood white)
			const glm::vec3 in = m_Shape->Inward({ lamps[i].x, lamps[i].z, lamps[i].y });
			m_Scene.PointLights.push_back({ at + 0.55f * glm::normalize(glm::vec3(in.x, 0.0f, -in.z) + glm::vec3(1e-4f)) + glm::vec3(0.0f, 0.1f, 0.0f), d.LampColor, d.LampIntensity * flicker, d.LampRadius });
			visuals.AddModel(lamp, 1.0f, 0, glm::rotate(glm::translate(glm::mat4(1.0f), at), ph, glm::vec3(0, 1, 0)), m_Scene);
		}
		m_Scene.PointLights.push_back({ m_Shape->World({ 0.0f, -4.2f }, 1.6f), { 0.75f, 0.88f, 1.0f }, 26.0f, 9.0f });
		m_Scene.PointLights.push_back({ m_Shape->World(d.SkyAt, d.SkyFrom + 3.0f), { 0.80f, 0.88f, 1.0f }, 170.0f, 26.0f });
		m_Scene.PointLights.push_back({ m_Shape->World(d.SkyAt, 0.0f) + m_BeamDir * 2.0f + glm::vec3(0.0f, 4.5f, 0.0f), { 1.0f, 0.80f, 0.50f }, 150.0f, 24.0f });
		for (const glm::vec3& c : d.Cold) m_Scene.PointLights.push_back({ m_Shape->World({ c.x, c.y }, c.z), d.ColdColor, d.ColdIntensity, d.ColdRadius });
		const auto plate = [&](const glm::vec3& at, const glm::vec3& size, float turn)
		{
			const size_t first = m_Scene.Objects.size();
			visuals.AddModel("mine_day", 1.0f, 0, glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), at), turn, glm::vec3(1, 0, 0)), size), m_Scene);
			for (size_t i = first; i < m_Scene.Objects.size(); ++i) m_Scene.Objects[i].CastsShadow = false;
		};
		plate(m_Shape->World(d.SkyAt, d.SkyTo - 0.4f), glm::vec3(12.0f), 0.0f);
		plate(m_Shape->World({ 0.0f, -7.4f }, 1.5f), glm::vec3(7.0f), glm::half_pi<float>());

		for (const MineDef::Prop& p : d.Props)
		{
			const std::string& model = m_Real ? p.Real : p.Model;
			if (model.empty()) continue;
			const float h = p.Height > 0.0f ? p.Height : m_Shape->Floor(p.At) - 0.02f;
			visuals.AddModel(model, 1.0f, 0, glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), m_Shape->World(p.At, h)), glm::radians(p.Yaw), glm::vec3(0, 1, 0)), glm::vec3(p.Scale)), m_Scene);
		}

		// the train, its load rising in its boxes from the first wagon on
		int left = game.TrainLoad(), before = 0;
		for (int k = 0; k < game.TrainWagons(); ++k)
		{
			glm::mat4 at = WagonMatrix(game, k);
			if (k == 0 && m.Train.Tipping > 0.0f)
				at = glm::rotate(at, 0.45f * std::sin(glm::pi<float>() * std::min(m.Train.Tipping / 0.9f, 1.0f)), glm::vec3(0, 0, 1));
			visuals.AddModel("mine_wagon", 1.0f, 0, at, m_Scene);
			const int here = std::min(left, d.WagonCapacity);
			std::map<std::string, int> load;
			int skip = before, take = here;
			for (const auto& [id, n] : m.Train.Load)
			{
				const int from = std::min(skip, n), use = std::min(n - from, take);
				skip -= from;
				take -= use;
				if (use > 0) load[id] = use;
			}
			const float fill = static_cast<float>(here) / static_cast<float>(d.WagonCapacity);
			AddLoad(load, here, glm::translate(at, glm::vec3(0.0f, 0.36f + 0.52f * std::sqrt(fill), 0.0f)), static_cast<unsigned>(k));
			left -= here;
			before += here;
		}
		for (size_t i = 0; i < d.Stops.size(); ++i)
		{
			const int n = game.PileCount(static_cast<int>(i));
			if (n <= 0) continue;
			const float size = 0.7f + 1.5f * std::cbrt(static_cast<float>(n) / static_cast<float>(d.Stops[i].Capacity));
			for (int turn = 0; turn < 2; ++turn)
			{
				glm::mat4 at = glm::translate(glm::mat4(1.0f), m_Shape->World(d.Stops[i].At, m_Shape->Floor(d.Stops[i].At) - 0.05f + 0.16f * size * static_cast<float>(turn)));
				at = glm::rotate(at, 1.2f * static_cast<float>(turn) + static_cast<float>(i), glm::vec3(0, 1, 0));
				AddLoad(m.Piles[i], n, glm::scale(at, glm::vec3(size * (1.25f - 0.55f * static_cast<float>(turn)), size * 0.9f, size * (0.95f - 0.35f * static_cast<float>(turn)))), static_cast<unsigned>(turn));
			}
		}

		// the miners: before their vein, the arm coming down on it; asleep at their charge, still while the stop is full
		for (size_t i = 0; i < m.Miners.size(); ++i)
		{
			const MineState::Miner& b = m.Miners[i];
			const MineShape::VeinSpot& v = m_Shape->Veins()[static_cast<size_t>(b.Vein)];
			const bool at_work = b.Charge <= 0.0f && !b.Waiting;
			const float swing = at_work ? std::sin(game.Clock * 6.5f + 1.9f * static_cast<float>(i)) : 0.0f;
			glm::mat4 at = glm::translate(glm::mat4(1.0f), m_Shape->World(v.Stand, v.StandHeight));
			at = glm::rotate(at, std::atan2(-v.Out.x, -v.Out.z), glm::vec3(0, 1, 0));
			at = glm::rotate(at, b.Charge > 0.0f ? 0.16f : 0.08f * swing, glm::vec3(1, 0, 0));
			visuals.AddModel("inc_bot_mason", 1.0f, 0, at, m_Scene);
			glm::mat4 arm = glm::translate(at, glm::vec3(-0.27f, 0.68f, 0.0f));
			arm = glm::rotate(arm, at_work ? -0.55f + 0.85f * swing : 0.1f, glm::vec3(1, 0, 0));
			visuals.AddModel("inc_bot_mason_arm", 1.0f, 0, arm, m_Scene);
		}

		// the beam: big soft puffs of lit dust along the sun's way in, and specks
		if (open)
			for (m_BeamClock += dt; m_BeamClock > 0.0f; m_BeamClock -= 0.027f)
				for (int n = 0; n < 2; ++n)
				{
					const float t = Random(), a = 6.2831853f * Random(), r = d.SkyRadius * (n == 0 ? 0.6f : 0.95f) * std::sqrt(Random());
					(n == 0 ? *m_Beam : *m_Motes).EmitAt(m_SkyTop + m_BeamDir * (t * m_BeamLength) + glm::vec3(r * std::cos(a), 0.0f, r * std::sin(a)), 1);
				}
		m_Beam->Update(dt);
		m_Motes->Update(dt);
	}
}
