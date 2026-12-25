// The game's other looks (Incremental/src/Look.*): look_real.json reads and names only what exists, its decor is the same twice and stands
// where its rule says, off the footprints and the paths, a broken file is refused whole, its crags and its coast leave the paths and the
// ground under every element as they were, and a material's maps survive a save. CPU only; the pack is looked at only where it
// is: no vertex of its models lies out of the bounds its file states.
#include "Colliders.h"
#include "Elements.h"
#include "IncrementalData.h"
#include "IslandGrass.h"
#include "IslandShape.h"
#include "Look.h"
#include "GB/Renderer/TerrainLayerTextures.h"
#include "GB/Visual/VisualDefs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace GB::Incremental;

namespace
{
	int s_Failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { ++s_Failures; std::printf("FAIL: %s\n", what); }
	}

	// The vertices of a .gltf of the pack against the bounds it states (a wheel saved in doubles read as floats once blacked out the island).
	bool InItsBounds(const std::filesystem::path& file)
	{
		std::ifstream in(file), bin(std::filesystem::path(file).replace_extension(".bin"), std::ios::binary);
		const nlohmann::json doc = nlohmann::json::parse(in, nullptr, false);
		if (doc.is_discarded()) return false;
		if (!doc.contains("meshes")) return doc.contains("animations");   // (the clips of the people: nothing to draw)
		for (const auto& part : doc["meshes"][0]["primitives"])
		{
			const auto& a = doc["accessors"][part["attributes"]["POSITION"].get<size_t>()];
			std::vector<glm::vec3> p(a["count"].get<size_t>());
			bin.seekg(doc["bufferViews"][a["bufferView"].get<size_t>()].value("byteOffset", 0));
			if (!bin.read(reinterpret_cast<char*>(p.data()), static_cast<std::streamsize>(p.size() * sizeof(glm::vec3)))) return false;
			for (const glm::vec3& v : p)
				for (int k = 0; k < 3; ++k)
					if (!(v[k] >= a["min"][k].get<float>() - 0.001f && v[k] <= a["max"][k].get<float>() + 0.001f)) return false;
		}
		return true;
	}
}

