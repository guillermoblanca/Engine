// La isla que se hace sola: the arrival by sea (Arrival.h) on the island's real ground, the dock's floor (Look::Decks), the waves' sound and
// the plane the holograms hang on (HoloPlane.h).
//   - the boat's course is over deep water from end to end, never jumps nor turns on a point, and ends still beside the dock, where the moored
//     boat of the look lies;
//   - its lines fit the screen and have their Spanish; the black covers both ends and nothing between;
//   - one lands on the planks, dry, and walks off the dock by its gangway onto the sand, and back up;
//   - a point of a turned pane projected to the screen comes back; a pane that is not turned is where it was laid out;
//   - the waves' sound is one loop without a step at its join.
#include "Arrival.h"
#include "Colliders.h"
#include "HoloPlane.h"
#include "IslandShape.h"
#include "Look.h"
#include "Sfx.h"
#include "GB/Game/CharacterController.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace GB::Incremental;

namespace
{
	int s_Failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { ++s_Failures; std::printf("FAIL: %s\n", what.c_str()); }
	}

	// The player walked straight to a point of the plan; how far from it they end.
	float WalkTo(GB::CharacterController& pc, const GB::CharacterWorld& world, glm::vec2 plan)
	{
		const glm::vec2 to = PlanToWorld(plan);
		float left = 1e9f;
		for (int i = 0; i < 60 * 12; ++i)
		{
			const glm::vec2 d = to - glm::vec2(pc.GetPosition().x, pc.GetPosition().z);
			left = glm::length(d);
			if (left < 0.25f) break;
			GB::CharacterInput in;
			in.Move = { 0.0f, 1.0f };
			in.CameraYaw = std::atan2(-d.x, -d.y);
			pc.Step(in, world, 1.0f / 60.0f);
		}
		return left;
	}
}

