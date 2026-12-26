// La isla que se hace sola (branch `incremental`): the player's feet, walked by a script without a window on the real island (bugs of the
// playtest of 2026-12-22: the terraces' cliffs were climbed step by step, the house, the station, the chutes and the stall were walked
// through). With every goal built and every hito open (the most solids, no rubble), the engine's controller with the game's body (Colliders.h
// PlayerBody) and the game's solids (CollectWorldSolids):
//   - walks every path of island.json from end to end, both ways, and gets to the other end;
//   - pushes against ten cliffs of the terraces, straight on foot, jumping, and slanted, and never gets up them (nor trembles at the wall):
//     at most one jump's step (hands.json controller jumpStepHeight) over the foot of the cliff, never hop by hop;
//   - on a ledge of its own (a ground step): walks up 0.5 m, jumps up 1.0 m (running and from against the wall) and lands on top, and
//     never gets up 1.5 m; the rubble of the closed passes and the closed caves' mouths are not jumped over;
//   - from the open side of each pass and cave, along its path and beside it, walking, running and jumping toward the closed zone and past
//     each end of the heap: never into the closed zone (the pass walls pretil_paso_* of isla_v3.py); once open, walked and Nav-routed through;
//   - bumps into the house's walls, the automatons' station, the sawmill's stall and a chute's trestles without going through, goes in by
//     the house's door to the bed, and walks under the plank chute where it bridges a path;
//   - the house's built phase replaces the collision of the one before; every shape of colliders.json lies inside its element's footprint.
//
//     GBRenderTests incremental_walk [content dir]
#include "Look.h"
#include "Colliders.h"
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Nav.h"
#include "GB/Game/CharacterController.h"
#include <optional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace GB::Incremental;

namespace
{
	int g_Failures = 0;

	void Expect(bool ok, const std::string& what)
	{
		if (!ok)
		{
			++g_Failures;
			std::printf("FAIL: %s\n", what.c_str());
		}
	}

	constexpr float kDt = 1.0f / 60.0f;

	template <class Ground>
	glm::vec2 Gradient2(const Ground& ground, glm::vec2 p)
	{
		constexpr float e = 0.25f;
		return { (ground(p.x + e, p.y) - ground(p.x - e, p.y)) / (2.0f * e), (ground(p.x, p.y + e) - ground(p.x, p.y - e)) / (2.0f * e) };
	}

	// how far the body at p (feet at `feet`) is inside a solid it meets (0: clear)
	float Penetration(const GB::CharacterWorld& w, glm::vec2 p, float feet, const GB::CharacterConfig& c)
	{
		float worst = 0.0f;
		for (const GB::SolidObstacle& s : w.Solids)
		{
			if (!(s.Top > feet + (c.SolidStepHeight >= 0.0f ? c.SolidStepHeight : c.StepHeight) && s.Bottom < feet + c.BodyHeight)) continue;
			float d = 0.0f;
			if (s.Round) d = glm::distance(p, s.Center) - s.HalfSize.x;
			else
			{
				const glm::vec2 ax(std::cos(s.Yaw), -std::sin(s.Yaw)), az(std::sin(s.Yaw), std::cos(s.Yaw));
				const glm::vec2 rel = p - s.Center, local(glm::dot(rel, ax), glm::dot(rel, az));
				const glm::vec2 q = glm::abs(local) - s.HalfSize;
				d = glm::length(glm::max(q, glm::vec2(0.0f))) + std::min(std::max(q.x, q.y), 0.0f);
			}
			worst = std::max(worst, c.Radius - d);
		}
		return worst;
	}

	// one frame toward a world direction (x, z) as the game does (the camera looks along it, W held)
	void StepToward(GB::CharacterController& pc, const GB::CharacterWorld& w, glm::vec2 dir, bool run = false, bool jump = false)
	{
		GB::CharacterInput in;
		if (glm::length(dir) > 1e-5f)
		{
			dir = glm::normalize(dir);
			in.Move = { 0.0f, 1.0f };
			in.CameraYaw = std::atan2(-dir.x, -dir.y);   // forward = (-sin yaw, -cos yaw)
		}
		in.Run = run;
		in.Jump = jump;
		pc.Step(in, w, kDt);
	}

	struct Polyline
	{
		std::vector<glm::vec2> P;
		float Length() const { float l = 0.0f; for (size_t i = 1; i < P.size(); ++i) l += glm::distance(P[i - 1], P[i]); return l; }
		// the distance along it of the point nearest q
		float Project(glm::vec2 q) const
		{
			float best = 1e9f, at = 0.0f, walked = 0.0f;
			for (size_t i = 1; i < P.size(); ++i)
			{
				const glm::vec2 a = P[i - 1], ab = P[i] - a;
				const float l = glm::length(ab), t = std::clamp(glm::dot(q - a, ab) / std::max(l * l, 1e-6f), 0.0f, 1.0f);
				const float d = glm::distance(q, a + ab * t);
				if (d < best) { best = d; at = walked + t * l; }
				walked += l;
			}
			return at;
		}
		glm::vec2 At(float s) const
		{
			for (size_t i = 1; i < P.size(); ++i)
			{
				const float l = glm::distance(P[i - 1], P[i]);
				if (s <= l || i + 1 == P.size()) return P[i - 1] + (P[i] - P[i - 1]) * std::clamp(s / std::max(l, 1e-6f), 0.0f, 1.0f);
				s -= l;
			}
			return P.back();
		}
	};

	// Follows a polyline (pure pursuit 1.5 m ahead) until within `arrive` of its end; the worst penetration into a solid on the way.
	struct Walk { bool Arrived = false; glm::vec2 End{ 0.0f }; float Left = 0.0f, Seconds = 0.0f, Penetration = 0.0f; };
	Walk Follow(GB::CharacterController& pc, const GB::CharacterWorld& w, const Polyline& line, float arrive = 0.8f)
	{
		Walk r;
		const float length = line.Length(), timeout = length / 1.5f + 15.0f;
		pc.SetPosition(w, line.P.front().x, line.P.front().y, 0.0f);
		for (float t = 0.0f; t < timeout; t += kDt)
		{
			const glm::vec2 at(pc.GetPosition().x, pc.GetPosition().z);
			if (glm::distance(at, line.P.back()) < arrive) { r.Arrived = true; break; }
			const float s = line.Project(at);
			StepToward(pc, w, line.At(std::min(s + 1.5f, length)) - at);
			r.Penetration = std::max(r.Penetration, Penetration(w, { pc.GetPosition().x, pc.GetPosition().z }, pc.GetPosition().y, pc.Config));
			r.Seconds = t;
		}
		r.End = { pc.GetPosition().x, pc.GetPosition().z };
		r.Left = glm::distance(r.End, line.P.back());
		return r;
	}

	const GB::SolidObstacle* NearestSolid(const GB::CharacterWorld& w, glm::vec2 p)
	{
		const GB::SolidObstacle* best = nullptr;
		float bestD = 1e9f;
		for (const GB::SolidObstacle& s : w.Solids)
			if (const float d = glm::distance(p, s.Center); d < bestD) { bestD = d; best = &s; }
		return best;
	}