int GBTest_incremental_look(int argc, char** argv)
{
	const std::string dir = DefaultContentDir();
	Content content;
	if (const std::string e = content.Load(dir); !e.empty()) { std::printf("FAIL: the content does not load: %s\n", e.c_str()); return 1; }

	Look look;
	const std::string error = LoadLook(dir, "real", look);
	if (!error.empty()) { std::printf("FAIL: %s\n", error.c_str()); return 1; }
	Check(!look.Pack.empty() && !look.Rules.empty() && !look.Pieces.empty() && look.Layers.size() == 7, "look_real.json has its pack, its scatter, its decor and seven layers");

	// its visuals go over the game's, and every model of the decor is there
	GB::VisualLibrary visuals;
	Check(GB::LoadVisualsFile(dir + "/visuals_incremental.json", visuals).empty(), "the game's visuals read");
	const std::string laid = GB::LoadVisualsFile(dir + "/" + look.Visuals, visuals);
	if (!laid.empty()) std::printf("  %s\n", laid.c_str());
	Check(laid.empty(), "the look's visuals read over them");
	for (const DecorRule& r : look.Rules) if (!visuals.Models.count(r.Model)) { std::printf("  scatter: %s\n", r.Model.c_str()); Check(false, "a rule's model exists"); }
	for (const auto& [trade, model] : look.Seated)
	{
		const bool known = trade.empty() || content.Econ.FindBotKind(trade);
		if (!known || !visuals.Models.count(model)) { std::printf("  seated: %s -> %s\n", trade.c_str(), model.c_str()); Check(false, "a seated automaton's trade and model exist"); }
	}
	for (const DecorPiece& p : look.Pieces) if (!visuals.Models.count(p.Model)) { std::printf("  decor: %s\n", p.Model.c_str()); Check(false, "a piece's model exists"); }
	Check(visuals.Materials.count("inc_wood") && visuals.Materials["inc_wood"].Maps == "realistic/tex/wood", "a material's maps are read");
	GB::VisualLibrary again;
	Check(GB::LoadVisuals(GB::VisualsToJson(visuals), again).empty() && again.Materials["inc_wood"].Maps == "realistic/tex/wood", "and saved");

	int read = 0;
	if (const auto models = std::filesystem::path(dir) / "../.." / look.Pack / "models"; std::filesystem::exists(models))
		for (const auto& f : std::filesystem::directory_iterator(models))
			if (f.path().extension() == ".gltf" && ++read && !InItsBounds(f.path())) { std::printf("  %s\n", f.path().filename().string().c_str()); Check(false, "a model's vertices lie in the bounds it states"); }
	std::printf("pack: %d models%s\n", read, read ? "" : " (not built here)");

	// the look's ground: the sea's edge moves and crags rise, and nothing in use does
	const IslandGround plain = BuildIslandGround(content.Island);
	const std::vector<Placement> features = FeaturePlacements(content);
	const std::vector<Placement> layout = content.Layout;
	const IslandDesc island = content.Island;
	ApplyLookGround(look, content);
	const IslandGround ground = BuildIslandGround(content.Island);
	const GB::Terrain& terrain = *ground.TerrainPtr;
	const glm::vec2 lo = terrain.GetHeightmap().GetMin(), hi = terrain.GetHeightmap().GetMax();
	IslandDesc led = content.Island;   // the paths that go another way in this look, as they were and as they are
	led.Paths.clear();
	for (const Path& p : island.Paths) if (look.Paths.count(p.Id)) led.Paths.push_back(p);
	Check(led.Paths.size() == look.Paths.size(), "a path of the look is one of the island's");
	for (const Path& p : content.Island.Paths) if (look.Paths.count(p.Id)) led.Paths.push_back(p);
	int raised = 0;
	float highest = 0.0f, onPaths = 0.0f, under = 0.0f;
	for (float z = lo.y + 1.0f; z < hi.y; z += 1.0f)
		for (float x = lo.x + 1.0f; x < hi.x; x += 1.0f)
		{
			const float up = terrain.GetHeight(x, z) - plain.TerrainPtr->GetHeight(x, z);
			const glm::vec2 p = WorldToPlan(x, z);
			const float coast = CoastDistance(content.Island, p);
			if (coast > 6.0f && up > 3.0f) ++raised;
			if (coast > 6.0f) highest = std::max(highest, up);
			if (coast > 0.0f && PathInfluence(content.Island, p) > 0.99f && PathInfluence(led, p) <= 0.0f) onPaths = std::max(onPaths, std::abs(up));
		}
	// what the look moves stands level on its new ground; the rest, on the ground it had
	int moved = 0;
	float uneven = 0.0f;
	const auto stands = [&](const Placement& p, const Placement& was)
	{
		if (CoastDistance(content.Island, WorldToPlan(p.X, p.Z)) <= 6.0f) return;
		if (p.X == was.X && p.Z == was.Z)
		{
			const float up = std::abs(terrain.GetHeight(p.X, p.Z) - plain.TerrainPtr->GetHeight(p.X, p.Z));
			if (up > 0.05f) std::printf("  the ground under %s at plan %.1f, %.1f: %.2f m\n", p.Element.c_str(), p.X, -p.Z, up);
			under = std::max(under, up);
			return;
		}
		++moved;
		const Element* e = content.FindElement(p.Element);
		const glm::vec2 half = e ? 0.5f * p.Scale * e->Footprint : glm::vec2(0.5f);
		const float yaw = glm::radians(p.Yaw), middle = terrain.GetHeight(p.X, p.Z);
		for (const glm::vec2 c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1) })
		{
			const glm::vec2 q = c * half;
			uneven = std::max(uneven, std::abs(terrain.GetHeight(p.X + std::cos(yaw) * q.x + std::sin(yaw) * q.y, p.Z - std::sin(yaw) * q.x + std::cos(yaw) * q.y) - middle));
		}
	};
	std::vector<Placement> kept = layout;
	std::erase_if(kept, [&](const Placement& p)
	{
		const glm::vec2 at = WorldToPlan(p.X, p.Z);
		return std::any_of(look.Moves.begin(), look.Moves.end(), [&](const Look::Move& m)
			{ return m.Gone && (m.Element.empty() ? content.FindElement(p.Element)->Kind == "prop" : m.Element == p.Element) && at.x >= m.Box.x && at.y >= m.Box.y && at.x <= m.Box.z && at.y <= m.Box.w; });
	});
	Check(kept.size() == content.Layout.size(), "only the props the look puts out are gone");
	for (size_t i = 0; i < std::min(kept.size(), content.Layout.size()); ++i) stands(content.Layout[i], kept[i]);
	for (const Placement& p : features) stands(p, p);
	std::printf("moved: %d elements, the ground under them level to %.2f m\n", moved, uneven);
	Check(moved > 0 && uneven < 0.3f, "what the look moves stands level");
	for (const Look::Move& m : look.Moves)
	{
		bool found = false;
		for (const Placement& p : layout) { const glm::vec2 at = WorldToPlan(p.X, p.Z); found = found || (at.x >= m.Box.x && at.y >= m.Box.y && at.x <= m.Box.z && at.y <= m.Box.w); }
		if (!found) std::printf("  the box from plan %.1f, %.1f\n", m.Box.x, m.Box.y);
		Check(found, "a move of the look finds something to move");
	}
	std::printf("crags: %d m2 over 3 m, the highest %.1f m; on the paths %.3f m, under the elements %.3f m\n", raised, highest, onPaths, under);
	Check(raised > 1500 && highest > 12.0f, "crags rise over the free ground");
	Check(onPaths < 0.05f, "the paths the look does not lead another way stay as they were");
	Check(under < 0.08f, "the ground under every element that stays is as it was");   // (the stream's water takes the place of a dry bed that reached under the water saw)

	// the decor
	const IslandGrassGround footprints(content, terrain, content.Layout);
	const auto taken = [&](float x, float z) { return footprints.InFootprint(x, z); };
	const std::vector<DecorPiece> a = PlaceDecor(look, terrain, content.Island, taken), b = PlaceDecor(look, terrain, content.Island, taken);
	std::printf("decor: %zu pieces, %zu by hand\n", a.size(), look.Pieces.size());
	Check(a.size() > 1000 && a.size() < 20000, "an island's worth of decor, and no more");
	bool same = a.size() == b.size();
	for (size_t i = 0; same && i < a.size(); ++i) same = a[i].Model == b[i].Model && a[i].At == b[i].At && a[i].Yaw == b[i].Yaw && a[i].Scale == b[i].Scale;
	Check(same, "the same decor twice");
	int shut = 0;
	for (const DecorPiece& p : a)
		if (!p.Hand && (p.Model == "real_pine_big" || p.Model == "inc_cypress"))
			for (const glm::vec3& o : look.Open) shut += glm::length(WorldToPlan(p.At.x, p.At.y) - glm::vec2(o)) < o.z - 0.01f ? 1 : 0;
	Check(!look.Open.empty() && shut == 0, "no tree of a rule stands in an open view");
	glm::vec2 facingAt;
	// nothing a rule grows goes through a wall or a floor placed by hand
	{
		std::vector<GB::SolidObstacle> hand;
		for (DecorPiece p : a)
			if (p.Hand && !p.AtSea) { p.Needs.clear(); p.Until.clear(); AddDecorSolids(look, { p }, [](const std::string&) { return true; }, hand); }
		int through = 0;
		for (const DecorPiece& p : a)
			if (!p.Hand && !p.OnCrag && look.Spread.count(p.Model) && look.Spread.at(p.Model) > 0.0f && !DecorSpot("coast", terrain, content.Island, p.At, facingAt) && !DecorSpot("cliff", terrain, content.Island, p.At, facingAt))
				for (const GB::SolidObstacle& o : hand)
				{
					const glm::vec2 d = p.At - o.Center;
					const float u = std::cos(o.Yaw) * d.x - std::sin(o.Yaw) * d.y, v = std::sin(o.Yaw) * d.x + std::cos(o.Yaw) * d.y;
					if (o.Bottom < p.Height + 1.0f && o.Top > p.Height && (o.Round ? glm::length(d) < o.HalfSize.x : std::abs(u) < o.HalfSize.x && std::abs(v) < o.HalfSize.y)) { ++through; std::printf("  %s in a wall at plan %.1f, %.1f\n", p.Model.c_str(), p.At.x, -p.At.y); break; }
				}
		Check(hand.size() > 200 && through == 0, "nothing scattered stands in what is placed by hand");
		for (const auto& [model, reach] : look.Spread) Check(visuals.Models.count(model) == 1 && reach >= 0.0f, "spread names a model");
	}
	int inside = 0, onPath = 0, floating = 0, verge = 0;
	int seated = 0, hanging = 0;
	for (const DecorPiece& p : a)
	{
		// nothing hangs over the ground: under every corner of what a piece covers there is ground at its foot, or it is a wall's upper course
		// with another under it, or a rock set into a cliff
		if (const auto seat = look.Seats.find(p.Model); seat != look.Seats.end() && !p.OnCrag && p.Up.y > 0.999f)   // (what lies along the slope has its foot on it)
		{
			const float gap = SeatGap(seat->second, terrain, p, p.Height);
			const bool carried = std::any_of(a.begin(), a.end(), [&](const DecorPiece& q) { return p.AtSea && q.Model == p.Model && q.Height < p.Height - 0.1f && glm::length(q.At - p.At) < 0.2f; });
			const bool wall = !p.Hand && DecorSpot("cliff", terrain, content.Island, p.At, facingAt);
			++seated;
			if (gap > 0.2f && !carried && !wall) { ++hanging; std::printf("  %s at plan %.1f, %.1f hangs %.2f m\n", p.Model.c_str(), p.At.x, -p.At.y, gap); }
		}
		if (p.Hand) continue;
		inside += taken(p.At.x, p.At.y);
		onPath += PathInfluence(content.Island, WorldToPlan(p.At.x, p.At.y)) > (p.Verge ? 0.97f : 0.5f) || (p.Verge && p.Scale > 0.5f && p.Model == "real_boulder");   // (the verge has pebbles and tufts, the way itself nothing)
		verge += p.Verge;
		floating += p.Model != "real_ivy" && p.Up.y > 0.999f && p.Height > terrain.GetHeight(p.At.x, p.At.y) + 0.05f;
	}
	std::printf("  in a footprint %d, on a path %d, floating %d; %d on the verges\n", inside, onPath, floating, verge);
	std::printf("  seated %d, hanging %d\n", seated, hanging);
	Check(seated > 1000 && hanging == 0, "no piece hangs over its ground");
	Check(verge > 200, "the paths' verges have their stones and tufts");
	Check(inside == 0 && onPath == 0 && floating == 0, "no piece in a footprint, on a path or in the air");

	// what of it stands in the way: only the models named, only where a goal has put them, and never on a path
	// what lives there: every model of it, no gull through the ground, no fish through the bed or in the air but a dolphin's leap, no boat aground
	{
		const LookLife& life = look.Life;
		Check(!life.Flocks.empty() && !life.Schools.empty() && !life.Butterflies.empty() && !life.Lizards.empty() && !life.Sails.empty() && !life.Effects.empty(), "the look has its life");
		for (const char* model : { "real_gull", "real_gull_body", "real_gull_arm", "real_gull_arm_left", "real_gull_hand", "real_gull_hand_left", "real_dolphin", "real_dolphin_tail", "real_bass", "real_bass_tail",
			"real_butterfly_0", "real_butterfly_0_left", "real_butterfly_1", "real_butterfly_1_left", "real_lizard", "real_llaut_sail" })
			if (!visuals.Models.count(model)) { std::printf("  life: %s\n", model); Check(false, "an animal's model exists"); }
		const auto bed = [&](float x, float z) { return terrain.GetHeight(std::clamp(x, lo.x, hi.x), std::clamp(z, lo.y, hi.y)); };
		std::vector<GB::BirdPose> birds;
		std::vector<GB::FishPose> fish;
		glm::vec3 lowest(0.0f);
		float overGround = 1e9f, overBed = 1e9f, underSurface = 1e9f, keel = 1e9f;
		for (float t = 0.0f; t < 600.0f; t += 0.7f)
		{
			birds.clear();
			for (const GB::BirdFlock& f : life.Flocks) GB::PoseFlock(f, t, birds);
			for (const GB::BirdPose& b : birds)
				if (const float gap = b.Position.y - std::max(bed(b.Position.x, b.Position.z), 0.0f); gap < overGround) { overGround = gap; lowest = b.Position; }
			for (const GB::FishSchool& f : life.Schools)
			{
				fish.clear();
				GB::PoseSchool(f, t, fish);
				for (const GB::FishPose& p : fish)
				{
					overBed = std::min(overBed, p.Position.y - bed(p.Position.x, p.Position.z));
					if (f.Kind != GB::FishKind::Dolphin) underSurface = std::min(underSurface, f.Surface - p.Position.y);
				}
			}
			for (const LookLife::Sail& s : life.Sails)
			{
				float yaw = 0.0f;
				const glm::vec2 at = SailAt(s, 2.0 * t, yaw), next = SailAt(s, 2.0 * t + 0.1, yaw);
				keel = std::min(keel, -bed(at.x, at.y));
				if (glm::length(next - at) > 0.1f) { const glm::vec2 way = glm::normalize(next - at); Check(glm::dot(way, glm::vec2(std::sin(yaw), std::cos(yaw))) > 0.99f, "the boat goes where its bow points"); }
			}
		}
		std::printf("life: a gull %.1f m over the ground at least (at plan %.0f, %.0f), a fish %.2f over the bed and %.2f under the surface, %.1f m under a boat\n", overGround, lowest.x, -lowest.z, overBed, underSurface, keel);
		Check(overGround > 1.5f, "no gull flies into the ground");
		Check(overBed > 0.15f && underSurface > 0.1f, "the fish keep between the bed and the surface");
		Check(keel > 3.0f, "the boats under sail have water under them");
	}
	// a thing afloat keeps within its swell and its lean
	{
		Motion m;
		m.Type = "bob"; m.Amplitude = 0.1f; m.Period = 3.0f; m.Rate = 10.0f;
		bool within = IsKnownMotion("bob"), moves = false;
		for (float t = 0.0f; t < 60.0f; t += 0.21f)
		{
			const glm::mat4 b = MotionMatrix(m, t);
			within &= std::abs(b[3].y) <= 0.1001f && b[1].y > std::cos(glm::radians(12.0f));
			moves |= std::abs(b[3].y) > 0.05f;
		}
		Check(within && moves, "a buoy bobs within its swell");
	}
	for (const auto& [model, boxes] : look.Solids) Check((visuals.Models.count(model) || model == "villager") && !boxes.empty(), "a solid's model exists");
	{
		std::set<std::string> placed;
		for (const DecorPiece& p : look.Pieces) if (!p.Model.empty() && p.Ride.empty()) placed.insert(p.Model);
		for (const DecorRule& r : look.Rules) placed.insert(r.Model);
		for (const std::string& m : placed)
			if (!look.Solids.count(m) && !look.Soft.count(m)) { std::printf("  %s: neither in solids nor in soft\n", m.c_str()); Check(false, "every model placed says whether it stands in the way"); }
		for (const auto& [id, boxes] : look.ElementSolids) Check(content.FindElement(id) != nullptr, "elementSolids names an element");
		for (const char* bush : { "real_mastic", "real_mastic_big", "real_broom", "real_lavender", "real_canes", "real_vines", "real_pots_1" }) Check(look.Soft.count(bush) == 1, "the bushes and the small things are walked through");
	}
	for (const auto& [model, size] : look.Clears) Check(visuals.Models.count(model) && size.x > 0.0f && size.y > 0.0f, "a floor's model exists");
	if (argc > 1 && std::strcmp(argv[1], "overlaps") == 0)   // what stands in what: each pair, how deep, to look at
	{
		struct Thing { std::string Name, Needs, Until; bool Hand; std::vector<GB::SolidObstacle> Solids; };
		std::vector<Thing> things;
		for (DecorPiece p : a)
		{
			Thing t{ p.Model, p.Needs, p.Until, p.Hand, {} };
			p.Needs.clear(); p.Until.clear();
			AddDecorSolids(look, { p }, [](const std::string&) { return true; }, t.Solids);
			if (!t.Solids.empty()) things.push_back(std::move(t));
		}
		ColliderSet colliders;
		Check(LoadColliders(dir + "/colliders.json", colliders).empty(), "the colliders load");
		ApplyLookSolids(look, colliders);
		for (const std::vector<Placement>* list : std::initializer_list<const std::vector<Placement>*>{ &content.Layout, &features })
			for (const Placement& p : *list)
				if (const Element* e = content.FindElement(p.Element))
				{
					Thing t{ p.Element, "", "", true, {} };
					AddElementSolids(colliders.Of(*e), { p.X, terrain.GetHeight(p.X, p.Z), p.Z }, p.Yaw, p.Scale, t.Solids);
					if (!t.Solids.empty()) things.push_back(std::move(t));
				}
		const auto depth = [](const GB::SolidObstacle& o, const GB::SolidObstacle& q)   // how far one would have to move, flat (0: they do not touch)
		{
			if (std::min(o.Top, q.Top) - std::max(o.Bottom, q.Bottom) < 0.1f) return 0.0f;
			float least = 1e9f;
			const auto half = [](const GB::SolidObstacle& s, glm::vec2 d) { return s.Round ? s.HalfSize.x : s.HalfSize.x * std::abs(glm::dot(d, { std::cos(s.Yaw), -std::sin(s.Yaw) })) + s.HalfSize.y * std::abs(glm::dot(d, { std::sin(s.Yaw), std::cos(s.Yaw) })); };
			for (const float yaw : { o.Yaw, o.Yaw + 1.5708f, q.Yaw, q.Yaw + 1.5708f })
			{
				const glm::vec2 d(std::cos(yaw), -std::sin(yaw));
				least = std::min(least, half(o, d) + half(q, d) - std::abs(glm::dot(d, o.Center - q.Center)));
			}
			return std::max(least, 0.0f);
		};
		for (const DecorPiece& p : a)   // and the plants set by hand
			if (const auto it = look.Spread.find(p.Model); p.Hand && it != look.Spread.end() && !look.Solids.count(p.Model))
			{
				const GB::SolidObstacle own{ p.At, glm::vec2(0.6f * it->second * p.Scale), 0.0f, p.Height, p.Height + 0.5f, true };
				for (const Thing& t : things)
					for (const auto& q : t.Solids)
						if (const float v = depth(own, q); v > 0.12f) { std::printf("plant %.2f  %s  %s  at plan %.1f %.1f\n", v, p.Model.c_str(), t.Name.c_str(), p.At.x, -p.At.y); break; }
			}
		for (size_t i = 0; i < things.size(); ++i)
			for (size_t k = i + 1; k < things.size(); ++k)
			{
				const Thing &x = things[i], &y = things[k];
				if ((!x.Hand && !y.Hand) || (!x.Until.empty() && x.Until == y.Needs) || (!y.Until.empty() && y.Until == x.Needs)) continue;
				float deep = 0.0f;
				glm::vec2 at(0.0f);
				for (const auto& o : x.Solids) for (const auto& q : y.Solids) if (const float v = depth(o, q); v > deep) { deep = v; at = 0.5f * (o.Center + q.Center); }
				if (deep > 0.12f && !(x.Name == y.Name && x.Name == "real_drywall") && !(x.Name.rfind("house_f", 0) == 0 && y.Name.rfind("house_f", 0) == 0))   // (walls end to end, and the phases of the house)
					std::printf("overlap %.2f  %s  %s  at plan %.1f %.1f\n", deep, x.Name.c_str(), y.Name.c_str(), at.x, -at.y);
			}
		return 0;
	}
	std::vector<GB::SolidObstacle> before, after;
	AddDecorSolids(look, a, [](const std::string&) { return false; }, before);
	AddDecorSolids(look, a, [](const std::string&) { return true; }, after);
	int blocking = 0;
	for (const GB::SolidObstacle& o : after)
	{
		const glm::vec2 ax(std::cos(o.Yaw), -std::sin(o.Yaw)), az(std::sin(o.Yaw), std::cos(o.Yaw));
		for (float v = -1.0f; v <= 1.0f; v += 0.25f)
			for (float u = -1.0f; u <= 1.0f; u += 0.25f)
			{
				if (o.Round && u * u + v * v > 1.0f) continue;
				const glm::vec2 at = o.Center + ax * (u * o.HalfSize.x) + az * (v * o.HalfSize.y);
				if (PathInfluence(content.Island, WorldToPlan(at.x, at.y)) <= 0.9f) continue;   // (the way itself, not its verge)
				const float up = terrain.GetHeight(at.x, at.y);
				if (o.Top < up + kSolidStepHeight || o.Bottom > up + 1.8f) continue;   // (under the way, or over the head)
				++blocking;
				const DecorPiece* whose = nullptr;
				for (const DecorPiece& p : a) if (look.Solids.count(p.Model) && (!whose || glm::distance(p.At, o.Center) < glm::distance(whose->At, o.Center))) whose = &p;
				std::printf("  a solid on a path at plan %.1f, %.1f (%s, scale %.2f, %s, %.1f to %.1f m over the ground)\n", at.x, -at.y, whose ? whose->Model.c_str() : "?", whose ? whose->Scale : 0.0f,
					whose && whose->Hand ? "by hand" : "by a rule", o.Bottom - terrain.GetHeight(at.x, at.y), o.Top - terrain.GetHeight(at.x, at.y));
				u = v = 2.0f;
			}
	}
	std::printf("solids: %zu, %zu before the goals are built, %d on a path\n", after.size(), before.size(), blocking);
	Check(!before.empty() && after.size() > before.size() && blocking == 0, "the solids stand off the paths");

	for (const std::string& t : look.Tilts) Check(content.FindElement(t) != nullptr, "what lies along the slope is an element");

	// the stream: water in its bed all the way down, never over its banks nor over a path, and nothing of the dry ground growing in it
	{
		const IslandDesc& wet = content.Island;
		Check(island.StreamWater.empty() && wet.StreamWater.size() > 100, "only the look puts water in the stream");
		const auto bank = [&](const glm::vec2& q) { return IslandHeight(wet, q.x, -q.y); };
		int falls = 0, dry = 0, spilt = 0, roads = 0;
		for (size_t i = 0; i < wet.StreamWater.size(); ++i)
		{
			const IslandDesc::WaterPoint& p = wet.StreamWater[i];
			if (i > 0 && wet.StreamWater[i - 1].Level - p.Level >= IslandDesc::kWaterfall) { ++falls; std::printf("  a fall of %.1f m at %.1f, %.1f\n", wet.StreamWater[i - 1].Level - p.Level, p.At.x, p.At.y); }
			if (p.Level < 0.3f) continue;   // (its mouth is the sea's)
			const glm::vec2 way = glm::normalize(wet.StreamWater[std::min(i + 1, wet.StreamWater.size() - 1)].At - wet.StreamWater[i ? i - 1 : 0].At), side(way.y, -way.x);
			const bool road = PathInfluence(wet, p.At) > 0.02f;   // (under the bridge)
			if (road) ++roads;
			else if (bank(p.At) > p.Level - 0.1f) { ++dry; std::printf("  dry at %.1f, %.1f: %.2f over %.2f\n", p.At.x, p.At.y, bank(p.At), p.Level); }
			const bool brink = i + 1 < wet.StreamWater.size() && p.Level - wet.StreamWater[i + 1].Level >= IslandDesc::kWaterfall;
			for (const float s : { -1.0f, 1.0f })
				if (!road && !brink && bank(p.At + side * s * (p.Half + 1.6f)) < p.Level) { ++spilt; std::printf("  spilt at %.1f, %.1f side %.0f: %.2f under %.2f\n", p.At.x, p.At.y, s, bank(p.At + side * s * (p.Half + 1.6f)), p.Level); }
		}
		Check(falls == 3, "three waterfalls");
		Check(dry == 0, "its bed lies under its water");
		if (spilt || roads > 12) std::printf("  spilt %d, under the road %d of %zu\n", spilt, roads, wet.StreamWater.size());
		Check(spilt == 0, "its banks hold it");
		Check(roads > 0 && roads < 12, "it passes under one path");
		int swimming = 0;
		for (const DecorPiece& p : a)
			if (!p.Hand && (p.Model == "real_mastic_big" || p.Model == "real_lavender" || p.Model == "real_drygrass") && StreamSide(wet, WorldToPlan(p.At.x, p.At.y)) < 0.0f) ++swimming;
		Check(swimming == 0, "no bush stands in the stream");
	}

	// a broken look is refused, and what was there stays
	const std::filesystem::path bad = std::filesystem::temp_directory_path() / "gb_look_test";
	std::filesystem::create_directories(bad);
	std::ofstream(bad / "look_bad.json") << R"({"pack": "x", "scatter": [{"model": "real_ivy", "where": "moon"}]})";
	Check(!LoadLook(bad.string(), "bad", look).empty() && look.Layers.size() == 7, "an unknown place is refused");
	std::ofstream(bad / "look_flat.json") << R"({"pack": "x", "solids": {"real_table": [[0, 0, 1, 1, 0]]}})";
	Check(!LoadLook(bad.string(), "flat", look).empty() && !look.Solids.empty(), "a solid without a height is refused");
	std::ofstream(bad / "look_dry.json") << R"({"pack": "x", "life": {"fish": [{"x": 0, "y": 0, "top": 1, "bottom": -1}]}})";
	Check(!LoadLook(bad.string(), "dry", look).empty() && !look.Life.Schools.empty(), "a school out of the water is refused");
	std::ofstream(bad / "look_box.json") << R"({"pack": "x", "life": {"effects": [{"kind": "leaves"}]}})";
	Check(!LoadLook(bad.string(), "box", look).empty(), "leaves without a place are refused");
	Check(!LoadLook(bad.string(), "none", look).empty(), "a look that is not there is refused");
	std::filesystem::remove_all(bad);

	// the ground's pictures: only of the right size, and only before the set is asked for
	namespace Layers = GB::TerrainLayerTextures;
	const auto picture = [](uint32_t side, uint8_t value) { GB::Image i; i.Width = i.Height = side; i.Pixels.assign(size_t(side) * side * 4, value); return i; };
	const uint32_t side = Layers::Size(false, Layers::LookSet::Photo);
	std::vector<Layers::PhotoLayer> small(1), right(1);
	small[0].Kind = right[0].Kind = 3;
	small[0].Albedo = small[0].Surface = picture(64, 128);
	right[0].Albedo = right[0].Surface = picture(side, 128);
	right[0].TileMetres = 7.0f;
	Check(!Layers::SetPhotoLayers(small), "a picture of another size is refused");
	Check(Layers::SetPhotoLayers(right), "the right one is taken");
	Check(Layers::Looks(Layers::LookSet::Photo)[3].TileMetres == 7.0f && Layers::Looks(Layers::LookSet::CrispMeadow)[3].TileMetres != 7.0f, "only the photo set changes");
	Check(!Layers::SetPhotoLayers(right), "and it does not change once asked for");

	std::printf(s_Failures ? "%d failures\n" : "ok\n", s_Failures);
	return s_Failures ? 1 : 0;
}
