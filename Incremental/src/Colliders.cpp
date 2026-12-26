#include "Colliders.h"
#include "IslandShape.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <map>
#include <cmath>
#include <fstream>
#include <sstream>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kHalfPi = 1.5707963f;

		// the inc_trestle model (visuals_incremental.json): two legs 0.12 m thick, 0.75 m apart along its own x, a brace between them at
		// 0.72 of its height; scaled up to the trough
		constexpr float kLegSpacing = 0.75f, kLegRadius = 0.06f, kBraceAt = 0.72f, kBraceThick = 0.07f, kBraceLength = 0.9f;

		void AddTrestle(glm::vec3 base, float height, float yaw, std::vector<GB::SolidObstacle>& out)
		{
			const glm::vec2 ax(std::cos(yaw), -std::sin(yaw));
			for (float side : { -0.5f, 0.5f })
			{
				GB::SolidObstacle leg;
				leg.Round = true;
				leg.Center = glm::vec2(base.x, base.z) + ax * (side * kLegSpacing);
				leg.HalfSize = glm::vec2(kLegRadius);
				leg.Bottom = base.y;
				leg.Top = base.y + height;
				out.push_back(leg);
			}
			GB::SolidObstacle brace;
			brace.Center = { base.x, base.z };
			brace.HalfSize = { 0.5f * kBraceLength, 0.5f * kBraceThick };
			brace.Yaw = yaw;
			brace.Bottom = base.y + height * (kBraceAt - 0.5f * kBraceThick);
			brace.Top = base.y + height * (kBraceAt + 0.5f * kBraceThick);
			out.push_back(brace);
		}

		// a trough along a line, in pieces of at most a metre (a long ramp's height changes along it), `halfWidth` across, `depth` deep
		void AddTrough(glm::vec3 a, glm::vec3 b, float halfWidth, float depth, std::vector<GB::SolidObstacle>& out)
		{
			const glm::vec3 d = b - a;
			const float run = glm::length(glm::vec2(d.x, d.z));
			if (run < 1e-3f) return;
			const int pieces = std::max(1, static_cast<int>(std::ceil(run / 1.0f)));
			for (int i = 0; i < pieces; ++i)
			{
				const glm::vec3 p0 = a + d * (static_cast<float>(i) / static_cast<float>(pieces));
				const glm::vec3 p1 = a + d * (static_cast<float>(i + 1) / static_cast<float>(pieces));
				GB::SolidObstacle s;
				s.Center = { 0.5f * (p0.x + p1.x), 0.5f * (p0.z + p1.z) };
				s.HalfSize = { halfWidth, 0.5f * run / static_cast<float>(pieces) };
				s.Yaw = std::atan2(d.x, d.z);   // its own z along the line
				s.Bottom = std::min(p0.y, p1.y) - 0.02f;
				s.Top = std::max(p0.y, p1.y) + depth;
				out.push_back(s);
			}
		}

		bool ReadShape(const nlohmann::json& j, ColliderShape& s, std::string& error, const std::string& id)
		{
			if (j.contains("box"))
			{
				const auto& b = j["box"];
				if (!b.is_array() || b.size() != 4) { error = id + ": box wants [x, z, sizeX, sizeZ]"; return false; }
				s.Round = false;
				s.At = { b[0].get<float>(), b[1].get<float>() };
				s.Size = { b[2].get<float>(), b[3].get<float>() };
			}
			else if (j.contains("circle"))
			{
				const auto& c = j["circle"];
				if (!c.is_array() || c.size() != 3) { error = id + ": circle wants [x, z, radius]"; return false; }
				s.Round = true;
				s.At = { c[0].get<float>(), c[1].get<float>() };
				s.Size = glm::vec2(c[2].get<float>());
			}
			else { error = id + ": a shape is a box or a circle"; return false; }
			if (!j.contains("y") || !j["y"].is_array() || j["y"].size() != 2) { error = id + ": a shape wants \"y\": [bottom, top]"; return false; }
			s.Bottom = j["y"][0].get<float>();
			s.Top = j["y"][1].get<float>();
			s.Yaw = j.value("yaw", 0.0f);
			if (s.Top <= s.Bottom || s.Size.x <= 0.0f || s.Size.y <= 0.0f) { error = id + ": a shape with no size"; return false; }
			return true;
		}
	}

	void PlayerBody(GB::CharacterConfig& c, const Hands::ControllerDef& climb, bool stable)
	{
		c.Radius = 0.3f;
		c.MaxWadeDepth = 0.6f;
		c.TurnSharpness = 30.0f;
		c.MaxTurnRate = 40.0f;
		c.MaxSlope = climb.MaxSlope;
		c.JumpSpeed = climb.JumpSpeed;
		c.StepHeight = stable ? climb.StepHeight : 0.0f;
		c.JumpStepHeight = stable ? climb.JumpStepHeight : 0.0f;
		c.SolidStepHeight = stable ? kSolidStepHeight : -1.0f;
		c.BodyHeight = 1.8f;
	}

	bool OnCliffCoast(const IslandDesc& island, glm::vec2 plan)
	{
		if (std::fabs(CoastDistance(island, plan)) >= kCoastRail) return false;
		for (const Zone& z : island.Zones)
			if (z.Beach && z.Outside(plan) < island.BeachWidth * 1.5f) return false;
		return true;
	}

	void CloseCliffCoasts(GB::CharacterWorld& world, const IslandDesc& island)
	{
		const std::function<float(float, float)> ground = world.GroundHeight, water = world.WaterLevel;
		world.WaterLevel = [ground, water, &island](float x, float z)
		{
			if (OnCliffCoast(island, WorldToPlan(x, z))) return (ground ? ground(x, z) : 0.0f) + 5.0f;
			return water ? water(x, z) : -1e9f;
		};
	}

	bool WayOut(const GB::CharacterWorld& world, const GB::CharacterConfig& body, const IslandDesc& island, glm::vec2 at, const std::function<bool(const std::string&)>& gateOpen)
	{
		constexpr float kCell = 0.5f;
		constexpr size_t kMost = 12000;   // cells: so much room is no hole
		const auto ground = [&](glm::vec2 p) { return world.GroundHeight ? world.GroundHeight(p.x, p.y) : 0.0f; };
		const auto depth = [&](glm::vec2 p) { return world.WaterLevel ? std::max(0.0f, world.WaterLevel(p.x, p.y) - ground(p)) : 0.0f; };
		const auto standable = [&](glm::vec2 p)
		{
			constexpr float e = 0.25f;
			return glm::length(glm::vec2(ground({ p.x + e, p.y }) - ground({ p.x - e, p.y }), ground({ p.x, p.y + e }) - ground({ p.x, p.y - e }))) / (2.0f * e) <= body.MaxSlope;
		};
		const auto onPath = [&](glm::vec2 p)
		{
			const glm::vec2 plan = WorldToPlan(p.x, p.y);
			for (const Path& path : island.Paths)
			{
				if (!path.Opens.empty() && gateOpen && !gateOpen(path.Opens)) continue;
				for (size_t i = 1; i < path.Points.size(); ++i)
				{
					const glm::vec2 a = path.Points[i - 1].At, ab = path.Points[i].At - a;
					const float t = std::clamp(glm::dot(plan - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
					if (glm::length(plan - (a + ab * t)) < 0.5f * island.WidthOf(path)) return true;
				}
			}
			return false;
		};
		// the ground a jump is measured from: the last one that could be stood on (CharacterController's stable ground)
		std::map<std::pair<int, int>, float> seen{ { { 0, 0 }, ground(at) } };
		std::vector<std::pair<int, int>> open{ { 0, 0 } };
		for (size_t k = 0; k < open.size(); ++k)
		{
			if (open.size() > kMost) return true;
			const std::pair<int, int> cell = open[k];
			const glm::vec2 a = at + kCell * glm::vec2(static_cast<float>(cell.first), static_cast<float>(cell.second));
			if (onPath(a)) return true;
			const float stable = seen[cell], ga = ground(a), da = depth(a);
			for (const auto& [x, z] : { std::pair{ 1, 0 }, std::pair{ -1, 0 }, std::pair{ 0, 1 }, std::pair{ 0, -1 } })
			{
				const glm::vec2 b = a + kCell * glm::vec2(static_cast<float>(x), static_cast<float>(z));
				if (b.x < world.BoundsMin.x || b.y < world.BoundsMin.y || b.x > world.BoundsMax.x || b.y > world.BoundsMax.y || depth(b) > std::max(body.MaxWadeDepth, da)) continue;
				const float gb = ground(b);
				const bool stands = standable(b);
				if (gb > ga + 1e-4f && gb > stable + std::max(body.StepHeight, body.JumpStepHeight) && !(stands && (gb - ga) / kCell <= body.MaxSlope)) continue;
				const float now = stands ? gb : std::min(stable, gb);
				const auto [it, fresh] = seen.try_emplace({ cell.first + x, cell.second + z }, now);
				if (!fresh && now <= it->second + 0.1f) continue;
				it->second = now;
				open.push_back(it->first);
			}
		}
		return false;
	}

	std::vector<ColliderShape> ColliderSet::Of(const Element& e) const
	{
		if (const auto it = Elements.find(e.Id); it != Elements.end()) return it->second;
		if (e.Obstacle <= 0.0f) return {};
		ColliderShape s;
		s.Top = e.Height;
		if (e.Kind == "node")
		{
			s.Round = true;
			s.Size = glm::vec2(e.Obstacle);
		}
		else s.Size = e.Footprint;
		return { s };
	}

	std::string LoadColliders(const std::string& path, ColliderSet& out)
	{
		std::ifstream file(path);
		if (!file) return "cannot read " + path;
		std::stringstream text;
		text << file.rdbuf();
		nlohmann::json doc = nlohmann::json::parse(text.str(), nullptr, false);
		if (doc.is_discarded() || !doc.contains("elements") || !doc["elements"].is_object()) return path + ": not a colliders document";
		ColliderSet set;
		std::map<std::string, std::string> like;
		std::string error;
		for (const auto& [id, value] : doc["elements"].items())
		{
			const nlohmann::json* list = &value;
			if (value.is_object())
			{
				if (value.contains("like")) like[id] = value["like"].get<std::string>();
				if (!value.contains("add")) { set.Elements[id]; continue; }
				list = &value["add"];
			}
			if (!list->is_array()) return path + ": " + id + " wants a list of shapes";
			std::vector<ColliderShape>& shapes = set.Elements[id];
			for (const auto& j : *list)
			{
				ColliderShape s;
				if (!ReadShape(j, s, error, id)) return path + ": " + error;
				shapes.push_back(s);
			}
		}
		// "like": the other element's shapes first (one level: a phase over the one before)
		for (const auto& [id, base] : like)
		{
			const auto it = set.Elements.find(base);
			if (it == set.Elements.end() || like.count(base)) return path + ": " + id + " is like " + base + ", which has no shapes of its own";
			std::vector<ColliderShape> shapes = it->second;
			shapes.insert(shapes.end(), set.Elements[id].begin(), set.Elements[id].end());
			set.Elements[id] = std::move(shapes);
		}
		out = std::move(set);
		return {};
	}

	void AddElementSolids(const std::vector<ColliderShape>& shapes, glm::vec3 base, float yawDegrees, float scale, std::vector<GB::SolidObstacle>& out, float topScale)
	{
		const float yaw = glm::radians(yawDegrees);
		const glm::vec2 ax(std::cos(yaw), -std::sin(yaw)), az(std::sin(yaw), std::cos(yaw));   // world (x, z) of the element's x and z
		for (const ColliderShape& s : shapes)
		{
			GB::SolidObstacle o;
			o.Round = s.Round;
			o.Center = glm::vec2(base.x, base.z) + (ax * s.At.x + az * s.At.y) * scale;
			o.HalfSize = s.Round ? glm::vec2(s.Size.x * scale) : 0.5f * s.Size * scale;
			o.Yaw = yaw + glm::radians(s.Yaw);
			o.Bottom = base.y + s.Bottom * scale;
			o.Top = base.y + std::max(s.Bottom, s.Top * topScale) * scale;
			if (o.Top - o.Bottom > 1e-3f) out.push_back(o);
		}
	}

	std::vector<glm::vec3> ChuteLinePoints(const Content& content, const Hands::ChuteDef& c, glm::vec2 siteAt, float siteYawDegrees, const glm::vec2* pileAt,
		const std::function<float(float, float)>& ground)
	{
		std::vector<glm::vec3> line;
		auto groundAt = [&](glm::vec2 q) { return ground(q.x, q.y); };
		const float siteYaw = glm::radians(siteYawDegrees);
		const glm::vec2 mouth = siteAt + glm::vec2(std::sin(siteYaw), std::cos(siteYaw)) * 1.2f;   // the element's local +Z in world X, Z
		if (const auto own = content.Island.ChuteLines.find(c.Element); own != content.Island.ChuteLines.end())
		{
			// T2, T3 (island.json chutes): from over its mouth down its line to the dock at an even fall, a point every 2 m; never under the
			// ground, and over a path high enough to walk under (a bridge, mapa-isla-v3.md 5)
			std::vector<glm::vec2> pts;
			pts.push_back(mouth);
			for (size_t i = 1; i < own->second.size(); ++i) pts.push_back(PlanToWorld(own->second[i]));
			float total = 0.0f;
			for (size_t i = 1; i < pts.size(); ++i) total += glm::length(pts[i] - pts[i - 1]);
			const float top = groundAt(pts.front()) + 0.9f, bottom = groundAt(pts.back()) + 0.6f;
			const auto overPath = [&](glm::vec2 q, float margin)
			{
				const glm::vec2 plan = WorldToPlan(q.x, q.y);
				for (const Path& path : content.Island.Paths)
					for (size_t i = 1; i < path.Points.size(); ++i)
					{
						const glm::vec2 a = path.Points[i - 1].At, ab = path.Points[i].At - a;
						const float t = std::clamp(glm::dot(plan - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
						if (glm::length(plan - (a + ab * t)) < 0.5f * content.Island.WidthOf(path) + margin) return true;
					}
				return false;
			};
			constexpr float kLanding = 7.0f;   // its last metres come down to the box beside a path, unless it lies over it
			float walked = 0.0f;
			for (size_t i = 1; i < pts.size(); ++i)
			{
				const float seg = glm::length(pts[i] - pts[i - 1]);
				const int n = std::max(1, static_cast<int>(seg / 2.0f));
				for (int k = (i == 1 ? 0 : 1); k <= n; ++k)
				{
					const float f = static_cast<float>(k) / static_cast<float>(n);
					const glm::vec2 q = pts[i - 1] + (pts[i] - pts[i - 1]) * f;
					const float straight = top + (bottom - top) * (walked + seg * f) / std::max(total, 0.01f);
					const float lowest = groundAt(q) + (overPath(q, total - walked - seg * f > kLanding ? 1.0f : 0.54f) ? 2.3f : 0.45f);
					line.push_back({ q.x, std::max(straight, lowest), q.y });
				}
				walked += seg;
			}
			for (size_t i = line.size(); i-- > 1;) line[i - 1].y = std::max(line[i - 1].y, line[i].y + 0.02f);   // it never climbs: nothing would slide up it
			return line;
		}
		if (!pileAt) return line;
		const glm::vec2 end = *pileAt + glm::normalize(siteAt - *pileAt) * 1.2f;
		const float bottom = groundAt(end) + 0.6f;
		// a straight ramp on trestles (plan-bucle-base B): from over the mouth down to over its end, never under the ground
		const glm::vec2 a = mouth, b = end;
		const float top = groundAt(a) + 0.9f;
		const int n = std::max(2, static_cast<int>(glm::length(b - a) / 2.0f));
		bool bent = false;
		for (int i = 0; i <= n; ++i)
		{
			const float t = static_cast<float>(i) / static_cast<float>(n);
			const glm::vec2 q = a + (b - a) * t;
			const float straight = top + (bottom - top) * t, lowest = groundAt(q) + 0.45f;
			bent |= i > 0 && i < n && lowest > straight;
			line.push_back({ q.x, std::max(straight, lowest), q.y });
		}
		// a ramp the ground never lifts is one piece, stretched from end to end: no joints between pieces (plan-isla-referencia 1d)
		if (!bent) line = { line.front(), line.back() };
		return line;
	}

	void AddChuteSolids(const std::vector<glm::vec3>& line, const std::function<float(float, float)>& ground, std::vector<GB::SolidObstacle>& out)
	{
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const glm::vec3 a = line[i], b = line[i + 1], d = b - a;
			AddTrough(a, b, 0.54f, 0.5f, out);   // inc_chute_run: 1.08 m wide, 0.5 m deep
			// the trestles as the game draws them (IncrementalApp AddChuteLine): about every 1.6 m, from the ground up to the trough
			const float length = glm::length(glm::vec2(d.x, d.z));
			const int legs = std::max(1, static_cast<int>(length / 1.6f));
			for (int k = 1; k <= legs; ++k)
			{
				const float f = static_cast<float>(k) / static_cast<float>(legs + 1);
				const glm::vec3 c = a + d * f;
				const float g = ground(c.x, c.z), under = c.y - g - kTrestleUnder;
				if (under < 0.35f) continue;
				AddTrestle({ c.x, g, c.z }, under, std::atan2(d.x, d.z) + kHalfPi, out);
			}
		}
	}

	void AddFlumeSolids(const FlumeRun& run, std::vector<GB::SolidObstacle>& out)
	{
		for (size_t i = 0; i + 1 < run.Line.size(); ++i) AddTrough(run.Line[i], run.Line[i + 1], 0.48f, 0.44f, out);   // inc_flume_run: ribs 0.96 wide
		for (const FlumeRun::Leg& leg : run.Legs) AddTrestle(leg.Base, leg.Height, leg.Yaw, out);
	}

	void AddScenerySolids(const Content& content, const std::vector<Placement>& placements, const ColliderSet& colliders, const std::function<float(float, float)>& ground,
		std::vector<GB::SolidObstacle>& out)
	{
		const Hands& hand = content.Hand;
		const Economy& econ = content.Econ;
		for (const Placement& p : placements)
		{
			const Element* e = content.FindElement(p.Element);
			if (!e || !p.Hito.empty() || hand.FindNode(p.Element) || hand.FindFurniture(p.Element)) continue;
			if (e->Site && p.Element != hand.BotHome) continue;
			if (p.Element == hand.LogPile || p.Element == hand.PlankPile || p.Element == hand.BedElement || p.Element == econ.SaleElement || p.Element == econ.PostElement || econ.FindStall(p.Element)) continue;
			if (std::any_of(econ.Goals.begin(), econ.Goals.end(), [&](const Goal& g) { return g.Unlocks == p.Element || g.Replaces == p.Element; })) continue;
			AddElementSolids(colliders.Of(*e), { p.X, StandHeight(*e, { p.X, p.Z }, p.Yaw, p.Scale, ground), p.Z }, p.Yaw, p.Scale, out);
		}
	}

	void CollectWorldSolids(const WorldSolidsInput& in, std::vector<GB::SolidObstacle>& out)
	{
		if (!in.Data || !in.Loop || !in.Colliders || !in.Ground) return;
		const Content& content = *in.Data;
		const Game& game = *in.Loop;
		const Hands& hand = content.Hand;
		const Economy& econ = content.Econ;
		auto groundAt = [&](glm::vec2 q) { return in.Ground(q.x, q.y); };
		auto unlocked = [&](const std::string& element) { for (const Goal& g : econ.Goals) if (g.Unlocks == element) return true; return false; };
		auto replacedBy = [&](const std::string& element) -> const Goal* { for (const Goal& g : econ.Goals) if (g.Replaces == element) return &g; return nullptr; };
		// a built element a later goal's building, also built, has replaced on its spot (the house's F1 once F2 is built)
		auto replacedNow = [&](const std::string& element) { for (const Goal& g : econ.Goals) if (g.Replaces == element && game.Built(g.Id)) return true; return false; };

		// the placements, as the game sorts them (IncrementalApp BuildElements): the loop's own (nodes, sites, piles, what a goal replaces),
		// a pass's pieces, the works no goal builds yet (only their stakes), and the scenery
		if (in.Placements)
			for (const Placement& p : *in.Placements)
			{
				const Element* e = content.FindElement(p.Element);
				if (!e || hand.FindNode(p.Element) || hand.FindFurniture(p.Element)) continue;   // nodes and the house's furniture: from the loop, below
				const std::vector<ColliderShape> shapes = in.Colliders->Of(*e);
				if (shapes.empty()) continue;
				const glm::vec3 base(p.X, StandHeight(*e, { p.X, p.Z }, p.Yaw, p.Scale, in.Ground), p.Z);
				if (!p.Hito.empty() && p.Element != "hito_pillar")
				{
					// a pass's rubble stands until its hito's work is done, or until the goal that opens it is built (the house's F2: the vega)
					const int hito = game.HitoIndex(p.Hito);
					const bool open = hito >= 0 ? game.Hitos[static_cast<size_t>(hito)].Open : game.Built(p.Hito);
					if (!open) AddElementSolids(shapes, base, p.Yaw, p.Scale, out);
					continue;
				}
				const bool isPile = p.Element == "log_pile" || p.Element == "plank_pile";
				const bool interactive = isPile || p.Element == econ.SaleElement || econ.FindStall(p.Element) || unlocked(p.Element) || replacedBy(p.Element);
				if (e->Site && !interactive && p.Element != hand.BotHome && p.Element != hand.BedElement) continue;   // only its stakes
				if (interactive)
				{
					if (isPile)
					{
						const float fill = in.PileFill ? std::clamp(in.PileFill(p.Element), 0.0f, 1.0f) : 1.0f;
						AddElementSolids(shapes, base, p.Yaw, p.Scale, out, fill);
					}
					else if (econ.FindStall(p.Element)) { if (game.StallOpen(p.Element)) AddElementSolids(shapes, base, p.Yaw, p.Scale, out); }
					else if (p.Element == econ.SaleElement) AddElementSolids(shapes, base, p.Yaw, p.Scale, out);
					else if (!unlocked(p.Element))
					{
						// an element a goal replaces (the ruin of the house) stands until that goal is built
						if (const Goal* g = replacedBy(p.Element); g && !game.Built(g->Id)) AddElementSolids(shapes, base, p.Yaw, p.Scale, out);
					}
					continue;   // a goal's building: its site, below
				}
				AddElementSolids(shapes, base, p.Yaw, p.Scale, out);
			}

		// the goals' buildings once built, the phase that stands (not the one a later phase replaced)
		for (const SiteInstance& s : game.Sites)
			if (s.Built && s.Def && !replacedNow(s.Def->Id))
				AddElementSolids(in.Colliders->Of(*s.Def), { s.At.x, groundAt(s.At), s.At.y }, s.Yaw, 1.0f, out);

		// the automatons' small chargers by the works (economy.json bots posts), once bought
		if (const Element* post = content.FindElement(econ.PostElement))
			for (const PostInstance& p : game.Posts)
				if (p.Built) AddElementSolids(in.Colliders->Of(*post), { p.At.x, groundAt(p.At), p.At.y }, glm::degrees(p.Yaw), 1.0f, out);

		// the house's big furniture once it stands at its spot (the chest, the table): only the pieces colliders.json names (a rug is walked on)
		for (const Hands::Furniture& f : hand.FurnitureList)
		{
			const Element* e = content.FindElement(f.Id);
			glm::vec2 at;
			float yaw = 0.0f;
			if (e && in.Colliders->Listed(f.Id) && game.FurnitureShown(f.Id) && game.FurnitureSpot(f.Id, at, yaw))
				AddElementSolids(in.Colliders->Of(*e), { at.x, groundAt(at), at.y }, yaw, 1.0f, out);
		}

		// the standing and young trees, the veins, the rocks
		for (const NodeInstance& n : game.Nodes)
		{
			if (n.State != NodeState::Standing && n.State != NodeState::Young) continue;
			if (const Element* e = content.FindElement(n.Element))
				AddElementSolids(in.Colliders->Of(*e), { n.At.x, groundAt(n.At), n.At.y }, n.Yaw, n.Scale, out);
		}

		// the chutes' lines and their trestles, once built
		for (const Hands::ChuteDef& c : hand.Chutes)
		{
			const SiteInstance* site = nullptr;
			for (const SiteInstance& s : game.Sites) if (s.Def && s.Def->Id == c.Element) site = &s;
			if (!site || !site->Built) continue;
			AddChuteSolids(ChuteLinePoints(content, c, site->At, site->Yaw, &game.LogPileAt, in.Ground), in.Ground, out);
		}
		// the log flume, once its mouth is built
		if (in.Flume && !hand.Flume.Element.empty())
			for (const SiteInstance& s : game.Sites)
				if (s.Def && s.Def->Id == hand.Flume.Element && s.Built) AddFlumeSolids(*in.Flume, out);
	}
}