	glm::vec2 Local(glm::vec2 base, float yawDeg, glm::vec2 local)
	{
		const float y = glm::radians(yawDeg);
		return base + glm::vec2(std::cos(y), -std::sin(y)) * local.x + glm::vec2(std::sin(y), std::cos(y)) * local.y;
	}
	glm::vec2 ToLocal(glm::vec2 base, float yawDeg, glm::vec2 world)
	{
		const float y = glm::radians(yawDeg);
		const glm::vec2 rel = world - base;
		return { glm::dot(rel, glm::vec2(std::cos(y), -std::sin(y))), glm::dot(rel, glm::vec2(std::sin(y), std::cos(y))) };
	}

	// pushes from `from` toward `toward` for `seconds`; the worst penetration, the highest the feet got and where it ended
	struct Push { glm::vec2 End{ 0.0f }; float Penetration = 0.0f, Highest = -1e9f, Tremble = 0.0f, Closest = 1e9f, Stable = -1e9f; };
	Push PushToward(GB::CharacterController& pc, const GB::CharacterWorld& w, glm::vec2 from, glm::vec2 toward, float seconds, bool jump = false, bool run = false,
		glm::vec2 watch = glm::vec2(1e9f))
	{
		Push r;
		pc.SetPosition(w, from.x, from.y, 0.0f);
		glm::vec2 last(0.0f), heading(0.0f);
		bool started = false;
		int frame = 0;
		for (float t = 0.0f; t < seconds; t += kDt, ++frame)
		{
			const glm::vec2 at(pc.GetPosition().x, pc.GetPosition().z);
			StepToward(pc, w, toward - at, run, jump && (frame / 10) % 2 == 0);   // jumping: the key pressed again every third of a second
			const glm::vec3 p = pc.GetPosition();
			r.Penetration = std::max(r.Penetration, Penetration(w, { p.x, p.z }, p.y, pc.Config));
			r.Highest = std::max(r.Highest, w.GroundHeight(p.x, p.z));
			r.Stable = std::max(r.Stable, pc.GetStableGround());
			r.Closest = std::min(r.Closest, glm::distance(glm::vec2(p.x, p.z), watch));
			if (t > seconds - 1.0f)
			{
				const glm::vec2 q(p.x, p.z);
				if (!started) { last = q; started = true; }
				// back and forth over the last second: each frame's move back against the way the last move went (a slide along a wall,
				// even round its curve, goes on the same way; a tremble turns back)
				const glm::vec2 d = q - last;
				if (glm::length(heading) > 0.5f) r.Tremble += std::max(0.0f, -glm::dot(d, heading));
				if (glm::length(d) > 1e-4f) heading = glm::normalize(d);
				last = q;
			}
		}
		r.End = { pc.GetPosition().x, pc.GetPosition().z };
		return r;
	}
}

