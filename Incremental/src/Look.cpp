#include "Look.h"
#include "IslandShape.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	namespace
	{
		using Json = nlohmann::json;

		float Hash01(int a, int b, unsigned seed)
		{
			unsigned n = static_cast<unsigned>(a) * 73856093u ^ static_cast<unsigned>(b) * 19349663u ^ seed * 83492791u;
			n = (n << 13u) ^ n;
			n = n * (n * n * 15731u + 789221u) + 1376312589u;
			return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
		}

		// value noise with cells of `cell` metres, 0..1
		float Noise(glm::vec2 p, float cell, unsigned seed)
		{
			const glm::vec2 f = p / cell, i = glm::floor(f), t = glm::smoothstep(glm::vec2(0.0f), glm::vec2(1.0f), f - i);
			const int x = static_cast<int>(i.x), y = static_cast<int>(i.y);
			return glm::mix(glm::mix(Hash01(x, y, seed), Hash01(x + 1, y, seed), t.x), glm::mix(Hash01(x, y + 1, seed), Hash01(x + 1, y + 1, seed), t.x), t.y);
		}

		glm::vec3 Vec3(const Json& j, const char* key, glm::vec3 fallback)
		{
			const auto it = j.find(key);
			if (it == j.end()) return fallback;
			return { it->at(0).get<float>(), it->at(1).get<float>(), it->at(2).get<float>() };
		}

		// "life": the places in plan metres, the heights the world's. "" or what is wrong.
		std::string ReadLife(const Json& j, LookLife& life)
		{
			const auto at = [](const Json& v) { return PlanToWorld({ v.at("x").get<float>(), v.at("y").get<float>() }); };
			const auto pair = [](const Json& v) { return PlanToWorld({ v.at(0).get<float>(), v.at(1).get<float>() }); };
			const auto each = [&](const char* key, const auto& read) { if (const auto it = j.find(key); it != j.end()) for (const Json& v : *it) read(v); };
			std::string wrong;
			uint32_t seed = 700;
			each("gulls", [&](const Json& v)
			{
				BirdFlock f;
				f.Centre = at(v);
				f.Radius = v.value("radius", f.Radius);
				f.Height = v.at("height").get<float>();
				f.Low = v.value("low", f.Height - 5.0f);
				f.Speed = v.value("speed", 8.0f);
				f.Count = v.value("count", 4);
				f.Kind = BirdKind::Gull;
				f.Seed = v.value("seed", seed++);
				if (!(f.Radius >= 5.0f && f.Count > 0 && f.Count <= 30)) wrong = "a flock has a radius of 5 m or more and 1 to 30 birds";
				life.Flocks.push_back(f);
			});
			each("fish", [&](const Json& v)
			{
				FishSchool f;
				const std::string kind = v.value("kind", "bass");
				if (kind != "bass" && kind != "dolphin") wrong = "unknown fish '" + kind + "'";
				f.Kind = kind == "dolphin" ? FishKind::Dolphin : FishKind::Open;
				f.Home = at(v);
				f.Radius = v.value("radius", f.Radius);
				f.Spread = v.value("spread", f.Spread);
				f.Surface = v.value("surface", 0.0f);
				f.Top = v.at("top").get<float>();
				f.Bottom = v.at("bottom").get<float>();
				f.Length = v.value("length", kind == "dolphin" ? 2.1f : 0.34f);
				f.Speed = v.value("speed", kind == "dolphin" ? 3.2f : 0.55f);
				f.Count = v.value("count", f.Count);
				f.Seed = v.value("seed", seed++);
				if (!(f.Bottom < f.Top && f.Top < f.Surface && f.Count > 0 && f.Count <= 40)) wrong = "a school swims between its bottom and its top, under the surface, 1 to 40 fish";
				life.Schools.push_back(f);
			});
			each("butterflies", [&](const Json& v)
			{
				life.Butterflies.push_back({ at(v), v.value("radius", 3.0f), v.value("count", 3), v.value("kind", 0) });
				if (life.Butterflies.back().Kind < 0 || life.Butterflies.back().Kind > 1) wrong = "there are butterflies 0 and 1";
			});
			for (const auto& [name, to] : { std::pair{ "gullHours", &LookLife::GullHours }, std::pair{ "smallHours", &LookLife::SmallHours } })
				if (const auto h = j.find(name); h != j.end()) life.*to = { h->at(0).get<float>(), h->at(1).get<float>() };
			each("lizards", [&](const Json& v)
			{
				life.Lizards.push_back({ at(v), pair(v.at("hide")), v.value("lift", 0.0f) });
				if (glm::length(life.Lizards.back().Hide - life.Lizards.back().At) < 0.2f) wrong = "a lizard's hole is 0.2 m or more from it";
			});
			each("sails", [&](const Json& v)
			{
				life.Sails.push_back({ at(v), { v.at("half").at(0).get<float>(), v.at("half").at(1).get<float>() }, v.value("speed", 2.0f), v.value("start", 0.0f) });
				if (!(life.Sails.back().Half.x > 5.0f && life.Sails.back().Half.y > 5.0f)) wrong = "a sail's round is over 5 m";
			});
			each("effects", [&](const Json& v)
			{
				LookLife::Effect e;
				e.Kind = v.at("kind").get<std::string>();
				e.Needs = v.value("needs", "");
				e.Until = v.value("until", "");
				e.Count = v.value("count", e.Count);
				e.Reach = v.value("reach", e.Reach);
				e.Size = v.value("size", e.Size);
				if (const auto h = v.find("hours"); h != v.end()) e.Hours = { h->at(0).get<float>(), h->at(1).get<float>() };
				if (const auto b = v.find("box"); b != v.end()) e.Box = { b->at(0).get<float>(), b->at(1).get<float>(), b->at(2).get<float>(), b->at(3).get<float>() };
				if (const auto k = v.find("at"); k != v.end())
					for (const Json& q : *k) { const glm::vec2 w = pair(q); e.At.push_back({ w.x, q.at(2).get<float>(), w.y }); }
				const bool zone = e.Kind == "leaves" || e.Kind == "pollen" || e.Kind == "fireflies", point = e.Kind == "spray" || e.Kind == "smoke" || e.Kind == "bees";
				if (!zone && !point) wrong = "unknown effect '" + e.Kind + "'";
				else if (zone && !(e.At.empty() && e.Box.z > e.Box.x && e.Box.w > e.Box.y)) wrong = "'" + e.Kind + "' needs a box";
				else if (point && e.At.empty()) wrong = "'" + e.Kind + "' needs its places";
				if (!(e.Count > 0.0f && e.Count <= 600.0f)) wrong = "'" + e.Kind + "' has 1 to 600 particles";
				life.Effects.push_back(std::move(e));
			});
			return wrong;
		}
	}

	glm::vec2 SailAt(const LookLife::Sail& sail, double time, float& yaw)
	{
		const float round = glm::pi<float>() * (sail.Half.x + sail.Half.y);
		const float a = glm::two_pi<float>() * static_cast<float>(std::fmod(sail.Start + time * sail.Speed / round, 1.0));
		const glm::vec2 way(-sail.Half.x * std::sin(a), sail.Half.y * std::cos(a));
		yaw = std::atan2(way.x, way.y);
		return sail.Centre + sail.Half * glm::vec2(std::cos(a), std::sin(a));
	}

	bool IsDecorPlace(const std::string& where)
	{
		return where == "meadow" || where == "cliff" || where == "brink" || where == "foot" || where == "beach" || where == "shallows" || where == "coast" || where == "terrace" || where == "ground" || where == "verge" || where == "stream" || where == "bank" || where == "pool";
	}

	float LookAir::At(glm::vec2 plan) const
	{
		if (!Has()) return 0.0f;
		const glm::vec2 out = glm::max(glm::max(glm::vec2(Box) - plan, plan - glm::vec2(Box.z, Box.w)), glm::vec2(0.0f));
		const float t = std::clamp(1.0f - glm::length(out) / Edge, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	void ApplyLookGround(const Look& look, Content& content)
	{
		content.Elders.There = look.Elders;
		content.Clay.There = look.Clay;
		content.Village.There = look.Village && !content.Village.Parts.empty();
		content.Rides.There = look.Clay;   // (its posts come with the same look)
		for (const DecorPiece& p : look.Pieces)
		{
			if (!look.HandLantern.empty() && p.Model == look.HandLantern) content.Hours.Lanterns.push_back(p.At);
			if (!look.OrderBoard.empty() && p.Model == look.OrderBoard) { content.Hours.Board = p.At; content.Hours.HasBoard = true; }
		}
		IslandDesc& island = content.Island;
		for (const Look::Gate& g : look.Gates)
		{
			for (Zone& z : island.Zones) if (z.Opens == g.From && g.Zones.count(z.Id)) z.Opens = g.To;
			for (Feature& p : island.Passes) if (p.Id == g.From && glm::length(p.At - g.Pass) < 0.5f) p.Id = g.To;   // (its rockfall goes with that hito's)
		}
		island.RaggedCoast = look.RaggedCoast;
		for (const auto& [kind, tint] : look.Tint) island.Tint[kind] = tint;
		for (Zone& z : island.Zones)
			if (const auto it = look.Shoal.find(z.Id); it != look.Shoal.end()) z.Shoal = it->second;
		island.Zones.insert(island.Zones.end(), look.Terraces.begin(), look.Terraces.end());
		for (Path& p : island.Paths)
			if (const auto it = look.Paths.find(p.Id); it != look.Paths.end())
			{
				if (!it->second.Points.empty()) p.Points = it->second.Points;
				if (it->second.Width > 0.0f) p.Width = it->second.Width;
				p.Shoulder = it->second.Shoulder;
			}
		island.Seabed = look.Seabed;
		island.Litter = look.Litter;
		island.LitterPatches = look.LitterPatches;
		island.Trodden = look.Trodden;
		island.TroddenTint = look.TroddenTint;
		std::erase_if(content.Layout, [&](const Placement& p)
		{
			const Element* e = content.FindElement(p.Element);
			const glm::vec2 at = WorldToPlan(p.X, p.Z);
			return e && std::any_of(look.Moves.begin(), look.Moves.end(), [&](const Look::Move& m)
				{ return m.Gone && (m.Element.empty() ? e->Kind == "prop" : m.Element == p.Element) && at.x >= m.Box.x && at.y >= m.Box.y && at.x <= m.Box.z && at.y <= m.Box.w; });
		});
		for (Placement& p : content.Layout)
		{
			const glm::vec2 at = WorldToPlan(p.X, p.Z);
			for (const Look::Move& m : look.Moves)
				if (!m.Gone && at.x >= m.Box.x && at.y >= m.Box.y && at.x <= m.Box.z && at.y <= m.Box.w)
				{
					const glm::vec2 to = PlanToWorld(at + m.By);
					p.X = to.x;
					p.Z = to.y;
					p.Yaw += m.Turn;
					break;
				}
		}
		island.PathBed = look.PathBed;
		island.StreamWater = look.StreamWater;
		island.PathBedKeeps.clear();
		for (const std::vector<Placement>& placed : { content.Layout, FeaturePlacements(content) })
			for (const Placement& p : placed)
			{
				const Element* e = content.FindElement(p.Element);
				island.PathBedKeeps.push_back({ WorldToPlan(p.X, p.Z), (e ? 0.75f * std::max(e->Footprint.x, e->Footprint.y) * p.Scale : 1.0f) + 0.2f });
			}
		for (const glm::vec3& k : look.BedKeeps) island.PathBedKeeps.push_back(k);
		for (const Feature& f : island.Passes) island.PathBedKeeps.push_back({ f.At, 9.0f });   // (the gorges that close a zone)
		for (const Feature& f : island.Caves) island.PathBedKeeps.push_back({ f.At, 5.0f });
		island.CragHeight = look.CragHeight;
		island.CragBlocks = look.Cliffs;
		island.CragKeeps.clear();
		island.CragFree = look.CragFree;
		if (look.CragHeight <= 0.0f) return;
		auto keep = [&](glm::vec2 plan, float radius) { island.CragKeeps.push_back({ plan, radius }); };
		std::vector<Placement> all = content.Layout;
		for (const Placement& p : FeaturePlacements(content)) all.push_back(p);
		for (const Placement& p : all)
		{
			const Element* e = content.FindElement(p.Element);
			keep(WorldToPlan(p.X, p.Z), (e ? 0.6f * std::max(e->Footprint.x, e->Footprint.y) * p.Scale : 1.0f) + 1.6f);
		}
		auto line = [&](const std::vector<glm::vec2>& points)
		{
			for (size_t i = 1; i < points.size(); ++i)
			{
				const int steps = std::max(1, static_cast<int>(glm::length(points[i] - points[i - 1]) / 1.5f));
				for (int k = 0; k <= steps; ++k) keep(glm::mix(points[i - 1], points[i], static_cast<float>(k) / static_cast<float>(steps)), 2.4f);
			}
		};
		for (const glm::vec3& o : look.Open) keep(glm::vec2(o), o.z);
		line(island.FlumeLine);
		for (const auto& [chute, points] : island.ChuteLines) line(points);
		for (const Feature& f : island.Caves) keep(f.At, 9.0f);
		for (const Feature& f : island.Passes) keep(f.At, 9.0f);   // (their gorges stay as they are)
		for (const DecorPiece& p : look.Pieces) if (!p.AtSea && !p.OnCrag) keep(WorldToPlan(p.At.x, p.At.y), 2.5f);
	}

	std::string LoadLook(const std::string& dir, const std::string& name, Look& look)
	{
		const std::string file = "look_" + name + ".json";
		std::ifstream in(dir + "/" + file);
		if (!in) return "there is no " + file;
		const Json j = Json::parse(in, nullptr, false);
		if (!j.is_object()) return file + " is not valid JSON";
		Look next;
		try
		{
			next.Pack = j.value("pack", "");
			next.Visuals = j.value("visuals", "");
			next.Models = j.value("models", "");
			const Json none = Json::object();
			auto part = [&](const char* key) -> const Json& { const auto it = j.find(key); return it == j.end() ? none : *it; };
			const Json& sky = part("sky");
			next.SkyMap = sky.value("map", "");
			next.SkyTurn = sky.value("turn", next.SkyTurn);
			next.SkyExposure = sky.value("exposure", next.SkyExposure);
			next.SkyTop = Vec3(sky, "top", next.SkyTop);
			next.SkyHorizon = Vec3(sky, "horizon", next.SkyHorizon);
			next.SkyGround = Vec3(sky, "ground", next.SkyGround);
			next.Ambient = sky.value("ambient", next.Ambient);
			next.FogColor = Vec3(sky, "fogColor", next.FogColor);
			next.FogDensity = sky.value("fog", next.FogDensity);
			const Json& sun = part("sun");
			next.SunAzimuth = sun.value("azimuth", next.SunAzimuth);
			next.SunElevation = sun.value("elevation", next.SunElevation);
			next.SunColor = Vec3(sun, "color", next.SunColor);
			next.SunIntensity = sun.value("intensity", next.SunIntensity);
			next.ShadowRadius = sun.value("shadowRadius", next.ShadowRadius);
			if (!(next.SunElevation > 0.0f && next.SunElevation <= 90.0f)) return file + ": the sun's elevation is over 0 and up to 90 degrees";
			next.ShadowNear = sun.value("shadowNear", 0.0f);
			next.ShadowFar = sun.value("shadowFar", 0.0f);
			if (!(next.ShadowRadius > 0.0f)) return file + ": shadowRadius is over 0";
			if (next.ShadowFar != 0.0f && !(next.ShadowNear > 0.0f && next.ShadowNear < next.ShadowRadius && next.ShadowRadius < next.ShadowFar)) return file + ": shadowNear < shadowRadius < shadowFar";
			const Json& bounce = part("bounce");
			next.FieldSky = bounce.value("sky", 0.0f);
			next.FieldBounce = bounce.value("light", 0.0f);
			if (next.FieldSky < 0.0f || next.FieldSky > 1.0f || next.FieldBounce < 0.0f) return file + ": bounce: sky from 0 to 1, light not under 0";
			next.Story = j.value("story", "");
			next.Elders = j.value("elders", false);
			next.Clay = j.value("clay", false);
			if (const auto it = j.find("village"); it != j.end())
			{
				next.Village = true;
				next.Hearth = { it->at("hearth").at(0).get<float>(), it->at("hearth").at(1).get<float>() };
				next.Anvil = { it->at("anvil").at(0).get<float>(), it->at("anvil").at(1).get<float>() };
				for (const Json& v : it->at("people"))
				{
					LookPerson p;
					p.Body = v.at("body").get<size_t>();
					p.At = PlanToWorld({ v.at("x").get<float>(), v.at("y").get<float>() });
					p.Yaw = v.value("yaw", 0.0f);
					p.Lift = v.value("lift", 0.0f);
					p.Act = v.value("act", "");
					p.Needs = v.value("needs", "");
					p.Every = v.value("every", 0.0f);
					p.Lasts = v.value("lasts", p.Lasts);
					if (const auto h = v.find("hours"); h != v.end()) p.Hours = { h->at(0).get<float>(), h->at(1).get<float>() };
					next.Villagers.push_back(p);
				}
			}
			if (const auto it = j.find("day"); it != j.end())
				if (const std::string e = ReadDay(*it, next.Day); !e.empty()) return file + ": day: " + e;
			if (const auto it = j.find("air"); it != j.end())
			{
				LookAir& a = next.Air;
				const Json &v = *it, &b = v.at("box");
				a.Box = { b.at(0).get<float>(), b.at(1).get<float>(), b.at(2).get<float>(), b.at(3).get<float>() };
				a.Edge = v.value("edge", a.Edge);
				a.Sun = v.value("sun", a.Sun);
				a.Sky = v.value("sky", a.Sky);
				a.Tint = Vec3(v, "tint", a.Tint);
				a.FogDensity = v.value("fog", a.FogDensity);
				a.FogTint = Vec3(v, "fogTint", a.FogTint);
				a.Shafts = v.value("shafts", a.Shafts);
				a.Saturation = v.value("saturation", a.Saturation);
				a.Mist = v.value("mist", a.Mist);
				a.MistColor = Vec3(v, "mistColor", a.MistColor);
				if (!(a.Box.z > a.Box.x && a.Box.w > a.Box.y && a.Edge > 0.0f)) return file + ": the air's box and edge are over 0";
			}
			if (const auto it = j.find("mist"); it != j.end())
			{
				const Json& v = *it;
				GB::AirSettings& a = next.Mist.Air;
				for (const auto& [name, value] : std::initializer_list<std::pair<const char*, float*>>{ { "density", &a.Density }, { "high", &a.High }, { "depth", &a.Depth }, { "lowest", &a.Lowest },
					{ "patches", &a.Patches }, { "reach", &a.Reach }, { "forward", &a.Forward }, { "sun", &a.Sun }, { "sunReach", &a.SunReach }, { "lamps", &a.Lamps }, { "sky", &a.Sky }, { "particles", &a.Particles },
					{ "dust", &a.Dust }, { "dustSize", &a.DustSize } }) *value = v.value(name, *value);
				a.Color = Vec3(v, "color", a.Color);
				if (!(a.Density >= 0.0f && a.Depth > 0.0f && a.Reach > 1.0f && a.Forward >= 0.0f && a.Forward < 1.0f)) return file + ": mist: a density of 0 or more, a depth and a reach over 0, forward from 0 to 1";
				if (const auto places = v.find("places"); places != v.end())
					for (const Json& w : *places)
					{
						LookMist::Place p;
						const Json& b = w.at("box");
						p.Box = { b.at(0).get<float>(), b.at(1).get<float>(), b.at(2).get<float>(), b.at(3).get<float>() };
						p.Edge = w.value("edge", p.Edge);
						p.More = w.value("more", p.More);
						p.Sun = w.value("sun", p.Sun);
						p.Dust = w.value("dust", p.Dust);
						if (!(p.Box.z > p.Box.x && p.Box.w > p.Box.y && p.Edge > 0.0f)) return file + ": mist: a place's box and edge are over 0";
						next.Mist.Places.push_back(p);
					}
			}
			if (const auto it = j.find("crows"); it != j.end())
				for (const Json& v : *it)
				{
					const glm::vec2 at = PlanToWorld({ v.at("x").get<float>(), v.at("y").get<float>() });
					next.Crows.push_back({ { at.x, v.value("height", 0.0f), at.y }, v.value("yaw", 0.0f), v.value("gull", false), !v.contains("height") });
				}
			if (const auto it = j.find("life"); it != j.end())
				if (const std::string e = ReadLife(*it, next.Life); !e.empty()) return file + ": life: " + e;
			if (const auto it = j.find("lamp"); it != j.end())
			{
				next.Lamp.At = PlanToWorld({ it->at("x").get<float>(), it->at("y").get<float>() });
				next.Lamp.Height = it->at("height").get<float>();
				next.Lamp.Period = std::max(it->value("period", next.Lamp.Period), 1.0f);
				next.Lamp.Reach = std::clamp(it->value("reach", next.Lamp.Reach), 5.0f, 200.0f);
				next.Lamp.Beam = it->value("beam", next.Lamp.Beam);
				next.Lamp.Intensity = it->value("intensity", next.Lamp.Intensity);
				if (const auto c = it->find("color"); c != it->end()) next.Lamp.Color = { c->at(0).get<float>(), c->at(1).get<float>(), c->at(2).get<float>() };
			}
			if (const auto it = j.find("gates"); it != j.end())
				for (const Json& v : *it)
				{
					Look::Gate g;
					g.From = v.at("from").get<std::string>();
					g.To = v.at("to").get<std::string>();
					for (const Json& z : v.at("zones")) g.Zones.insert(z.get<std::string>());
					g.Pass = { v.at("pass").at(0).get<float>(), v.at("pass").at(1).get<float>() };
					next.Gates.push_back(g);
				}
			const Json& post = part("post");
			next.SunShafts = post.value("shafts", next.SunShafts);
			next.EyeKey = post.value("eyeKey", next.EyeKey);
			next.EyeMost = post.value("eyeMost", next.EyeMost);
			next.SSAO = post.value("ssao", next.SSAO);
			next.SSAORadius = post.value("ssaoRadius", next.SSAORadius);
			next.Contrast = post.value("contrast", next.Contrast);
			next.Saturation = post.value("saturation", next.Saturation);
			next.SplitTone = post.value("splitTone", next.SplitTone);
			const Json& sea = part("sea");
			next.SeaShallow = Vec3(sea, "shallow", next.SeaShallow);
			next.SeaDeep = Vec3(sea, "deep", next.SeaDeep);
			next.SeaClarity = sea.value("clarity", next.SeaClarity);
			next.SeaFoam = sea.value("foam", next.SeaFoam);
			next.SeaFoamWidth = sea.value("foamWidth", next.SeaFoamWidth);
			next.SeaWaves = sea.value("waves", next.SeaWaves);
			next.SeaWindSea = sea.value("windSea", 0.0f);
			next.SeaSurf = sea.value("surf", 0.0f);
			next.SeaLace = sea.value("lace", 0.0f);
			const Json& grass = part("grass");
			next.GrassBase = Vec3(grass, "base", next.GrassBase);
			next.GrassTip = Vec3(grass, "tip", next.GrassTip);
			next.GrassDry = Vec3(grass, "dry", next.GrassDry);
			next.GrassHeight = grass.value("height", next.GrassHeight);
			const Json& ground = part("ground");
			next.RaggedCoast = ground.value("raggedCoast", false);
			next.CragHeight = ground.value("crags", 0.0f);
			next.PathBed = ground.value("pathBed", 0.0f);
			next.Seabed = ground.value("seabed", 0.0f);
			auto ellipse = [](const Json& v)
			{
				Zone z;
				z.Center = { v.at("center").at(0).get<float>(), v.at("center").at(1).get<float>() };
				z.Radii = { v.at("radii").at(0).get<float>(), v.at("radii").at(1).get<float>() };
				return z;
			};
			auto valid = [](const Zone& z) { return z.Radii.x > 0.0f && z.Radii.y > 0.0f; };
			if (const auto it = ground.find("trodden"); it != ground.end())
				for (const Json& v : *it)
				{
					next.Trodden.push_back(ellipse(v));
					if (!valid(next.Trodden.back())) return file + ": a trodden patch's radii are over 0";
					const auto tint = v.value("tint", std::vector<float>{ 1.0f, 1.0f, 1.0f });
					if (tint.size() != 3) return file + ": a trodden patch's tint is three numbers";
					next.TroddenTint.push_back({ tint[0], tint[1], tint[2] });
				}
			if (const auto it = j.find("byHand"); it != j.end()) { next.HandLantern = it->value("lanterns", ""); next.OrderBoard = it->value("board", ""); }
			if (const auto it = j.find("lanterns"); it != j.end()) for (const Json& v : *it) next.Lanterns.insert(v.get<std::string>());
			if (const auto it = j.find("lights"); it != j.end())
				for (const Json& v : *it)
				{
					LookLight l;
					l.At = PlanToWorld({ v.at("x").get<float>(), v.at("y").get<float>() });
					l.OnGround = v.contains("lift");
					l.Height = v.at(l.OnGround ? "lift" : "height").get<float>();
					l.Shadow = v.value("shadow", l.Shadow);
					l.Intensity = v.value("intensity", l.Intensity);
					l.Radius = v.value("radius", l.Radius);
					if (const auto c = v.find("color"); c != v.end()) l.Color = { c->at(0).get<float>(), c->at(1).get<float>(), c->at(2).get<float>() };
					l.Needs = v.value("needs", "");
					l.Until = v.value("until", "");
					l.Always = v.value("always", l.Always);
					l.Early = v.value("early", l.Early);
					l.Shy = v.value("shy", l.Shy);
					if (const auto h = v.find("hours"); h != v.end()) l.Hours = { h->at(0).get<float>(), h->at(1).get<float>() };
					l.Turn = glm::fract(std::fabs(std::sin(12.9898f * l.At.x + 78.233f * l.At.y)) * 437.5453f);
					if (!(l.Radius > 0.0f)) return file + ": a light's radius is over 0";
					next.Lights.push_back(l);
				}
			if (const auto it = ground.find("litter"); it != ground.end())
				for (const Json& zone : *it)
				{
					if (zone.is_string()) { next.Litter.insert(zone.get<std::string>()); continue; }
					const Zone patch = ellipse(zone);
					if (!valid(patch)) return file + ": a patch of litter's radii are over 0";
					next.LitterPatches.push_back(patch);
				}
			if (const auto it = ground.find("stream"); it != ground.end())
			{
				const Json& points = it->at("points");
				std::vector<IslandDesc::WaterPoint> line;
				for (const Json& p : points) line.push_back({ { p.at(0).get<float>(), p.at(1).get<float>() }, p.at(2).get<float>(), p.at(3).get<float>() });
				if (line.size() < 2) return file + ": the stream needs two points";
				for (size_t i = 0; i < line.size(); ++i)
					if (!(line[i].Half > 0.0f) || (i > 0 && line[i].Level > line[i - 1].Level)) return file + ": the stream's widths are over 0 and its water never climbs";
				// (a curve through them, a point every metre; a fall stays as it is given)
				for (size_t i = 0; i + 1 < line.size(); ++i)
				{
					const IslandDesc::WaterPoint &a = line[i], &b = line[i + 1];
					const glm::vec2 before = i > 0 ? line[i - 1].At : a.At, after = i + 2 < line.size() ? line[i + 2].At : b.At;
					const float drop = a.Level - b.Level;   // (a slope is no fall: it is steeper than one in two)
					const int steps = drop >= IslandDesc::kWaterfall && drop > 0.5f * glm::length(b.At - a.At) ? 1 : std::max(1, static_cast<int>(glm::length(b.At - a.At)));
					for (int k = 0; k < steps; ++k)
					{
						const float t = static_cast<float>(k) / static_cast<float>(steps);
						const glm::vec2 at = 0.5f * (2.0f * a.At + (b.At - before) * t + (2.0f * before - 5.0f * a.At + 4.0f * b.At - after) * t * t + (3.0f * a.At - before - 3.0f * b.At + after) * t * t * t);
						next.StreamWater.push_back({ at, glm::mix(a.Level, b.Level, t), glm::mix(a.Half, b.Half, t) });
					}
				}
				next.StreamWater.push_back(line.back());
				next.StreamShallow = Vec3(*it, "shallow", next.StreamShallow);
				next.StreamDeep = Vec3(*it, "deep", next.StreamDeep);
				next.StreamClarity = it->value("clarity", next.StreamClarity);
			}
			if (const auto it = ground.find("open"); it != ground.end())
				for (const Json& v : *it) next.Open.push_back({ v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>() });
			if (const auto it = ground.find("cragFree"); it != ground.end())
				for (const Json& zone : *it) next.CragFree.insert(zone.get<std::string>());
			if (const auto it = ground.find("cliffs"); it != ground.end())
				for (const Json& v : *it)
				{
					IslandDesc::CragBlock c;
					c.At = { v.at("center").at(0).get<float>(), v.at("center").at(1).get<float>() };
					c.Half = { v.at("half").at(0).get<float>(), v.at("half").at(1).get<float>() };
					c.Height = v.at("height").get<float>();
					if (!(c.Half.x > 0.0f && c.Half.y > 0.0f && c.Height > 0.0f)) return file + ": a cliff's half and height are over 0";
					next.Cliffs.push_back(c);
				}
			if (const auto it = ground.find("terraces"); it != ground.end())
				for (const auto& [zone, v] : it->items())
				{
					Zone t;
					t.Id = zone;
					t.Rect = true;
					t.Center = { v.at("center").at(0).get<float>(), v.at("center").at(1).get<float>() };
					t.Radii = { v.at("half").at(0).get<float>(), v.at("half").at(1).get<float>() };
					t.Height = t.Height2 = v.at("height").get<float>();
					t.Edge = v.value("edge", 0.8f);
					t.Corner = v.value("corner", 1.0f);
					t.Rough = 0.2f;
					if (!(t.Radii.x > 0.0f && t.Radii.y > 0.0f && t.Edge > 0.0f && t.Corner >= 0.0f)) return file + ": terrace " + zone + ": half and edge are over 0";
					if (const float r = v.value("keep", 0.0f); r > 0.0f) next.BedKeeps.push_back({ t.Center, r });
					next.Terraces.push_back(t);
				}
			if (const auto it = ground.find("paths"); it != ground.end())
				for (const auto& [path, v] : it->items())
				{
					Look::Way& way = next.Paths[path];
					way.Width = v.value("width", 0.0f);
					way.Shoulder = v.value("shoulder", 0.0f);
					if (const auto points = v.find("points"); points != v.end())
						for (const Json& p : *points) way.Points.push_back({ { p.at(0).get<float>(), p.at(1).get<float>() }, p.at(2).get<float>() });
					if (way.Points.size() == 1 || (way.Points.empty() && way.Width <= 0.0f)) return file + ": path " + path + " needs a width or two points";
				}
			if (const auto it = j.find("move"); it != j.end())
				for (const Json& v : *it)
				{
					const Json& b = v.at("box");
					Look::Move m;
					m.Box = { b.at(0).get<float>(), b.at(1).get<float>(), b.at(2).get<float>(), b.at(3).get<float>() };
					m.Gone = v.value("gone", false);
					m.Element = v.value("element", "");
					if (!m.Gone) m.By = { v.at("by").at(0).get<float>(), v.at("by").at(1).get<float>() };
					m.Turn = v.value("turn", 0.0f);
					next.Moves.push_back(m);
				}
			if (const auto it = ground.find("shoal"); it != ground.end())
				for (const auto& [zone, v] : it->items()) next.Shoal[zone] = v.get<float>();
			if (const auto it = ground.find("tint"); it != ground.end())
				for (const auto& [kind, v] : it->items()) next.Tint[kind] = { v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>() };
			if (const auto it = ground.find("layers"); it != ground.end())
				for (const auto& [kind, v] : it->items())
				{
					if (kind != "sand" && kind != "rock" && kind != "path" && kind != "dry" && kind != "grass" && kind != "gravel" && kind != "litter") return file + ": unknown ground layer '" + kind + "'";
					LookLayer l;
					l.Kind = kind;
					l.Albedo = v.at("albedo").get<std::string>();
					l.Surface = v.at("surface").get<std::string>();
					l.TileMetres = v.value("tile", l.TileMetres);
					l.Contrast = v.value("contrast", l.Contrast);
					l.Triplanar = v.value("triplanar", false);
					l.BrokenTiles = v.value("broken", false);
					next.Layers.push_back(l);
				}
			if (const auto it = j.find("far"); it != j.end())
				for (const auto& [model, v] : it->items())
				{
					const Look::FarModel distant{ v.at("model").get<std::string>(), v.value("from", 30.0f) };
					if (!(distant.From > 0.0f)) return file + ": far model of '" + model + "': from is over 0";
					next.Far[model] = distant;
				}
			if (const auto it = j.find("decks"); it != j.end())
				for (const Json& d : *it)
				{
					const Json &b = d.at("box"), &o = d.at("over"), &h = d.at("height");
					next.Decks.push_back({ { b.at(0).get<float>(), b.at(1).get<float>() }, { b.at(2).get<float>(), b.at(3).get<float>() }, { o.at(0).get<float>(), o.at(1).get<float>() }, h.at(0).get<float>(), h.at(1).get<float>() });
				}
			for (const auto& [key, into] : { std::pair{ "solids", &next.Solids }, std::pair{ "elementSolids", &next.ElementSolids } })
				if (const auto it = j.find(key); it != j.end())
					for (const auto& [model, list] : it->items())
					{
						std::vector<Look::SolidBox>& boxes = (*into)[model];
						for (const Json& v : list)
						{
							Look::SolidBox box{ { v.at(0).get<float>(), v.at(1).get<float>() }, { v.at(2).get<float>(), v.at(3).get<float>() }, v.at(4).get<float>() };
							if (v.size() > 5) box.Bottom = v.at(5).get<float>();
							if (v.size() > 6) box.Variant = v.at(6).get<int>();
							if (!(box.Size.x > 0.0f && box.Size.y >= 0.0f && box.Height > box.Bottom && (v.size() > 5 || box.Height > 0.0f))) return file + ": " + key + " of '" + model + "': the sizes are over 0";
							boxes.push_back(box);
						}
					}
			if (const auto it = j.find("soft"); it != j.end())
				for (const Json& v : *it)
				{
					next.Soft.insert(v.get<std::string>());
					if (next.Solids.count(v.get<std::string>())) return file + ": '" + v.get<std::string>() + "' is both in solids and in soft";
				}
			if (const auto it = j.find("seated"); it != j.end())
				for (const auto& [trade, model] : it->items()) next.Seated[trade] = model.get<std::string>();
			if (const auto it = j.find("tilt"); it != j.end())
				for (const Json& element : *it) next.Tilts.insert(element.get<std::string>());
			if (const auto it = j.find("seat"); it != j.end())
				for (const auto& [model, v] : it->items())
				{
					const Look::Seat seat{ { v.at(0).get<float>(), v.at(1).get<float>() }, v.at(2).get<float>() };
					if (!(seat.Half.x >= 0.0f && seat.Half.y >= 0.0f && seat.Most > 0.0f)) return file + ": seat of '" + model + "': the most it sinks is over 0";
					next.Seats[model] = seat;
				}
			if (const auto it = j.find("clear"); it != j.end())
				for (const auto& [model, v] : it->items()) next.Clears[model] = { v.at(0).get<float>(), v.at(1).get<float>() };
			if (const auto it = j.find("spread"); it != j.end())
				for (const auto& [model, v] : it->items()) next.Spread[model] = v.get<float>();
			if (const auto it = j.find("scatter"); it != j.end())
				for (const Json& v : *it)
				{
					DecorRule r;
					r.Model = v.at("model").get<std::string>();
					r.Where = v.at("where").get<std::string>();
					r.Per100 = v.value("per100", r.Per100);
					r.Clump = v.value("clump", r.Clump);
					r.Sink = v.value("sink", r.Sink);
					r.Tilt = v.value("tilt", false);
					r.Reach = v.value("reach", r.Reach);
					r.Rest = v.value("rest", false);
					if (const auto s = v.find("scale"); s != v.end()) r.Scale = { s->at(0).get<float>(), s->at(1).get<float>() };
					if (const auto b = v.find("box"); b != v.end()) r.Box = { b->at(0).get<float>(), b->at(1).get<float>(), b->at(2).get<float>(), b->at(3).get<float>() };
					if (!IsDecorPlace(r.Where)) return file + ": scatter of '" + r.Model + "': unknown place '" + r.Where + "'";
					if (!(r.Per100 > 0.0f && r.Per100 <= 1000.0f)) return file + ": scatter of '" + r.Model + "': per100 is over 0 and up to 1000";
					next.Rules.push_back(r);
				}
			if (const auto it = j.find("decor"); it != j.end())
				for (const Json& v : *it)
				{
					DecorPiece p;
					p.Model = v.at("model").get<std::string>();
					p.Needs = v.value("needs", "");
					p.Until = v.value("until", "");
					p.At = PlanToWorld({ v.at("x").get<float>(), v.at("y").get<float>() });
					p.Height = v.value("lift", 0.0f);
					p.AtSea = v.value("atSea", false);
					p.OnCrag = v.value("onCrag", false);
					p.Stack = v.value("stack", false);
					p.Yaw = v.value("yaw", 0.0f);
					p.Scale = v.value("scale", 1.0f);
					p.Spin = v.value("spin", 0.0f);
					if (const auto k = v.find("motion"); k != v.end())
					{
						p.Move.Type = k->at("type").get<std::string>();
						if (!IsKnownMotion(p.Move.Type)) return file + ": the motion '" + p.Move.Type + "' of '" + p.Model + "' is unknown";
						p.Move.Axis = Vec3(*k, "axis", p.Move.Axis);
						p.Move.Amplitude = k->value("amplitude", p.Move.Amplitude);
						p.Move.Period = std::max(k->value("period", p.Move.Period), 0.1f);
						p.Move.Phase = k->value("phase", p.Move.Phase);
						p.Move.Rate = k->value("lean", p.Move.Rate);
					}
					if (const auto k = v.find("ride"); k != v.end())
					{
						for (const Json& q : k->at("way")) p.Ride.push_back(PlanToWorld({ q.at(0).get<float>(), q.at(1).get<float>() }));
						p.Back = k->at("back").get<std::string>();
						p.Wheels = k->at("wheels").get<std::string>();
						if (p.Ride.size() < 3) return file + ": the way of '" + p.Model + "' needs three points";
					}
					next.Pieces.push_back(p);
				}
		}
		catch (const Json::exception& e)
		{
			return file + ": " + e.what();
		}
		look = std::move(next);
		return "";
	}

	void AddDecks(const Look& look, GB::CharacterWorld& world)
	{
		if (look.Decks.empty()) return;
		struct Floor { glm::vec2 Min, Max; float South, North; };
		std::vector<Floor> floors;
		for (const Look::Deck& d : look.Decks)
		{
			const glm::vec2 over = PlanToWorld(d.Over);
			const float base = world.GroundHeight(over.x, over.y);
			floors.push_back({ d.Min, d.Max, base + d.South, base + d.North });
		}
		world.GroundHeight = [floors, ground = world.GroundHeight](float x, float z)
		{
			float y = ground(x, z);
			for (const Floor& f : floors)
				if (x >= f.Min.x && x <= f.Max.x && -z >= f.Min.y && -z <= f.Max.y) y = std::max(y, glm::mix(f.South, f.North, (-z - f.Min.y) / std::max(f.Max.y - f.Min.y, 1e-3f)));
			return y;
		};
	}

	static ColliderShape ShapeOf(const Look::SolidBox& b)
	{
		ColliderShape s;
		s.Round = b.Size.y <= 0.0f;
		s.At = b.At;
		s.Size = s.Round ? glm::vec2(0.5f * b.Size.x) : b.Size;
		s.Bottom = b.Bottom;
		s.Top = b.Height;
		return s;
	}

	void ApplyLookSolids(const Look& look, ColliderSet& colliders)
	{
		for (const auto& [id, boxes] : look.ElementSolids)
		{
			std::vector<ColliderShape>& shapes = colliders.Elements[id];
			shapes.clear();
			for (const Look::SolidBox& b : boxes) shapes.push_back(ShapeOf(b));
		}
	}

	void AddDecorSolids(const Look& look, const std::vector<DecorPiece>& placed, const std::function<bool(const std::string&)>& built, std::vector<GB::SolidObstacle>& out)
	{
		std::vector<ColliderShape> shapes;
		for (const DecorPiece& p : placed)
		{
			const auto it = look.Solids.find(p.Model);
			if (it == look.Solids.end() || (!p.Needs.empty() && !built(p.Needs)) || (!p.Until.empty() && built(p.Until))) continue;
			if (!p.Hand && p.Up.y < 0.8f) continue;   // (set into the wall of a cliff: the ground itself stops who walks at it)
			shapes.clear();
			for (const Look::SolidBox& b : it->second)
			{
				if (b.Variant >= 0 && b.Variant != DecorVariant(p.At.x, p.At.y)) continue;
				if (!p.Hand && b.Height * p.Scale < kSmallPiece) continue;
				shapes.push_back(ShapeOf(b));
			}
			AddElementSolids(shapes, { p.At.x, p.Height, p.At.y }, p.Yaw, p.Scale, out);
		}
	}

	bool DecorSpot(const std::string& where, const Terrain& terrain, const IslandDesc& desc, glm::vec2 at, glm::vec2& facing)
	{
		facing = glm::vec2(0.0f);
		const float h = terrain.GetHeight(at.x, at.y) - desc.SeaLevel;
		const glm::vec3 n = terrain.GetHeightmap().GetNormal(at.x, at.y);
		const float path = PathInfluence(desc, WorldToPlan(at.x, at.y));
		const glm::vec2 down = glm::length(glm::vec2(n.x, n.z)) > 1e-4f ? glm::normalize(glm::vec2(n.x, n.z)) : glm::vec2(0.0f, 1.0f);
		if (where == "cliff") { facing = down; return n.y < 0.74f && h > -0.4f && path < 0.3f; }
		if (where == "coast") { facing = down; return h > -1.6f && h < 0.5f && n.y < 0.93f && path < 0.05f; }
		if (where == "verge") return h > 0.6f && n.y > 0.8f && path > 0.2f && path < 0.96f;   // (the worn edge of a path)
		if (path > 0.12f) return false;
		if (where == "stream" || where == "bank" || where == "pool")   // in the stream's bed, along its edge, or under a waterfall
		{
			const float side = StreamSide(desc, WorldToPlan(at.x, at.y));
			if (where == "stream") return side < 0.25f && h > 0.1f && n.y > 0.78f;
			if (where == "bank") return side > 0.1f && side < 1.7f && h > 0.5f && n.y > 0.62f;
			if (n.y < 0.78f) return false;   // (no stones on the wall behind a fall)
			for (size_t i = 1; i < desc.StreamWater.size(); ++i)
				if (desc.StreamWater[i - 1].Level - desc.StreamWater[i].Level >= IslandDesc::kWaterfall)
				{
					const glm::vec2 foot = WorldToPlan(at.x, at.y) - desc.StreamWater[i].At;
					if (glm::length(foot) < 4.5f && side > -0.5f && side < 1.2f && n.y > 0.35f && h + desc.SeaLevel < desc.StreamWater[i].Level + 1.6f) { facing = down; return true; }
				}
			return false;
		}
		if (where == "shallows") return h < -0.2f && h > -2.2f && n.y > 0.8f;
		if (where == "terrace") return n.y > 0.9f && CragAt(desc, WorldToPlan(at.x, at.y)) > 3.0f;   // (the flats of the crags)
		if (where == "ground") return h > 0.9f && n.y > 0.62f && terrain.SurfaceLayerWeight(SurfaceLayerKind::Sand, at.x, at.y) < 0.5f;   // (any ground a root takes: rock too)
		if (where == "beach") return h > 0.12f && h < 1.7f && n.y > 0.9f && terrain.SurfaceLayerWeight(SurfaceLayerKind::Sand, at.x, at.y) > 0.6f;
		const float meadow = terrain.SurfaceLayerWeight(SurfaceLayerKind::Dry, at.x, at.y) + terrain.SurfaceLayerWeight(SurfaceLayerKind::Grass, at.x, at.y);
		if (where == "meadow") return h > 0.4f && n.y > 0.9f && meadow > 0.6f;
		// by a step of the ground: its brink (a drop close by) or its foot (a rise close by)
		if (h < 0.25f || n.y < 0.8f) return false;
		const float want = where == "brink" ? -1.0f : 1.0f;
		float most = 0.7f;
		for (int i = 0; i < 12; ++i)
		{
			const float a = glm::two_pi<float>() * static_cast<float>(i) / 12.0f;
			const glm::vec2 d(std::sin(a), std::cos(a));
			const float step = want * (terrain.GetHeight(at.x + d.x * 1.3f, at.y + d.y * 1.3f) - desc.SeaLevel - h);
			if (step > most) { most = step; facing = where == "brink" ? d : -d; }
		}
		return most > 0.7f;
	}

	float SeatGap(const Look::Seat& seat, const Terrain& terrain, const DecorPiece& piece, float base)
	{
		const float yaw = glm::radians(piece.Yaw);
		const glm::vec2 ax(std::cos(yaw), -std::sin(yaw)), az(std::sin(yaw), std::cos(yaw));
		float gap = 0.0f;
		for (int j = -2; j <= 2; ++j)
			for (int i = -2; i <= 2; ++i)
			{
				const glm::vec2 at = piece.At + piece.Scale * 0.5f * (ax * (static_cast<float>(i) * seat.Half.x) + az * (static_cast<float>(j) * seat.Half.y));
				gap = std::max(gap, base - terrain.GetHeight(at.x, at.y));
			}
		return gap;
	}

	// The most a piece leaning along the slope's normal (DecorPiece::Up) stands off the ground under its foot, along that normal.
	static float TiltedGap(const Look::Seat& seat, const Terrain& terrain, const DecorPiece& piece)
	{
		const glm::vec3 up = glm::normalize(piece.Up);
		const glm::vec3 side = glm::normalize(glm::cross(up, std::fabs(up.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f))), along = glm::cross(side, up);
		const float half = 0.5f * piece.Scale * std::max(seat.Half.x, seat.Half.y);
		float gap = 0.0f;
		for (int j = -1; j <= 1; ++j)
			for (int i = -1; i <= 1; ++i)
			{
				const glm::vec3 at = glm::vec3(piece.At.x, piece.Height, piece.At.y) + half * (side * static_cast<float>(i) + along * static_cast<float>(j));
				gap = std::max(gap, (at.y - terrain.GetHeight(at.x, at.z)) * up.y);
			}
		return gap;
	}

	namespace
	{
		bool OnRails(const Look& look, glm::vec2 at)   // where a wagon of the look rides (DecorPiece::Ride)
		{
			for (const DecorPiece& p : look.Pieces)
				for (size_t i = 1; i < p.Ride.size(); ++i)
				{
					const glm::vec2 a = p.Ride[i - 1], d = p.Ride[i] - a;
					if (glm::length(at - a - d * glm::clamp(glm::dot(at - a, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f)) < 1.0f) return true;
				}
			return false;
		}
	}

	std::vector<DecorPiece> PlaceDecor(const Look& look, const Terrain& terrain, const IslandDesc& desc, const std::function<bool(float, float)>& taken)
	{
		std::vector<DecorPiece> out;
		for (DecorPiece p : look.Pieces)
		{
			const float base = p.AtSea ? desc.SeaLevel : terrain.GetHeight(p.At.x, p.At.y);
			p.Height += base;
			p.Hand = true;
			const auto seat = look.Seats.find(p.Model);
			if (seat != look.Seats.end() && p.Stack)
			{
				// (each course a little further out than the one over it, its stones the other way round)
				const float yaw = glm::radians(p.Yaw);
				DecorPiece course = p;
				for (int k = 0; k < 8 && SeatGap(seat->second, terrain, course, course.Height) > 0.15f; ++k)
				{
					course.Height -= seat->second.Most * p.Scale;
					course.At += glm::vec2(std::sin(yaw), std::cos(yaw)) * 0.07f;
					course.Yaw += 180.0f;
					out.push_back(course);
				}
			}
			else if (seat != look.Seats.end() && !p.AtSea) p.Height -= std::min(SeatGap(seat->second, terrain, p, base), 2.0f * seat->second.Most * p.Scale);   // (by hand: it was meant to be there)
			out.push_back(p);
		}
		// what is placed by hand, whatever of it is there in a given game: nothing a rule grows goes through it
		std::vector<GB::SolidObstacle> hand;
		for (DecorPiece p : out)
		{
			if (p.AtSea) continue;
			p.Needs.clear();
			p.Until.clear();
			AddDecorSolids(look, { p }, [](const std::string&) { return true; }, hand);
			if (const auto it = look.Clears.find(p.Model); it != look.Clears.end())
				hand.push_back({ p.At, it->second * p.Scale, glm::radians(p.Yaw), p.Height - 0.5f, p.Height + 0.5f, false });
		}
		const auto through = [&](const DecorPiece& p, const std::string& where)
		{
			const auto it = look.Spread.find(p.Model);
			if (it == look.Spread.end()) return false;
			const bool wall = where == "cliff" || where == "coast";   // (set into a rock face: only its middle stays out of what is built)
			const float reach = wall ? 0.0f : it->second * p.Scale;
			for (int k = 0; k < 8 && !wall; ++k)
				if (const float a = 0.785398f * static_cast<float>(k); taken(p.At.x + 0.7f * reach * std::cos(a), p.At.y + 0.7f * reach * std::sin(a))) return true;
			return std::any_of(hand.begin(), hand.end(), [&](const GB::SolidObstacle& o)
			{
				if (o.Bottom > p.Height + 1.5f || o.Top < p.Height - 0.5f) return false;
				const glm::vec2 d = p.At - o.Center, own(std::cos(o.Yaw) * d.x - std::sin(o.Yaw) * d.y, std::sin(o.Yaw) * d.x + std::cos(o.Yaw) * d.y);
				return o.Round ? glm::length(d) < o.HalfSize.x + reach : glm::length(glm::max(glm::abs(own) - o.HalfSize, glm::vec2(0.0f))) <= reach;
			});
		};
		const Heightmap& hm = terrain.GetHeightmap();
		unsigned seed = 9001u;
		for (const DecorRule& r : look.Rules)
		{
			seed += 17u;
			const float cell = 10.0f / std::sqrt(r.Per100);
			const glm::vec2 lo(std::max(hm.GetMin().x + 1.0f, r.Box.x), std::max(hm.GetMin().y + 1.0f, -r.Box.w));   // (the plan's y is -z)
			const glm::vec2 hi(std::min(hm.GetMax().x - 1.0f, r.Box.z), std::min(hm.GetMax().y - 1.0f, -r.Box.y));
			for (int j = static_cast<int>(std::floor(lo.y / cell)); static_cast<float>(j) * cell < hi.y; ++j)
				for (int i = static_cast<int>(std::floor(lo.x / cell)); static_cast<float>(i) * cell < hi.x; ++i)
				{
					const glm::vec2 at((static_cast<float>(i) + Hash01(i, j, seed)) * cell, (static_cast<float>(j) + Hash01(i, j, seed + 1u)) * cell);
					if (at.x < lo.x || at.y < lo.y || at.x >= hi.x || at.y >= hi.y) continue;
					if (Hash01(i, j, seed + 2u) < r.Clump * (1.0f - glm::smoothstep(0.45f, 0.7f, Noise(at, 5.0f, seed + 3u)))) continue;
					glm::vec2 facing;
					if (taken(at.x, at.y) || !DecorSpot(r.Where, terrain, desc, at, facing)) continue;
					if ((r.Where == "ground" || r.Where == "meadow") && TroddenAt(desc, WorldToPlan(at.x, at.y)) > 0.35f) continue;
					if (r.Where == "terrace" && std::any_of(look.Open.begin(), look.Open.end(), [&](const glm::vec3& o) { return glm::length(WorldToPlan(at.x, at.y) - glm::vec2(o)) < o.z; })) continue;
					if (r.Where == "cliff" && std::any_of(look.Terraces.begin(), look.Terraces.end(), [&](const Zone& z) { return z.Outside(WorldToPlan(at.x, at.y)) < 1.8f; })) continue;   // (its walls are built by hand)
					const bool wet = r.Where == "stream" || r.Where == "bank" || r.Where == "pool";
					if (!wet && !desc.StreamWater.empty() && StreamSide(desc, WorldToPlan(at.x, at.y)) < 0.15f + 0.45f * r.Scale.x) continue;   // (nothing of the dry ground grows in the stream)
					if (OnRails(look, at)) continue;
					DecorPiece p;
					p.Model = r.Model;
					p.At = at;
					p.Scale = glm::mix(r.Scale.x, r.Scale.y, Hash01(i, j, seed + 4u));
					p.Yaw = 360.0f * Hash01(i, j, seed + 5u);
					if (facing != glm::vec2(0.0f)) p.Yaw = glm::degrees(std::atan2(facing.x, facing.y)) + 40.0f * (Hash01(i, j, seed + 5u) - 0.5f);
					if (r.Where == "brink" && r.Sink < 0.0f)   // (what hangs: from the edge itself, where the ground starts to fall)
					{
						const float top = terrain.GetHeight(at.x, at.y);
						for (int k = 0; k < 13 && terrain.GetHeight(p.At.x, p.At.y) > top - 0.25f; ++k) p.At += facing * 0.1f;
						if (taken(p.At.x, p.At.y) || PathInfluence(desc, WorldToPlan(p.At.x, p.At.y)) > 0.3f) continue;
						p.Height = top - r.Sink * p.Scale;
					}
					else
					{
						p.Height = terrain.GetHeight(at.x, at.y) - r.Sink * p.Scale;
						if (r.Tilt)   // (its foot on the slope, or on the wall of a cliff: it sinks along the way it points)
						{
							p.Up = hm.GetNormal(at.x, at.y);
							p.At -= glm::vec2(p.Up.x, p.Up.z) * (r.Sink * p.Scale);
							p.Height = terrain.GetHeight(at.x, at.y) - p.Up.y * r.Sink * p.Scale;
							if (taken(p.At.x, p.At.y) || PathInfluence(desc, WorldToPlan(p.At.x, p.At.y)) > 0.3f) continue;
							if (r.Rest && facing != glm::vec2(0.0f))   // (the ground under its outer half: a step down of more than a third of it, and it hangs)
							{
								const glm::vec2 q = at + facing * (0.45f * p.Scale);
								if (p.Height - terrain.GetHeight(q.x, q.y) > 0.3f * p.Scale) continue;
							}
							// (no rock over the brow of a slope with its hollow foot in the air)
							if (const auto seat = look.Seats.find(r.Model); seat != look.Seats.end() && TiltedGap(seat->second, terrain, p) > seat->second.Most * p.Scale) continue;
						}
						else if (const auto seat = look.Seats.find(r.Model); seat != look.Seats.end() && r.Where != "cliff")   // (on a wall a rock hangs from its back)
						{
							const float gap = SeatGap(seat->second, terrain, p, p.Height);
							if (gap > seat->second.Most * p.Scale) continue;
							p.Height -= gap;
						}
					}
					if (through(p, r.Where)) continue;
					p.Reach = r.Reach;
					p.Verge = r.Where == "verge";
					out.push_back(p);
				}
		}
		return out;
	}
}