int GBTest_incremental_arrival(int, char**)
{
	const std::string dir = DefaultContentDir();
	Content content;
	std::string error = content.Load(dir);
	if (!error.empty()) { std::printf("FAIL: %s\n", error.c_str()); return 1; }
	Look look;
	Check(LoadLook(dir, "real", look).empty(), "the look loads");
	ApplyLookGround(look, content);
	const IslandGround island = BuildIslandGround(content.Island);
	const auto ground = [&](float x, float z) { return island.TerrainPtr->GetHeight(x, z); };

	Arrival arrival;
	error = arrival.Read(dir + "/" + look.Story);
	Check(error.empty() && !arrival.Empty(), "the story has its arrival: " + error);
	if (arrival.Empty()) return 1;
	{
		float shallow = 1e9f, fastest = 0.0f, turned = 0.0f;
		Arrival::Pose before = arrival.At(0.0f);
		for (float t = 0.0f; t <= arrival.Seconds; t += 0.05f)
		{
			const Arrival::Pose p = arrival.At(t);
			const glm::vec2 bow(std::sin(p.Yaw), std::cos(p.Yaw)), side(bow.y, -bow.x);
			for (float along : { -3.2f, -1.6f, 0.0f, 1.6f, 3.2f })
				for (float across : { -1.0f, 0.0f, 1.0f })
				{
					const glm::vec2 q = p.At + bow * along + side * across;
					shallow = std::min(shallow, -ground(q.x, q.y));
				}
			fastest = std::max(fastest, glm::length(p.At - before.At) / 0.05f);
			turned = std::max(turned, std::fabs(std::remainder(p.Yaw - before.Yaw, 6.2831853f)) / 0.05f);
			before = p;
		}
		std::printf("arrival: %.0f m in %.0f s, at most %.1f m/s and %.0f degrees a second; the shallowest water under the hull %.2f m\n", arrival.Length(), arrival.Seconds, fastest, glm::degrees(turned), shallow);
		Check(shallow > 0.75f, "the hull (0.42 m) never comes near the bottom");
		Check(fastest < 7.0f && turned < glm::radians(35.0f), "it sails as a boat does");
		const Arrival::Pose berth = arrival.At(arrival.Seconds);
		Check(berth.Speed == 0.0f && glm::length(arrival.At(arrival.Seconds - 2.5f).At - berth.At) < 0.1f, "it lies still before the black");
		bool moored = false;
		for (const DecorPiece& d : PlaceDecor(look, *island.TerrainPtr, content.Island, [](float, float) { return false; }))
			moored |= d.Model == "real_llaut" && glm::length(d.At - berth.At) < 0.3f && std::fabs(std::remainder(glm::radians(d.Yaw) - berth.Yaw, 6.2831853f)) < 0.2f;
		Check(moored, "the moored boat of the look is the one that came in");
	}
	{
		Check(arrival.Black(0.0f) == 1.0f && arrival.Black(arrival.Seconds) == 1.0f, "black at both ends");
		for (float t = 5.0f; t < arrival.Seconds - 2.0f; t += 0.5f) Check(arrival.Black(t) == 0.0f, "and clear between");
		std::ifstream file(dir + "/lang/es.json");
		const nlohmann::json es = nlohmann::json::parse(file);
		for (const Arrival::Said& l : arrival.Lines)
		{
			float strength = 0.0f;
			const std::string* said = arrival.Line(l.At + 2.0f, strength);
			Check(said && *said == l.Line && strength == 1.0f, "said at its time: " + l.Line);
			Check(es["ui"].contains(l.Line), "'" + l.Line + "' has its Spanish");
			Check(l.At < arrival.TitleAt - 5.5f || l.At > arrival.TitleAt + arrival.TitleFor, "a line and the title are not there at once");
		}
		Check(es["ui"].contains(arrival.Landed) && es["ui"].contains("Space: skip"), "the landing's words have their Spanish");
	}

	// ---- the dock
	{
		GB::CharacterWorld world = GB::MakeTerrainCharacterWorld(*island.TerrainPtr);
		AddDecks(look, world);
		GB::CharacterController pc;
		PlayerBody(pc.Config, content.Hand.Controller);
		const glm::vec2 land = PlanToWorld(arrival.Land);
		pc.SetPosition(world, land.x, land.y, 0.0f);
		const float deck = pc.GetPosition().y, sand = ground(PlanToWorld({ 4.0f, 6.5f }).x, PlanToWorld({ 4.0f, 6.5f }).y);
		std::printf("dock: the planks at %.2f m, the sand by it at %.2f m, the bottom under where one lands at %.2f m\n", deck, sand, ground(land.x, land.y));
		Check(deck > 0.6f && deck > ground(land.x, land.y) + 1.0f, "one lands on the planks, over the water");
		Check(WalkTo(pc, world, { 4.0f, -4.4f }) < 0.3f && std::fabs(pc.GetPosition().y - deck) < 0.05f, "along the dock");
		Check(WalkTo(pc, world, { 4.0f, 6.5f }) < 0.3f && std::fabs(pc.GetPosition().y - sand) < 0.1f, "down the gangway to the sand");
		Check(WalkTo(pc, world, { 4.0f, 0.0f }) < 0.3f && std::fabs(pc.GetPosition().y - deck) < 0.05f, "and up again");
	}

	// ---- the holograms' plane
	{
		const HoloEye eye = HoloEye::Of(1280.0f, 720.0f, 70.0f);
		HoloPlane flat;
		flat.Pivot = { 200.0f, 100.0f };
		Check(glm::length(flat.Project({ 340.0f, 220.0f }, 0.0f, eye) - glm::vec2(340.0f, 220.0f)) < 1e-2f, "a pane that is not turned is where it was laid out");
		float worst = 0.0f;
		for (float yaw : { -0.62f, -0.3f, 0.0f, 0.3f, 0.62f })
			for (float pitch : { -0.5f, 0.0f, 0.5f })
				for (float x = -200.0f; x <= 200.0f; x += 80.0f)
					for (float y = -120.0f; y <= 120.0f; y += 60.0f)
					{
						HoloPlane p;
						p.Pivot = { 420.0f, 260.0f };
						p.Yaw = yaw;
						p.Pitch = pitch;
						p.Curve = 26.0f;
						p.Half = 220.0f;
						p.Shift = { 6.0f, -4.0f };
						const glm::vec2 at = p.Pivot + glm::vec2(x, y);
						worst = std::max(worst, glm::length(p.Unproject(p.Project(at, 16.0f, eye), 16.0f, eye) - at));
					}
		Check(worst < 0.1f, "the mouse finds the point of a turned pane (" + std::to_string(worst) + " px)");
		HoloPlane turned = flat;
		turned.Pivot = eye.Centre;
		turned.Yaw = 0.4f;
		const float right = turned.Project(eye.Centre + glm::vec2(100.0f, 0.0f), 0.0f, eye).x - eye.Centre.x, left = eye.Centre.x - turned.Project(eye.Centre - glm::vec2(100.0f, 0.0f), 0.0f, eye).x;
		Check(right < left, "the side that turns away shrinks");
	}

	// ---- the waves' sound
	{
		const auto surf = Sfx::Surf();
		const std::vector<float>& s = surf->Samples();
		float step = 0.0f;
		for (size_t i = 1; i < s.size(); ++i) step = std::max(step, std::fabs(s[i] - s[i - 1]));
		Check(surf->Duration() > 12.9f && surf->Duration() < 13.1f && surf->Peak() <= 0.81f && surf->Rms() > 0.02f, "two waves long, never clipping, audible");
		Check(std::fabs(s.front() - s.back()) <= step, "it loops without a click");
	}

	if (s_Failures == 0) std::printf("incremental_arrival: OK\n");
	return s_Failures == 0 ? 0 : 1;
}