int GBTest_incremental_walk(int argc, char** argv)
{
	const bool ragged = argc > 1 && std::string(argv[1]) == "ragged";   // (the ground of the game's look; without it, the bare island's)
	const std::string dir = argc > 1 && !ragged ? argv[1] : DefaultContentDir();
	Content content;
	if (const std::string error = content.Load(dir); !error.empty())
	{
		std::printf("FAIL: the content does not load: %s\n", error.c_str());
		return 1;
	}
	Look look;
	std::optional<IslandDesc> own;   // the island as island.json draws it, when a look has changed the ground
	if (ragged)
	{
		own = content.Island;
		if (const std::string error = LoadLook(dir, "real", look); !error.empty()) { std::printf("FAIL: %s\n", error.c_str()); return 1; }
		ApplyLookGround(look, content);
	}
	ColliderSet colliders;
	if (const std::string error = LoadColliders(dir + "/colliders.json", colliders); !error.empty())
	{
		std::printf("FAIL: colliders.json: %s\n", error.c_str());
		return 1;
	}
	if (ragged) ApplyLookSolids(look, colliders);
	const IslandDesc& is = content.Island;
	const IslandGround island = BuildIslandGround(is);
	const auto ground = [&](float x, float z) { return island.TerrainPtr->GetHeight(x, z); };
	std::vector<Placement> placements = content.Layout;
	{
		const std::vector<Placement> features = FeaturePlacements(content, ground);
		placements.insert(placements.end(), features.begin(), features.end());
	}
	const FlumeRun flume = BuildFlumeRun(content, ground);

	// ---- the shapes: each inside its element's footprint, and the table of what collides
	{
		std::map<std::string, int> placed;
		for (const Placement& p : placements) ++placed[p.Element];
		std::printf("colliders: element  placed  shapes  source\n");
		for (const auto& [id, e] : content.Elements)
		{
			const std::vector<ColliderShape> shapes = colliders.Of(e);
			for (const ColliderShape& s : shapes)
			{
				if (!colliders.Listed(id) || look.ElementSolids.count(id)) continue;   // (the defaults are the old obstacle radius)
				const glm::vec2 half = s.Round ? glm::vec2(s.Size.x) : 0.5f * s.Size;
				const float yaw = glm::radians(s.Yaw);
				const glm::vec2 reach = s.Round ? half : glm::vec2(std::fabs(std::cos(yaw)) * half.x + std::fabs(std::sin(yaw)) * half.y, std::fabs(std::sin(yaw)) * half.x + std::fabs(std::cos(yaw)) * half.y);
				const glm::vec2 far = glm::abs(s.At) + reach, limit = 0.5f * e.Footprint + glm::vec2(0.15f);
				Expect(far.x <= limit.x && far.y <= limit.y, id + ": a shape of colliders.json reaches out of the footprint");
				Expect(s.Top <= std::max(e.Height, 0.5f) * 1.25f + 0.5f, id + ": a shape far taller than the element");
			}
			if (placed[id] > 0 || colliders.Listed(id))
				std::printf("  %-16s %3d  %2zu  %s\n", id.c_str(), placed[id], shapes.size(), colliders.Listed(id) ? "colliders.json" : shapes.empty() ? "none (walkable)" : e.Kind == "node" ? "circle of its obstacle" : "box of its footprint");
		}
		for (const auto& [id, shapes] : colliders.Elements) Expect(content.FindElement(id) != nullptr, "colliders.json names " + id + ", not an element");
	}

	auto solidsOf = [&](const Game& g)
	{
		WorldSolidsInput in;
		in.Data = &content;
		in.Loop = &g;
		in.Colliders = &colliders;
		in.Placements = &placements;
		in.Flume = &flume;
		in.Ground = ground;
		std::vector<GB::SolidObstacle> out;
		CollectWorldSolids(in, out);
		return out;
	};

	// ---- the house's phases: only the one that stands collides
	{
		Game g;
		g.Start(content, placements);
		const SiteInstance* f1 = nullptr;
		for (const SiteInstance& s : g.Sites) if (s.Def->Id == "house_f1") f1 = &s;
		Expect(f1 != nullptr, "the house's F1 has a site");
		if (f1)
		{
			const glm::vec2 house = f1->At;
			auto near = [&](const std::vector<GB::SolidObstacle>& solids)
			{
				int n = 0;
				for (const GB::SolidObstacle& s : solids) n += glm::distance(s.Center, house) < 7.5f;
				return n;
			};
			const int bed = static_cast<int>(colliders.Of(*content.FindElement("bed")).size());
			// the furniture that stands and colliders.json names collides too (the F3 shed's free board once F3 stands)
			auto furniture = [&]
			{
				int n = 0;
				for (const Hands::Furniture& f : content.Hand.FurnitureList)
					if (colliders.Listed(f.Id) && g.FurnitureShown(f.Id)) n += static_cast<int>(colliders.Of(*content.FindElement(f.Id)).size());
				return n;
			};
			const int f0 = near(solidsOf(g)) - furniture();
			for (SiteInstance& s : g.Sites) if (s.Target->Id == "house1") s.Built = true;
			const int p1 = near(solidsOf(g)) - furniture();
			for (SiteInstance& s : g.Sites) if (s.Target->Id == "house2") s.Built = true;
			const int p2 = near(solidsOf(g)) - furniture();
			for (SiteInstance& s : g.Sites) if (s.Target->Id == "house3" || s.Target->Id == "house4" || s.Target->Id == "house5") s.Built = true;
			const int p5 = near(solidsOf(g)) - furniture();
			auto count = [&](const char* id) { return static_cast<int>(colliders.Of(*content.FindElement(id)).size()) + bed; };
			std::printf("house: shapes near it with the ruin %d, F1 %d, F2 %d, F5 %d (bed %d)\n", f0, p1, p2, p5, bed);
			Expect(f0 == count("house_f0") && p1 == count("house_f1") && p2 == count("house_f2") && p5 == count("house_f5"),
				"the house collides as its standing phase only: the ruin, then F1, F2, F5 (each replaces the one before)");
		}
	}

	// ---- the island with everything built and open
	Game g;
	g.Start(content, placements);
	for (SiteInstance& s : g.Sites) { s.Built = true; s.Delivered = s.Target->Amount; }
	for (HitoInstance& h : g.Hitos) h.Paid = h.Open = true;
	for (PostInstance& p : g.Posts) p.Built = true;
	for (const Hands::Furniture& f : content.Hand.FurnitureList) g.Furniture.insert(f.Id);   // the house full (the chest stands; the way to the bed stays free)
	GB::CharacterWorld world = GB::MakeTerrainCharacterWorld(*island.TerrainPtr);
	if (ragged) AddDecks(look, world);
	CloseCliffCoasts(world, is);
	// (a look's own pieces stand in the way too, at every closed gate: the mine's gallery is a picture nobody walks into)
	std::vector<GB::SolidObstacle> lookSolids;
	if (ragged) AddDecorSolids(look, PlaceDecor(look, *island.TerrainPtr, is, [](float, float) { return false; }), [](const std::string&) { return true; }, lookSolids);
	auto allSolidsOf = [&](const Game& of)
	{
		std::vector<GB::SolidObstacle> all = solidsOf(of);
		all.insert(all.end(), lookSolids.begin(), lookSolids.end());
		return all;
	};
	world.Solids = allSolidsOf(g);   // (the look's rocks, walls and trunks too: every path is walked past them)
	{
		const GB::Heightmap& hm = island.TerrainPtr->GetHeightmap();
		world.BoundsMin = hm.GetMin() + glm::vec2(2.0f);
		world.BoundsMax = hm.GetMax() - glm::vec2(2.0f);
	}
	GB::CharacterController pc;
	PlayerBody(pc.Config, content.Hand.Controller);
	const Hands::ControllerDef& climb = content.Hand.Controller;
	std::printf("controller (hands.json): step %.2f m, jump step %.2f m, max slope %.2f (%.0f degrees), jump speed %.2f m/s (feet up %.2f m)\n", climb.StepHeight,
		climb.JumpStepHeight, climb.MaxSlope, glm::degrees(std::atan(climb.MaxSlope)), climb.JumpSpeed, climb.JumpSpeed * climb.JumpSpeed / (2.0f * pc.Config.Gravity));
	pc.Config.WalkSpeed = 4.6f;
	pc.Config.RunSpeed = 7.6f;
	std::printf("world: %zu solids\n", world.Solids.size());

	// ---- a look's house: from the head of the stairs over its porch to the middle of its floor, and out again, past the look's own solids
	if (ragged)
	{
		GB::CharacterWorld home = world;
		home.Solids = allSolidsOf(g);
		glm::vec2 house(0.0f);
		for (const Placement& p : placements) if (p.Element == "house_f2") house = WorldToPlan(p.X, p.Z);
		Polyline in, out;
		for (const glm::vec2 q : { glm::vec2(-9.7f, 3.0f), glm::vec2(-6.9f, 1.0f), glm::vec2(-6.4f, -2.6f), glm::vec2(-5.6f, -4.5f), glm::vec2(-0.5f, -4.6f), glm::vec2(-0.5f, -1.6f) }) in.P.push_back(PlanToWorld(house + q));
		out.P.assign(in.P.rbegin(), in.P.rend());
		for (const Polyline* way : { &in, &out })
		{
			const Walk w = Follow(pc, home, *way);
			const glm::vec2 end = WorldToPlan(w.End.x, w.End.y);
			std::printf("the look's house, %s: ended at plan %.1f, %.1f (%.2f m left, %.1f s)\n", way == &in ? "in" : "out", end.x, end.y, w.Left, w.Seconds);
			Expect(w.Arrived, "the look's house can be walked into and out of");
		}
	}

	// ---- the holes: the ledge at the foot of the eastern cliffs where the director was shut in (2026-12-26) has no way out, and what is walked has
	{
		const auto gate = [](const std::string&) { return true; };
		Expect(!WayOut(world, pc.Config, is, { 59.248f, -97.5986f }, gate), "the ledge under the eastern cliffs has no way out: who falls there is brought back");
		Expect(WayOut(world, pc.Config, is, PlanToWorld({ is.SpawnX, is.SpawnY }), gate), "the beach has a way out");
		int shut = 0;
		for (const GB::Incremental::Placement& p : placements)
			if (p.Element == "pine" || p.Element == "pine_big")
				if (!WayOut(world, pc.Config, is, { p.X, p.Z + 1.2f }, gate)) { ++shut; const glm::vec2 q = WorldToPlan(p.X, p.Z); std::printf("  no way out beside the %s at plan (%.1f, %.1f)\n", p.Element.c_str(), q.x, q.y); }
		Expect(shut == 0, "every pine that can be felled is reached from a path");
	}

	// ---- every path, both ways
	{
		int walked = 0;
		float worstPen = 0.0f;
		for (const Path& path : is.Paths)
		{
			Polyline line;
			for (const PathPoint& q : path.Points) line.P.push_back(PlanToWorld(q.At));
			for (int way = 0; way < 2; ++way)
			{
				Polyline l = line;
				if (way == 1) std::reverse(l.P.begin(), l.P.end());
				const Walk r = Follow(pc, world, l);
				worstPen = std::max(worstPen, r.Penetration);
				walked += r.Arrived;
				if (!r.Arrived)
				{
					const GB::SolidObstacle* s = NearestSolid(world, r.End);
					const glm::vec2 plan = WorldToPlan(r.End.x, r.End.y);
					const float lv = island.TerrainPtr->GetWaterLevelAt(r.End.x, r.End.y);
					std::printf("  path %s %s: stuck at plan (%.1f, %.1f), %.1f m short; ground %.2f, water %.2f, slope %.2f; nearest solid %.1f m away (%s %.2f x %.2f, y %.2f..%.2f)\n",
						path.Id.c_str(), way ? "backward" : "forward", plan.x, plan.y, r.Left, ground(r.End.x, r.End.y), lv, glm::length(Gradient2(ground, r.End)),
						s ? glm::distance(s->Center, r.End) : -1.0f, s && s->Round ? "circle" : "box", s ? s->HalfSize.x : 0.0f, s ? s->HalfSize.y : 0.0f, s ? s->Bottom : 0.0f, s ? s->Top : 0.0f);
				}
			}
		}
		std::printf("paths: %d of %zu walks (each path both ways) reached the end; worst overlap with a solid %.3f m\n", walked, 2 * is.Paths.size(), worstPen);
		Expect(walked == static_cast<int>(2 * is.Paths.size()), "every path of island.json is walked to its end, both ways");
		Expect(worstPen < 0.03f, "walking the paths, the body never goes into a solid");
	}
	world.Solids = solidsOf(g);   // (from here on, the walls of the game itself, pushed at from open ground)

	// ---- ten cliffs of the terraces: found on their rims where the step between them and the ground round them is 1.5 m or more, well off
	// the paths and the solids; pushed against on foot, jumping, and slanted
	{
		struct Cliff { std::string Zone; glm::vec2 Low{ 0.0f }, High{ 0.0f }; float Rise = 0.0f; };
		std::vector<Cliff> cliffs;
		std::map<std::string, int> perZone;
		auto clearOfSolids = [&](glm::vec2 p) { for (const GB::SolidObstacle& s : world.Solids) if (glm::distance(p, s.Center) < std::max(s.HalfSize.x, s.HalfSize.y) + 2.0f) return false; return true; };
		auto dry = [&](glm::vec2 p) { const float lv = island.TerrainPtr->GetWaterLevelAt(p.x, p.y); return lv <= -1e8f || lv - ground(p.x, p.y) < 0.2f; };
		for (const Zone& z : is.Zones)
		{
			if (!z.Rect || z.Id.rfind("rellano", 0) == 0 || z.Id.rfind("pretil", 0) == 0) continue;   // (the walls on the tops: incremental_data walks them)
			const float rot = glm::radians(z.Rotation);
			const glm::vec2 ux(std::cos(rot), std::sin(rot)), uy(-std::sin(rot), std::cos(rot));
			for (int side = 0; side < 4; ++side)
				for (float f = -0.75f; f <= 0.76f; f += 0.25f)
				{
					if (perZone[z.Id] >= 3) break;
					const glm::vec2 n = side == 0 ? ux : side == 1 ? -ux : side == 2 ? uy : -uy;
					const glm::vec2 along = side < 2 ? uy * (f * z.Radii.y) : ux * (f * z.Radii.x);
					const glm::vec2 edge = z.Center + n * (side < 2 ? z.Radii.x : z.Radii.y) + along;
					const glm::vec2 in = edge - n * 1.5f, out = edge + n * (z.Edge + 1.5f);
					const glm::vec2 wi = PlanToWorld(in), wo = PlanToWorld(out);
					const float rise = ground(wi.x, wi.y) - ground(wo.x, wo.y);
					if (std::fabs(rise) < 1.5f) continue;
					// (a look's crag over ground that was open: no wall of a terrace, and climbing onto it opens nothing: incremental_data_real walks it)
					if (own && std::fabs(IslandHeight(*own, wi.x, wi.y) - IslandHeight(*own, wo.x, wo.y)) < 1.5f) continue;
					// (the bushy slope between the ruined village and the shelf its way down crosses: a look clears the houses that stood at its foot,
					// and both sides open together, so whoever scrambles up it is where they could already walk)
					const Zone* shelf = is.FindZone("norte");
					if (own && z.Id == "pueblo" && n.y < -0.5f && shelf && shelf->Opens == z.Opens) continue;
					bool clear = true;
					for (float t = -1.0f; t <= 2.01f && clear; t += 0.25f)
						clear = PathInfluence(is, in + (out - in) * t) <= 0.0f && PathInfluence(is, in + (out - in) * t + glm::vec2(n.y, -n.x) * 3.0f) <= 0.0f
							&& PathInfluence(is, in + (out - in) * t - glm::vec2(n.y, -n.x) * 3.0f) <= 0.0f;
					const glm::vec2 lowPlan = rise > 0.0f ? out + n * 1.0f : in - n * 1.0f, highPlan = rise > 0.0f ? in : out;
					const glm::vec2 low = PlanToWorld(lowPlan), high = PlanToWorld(highPlan);
					if (!clear || !dry(low) || !clearOfSolids(low) || !clearOfSolids(high) || glm::length(Gradient2(ground, low)) > 0.5f) continue;
					cliffs.push_back({ z.Id, low, high, std::fabs(rise) });
					++perZone[z.Id];
				}
		}
		int held = 0, slid = 0, steady = 0;
		const size_t tried = cliffs.size();
		for (size_t k = 0; k < tried; ++k)
		{
			const Cliff& c = cliffs[k];
			const float low = ground(c.Low.x, c.Low.y), high = ground(c.High.x, c.High.y);
			const glm::vec2 into = c.High - c.Low, side(-into.y, into.x);
			const Push walk = PushToward(pc, world, c.Low, c.High + into, 5.0f);
			const Push run = PushToward(pc, world, c.Low, c.High + into, 5.0f, false, true);
			const Push jump = PushToward(pc, world, c.Low, c.High + into, 6.0f, true, true);
			const Push slant = PushToward(pc, world, c.Low, c.High + into + side, 4.0f);
			const float top = std::max(std::max(walk.Highest, run.Highest), std::max(jump.Highest, slant.Highest));
			// never on top; the highest ground stood on (the controller's stable ground: the foot of the cliff, never a step up its face) out of
			// a jump's reach of the top, and nothing reached more than a jump's step over it (no height won hop by hop: a cliff of 1.7 m is
			// jumped a metre up its face, not climbed)
			const float stood = std::max(std::max(walk.Stable, run.Stable), std::max(jump.Stable, slant.Stable));
			const bool ok = top < high - 0.3f && stood + climb.JumpStepHeight < high - 0.1f && top <= stood + climb.JumpStepHeight + 0.05f;
			held += ok;
			if (!ok) std::printf("  climbed: %s from plan (%.1f, %.1f) towards (%.1f, %.1f)\n", c.Zone.c_str(), c.Low.x, -c.Low.y, c.High.x, -c.High.y);
			slid += glm::distance(slant.End, c.Low) > 1.0f;
			steady += walk.Tremble < 0.03f && run.Tremble < 0.03f;
			std::printf("  cliff %-9s rise %.1f m (%.1f -> %.1f): highest ground reached %.2f (walk %.2f, run %.2f, jump %.2f, slant %.2f), stood on %.2f; slant moved %.1f m; tremble %.3f / %.3f m\n",
				c.Zone.c_str(), c.Rise, low, high, top, walk.Highest, run.Highest, jump.Highest, slant.Highest, stood, glm::distance(slant.End, c.Low), walk.Tremble, run.Tremble);
		}
		std::printf("cliffs: %zu found, %zu pushed against; %d not climbed, %d slid along slanted, %d steady at the wall\n", cliffs.size(), tried, held, slid, steady);
		for (const Cliff& c : cliffs)
			if (c.Rise <= climb.JumpStepHeight + 0.3f) std::printf("  note: cliff %s rises only %.1f m, within a jump\n", c.Zone.c_str(), c.Rise);
		Expect(tried >= 10, "ten cliffs of the terraces to push against");
		Expect(held == static_cast<int>(tried), "no cliff of a terrace is climbed, walking, running, jumping or slanted");
		Expect(slid >= static_cast<int>(tried) * 7 / 10, "pushed slanted against a cliff, the player slides along it");
		Expect(steady == static_cast<int>(tried), "pushed against a cliff, the player stands still (no trembling)");
	}

	// ---- ledges of its own: a ground step across half a metre (a heightmap cell), walked and jumped at, straight on
	{
		auto ledge = [&](float rise)
		{
			GB::CharacterWorld w;
			w.GroundHeight = [rise](float x, float) { return rise * std::clamp(x / 0.5f, 0.0f, 1.0f); };
			w.BoundsMin = glm::vec2(-50.0f);
			w.BoundsMax = glm::vec2(50.0f);
			return w;
		};
		struct Try { float Rise; bool Jump, Run; float From; bool Up; const char* What; };
		const Try tries[] = {
			{ 0.5f, false, false, -3.0f, true, "a step of 0.5 m is walked up" },
			{ 0.5f, false, true, -3.0f, true, "a step of 0.5 m is run up" },
			{ 1.0f, false, true, -3.0f, false, "a ledge of 1.0 m is not walked up" },
			{ 1.0f, true, true, -3.0f, true, "a ledge of 1.0 m is jumped up running" },
			{ 1.0f, true, false, -3.0f, true, "a ledge of 1.0 m is jumped up walking" },
			{ 1.0f, true, false, -0.35f, true, "a ledge of 1.0 m is jumped up from against it" },
			{ 1.5f, true, true, -3.0f, false, "a ledge of 1.5 m is not jumped up" },
			{ 1.5f, true, false, -0.35f, false, "a ledge of 1.5 m is not jumped up from against it" },
		};
		for (const Try& t : tries)
		{
			const GB::CharacterWorld w = ledge(t.Rise);
			const Push r = PushToward(pc, w, { t.From, 0.0f }, { 6.0f, 0.0f }, 5.0f, t.Jump, t.Run);
			const bool up = r.End.x > 1.0f && r.Stable > t.Rise - 0.01f;   // past the edge, standing on top
			std::printf("  ledge %.1f m, %s%s from %.2f m: %s (ended at x %.2f, highest ground %.2f, highest stood on %.2f)\n", t.Rise, t.Jump ? "jumping " : "", t.Run ? "running" : "walking",
				t.From, up ? "on top" : "below", r.End.x, r.Highest, r.Stable);
			Expect(up == t.Up && (t.Up || r.Highest <= climb.JumpStepHeight + 0.05f), t.What);
		}
	}

	// ---- the closed passes' rubble and the closed caves' mouths: with nothing bought, jumped at running from four sides, never got over
	{
		Game closed;
		closed.Start(content, placements);
		GB::CharacterWorld shut = world;
		shut.Solids = allSolidsOf(closed);
		std::vector<std::pair<std::string, glm::vec2>> gates;
		for (const Feature& f : is.Passes) gates.push_back({ "pass " + f.Id, PlanToWorld(f.At) });
		for (const Feature& f : is.Caves) gates.push_back({ "cave " + f.Opens, PlanToWorld(f.At) });
		int tried = 0, held = 0;
		for (const auto& [what, at] : gates)
		{
			const GB::SolidObstacle* s = NearestSolid(shut, at);
			if (!s || glm::distance(s->Center, at) > 1.0f) { std::printf("  %s: no solid on it\n", what.c_str()); continue; }
			const float top = s->Top - ground(s->Center.x, s->Center.y), reach = std::max(s->HalfSize.x, s->HalfSize.y);
			float worst = 0.0f;   // how far the body got into the heap's outline, at any height (0: never; a box's corner lets in a few cm)
			int approaches = 0;
			for (int k = 0; k < 4; ++k)
			{
				const float a = 1.5707963f * static_cast<float>(k) + 0.4f;
				const glm::vec2 dir(std::cos(a), std::sin(a)), from = s->Center - dir * (reach + 3.0f);
				// (from the pass's floor: a start higher than a jump over it is on the gorge's walls, which the player does not get onto; the
				// walks of incremental_data check those)
				if (ground(from.x, from.y) > ground(s->Center.x, s->Center.y) + climb.JumpStepHeight) continue;
				pc.SetPosition(shut, from.x, from.y, 0.0f);
				for (int frame = 0; frame < 180; ++frame)
				{
					const glm::vec2 here(pc.GetPosition().x, pc.GetPosition().z);
					StepToward(pc, shut, s->Center + dir * 3.0f - here, true, (frame / 10) % 2 == 0);
					GB::SolidObstacle tall = *s;
					tall.Bottom = -1e9f;
					tall.Top = 1e9f;
					GB::CharacterWorld only;
					only.Solids = { tall };
					worst = std::max(worst, Penetration(only, { pc.GetPosition().x, pc.GetPosition().z }, 0.0f, pc.Config));
				}
				++approaches;
			}
			++tried;
			const bool ok = approaches >= 2 && worst < 0.1f;   // (a few cm: the body rubbing a corner of the box)
			held += ok;
			std::printf("  %s: %s %.2f m over the ground, %.2f m across; jumped at from %d sides, at most %.3f m into it: %s\n", what.c_str(), s->Round ? "a circle" : "a box", top,
				2.0f * reach, approaches, worst, ok ? "held" : "JUMPED OVER");
		}
		std::printf("gates: %d of %d closed passes and caves not jumped over\n", held, tried);
		// a hito is paid at its pillar while its pass is still shut: from the open side one gets within the hand's reach of it
		for (const Placement& p : placements)
		{
			if (p.Element != "hito_pillar") continue;
			const Feature* pass = nullptr;
			for (const Feature& f : is.Passes) if (f.Id == p.Hito && !pass) pass = &f;
			if (!pass) continue;
			const glm::vec2 pillar(p.X, p.Z), way = glm::normalize(PlanToWorld(pass->At + glm::vec2(std::cos(glm::radians(pass->Facing)), std::sin(glm::radians(pass->Facing)))) - PlanToWorld(pass->At)), side(-way.y, way.x);
			const glm::vec3 aim(pillar.x, ground(pillar.x, pillar.y) + 1.0f, pillar.y);
			// (along the path to the heap, then on toward each spot round the pillar, on foot and jumping; the best the aim gets: along the look the
			// hand's reach and the pillar's half metre)
			float nearest = 1e9f;
			glm::vec2 where(0.0f);
			for (int k = 0; k < 24; ++k)
				for (const float ring : { 0.6f, 2.0f, 3.0f })
					for (const bool jump : { false, true })
					{
						const float a = 0.2617994f * static_cast<float>(k);
						const glm::vec2 to = pillar + ring * glm::vec2(std::cos(a), std::sin(a));
						pc.SetPosition(shut, PlanToWorld(pass->At).x - 5.0f * way.x, PlanToWorld(pass->At).y - 5.0f * way.y, 0.0f);
						for (float t = 0.0f; t < 4.0f; t += kDt)
						{
							const glm::vec2 at(pc.GetPosition().x, pc.GetPosition().z);
							if (glm::distance(at, to) < 0.2f) break;
							StepToward(pc, shut, to - at, false, jump);
							const float d = glm::length(aim - (pc.GetPosition() + glm::vec3(0.0f, 1.65f, 0.0f)));
							if (d < nearest) { nearest = d; where = { pc.GetPosition().x, pc.GetPosition().z }; }
						}
					}
			const glm::vec2 stood = WorldToPlan(where.x, where.y);
			std::printf("    from plan (%.1f, %.1f), ground %.2f against %.2f\n", stood.x, stood.y, ground(where.x, where.y), ground(pillar.x, pillar.y));
			const glm::vec2 q = WorldToPlan(p.X, p.Z);
			std::printf("  %s: its pillar at plan (%.1f, %.1f), %.1f m past the pass; from the open side the eye gets to %.2f m of it\n", p.Hito.c_str(), q.x, q.y, glm::dot(pillar - PlanToWorld(pass->At), way), nearest);
			Expect(nearest < content.Hand.Reach + 0.4f, p.Hito + "'s pillar is within the hand's reach while its pass is shut");
		}
		Expect(tried > 0 && held == tried, "the closed passes' rubble and the closed caves' mouths are not jumped over");
	}

	// ---- round the rubble (the controller's measure of 22-12: from the path beside a pass's rubble, pushing on toward the closed zone, the player
	// got into the mine yard by house4 14 times in 20, the gorge wider than the heap): with nothing bought, from the open side of each gate,
	// along its path and beside it, walking, running and jumping, toward the closed zone's centre and slanted past each end of the heap; no
	// push gets past it. With everything open the same pushes get through (the paths and the automatons' Nav pass once it opens).
	{
		Game closed;
		closed.Start(content, placements);
		GB::CharacterWorld shut = world;
		shut.Solids = allSolidsOf(closed);
		struct Gate { std::string What, Opens; glm::vec2 At; float Facing; bool OnPath, Cave; };
		std::vector<Gate> gates;
		auto onPath = [&](glm::vec2 plan)
		{
			float best = 1e9f;
			for (const Path& path : is.Paths)
				for (size_t i = 1; i < path.Points.size(); ++i)
				{
					const glm::vec2 a = path.Points[i - 1].At, ab = path.Points[i].At - a;
					const float t = std::clamp(glm::dot(plan - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
					best = std::min(best, glm::distance(plan, a + ab * t));
				}
			return best < 3.0f;
		};
		for (const Feature& f : is.Passes) gates.push_back({ "pass " + f.Id, f.Id, f.At, f.Facing, onPath(f.At), false });
		for (const Feature& f : is.Caves) gates.push_back({ "cave " + f.Opens, f.Opens, f.At, f.Facing, false, true });
		int entries = 0, pushesClosed = 0, gatesOpen = 0, gatesTried = 0, navThrough = 0, navShut = 0, navGates = 0;
		IslandNav nav;
		nav.Build(is);
		for (const Gate& gate : gates)
		{
			const glm::vec2 at = PlanToWorld(gate.At);
			const GB::SolidObstacle* heap = NearestSolid(shut, at);
			if (!heap || glm::distance(heap->Center, at) > 1.0f) { std::printf("  %s: no solid on it\n", gate.What.c_str()); continue; }
			const float reach = std::max(heap->HalfSize.x, heap->HalfSize.y);
			// the closed side: along the path's facing (a pass where its path crosses the wall), or into the wall (a cave's mouth, the quarry's face)
			const float f = glm::radians(gate.Facing);
			glm::vec2 d = PlanToWorld({ std::cos(f), std::sin(f) }) - PlanToWorld({ 0.0f, 0.0f });
			if (!gate.OnPath) d = -d;
			const glm::vec2 side(-d.y, d.x);
			glm::vec2 centre = at + d * 12.0f;
			float nearest = 40.0f;
			for (const Zone& z : is.Zones)
				if (z.Opens == gate.Opens)
					if (const glm::vec2 c = PlanToWorld(z.Center); glm::distance(c, at) < nearest && glm::dot(c - at, d) > 0.0f) { nearest = glm::distance(c, at); centre = c; }
			const float floor = ground(at.x, at.y);
			// in the gate's closed zone: half a metre inside the outline of a zone it opens (the quarry's face opens none near it: a push past it
			// is on the open upland, never an entry); a cave's mouth: a metre in past it
			auto inClosed = [&](glm::vec2 world)
			{
				if (gate.Cave) return glm::dot(world - at, d) > reach + 1.0f && std::abs(glm::dot(world - at, glm::vec2(-d.y, d.x))) < 2.5f;   // (a cave's mouth: in past it; farther to its side is the yard's own corner, where the stairs up the monte start)
				for (const Zone& z : is.Zones)
					if (z.Opens == gate.Opens && z.Inside(WorldToPlan(world.x, world.y)) > 0.5f) return true;
				return false;
			};
			int entered = 0, passed = 0, tried = 0;
			float deepest = -1e9f;
			for (const float back : { 1.0f, 2.0f, 3.0f, 5.0f, 7.0f })
				for (const float off : { -2.0f, -1.5f, -0.75f, 0.0f, 0.75f, 1.5f, 2.0f })
					for (int aim = 0; aim < 3; ++aim)
					{
						const glm::vec2 from = at - d * (reach + back) + side * off;
						if (ground(from.x, from.y) > floor + climb.JumpStepHeight || ground(from.x, from.y) < is.SeaLevel || inClosed(from)) continue;   // (on the gorge's walls, in the sea)
						const glm::vec2 target = aim == 0 ? centre : at + d * 6.0f + side * (aim == 1 ? 4.0f : -4.0f);
						const bool jump = (static_cast<int>(back) + aim) % 2 == 0, run = off >= 0.0f;
						for (const bool open : { false, true })
						{
							const GB::CharacterWorld& w = open ? world : shut;
							pc.SetPosition(w, from.x, from.y, 0.0f);
							bool past = false, in = false;
							float crossed = 1e9f;   // where it crossed the heap's line (metres to its side)
							int frame = 0;
							for (float t = 0.0f; t < 6.0f; t += kDt, ++frame)
							{
								const glm::vec2 here(pc.GetPosition().x, pc.GetPosition().z);
								StepToward(pc, w, target - here, run, jump && (frame / 10) % 2 == 0);
								const glm::vec2 q = glm::vec2(pc.GetPosition().x, pc.GetPosition().z) - at;
								const float along = glm::dot(q, d);
								if (!open) deepest = std::max(deepest, std::abs(glm::dot(q, side)) < 12.0f ? along : -1e9f);
								if (along > reach + 1.5f && std::abs(glm::dot(q, side)) < 12.0f) past = true;
								if (!open && along > reach && inClosed(here)) in = true;
								if (!open && crossed > 1e8f && along > 0.0f) crossed = glm::dot(q, side);
							}
							if (open) passed += past;
							else
							{
								entered += in;
								++tried;
								if (in) std::printf("    in from (%.1f, %.1f) %s%s toward %s, crossed the heap's line %.2f m to its side\n", WorldToPlan(from.x, from.y).x, WorldToPlan(from.x, from.y).y,
									run ? "running" : "walking", jump ? " jumping" : "", aim == 0 ? "the zone" : aim == 1 ? "its left end" : "its right end", crossed);
							}
						}
					}
			// the automatons' ways (Nav.h): through the pass once its gate opens. While it is shut only reported: Route walks a straight stretch
			// of under 30 m without looking at the gates (from 6 m before the heap to 6 m past it, so it says yes here; not looked at)
			if (gate.OnPath)
			{
				// two points on its path, 6 m either side of the heap (world)
				Polyline line;
				float bestD = 1e9f;
				for (const Path& path : is.Paths)
				{
					Polyline l;
					for (const PathPoint& q : path.Points) l.P.push_back(PlanToWorld(q.At));
					const float dd = glm::distance(l.At(l.Project(at)), at);
					if (dd < bestD) { bestD = dd; line = l; }
				}
				const float sAt = line.Project(at);
				glm::vec2 a = line.At(std::max(sAt - 6.0f, 0.0f)), b = line.At(std::min(sAt + 6.0f, line.Length()));
				if (glm::dot(b - a, d) < 0.0f) std::swap(a, b);
				std::vector<glm::vec2> way;
				const bool through = nav.Route(a, b, [](const std::string&) { return true; }, way);
				const bool shutWay = nav.Route(a, b, [&](const std::string& g) { return g != gate.Opens; }, way);
				++navGates;
				navThrough += through;
				navShut += shutWay;
				std::printf("    the automatons' way through it, (%.1f, %.1f) to (%.1f, %.1f): open %s, shut %s\n", WorldToPlan(a.x, a.y).x, WorldToPlan(a.x, a.y).y,
					WorldToPlan(b.x, b.y).x, WorldToPlan(b.x, b.y).y, through ? "yes" : "NO", shutWay ? "YES" : "no");
			}
			entries += entered;
			pushesClosed += tried;
			++gatesTried;
			gatesOpen += !gate.OnPath || passed > 0;   // (a cave's mouth and the quarry's face open onto no path)
			std::printf("  %s: %d pushes round the heap (%.1f m across), %d got into its closed zone (furthest %.1f m past its centre); open, %d got through\n", gate.What.c_str(), tried,
				2.0f * reach, entered, deepest, passed);
		}
		std::printf("round the rubble: %d entries in %d pushes at %zu gates; %d of %d gates walked through once open\n", entries, pushesClosed, gates.size(), gatesOpen, gatesTried);
		Expect(gatesTried == static_cast<int>(gates.size()) && pushesClosed >= 8 * gatesTried, "every gate pushed at from its open side");
		Expect(entries == 0, "no push from a gate's open side gets round its rubble into the closed zone");
		std::printf("the automatons' ways through the %d passes: %d once open (%d also straight while shut, not looked at)\n", navGates, navThrough, navShut);
		Expect(navGates > 0 && navThrough == navGates, "the automatons' ways go through every pass once its gate opens");
	}

	// ---- the solids
	{
		const SiteInstance* house = nullptr;
		for (const SiteInstance& s : g.Sites) if (s.Def->Id == "house_f5") house = &s;
		const Placement* station = nullptr;
		const Placement* stall = nullptr;
		const Placement* bed = nullptr;
		for (const Placement& p : placements)
		{
			if (p.Element == content.Hand.BotHome) station = &p;
			if (p.Element == "sawmill_stall") stall = &p;
			if (p.Element == content.Hand.BedElement) bed = &p;
		}
		Expect(house && station && stall && bed, "the house, the station, the sawmill's stall and the bed are placed");
		if (house && station && stall && bed)
		{
			// the house: against its back wall, its side wall and its front wall beside the door; then in by the door to the bed
			const glm::vec2 h = house->At;
			const float hy = house->Yaw;
			struct Try { const char* What; glm::vec2 From, To; float Limit; int Axis; float Sign; };
			const Try walls[] = {
				{ "the house's back wall", { -1.5f, -6.0f }, { -1.5f, 0.0f }, -3.25f - 0.29f, 1, -1.0f },
				{ "the house's left wall", { -8.0f, 0.0f }, { -1.5f, 0.0f }, -5.5f - 0.29f, 0, -1.0f },
				{ "the house's front wall", { -3.5f, 6.0f }, { -3.5f, 0.0f }, 3.25f + 0.29f, 1, 1.0f },
			};
			for (const Try& t : walls)
			{
				const Push r = PushToward(pc, world, Local(h, hy, t.From), Local(h, hy, t.To), 4.0f, false, true);
				const glm::vec2 end = ToLocal(h, hy, r.End);
				const float v = t.Axis == 0 ? end.x : end.y;
				std::printf("  %s: stopped at local (%.2f, %.2f), overlap %.3f m\n", t.What, end.x, end.y, r.Penetration);
				Expect(t.Sign * (v - t.Limit) >= 0.0f && r.Penetration < 0.03f, std::string(t.What) + " stops the player");
			}
			Polyline in;
			const glm::vec2 bedAt(bed->X, bed->Z), bedLocal = ToLocal(h, hy, bedAt);
			for (glm::vec2 q : { glm::vec2(-0.5f, 7.0f), glm::vec2(-0.5f, 4.5f), glm::vec2(-0.5f, 1.5f), glm::vec2(bedLocal.x + 1.0f, bedLocal.y + 1.3f) }) in.P.push_back(Local(h, hy, q));
			const Walk r = Follow(pc, world, in, 0.5f);
			std::printf("  in by the house's door to the bed: %s in %.1f s, %.2f m from the bed's side, overlap %.3f m\n", r.Arrived ? "got there" : "did not get there", r.Seconds,
				glm::distance(r.End, Local(h, hy, glm::vec2(bedLocal.x + 1.0f, bedLocal.y + 1.3f))), r.Penetration);
			Expect(r.Arrived && r.Penetration < 0.03f, "the player goes into the house by its door and gets to the bed");
			const Push onBed = PushToward(pc, world, Local(h, hy, glm::vec2(bedLocal.x + 1.0f, bedLocal.y + 1.3f)), bedAt, 3.0f);
			Expect(onBed.Penetration < 0.03f && glm::distance(onBed.End, bedAt) > 0.6f, "the bed is not walked through");
			// into the corner by the door (the front wall and the right wall meet there), then out by the door: never stuck nor trembling
			const Push corner = PushToward(pc, world, Local(h, hy, { 1.0f, 1.0f }), Local(h, hy, { 4.0f, 5.0f }), 2.0f, false, true);
			Polyline out;
			out.P = { corner.End, Local(h, hy, { -0.5f, 1.5f }), Local(h, hy, { -0.5f, 4.5f }), Local(h, hy, { -0.5f, 7.0f }) };
			const Walk away = Follow(pc, world, out, 0.5f);
			std::printf("  the corner by the door: held at local (%.2f, %.2f) (tremble %.3f m, overlap %.3f m), out by the door %s\n", ToLocal(h, hy, corner.End).x,
				ToLocal(h, hy, corner.End).y, corner.Tremble, corner.Penetration, away.Arrived ? "fine" : "STUCK");
			Expect(corner.Tremble < 0.03f && corner.Penetration < 0.03f && away.Arrived, "pushed into a corner of the house the player holds still and walks out by the door");

			// the station: along the row of its chargers, and into a post
			const glm::vec2 st(station->X, station->Z);
			const Push chargers = PushToward(pc, world, Local(st, station->Yaw, { -5.0f, -1.2f }), Local(st, station->Yaw, { 5.0f, -1.2f }), 4.0f, false, true);
			const glm::vec2 cl = ToLocal(st, station->Yaw, chargers.End);
			std::printf("  the station's chargers: stopped at local (%.2f, %.2f), overlap %.3f m\n", cl.x, cl.y, chargers.Penetration);
			Expect(cl.x < -1.8f - 0.18f - 0.29f + 0.01f && chargers.Penetration < 0.03f, "the station's first charger stops the player walking along their row");
			const Push post = PushToward(pc, world, Local(st, station->Yaw, { -2.8f, -5.0f }), Local(st, station->Yaw, { -2.8f, 0.0f }), 3.0f);
			Expect(ToLocal(st, station->Yaw, post.End).y < -1.8f - 0.12f - 0.29f + 0.01f && post.Penetration < 0.03f, "a post of the station stops the player");

			// the sawmill's stall, from the front
			const glm::vec2 sa(stall->X, stall->Z);
			const Push counter = PushToward(pc, world, Local(sa, stall->Yaw, { 0.0f, 2.2f }), Local(sa, stall->Yaw, { 0.0f, -3.0f }), 3.0f);
			const glm::vec2 sl = ToLocal(sa, stall->Yaw, counter.End);
			std::printf("  the sawmill's stall: stopped at local (%.2f, %.2f), overlap %.3f m\n", sl.x, sl.y, counter.Penetration);
			Expect(sl.y > 1.0f + 0.29f && counter.Penetration < 0.03f, "the sawmill's stall stops the player");
		}

		// the automatons' small chargers by the works, once bought: straight at the middle charger, never into it (round a pole the player slides)
		int posts = 0, postsHeld = 0;
		for (const PostInstance& p : g.Posts)
		{
			++posts;
			const float yaw = glm::degrees(p.Yaw);
			const glm::vec2 charger = Local(p.At, yaw, { 0.0f, -0.75f });
			const Push r = PushToward(pc, world, Local(p.At, yaw, { 0.0f, 2.5f }), Local(p.At, yaw, { 0.0f, -3.0f }), 3.0f, false, false, charger);
			const bool ok = r.Closest >= 0.15f + pc.Config.Radius - 0.03f && r.Penetration < 0.03f;
			postsHeld += ok;
			std::printf("  post %s: closest to its middle charger %.2f m, overlap %.3f m\n", p.Def->Id.c_str(), r.Closest, r.Penetration);
		}
		std::printf("posts: %d of %d chargers not walked through\n", postsHeld, posts);
		Expect(posts > 0 && postsHeld == posts, "the automatons' posts are solid once bought");

		// the plank chute (T2): a trestle's leg stops the player crossing it; where the trough bridges a path it is walked under
		const Hands::ChuteDef* t2 = content.Hand.FindChute("plank_chute");
		const SiteInstance* t2Site = nullptr;
		for (const SiteInstance& s : g.Sites) if (s.Def->Id == "plank_chute") t2Site = &s;
		Expect(t2 && t2Site, "the plank chute (T2) has its site");
		if (t2 && t2Site)
		{
			const std::vector<glm::vec3> line = ChuteLinePoints(content, *t2, t2Site->At, t2Site->Yaw, &g.LogPileAt, ground);
			std::vector<GB::SolidObstacle> own;
			AddChuteSolids(line, ground, own);
			int legs = 0, legsHeld = 0, low = 0, lowHeld = 0, bridges = 0, bridgesWalked = 0;
			for (const GB::SolidObstacle& s : own)
			{
				const glm::vec2 c = s.Center;
				const float g0 = ground(c.x, c.y);
				const GB::SolidObstacle* trough = nullptr;
				for (const GB::SolidObstacle& t : own) if (!t.Round && t.HalfSize.x > 0.5f && glm::distance(t.Center, c) < 1.2f) trough = &t;
				if (!trough) continue;
				const glm::vec2 across(std::cos(trough->Yaw), -std::sin(trough->Yaw));
				if (s.Round && s.Top - g0 > 0.8f && legs < 4)
				{
					// straight at a trestle's leg, across the trough: never into the leg; under a high trough the player goes round the leg
					++legs;
					const Push r = PushToward(pc, world, c - across * 2.5f, c + across * 2.5f, 3.0f, false, false, c);
					const bool ok = r.Penetration < 0.03f && r.Closest >= s.HalfSize.x + pc.Config.Radius - 0.03f;
					legsHeld += ok;
					const glm::vec2 plan = WorldToPlan(c.x, c.y);
					std::printf("  a leg at plan (%.1f, %.1f), trough %.2f m over the ground: %s (closest %.2f m, %s), overlap %.3f m\n", plan.x, plan.y, trough->Bottom - g0,
						ok ? "not walked through" : "WALKED THROUGH", r.Closest, glm::dot(r.End - c, across) > 0.0f ? "went round it" : "stopped", r.Penetration);
				}
				if (!s.Round && s.HalfSize.x > 0.5f && s.Bottom - g0 < 1.2f && low < 3)
				{
					// a low stretch of the trough: it is not crossed
					++low;
					const Push r = PushToward(pc, world, c - across * 2.5f, c + across * 2.5f, 3.0f);
					lowHeld += glm::dot(r.End - c, across) < 0.0f && r.Penetration < 0.03f;
				}
				if (!s.Round && s.HalfSize.x > 0.5f && s.Bottom - g0 > pc.Config.BodyHeight + 0.1f && PathInfluence(is, WorldToPlan(c.x, c.y)) >= 1.0f && bridges < 2)
				{
					++bridges;
					// along the path under it
					const glm::vec2 plan = WorldToPlan(c.x, c.y);
					glm::vec2 along(0.0f);
					float nearest = 1e9f;
					for (const Path& path : is.Paths)
						for (size_t i = 1; i < path.Points.size(); ++i)
						{
							const glm::vec2 a = path.Points[i - 1].At, ab = path.Points[i].At - a;
							const float t = std::clamp(glm::dot(plan - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
							if (const float d = glm::distance(plan, a + ab * t); d < nearest) { nearest = d; along = glm::normalize(PlanToWorld(path.Points[i].At) - PlanToWorld(a)); }
						}
					Polyline under;
					under.P = { c - along * 3.0f, c + along * 3.0f };
					const Walk r = Follow(pc, world, under, 0.5f);
					bridgesWalked += r.Arrived;
					std::printf("  a bridge at plan (%.1f, %.1f), %.2f m over the path: %s (%.2f m short)\n", plan.x, plan.y, s.Bottom - g0, r.Arrived ? "walked under" : "NOT WALKED UNDER", r.Left);
				}
			}
			std::printf("plank chute: %zu points, %zu solids; %d of %d legs not walked through, %d of %d low stretches not crossed, %d of %d bridges over a path walked under\n",
				line.size(), own.size(), legsHeld, legs, lowHeld, low, bridgesWalked, bridges);
			Expect(legs > 0 && legsHeld == legs, "the plank chute's trestles' legs are solid");
			Expect(low > 0 && lowHeld == low, "the plank chute's trough is not crossed where it runs low");
			Expect(bridges > 0 && bridgesWalked == bridges, "the plank chute is walked under where it bridges a path");
		}
	}

	std::printf(g_Failures ? "FAILED (%d failures)\n" : "OK\n", g_Failures);
	return g_Failures ? 1 : 0;
}
