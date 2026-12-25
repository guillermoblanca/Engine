// The ways down (rides.json; Rides.h): the zip line opened, paid once and saved; both lines clear of the ground and of all that stands, the
// landings free and on the way to where they go, who rides ends there with what they carried, and in less time than on foot.
#include "Colliders.h"
#include "Elements.h"
#include "Game.h"
#include "IncrementalData.h"
#include "IslandShape.h"
#include "Look.h"
#include "Save.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}
	void BuildTo(Game& g, const std::string& last)
	{
		for (SiteInstance& s : g.Sites) { s.Built = true; if (s.Target->Id == last) return; }
	}
	// Whether a point of the plan is within `r` of a solid.
	bool Within(const GB::SolidObstacle& s, glm::vec2 at, float r)
	{
		const glm::vec2 q = at - s.Center;
		if (s.Round) return glm::length(q) < s.HalfSize.x + r;
		const float c = std::cos(s.Yaw), n = std::sin(s.Yaw);
		const glm::vec2 l{ std::fabs(c * q.x - n * q.y), std::fabs(n * q.x + c * q.y) }, out = glm::max(l - s.HalfSize, glm::vec2(0.0f));
		return glm::length(out) < r;
	}
}

int GBTest_incremental_rides(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	std::string error = content.Load(dir);
	Check(error.empty(), error);
	if (failures) return 1;
	{
		Game bare;
		bare.Start(content, content.Layout);
		BuildTo(bare, content.Rides.After);
		for (const auto& [r, n] : content.Rides.Cost) bare.Stock[r] += n;
		Check(!bare.ZipOpen() && !bare.BuyZip(), "without the look there is no zip line");
	}
	Look look;
	error = LoadLook(dir, "real", look);
	Check(error.empty(), error);
	ApplyLookGround(look, content);
	const RidesDef& d = content.Rides;
	Check(d.There && d.Posts.size() >= 2, "the look has its posts");
	const IslandGround island = BuildIslandGround(content.Island);
	const auto ground = [&](float x, float z) { return island.TerrainPtr->GetHeight(x, z); };
	std::vector<Placement> placements = content.Layout;
	{
		const std::vector<Placement> features = FeaturePlacements(content, ground);
		placements.insert(placements.end(), features.begin(), features.end());
	}

	// ---- bought once, after the mine
	Game g;
	g.Start(content, placements);
	for (SiteInstance& s : g.Sites) { if (s.Target->Id == d.After) break; s.Built = true; }
	for (const auto& [r, n] : d.Cost) g.Stock[r] = n;
	Check(!g.ZipOpen() && !g.BuyZip(), "closed until " + d.After);
	BuildTo(g, d.After);
	g.Stock["coin"] -= 1;
	Check(g.ZipOpen() && !g.BuyZip(), "at its full price");
	g.Stock["coin"] += 1;
	Check(g.BuyZip() && !g.BuyZip() && g.ZipBuilt && g.Count("coin") == 0, "bought once, and paid");
	{
		const std::string text = SaveToText(g, SaveFile{});
		Game back;
		back.Start(content, placements);
		Check(LoadFromText(back, text).What == LoadResult::Status::Loaded && back.ZipBuilt, "the save keeps it");
		nlohmann::json j = nlohmann::json::parse(text);
		bool had = false;
		if (j.contains("rides")) { had = true; j.erase("rides"); }
		for (auto& [key, v] : j.items()) if (v.is_object() && v.contains("rides")) { had = true; v.erase("rides"); }
		Check(had, "the save has its block");
		Game older;
		older.Start(content, placements);
		Check(LoadFromText(older, j.dump()).What == LoadResult::Status::Loaded && !older.ZipBuilt, "a save from before loads, without the cable");
	}
	{
		Game early;
		early.Start(content, placements);
		Check(!early.CanRideFlume(), "no flume, no log to ride");
		Check(g.CanRideFlume(), "with the flume, no more to pay");
		// a rider pushes the logs before them, those behind stay
		const float seconds = content.Hand.Flume.Seconds;
		g.Floating = { 0.52f * seconds, 0.48f * seconds, 0.9f * seconds };
		g.PushFloating(0.5f, 0.05f);
		Check(std::fabs(g.Floating[0] - 0.45f * seconds) < 0.01f && std::fabs(g.Floating[1] - 0.40f * seconds) < 0.01f && std::fabs(g.Floating[2] - 0.9f * seconds) < 0.01f, "the logs ahead are pushed, one behind another");
		g.Floating.clear();
	}

	// ---- the lines against all that stands
	ColliderSet colliders;
	error = LoadColliders(dir + "/colliders.json", colliders);
	Check(error.empty(), error);
	ApplyLookSolids(look, colliders);
	for (SiteInstance& s : g.Sites) s.Built = true;
	for (HitoInstance& h : g.Hitos) h.Paid = h.Open = true;
	const FlumeRun run = BuildFlumeRun(content, ground);
	std::vector<GB::SolidObstacle> solids;
	{
		WorldSolidsInput in;
		in.Data = &content;
		in.Loop = &g;
		in.Colliders = &colliders;
		in.Placements = &placements;
		in.Flume = &run;
		in.Ground = ground;
		CollectWorldSolids(in, solids);
		AddDecorSolids(look, PlaceDecor(look, *island.TerrainPtr, content.Island, [](float, float) { return false; }), [](const std::string&) { return true; }, solids);
	}
	std::vector<GB::SolidObstacle> posts;
	{
		std::vector<DecorPiece> pieces;
		for (size_t i = 0; i < d.Posts.size(); ++i)
		{
			DecorPiece p;
			p.Model = d.Posts[i].Model;
			p.At = d.Posts[i].At;
			p.Yaw = PostYaw(d, i);
			p.Height = ground(p.At.x, p.At.y);
			p.Hand = true;
			pieces.push_back(p);
			Check(look.Solids.count(p.Model) > 0, p.Model + " is solid");
			float low = 1e9f, high = -1e9f;
			for (int k = 0; k < 16; ++k)
			{
				const float h = ground(p.At.x + 1.6f * std::cos(0.3927f * static_cast<float>(k)), p.At.y + 1.6f * std::sin(0.3927f * static_cast<float>(k)));
				low = std::min(low, h);
				high = std::max(high, h);
			}
			std::printf("post %zu: the ground round it %.2f .. %.2f m from its foot\n", i, low - p.Height, high - p.Height);
			Check(low > p.Height - 0.45f && high < p.Height + 0.6f, p.Model + " stands on level ground");
		}
		AddDecorSolids(look, pieces, [](const std::string&) { return true; }, posts);
		for (const GB::SolidObstacle& s : posts)
		{
			Check(PathInfluence(content.Island, WorldToPlan(s.Center.x, s.Center.y)) < 0.5f, "a post stands on a path at plan " + std::to_string(s.Center.x) + ", " + std::to_string(-s.Center.y));
			for (const GB::SolidObstacle& o : solids)
				if (o.Top > s.Bottom + 0.4f) Check(!Within(o, s.Center, 0.1f), "a post stands in something at plan " + std::to_string(s.Center.x) + ", " + std::to_string(-s.Center.y));
		}
	}

	struct Way { const char* Name; Ride::Kind Kind; const RideDef* Def; RideLine Line; glm::vec2 From; glm::vec2 To; };
	const std::vector<Way> ways{
		{ "zip line", Ride::Kind::Zip, &d.Zip, ZipRideLine(d, ground), d.Posts.front().At, g.BoxAt },
		{ "flume", Ride::Kind::Flume, &d.Flume, FlumeRideLine(run), { run.Line.front().x, run.Line.front().z }, d.Flume.Land } };
	for (const Way& w : ways)
	{
		const std::string name = w.Name;
		const glm::vec3 start(w.From.x, ground(w.From.x, w.From.y), w.From.y);
		Ride ride;
		ride.Begin(w.Kind, *w.Def, w.Line, start, ground(w.Def->Land.x, w.Def->Land.y));
		float seconds = 0.0f, fastest = 0.0f, least = 1e9f, step = 0.0f;
		glm::vec3 before = ride.Feet(), lowest = before;
		Check(glm::distance(before, start) < 0.01f, name + ": it begins where one stands");
		int bumps = 0;
		while (ride.Step(1.0f / 60.0f) && seconds < 60.0f)
		{
			seconds += 1.0f / 60.0f;
			const glm::vec3 feet = ride.Feet();
			fastest = std::max(fastest, ride.V);
			step = std::max(step, glm::distance(feet, before));
			before = feet;
			if (ride.Now != Ride::Phase::Go) continue;
			const float over = feet.y - ground(feet.x, feet.z);
			if (over < least) { least = over; lowest = feet; }
			// the body: from the feet to the head, a hand's breadth round the middle
			const float head = feet.y + ride.EyeHeight(1.7f) + 0.15f;
			for (const std::vector<GB::SolidObstacle>* set : { &solids, &posts })
				for (const GB::SolidObstacle& s : *set)
				{
					if (s.Top < feet.y + 0.02f || s.Bottom > head || !Within(s, { feet.x, feet.z }, 0.3f)) continue;
					if (w.Kind == Ride::Kind::Flume && (s.Top < feet.y + 0.3f || ride.S() < 2.5f)) continue;   // (the trough's own boards and its mouth)
					if (w.Kind == Ride::Kind::Zip && set == &posts && ride.S() < 2.0f) continue;                // (off the tower's own deck)
					if (++bumps <= 5) std::printf("  %s: bumps at plan (%.1f, %.1f), feet %.2f, the solid %.2f .. %.2f\n", w.Name, feet.x, -feet.z, feet.y, s.Bottom, s.Top);
				}
		}
		const glm::vec2 land{ ride.Feet().x, ride.Feet().z };
		const float drop = w.Line.Points.front().y - w.Line.Points.back().y;
		std::printf("%s: %.0f m, %.1f m down, %.1f s, at most %.1f m/s, never under %.2f m over the ground (at plan %.1f, %.1f)\n", w.Name, w.Line.Length(), drop, seconds, fastest, least, lowest.x, -lowest.z);
		Check(!ride.On() && seconds < 20.0f, name + ": it ends");
		Check(bumps == 0, name + ": nothing in the way");
		Check(least > (w.Kind == Ride::Kind::Zip ? 0.5f : 0.3f), name + ": the ground is cleared");
		Check(step < 0.35f, name + ": no jumps");
		Check(drop > 1.0f, name + ": downhill");
		Check(glm::distance(land, w.Def->Land) < 0.01f, name + ": one is left at the landing");
		for (const std::vector<GB::SolidObstacle>* set : { &solids, &posts })
			for (const GB::SolidObstacle& s : *set)
				if (s.Top > ground(land.x, land.y) + 0.35f && s.Bottom < ground(land.x, land.y) + 1.7f) Check(!Within(s, land, 0.45f), name + ": something stands on the landing");
		// on foot from the landing to where it goes, and what the walk was
		std::vector<GB::SolidObstacle> all = solids;
		all.insert(all.end(), posts.begin(), posts.end());
		g.Nav->SetSolids(all);
		std::vector<glm::vec2> route;
		float walked = 0.0f, after = 0.0f;
		const auto gate = [](const std::string&) { return true; };
		Check(g.Nav->Route(land, w.To, gate, route, &after), name + ": there is a way on from the landing");
		Check(g.Nav->Route(w.From + glm::vec2(1.6f, -2.0f), w.To, gate, route, &walked), name + ": there is a way on foot");
		const HandStats h = g.Stats();
		std::printf("  on foot %.0f m: %.0f s running, %.0f s with a load; riding %.0f s and %.0f m more on foot\n", walked, walked / h.Run, walked / h.Carry, seconds, after);
		Check(seconds + after / h.Carry < 0.75f * walked / h.Carry, name + ": it saves time with a load");
		Check(seconds + after / h.Run < walked / h.Run, name + ": and with none");
	}
	std::printf(failures ? "FAILED (%d)\n" : "OK\n", failures);
	return failures ? 1 : 0;
}
