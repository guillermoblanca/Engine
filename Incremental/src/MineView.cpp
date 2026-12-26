#include "MineView.h"
#include "GB/Core/Jobs.h"
#include "GB/Renderer/MeshLod.h"
#include "GB/Scene/Image.h"
#include "GB/Renderer/Renderer.h"
#include "GB/Renderer/Texture.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace GB::Incremental
{
	static const glm::vec3 kSkylight{ 1.0f, 0.86f, 0.62f };

	void MineView::Prepare(const MineShape& shape, bool real, const MineOpenings& open)
	{
		if (m_Shape) return;
		m_Shape = &shape;
		m_Real = real;
		m_Lit = m_Asked = m_Burn = shape.Burning(open);
		m_Making = std::async(std::launch::async, [&shape, lit = m_Lit]
		{
			Made made;
			made.Parts = shape.Meshes(0.25f, &made.Grid);
			made.Tint = shape.Tint();
			shape.Relight(made.Grid, made.Parts, lit);
			made.Refined.resize(made.Parts.size());
			GB::Jobs::ForEach(made.Parts.size(), [&](size_t i) { made.Refined[i] = GB::ShadowLods(made.Parts[i].Mesh.Vertices, made.Parts[i].Mesh.Indices); }, 1);
			return made;
		});
	}

	void MineView::SetMist(bool on)
	{
		GB::AirSettings& air = m_Scene.Air;
		air.Density = on ? 0.008f : 0.0f;
		air.High = 1.0f;
		air.Patches = 0.7f;
		air.Reach = 60.0f;
		air.Forward = 0.35f;
		air.Sun = 2.0f;
		air.Lamps = 0.8f;
		air.Sky = 0.35f;
		air.Dust = 0.8f;
	}

	void MineView::Upload(GB::VisualCache& visuals)
	{
		const MineDef& d = m_Shape->Def();
		m_Made = m_Making.get();
		const Made& made = m_Made;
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
			piece.MeshPtr = std::make_unique<GB::Mesh>(m_Made.Refined[static_cast<size_t>(&p - made.Parts.data())]);
			piece.Mat = visuals.MaterialFor(p.Material);
			if (m_Real && p.Material == "mine_puddle")
			{
				// (a slow ripple, from the relief of the rock's picture: it draws the lanterns' light out over the water)
				const GB::Image ripple = GB::Image::Load(std::string(GB_ASSET_DIR) + "/realistic/tex/rockface_normal.jpg", false);
				if (ripple.IsValid())
				{
					m_Pictures.push_back(std::make_unique<GB::Texture2D>(ripple, GB::TextureEncoding::Linear, GB::TextureUse::Normals));
					piece.Mat.NormalMap = m_Pictures.back().get();
					piece.Mat.NormalStrength = 0.10f;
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
				m_Pictures.push_back(std::make_unique<GB::Texture2D>(picture, GB::TextureEncoding::SRGB, GB::TextureUse::Picture));
				piece.Mat.AlbedoMap = m_Pictures.back().get();
				piece.Mat.FoliageNormals = true;
			}
			piece.Mat.BakedLight = true;
			// (a stone that lets some light through: what it glows with is its own picture)
			if (glm::length(piece.Mat.Emissive) > 0.0f && piece.Mat.AlbedoMap) piece.Mat.EmissiveMap = piece.Mat.AlbedoMap;
			piece.Vein = p.Vein;
			piece.Barrier = p.Barrier;
			piece.Until = p.Until;
			piece.Part = static_cast<size_t>(&p - made.Parts.data());
			piece.Shadow = p.Shadow;
			piece.LampShadow = p.Material != "mine_rubble" && p.Material.rfind("mine_stone", 0) != 0;   // (the loose stones: tens of thousands of triangles)
			m_Pieces.push_back(std::move(piece));
		}
		m_Made.Refined.clear();
		for (unsigned k = 0; k < 8; ++k)   // (four of rough stones, four of shards)
		{
			const MeshData heap = MineHeap(k % 4 + 1, { 0.36f, 0.56f }, 0.3f, 26, 0.115f, k > 3);
			m_Heaps.push_back(std::make_unique<GB::Mesh>(heap.Vertices, heap.Indices));
		}
		for (const auto& [id, ore] : d.Ores) m_OreMaterials[id] = visuals.MaterialFor(ore.Loose.empty() ? ore.Material : ore.Loose);

		// what lies over the mine, only for its shadow: the drawn rock is a skin, and by its ledges the sun would come in
		{
			GB::MeshData lid;
			const float h = d.SkyFrom + 5.0f, reach = d.SkyRadius + 2.5f;
			const auto slab = [&](glm::vec2 a, glm::vec2 b)
			{
				const uint32_t n = static_cast<uint32_t>(lid.Vertices.size());
				for (const glm::vec2 p : { a, glm::vec2(b.x, a.y), b, glm::vec2(a.x, b.y) }) lid.Vertices.push_back({ m_Shape->World(p, h), { 0, 1, 0 }, { 0, 0 }, { 1, 0, 0, 1 } });
				for (const uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u }) lid.Indices.push_back(n + k);
			};
			const glm::vec2 lo = d.SkyAt - reach, hi = d.SkyAt + reach;
			slab({ lo.x - 60.0f, lo.y - 90.0f }, { hi.x + 60.0f, lo.y });
			slab({ lo.x - 60.0f, hi.y }, { hi.x + 60.0f, hi.y + 60.0f });
			slab({ lo.x - 60.0f, lo.y }, { lo.x, hi.y });
			slab({ hi.x, lo.y }, { hi.x + 60.0f, hi.y });
			const int n = static_cast<int>(2.0f * reach / 0.25f) + 1;
			for (int y = 0; y < n; ++y)
				for (int x = 0; x < n; ++x)
				{
					const glm::vec2 a = lo + 0.25f * glm::vec2(x, y);
					if (m_Shape->Rock({ a.x + 0.125f, h, a.y + 0.125f }) > 0.0f) slab(a, a + 0.25f);
				}
			Piece piece;
			piece.MeshPtr = std::make_unique<GB::Mesh>(lid.Vertices, lid.Indices);
			piece.Part = kNoPart;
			m_Pieces.push_back(std::move(piece));
		}

		// the light: hardly any from the sky (a cold blue in the depth), the sun only by the skylight, the lanterns
		GB::Environment& env = m_Scene.Env;
		env.SkyTop = { 0.17f, 0.23f, 0.35f };
		env.SkyHorizon = { 0.12f, 0.165f, 0.25f };
		env.SkyGround = { 0.085f, 0.07f, 0.06f };
		env.Intensity = 0.55f;
		env.FogColor = { 0.02f, 0.07f, 0.18f };
		env.FogDensity = 0.022f;
		env.Exposure = 1.0f;
		env.BloomThreshold = 1.2f;
		env.BloomIntensity = 0.34f;
		env.Vignette = 0.32f;
		env.CloudCover = 0.0f;
		const glm::vec3 mid = m_Shape->World({ d.ChamberAt.x, 44.0f }, 2.0f);
		env.ShadowCenter = mid;
		env.ShadowRadius = 54.0f;   // (all of it: beyond, the sun would come in through the rock)
		m_BeamDir = glm::normalize(glm::vec3(-0.20f, -1.0f, 0.10f));
		m_Scene.Sun.Direction = m_BeamDir;
		m_Scene.Sun.Color = kSkylight;
		m_Scene.Sun.Intensity = 9.0f;
		m_Scene.Post.SSAO = true;
		m_Scene.Post.SSAORadius = 0.8f;
		m_Scene.Post.Contrast = 1.15f;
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
		const glm::vec2 dir = m_Shape->Line(game.Mine.Train.Route).Dir(s);
		const glm::vec3 at = m_Shape->World(m_Shape->Line(game.Mine.Train.Route).At(s), 0.0f), z(dir.x, 0.0f, -dir.y), x = glm::cross(glm::vec3(0, 1, 0), z);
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
			o.MeshPtr = m_Heaps[k + (m_Shape->Def().Ores.at(res).Shards ? 4u : 0u)].get();
			o.Mat = mat->second;
			o.Transform = at;
			o.BoundingCenter = glm::vec3(0.0f, 0.2f, 0.0f);
			o.BoundingRadius = 1.0f;
			m_Scene.Objects.push_back(o);
		}
	}

	void MineView::Light(const MineOpenings& open, float dt)
	{
		const std::vector<float> now = m_Shape->Burning(open);
		if (m_Relighting.valid())
		{
			if (m_Relighting.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
			const std::vector<char> changed = m_Relighting.get();
			for (size_t i = 0; i < m_Pieces.size(); ++i) if (m_Pieces[i].Part != kNoPart && changed[m_Pieces[i].Part]) m_ToSend.push_back(i);
		}
		for (size_t sent = 0; !m_ToSend.empty() && sent < 60000;)   // (vertices a frame: about three megabytes)
		{
			Piece& p = m_Pieces[m_ToSend.back()];
			const std::vector<GB::Vertex>& v = m_Made.Parts[p.Part].Mesh.Vertices;
			p.MeshPtr->UpdateVertices(0, v.data(), static_cast<uint32_t>(v.size()));
			sent += v.size();
			m_ToSend.pop_back();
		}
		if (!m_ToSend.empty()) return;
		m_Lit = m_Asked;
		if (now != m_Lit)
		{
			m_Asked = now;
			m_Relighting = std::async(std::launch::async, [this] { return m_Shape->Relight(m_Made.Grid, m_Made.Parts, m_Asked); });
			return;
		}
		// one lantern after another
		float wait = 0.0f;
		for (size_t i = 0; i < m_Burn.size(); ++i)
		{
			if (m_Burn[i] >= m_Lit[i]) { m_Burn[i] = m_Lit[i]; continue; }
			if (wait < 0.5f) m_Burn[i] = std::min(m_Lit[i], m_Burn[i] + dt / 0.35f);
			wait = 1.0f;
		}
	}

	void MineView::Update(const Game& game, GB::VisualCache& visuals, float dt, float time, const glm::vec3& eye, const glm::vec3& look)
	{
		if (!m_Shape) return;
		if (m_Pieces.empty()) Upload(visuals);
		const MineDef& d = m_Shape->Def();
		const MineState& m = game.Mine;
		m_Scene.Objects.clear();
		m_Scene.PointLights.clear();
		m_Scene.Env.Time = time;
		const MineOpenings opened = game.MineOpenNow();
		const bool open = game.MineLevel("shoring") > 0;
		Light(opened, dt);
		m_Scene.Sun.Color = kSkylight * Daylight;
		for (GB::ParticleSystem* p : { m_Beam.get(), m_Motes.get() })
		{
			p->Desc.StartColor = glm::vec4(m_Scene.Sun.Color, 1.0f);
			p->Desc.EndColor = glm::vec4(m_Scene.Sun.Color, 0.0f);
		}
		for (const Piece& p : m_Pieces)
		{
			if ((p.Barrier >= 0 && opened.Gone(static_cast<size_t>(p.Barrier))) || (p.Until >= 0 && opened.Restored(p.Until))) continue;
			GB::RenderObject o;
			o.MeshPtr = p.MeshPtr.get();
			o.Mat = p.Mat;
			o.BoundingCenter = p.Center;
			o.BoundingRadius = p.Radius;
			o.CastsShadow = p.Shadow;
			o.LampShadow = p.LampShadow;
			if (p.Vein >= 0 && static_cast<size_t>(p.Vein) < m.Shake.size() && m.Shake[static_cast<size_t>(p.Vein)] > 0.0f)
			{
				const float k = m.Shake[static_cast<size_t>(p.Vein)] / 0.25f;
				o.Transform[3] = glm::vec4(m_Shape->Veins()[static_cast<size_t>(p.Vein)].Out * (0.012f * k * std::sin(time * 90.0f)), 1.0f);
			}
			m_Scene.Objects.push_back(o);
		}

		// the lanterns that burn, each with its own flicker; the day at the mouth and under the skylight
		const std::vector<MineShape::Light>& lights = m_Shape->Lights();
		const std::vector<glm::vec3>& lamps = m_Shape->Lamps();
		const std::string& lamp = m_Real && !d.LampReal.empty() ? d.LampReal : d.LampModel;
		std::vector<std::pair<float, GB::PointLight>> shine;   // by how far off their reach is
		float round = 0.0f;
		for (size_t i = 0; i < lights.size(); ++i)
		{
			const MineShape::Light& g = lights[i];
			const bool lantern = i < lamps.size();
			const float ph = 1.7f * static_cast<float>(i), burn = m_Burn[i];
			const float flicker = lantern ? 1.0f + 0.05f * std::sin(time * 9.0f + ph) + 0.04f * std::sin(time * 14.3f + 2.1f * ph) + 0.03f * std::sin(time * 3.1f + ph) : 1.0f;
			if (lantern)
			{
				glm::mat4 at = glm::rotate(glm::translate(glm::mat4(1.0f), m_Shape->World({ lamps[i].x, lamps[i].y }, lamps[i].z)), ph, glm::vec3(0, 1, 0));
				visuals.AddModel(burn > 0.03f ? lamp : lamp + "_off", 1.0f, 0, at, m_Scene);
			}
			if (burn <= 0.0f) continue;
			const float away = glm::length(g.At - eye);
			round += burn * std::max(0.0f, 1.0f - away / 14.0f) * (lantern ? 1.0f : 0.6f);
			shine.push_back({ away - g.Radius, { g.At, g.Day ? g.Color * Daylight : g.Color, g.Intensity * flicker * burn, g.Radius, g.Size, true, lantern && LampShadows } });
		}
		round = std::min(round, 1.0f);
		m_Round = m_Round < 0.0f ? round : m_Round + (round - m_Round) * std::min(1.0f, dt / 0.6f);
		m_Scene.Env.Intensity = glm::mix(0.28f, 0.55f, m_Round);
		// (as many as the renderer takes, the nearest; and one's own lamp, on the head and soft so it does not burn the tool in the hand, that no wall's share counts: it is always where one is)
		if (d.Hand.Intensity > 0.0f)
		{
			const glm::vec3 right = glm::normalize(glm::cross(look, glm::vec3(0, 1, 0)) + glm::vec3(1e-5f));
			const float waver = 1.0f + 0.03f * std::sin(time * 7.0f) + 0.02f * std::sin(time * 17.0f);
			m_Scene.PointLights.push_back({ eye - 0.35f * look - 0.25f * right + glm::vec3(0.0f, 0.3f, 0.0f), d.Hand.Color, d.Hand.Intensity * waver * glm::mix(1.0f, d.Hand.Lit, m_Round), d.Hand.Radius, 1.7f, false });
			if (game.HandLight())   // (and the lantern in the hand: ahead of the arm, so it lights the way and not the sleeve)
				m_Scene.PointLights.push_back({ eye + 1.3f * look - 0.3f * right + glm::vec3(0.0f, 0.1f, 0.0f), d.Hand.Color, 0.9f * d.Hand.Intensity * waver, 1.35f * d.Hand.Radius, 1.7f, false });
		}
		for (const Other& o : Others)   // (theirs light the rock round them, as one's own does)
			if (d.Hand.Intensity > 0.0f)
				m_Scene.PointLights.push_back({ o.Head + (o.Lantern ? 0.6f : 0.25f) * o.Look + glm::vec3(0.0f, o.Lantern ? -0.3f : 0.2f, 0.0f), d.Hand.Color, (o.Lantern ? 1.2f : 1.0f) * d.Hand.Intensity * glm::mix(1.0f, d.Hand.Lit, m_Round), (o.Lantern ? 1.35f : 1.0f) * d.Hand.Radius, 1.7f, false });
		// the train's lanterns, one over each end: they go with it, so no wall's share counts for them either
		const int wagons = game.TrainWagons();
		m_Lean += (glm::clamp(-0.011f * m.Train.Push, -0.055f, 0.055f) - m_Lean) * std::min(1.0f, dt * 7.0f);
		m_SwingSpeed += (-26.0f * m_Swing - 1.6f * m_SwingSpeed + 2.2f * glm::clamp(m.Train.Push, -9.0f, 9.0f) + 0.5f * std::abs(m.Train.V) * std::sin(2.9f * m.Train.S)) * std::min(dt, 0.03f);
		m_Swing = glm::clamp(m_Swing + m_SwingSpeed * std::min(dt, 0.03f), -0.7f, 0.7f);
		// a wagon's box on its axles: it leans back as it is pushed on, and rocks over the joints
		const auto box = [&](int k)
		{
			const float run = std::min(std::abs(m.Train.V) / 5.0f, 1.0f), at = m.Train.S + 1.3f * static_cast<float>(k);
			glm::mat4 b = glm::translate(WagonMatrix(game, k), glm::vec3(0.0f, 0.325f + 0.006f * run * std::sin(5.3f * at), 0.0f));
			b = glm::rotate(b, m_Lean + 0.007f * run * std::sin(3.1f * at + 0.6f), glm::vec3(1, 0, 0));
			b = glm::rotate(b, 0.016f * run * std::sin(2.2f * at), glm::vec3(0, 0, 1));
			return glm::translate(b, glm::vec3(0.0f, -0.325f, 0.0f));
		};
		// (a lamp that moves has its six shadow faces drawn every frame: only the lantern nearest to who sees it throws one)
		const auto hook = [&](int end) { return glm::vec3(WagonMatrix(game, end == 0 ? 0 : wagons - 1) * glm::vec4(end == 0 ? -0.3f : 0.3f, 1.3f, end == 0 ? -0.94f : 0.94f, 1.0f)); };
		const int nearest = glm::distance(hook(0), eye) < glm::distance(hook(1), eye) ? 0 : 1;
		for (int end = 0; end < 2; ++end)
		{
			// (the hook's tip: 0.3 m aside, 1.62 m up, 0.94 m from the middle; the second one is the first turned round)
			glm::mat4 b = box(end == 0 ? 0 : wagons - 1);
			if (end == 0) b = glm::rotate(b, glm::pi<float>(), glm::vec3(0, 1, 0));
			visuals.AddModel("mine_wagon_hook", 1.0f, 0, b, m_Scene);
			glm::mat4 h = glm::rotate(glm::translate(b, glm::vec3(0.3f, 1.62f, 0.94f)), end == 0 ? -m_Swing : m_Swing, glm::vec3(1, 0, 0));
			h = glm::scale(glm::translate(h, glm::vec3(0.0f, -0.33f, 0.0f)), glm::vec3(0.7f));
			visuals.AddModel(lamp, 1.0f, 0, h, m_Scene);
			const float waver = 1.0f + 0.05f * std::sin(time * 9.7f + 2.0f * static_cast<float>(end)) + 0.04f * std::sin(time * 15.1f + static_cast<float>(end));
			if (d.WagonLamp.Intensity > 0.0f)
				m_Scene.PointLights.push_back({ glm::vec3(h * glm::vec4(0.0f, 0.02f, 0.2f, 1.0f)), d.WagonLamp.Color, d.WagonLamp.Intensity * waver, d.WagonLamp.Radius, 0.3f, false, LampShadows && end == nearest });
		}
		if (const size_t most = GB::Renderer::MaxPointLights - m_Scene.PointLights.size(); shine.size() > most)
		{
			std::nth_element(shine.begin(), shine.begin() + static_cast<std::ptrdiff_t>(most), shine.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			shine.resize(most);
		}
		for (const auto& [away, light] : shine) m_Scene.PointLights.push_back(light);
		const auto plate = [&](const glm::vec3& at, const glm::vec3& size, float turn)
		{
			const size_t first = m_Scene.Objects.size();
			visuals.AddModel("mine_day", 1.0f, 0, glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), at), turn, glm::vec3(1, 0, 0)), size), m_Scene);
			for (size_t i = first; i < m_Scene.Objects.size(); ++i) m_Scene.Objects[i].CastsShadow = false;
		};
		plate(m_Shape->World(d.SkyAt, d.SkyTo - 0.4f), glm::vec3(12.0f), 0.0f);
		plate(m_Shape->World({ 0.0f, -7.4f }, 1.5f), glm::vec3(7.0f), glm::half_pi<float>());

		if (const MineDef::SaleBox& b = d.Box; !b.Element.empty() && (opened.Box || game.StallOffered(b.Element)))
		{
			// the sale box, or the stakes of its place
			const glm::mat4 at = glm::rotate(glm::translate(glm::mat4(1.0f), m_Shape->World(b.At, m_Shape->Floor(b.At) - 0.01f)), glm::radians(b.Yaw), glm::vec3(0, 1, 0));
			if (const Element* e = game.Data->FindElement(opened.Box ? b.Element : "pile_marker"))
				for (const ElementPart& part : e->Parts) visuals.AddModel(part.Model, part.Fill, 0, glm::translate(opened.Box ? at : glm::scale(at, glm::vec3(0.45f)), part.Position), m_Scene);
		}
		for (const MineDef::Prop& p : d.Props)
		{
			const std::string& model = m_Real ? p.Real : p.Model;
			if (model.empty() || !opened.Restored(p.Section) || (p.Until >= 0 && opened.Restored(p.Until))) continue;
			const float h = p.Height > 0.0f && p.Until < 0 ? p.Height : m_Shape->Floor(p.At) - 0.02f + p.Height;
			glm::mat4 at = glm::rotate(glm::translate(glm::mat4(1.0f), m_Shape->World(p.At, h)), glm::radians(p.Yaw), glm::vec3(0, 1, 0));
			if (p.Roll != 0.0f) at = glm::rotate(at, glm::radians(p.Roll), glm::vec3(0, 0, 1));
			visuals.AddModel(model, 1.0f, 0, glm::scale(at, glm::vec3(p.Scale)), m_Scene);
		}

		// the train, its load rising in its boxes from the first wagon on
		int left = game.TrainLoad(), before = 0;
		for (int k = 0; k < game.TrainWagons(); ++k)
		{
			const glm::mat4 rails = WagonMatrix(game, k);
			for (const float z : { -0.4f, 0.4f })
				visuals.AddModel("mine_wheels", 1.0f, 0, glm::rotate(glm::translate(rails, glm::vec3(0.0f, 0.325f, z)), std::fmod(m.Train.S / 0.17f, glm::two_pi<float>()), glm::vec3(1, 0, 0)), m_Scene);
			glm::mat4 at = box(k);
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
		// the points' lever, over to the way that is open, and the bells that call the train
		if (!d.Way.empty())
		{
			const float want = m.Train.Route == 1 ? 1.0f : 0.0f;
			m_Arm = m_Arm < 0.0f ? want : m_Arm + glm::clamp(want - m_Arm, -4.0f * dt, 4.0f * dt);
			const glm::vec2 dir = m_Shape->Track().Dir(d.Switch.S);
			const glm::mat4 at = glm::rotate(glm::translate(glm::mat4(1.0f), m_Shape->World(d.Switch.At, m_Shape->Floor(d.Switch.At) - 0.02f)), std::atan2(dir.x, -dir.y), glm::vec3(0, 1, 0));
			visuals.AddModel("mine_lever", 1.0f, 0, at, m_Scene);
			visuals.AddModel("mine_lever_arm", 1.0f, 0, glm::rotate(glm::translate(at, glm::vec3(0.0f, 0.2f, 0.0f)), glm::mix(-0.55f, 0.55f, m_Arm), glm::vec3(1, 0, 0)), m_Scene);
		}
		for (size_t i = 0; i < d.Bells.size(); ++i)
		{
			if (!game.BellOpen(static_cast<int>(i))) continue;
			const glm::vec2 to = m_Shape->Track().At(d.Bells[i].S) - d.Bells[i].At;   // (its arm towards the rails)
			visuals.AddModel("mine_bell", 1.0f, 0, glm::rotate(glm::translate(glm::mat4(1.0f), m_Shape->World(d.Bells[i].At, m_Shape->Floor(d.Bells[i].At) - 0.02f)), std::atan2(to.x, -to.y), glm::vec3(0, 1, 0)), m_Scene);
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
