// The people of a shared game (tools/realistic/people.py): four persons and the clips that move them, on one skeleton with the names of Mixamo's.
//   GBRenderTests incremental_people                                      checks the pack's
//   GBRenderTests incremental_people bake <packs/full> <models folder>    makes people_clips.gltf of the pack's clips, for person_1's skeleton
#include "GB/Animation/Retarget.h"
#include "GB/Assets/Model.h"
#include "GB/Assets/Pose.h"
#include "IncrementalData.h"
#include "People.h"
#include "Players.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

using namespace GB;
using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what.c_str()); ++failures; }
	}

	struct Take { const char* File; const char* Name; };
	const Take kTakes[] = { { "idle", "idle" }, { "walking", "walk" }, { "standard run", "run" }, { "Standing Walk Back", "back" },
		{ "left strafe walking", "left" }, { "right strafe walking", "right" }, { "Standing Run Back", "run_back" }, { "left strafe", "run_left" }, { "right strafe", "run_right" }, { "jump", "jump" },  { "wheelbarrow idle", "barrow_idle" }, { "wheelbarrow walk", "barrow_walk" }, { "dig and plant seeds", "sow" },
		{ "plant tree", "plant" }, { "watering", "water" }, { "pick fruit", "pick" }, { "pull plant", "pull" }, { "kneeling idle", "kneel" },
		{ "happy hand gesture", "cheer" }, { "acknowledging", "nod" } };

	// The clips on the target's skeleton as a .gltf of bones only: turns in shorts, the hips' way without its travel (whoever plays it moves it).
	bool Bake(const std::string& pack, const std::string& models)
	{
		const std::unique_ptr<Model> bot = Model::Load(pack + "/X Bot.fbx"), person = Model::Load(models + "/person_1.gltf");
		if (!bot || !person) return false;
		std::vector<uint8_t> blob;
		nlohmann::json doc, nodes = nlohmann::json::array(), views = nlohmann::json::array(), accessors = nlohmann::json::array(), animations = nlohmann::json::array();
		const auto accessor = [&](const void* data, size_t bytes, size_t count, const char* type, int component, bool normalized) {
			while (blob.size() % 4) blob.push_back(0);
			views.push_back({ { "buffer", 0 }, { "byteOffset", blob.size() }, { "byteLength", bytes } });
			blob.insert(blob.end(), static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + bytes);
			accessors.push_back({ { "bufferView", views.size() - 1 }, { "componentType", component }, { "count", count }, { "type", type } });
			if (normalized) accessors.back()["normalized"] = true;
			return accessors.size() - 1;
		};
		for (const ModelNode& n : person->GetNodes())
		{
			nlohmann::json node = { { "name", n.Name }, { "translation", { n.Translation.x, n.Translation.y, n.Translation.z } } };
			if (!n.Children.empty()) node["children"] = n.Children;
			nodes.push_back(node);
		}
		for (const Take& take : kTakes)
		{
			std::string report;
			const size_t before = bot->GetClips().size();
			if (!bot->AppendAnimations(pack + "/" + take.File + ".fbx", &report)) { std::fprintf(stderr, "%s: %s\n", take.File, report.c_str()); return false; }
			const int from = static_cast<int>(std::max(before, bot->GetClips().size() - 1));
			const RetargetMap map = BuildRetargetMap(*bot, *person);
			const int made = RetargetClip(*bot, std::min(from, static_cast<int>(bot->GetClips().size()) - 1), *person, map);
			if (made < 0) { std::fprintf(stderr, "%s: cannot be retargeted\n", take.File); return false; }
			AnimationClip clip = person->GetClips()[static_cast<size_t>(made)];
			nlohmann::json samplers = nlohmann::json::array(), channels = nlohmann::json::array();
			size_t times = 0;
			glm::vec3 travel{ 0.0f };
			for (AnimationChannel& c : clip.Channels)
			{
				const size_t keys = c.Times.size();
				if (samplers.empty())
				{
					times = accessor(c.Times.data(), keys * 4, keys, "SCALAR", 5126, false);
					accessors.back()["min"] = { c.Times.front() };
					accessors.back()["max"] = { c.Times.back() };
				}
				size_t values;
				if (c.Target == AnimationTarget::Rotation)
				{
					std::vector<int16_t> q(c.Values.size());
					for (size_t i = 0; i < q.size(); ++i) q[i] = static_cast<int16_t>(std::lround(glm::clamp(c.Values[i], -1.0f, 1.0f) * 32767.0f));
					values = accessor(q.data(), q.size() * 2, keys, "VEC4", 5122, true);
				}
				else
				{
					const size_t last = (keys - 1) * 3;
					travel = { c.Values[last] - c.Values[0], 0.0f, c.Values[last + 2] - c.Values[2] };
					if (glm::length(travel) < 0.25f) travel = glm::vec3(0.0f);
					for (size_t k = 0; k < keys; ++k)
						for (int a : { 0, 2 }) c.Values[k * 3 + static_cast<size_t>(a)] -= travel[a] * static_cast<float>(k) / static_cast<float>(keys - 1);
					values = accessor(c.Values.data(), c.Values.size() * 4, keys, "VEC3", 5126, false);
				}
				samplers.push_back({ { "input", times }, { "output", values } });
				channels.push_back({ { "sampler", samplers.size() - 1 }, { "target", { { "node", c.Node }, { "path", c.Target == AnimationTarget::Rotation ? "rotation" : "translation" } } } });
			}
			animations.push_back({ { "name", take.Name }, { "samplers", samplers }, { "channels", channels } });
			std::printf("%-12s %5.2f s  %5.2f m/s (%.2f, %.2f)\n", take.Name, clip.Duration, glm::length(travel) / clip.Duration, travel.x, travel.z);
		}
		doc = { { "asset", { { "version", "2.0" }, { "generator", "GB realistic pack" } } }, { "scene", 0 }, { "scenes", { { { "nodes", person->GetRootNodes() } } } }, { "nodes", nodes },
			{ "accessors", accessors }, { "bufferViews", views }, { "animations", animations }, { "buffers", { { { "byteLength", blob.size() }, { "uri", "people_clips.bin" } } } } };
		std::ofstream(models + "/people_clips.gltf") << doc.dump();
		std::ofstream(models + "/people_clips.bin", std::ios::binary).write(reinterpret_cast<const char*>(blob.data()), static_cast<std::streamsize>(blob.size()));
		return true;
	}
}

int GBTest_incremental_people(int argc, char** argv)
{
	if (argc > 3 && std::strcmp(argv[1], "bake") == 0) return Bake(argv[2], argv[3]) ? 0 : 1;

	People people;
	const std::string error = people.Load(DefaultContentDir(), DefaultContentDir() + "/../..");
	Check(error.empty(), error);
	if (failures) return 1;
	Check(people.Count() >= static_cast<size_t>(kPlayersMost), "a body for each place");
	for (size_t i = 0; i < people.Count(); ++i)
	{
		const Model& m = people.Body(i);
		const std::string who = "person " + std::to_string(i + 1);
		Check(m.GetSkins().size() == 1 && m.GetSkins()[0].Joints.size() == 52 && m.GetTriangleCount() > 15000 && m.GetTriangleCount() < 42000, who + ": its bones and its triangles");
		Check(m.GetBoundsMax().y > 1.4f && m.GetBoundsMax().y < 1.95f && std::abs(m.GetBoundsMin().y) < 0.02f, who + ": of a person's height, on its feet");
		for (const Model::Primitive& p : m.GetPrimitives(0))
		{
			float worst = 0.0f;
			for (const SkinVertex& v : p.Skin) worst = std::max(worst, std::abs(v.Weights[0] + v.Weights[1] + v.Weights[2] + v.Weights[3] - 1.0f));
			Check(p.HasSkin() && worst < 0.01f, who + ": all its skin hangs from its bones");
		}
	}

	const auto bone = [](const Person& p, const char* name) { return glm::vec3(p.Root() * p.Instance().GetNodeWorld(p.Instance().GetModel().FindNode(std::string("mixamorig:") + name))[3]); };
	// ---- walking and running: the foot on the ground stays where it stepped, no foot goes under it, and the steps are counted
	for (const float speed : { 1.65f, 4.4f })
		for (size_t i = 0; i < people.Count(); ++i)
		{
			Person p(people, i);
			PersonState s;
			s.Velocity = { 0.0f, 0.0f, speed };
			const float dt = 1.0f / 120.0f;
			float slip = 0.0f, low = 1.0f, high = 0.0f;
			int steps = 0, still = 0;
			glm::vec3 before[2]{};
			for (int k = 0; k < 480; ++k)
			{
				s.At.z += speed * dt;
				p.Update(s, dt);
				glm::vec3 at;
				if (k > 120 && p.Stepped(at)) ++steps;
				const glm::vec3 feet[2] = { bone(p, "LeftToeBase"), bone(p, "RightToeBase") };
				if (k > 120)
				{
					const int down = feet[0].y < feet[1].y ? 0 : 1;
					low = std::min(low, feet[down].y);
					high = std::max(high, feet[1 - down].y);
					if (feet[down].y < 0.05f) { slip += std::abs(feet[down].z - before[down].z) / dt; ++still; }
				}
				before[0] = feet[0];
				before[1] = feet[1];
			}
			const std::string who = "person " + std::to_string(i + 1) + " at " + std::to_string(speed);
			std::printf("%s: %d steps in 3 s, the lowest toe %.3f, the highest %.3f, the foot down slides %.2f m/s\n", who.c_str(), steps, low, high, still ? slip / static_cast<float>(still) : -1.0f);
			Check(steps >= (speed < 2.0f ? 5 : 7) && steps <= (speed < 2.0f ? 8 : 12), who + ": its steps");
			Check(low > 0.0f && low < 0.08f && high > 0.08f, who + ": its feet on the ground");
			Check(still > 20 && slip / static_cast<float>(still) < 0.45f * speed, who + ": it does not slide");
		}

	// ---- what they do
	const auto after = [&](size_t who, PersonState s, float seconds, bool act)
	{
		auto p = std::make_unique<Person>(people, who);
		const std::string what = s.Act;
		s.Act.clear();
		for (int k = 0; k < 30; ++k) p->Update(s, 0.02f);
		s.Act = what;
		if (act) s.ActCount = 1;
		for (float t = 0.0f; t < seconds - 0.001f; t += 0.02f) p->Update(s, 0.02f);
		return p;
	};
	for (size_t i = 0; i < static_cast<size_t>(kPlayersMost); ++i)   // (those of the village do not work)
	{
		PersonState s;
		s.Act = "chop";
		const auto up = after(i, s, 0.36f, true), hit = after(i, s, 0.52f, true);
		const glm::vec3 raised = up->Tool() * glm::vec4(0.0f, 0.72f, 0.0f, 1.0f), blow = hit->Tool() * glm::vec4(-0.15f, 0.72f, 0.0f, 1.0f);
		Check(raised.y > 1.45f && raised.z < 0.05f && raised.x < -0.2f, "the axe goes up over the right shoulder");
		Check(blow.z > 0.75f && blow.y > 0.6f && blow.y < 1.4f && std::abs(blow.x) < 0.5f, "and into the trunk before them");
		Check(glm::length(glm::vec3(hit->Hand(true)[3]) - glm::vec3(hit->Hand(false)[3])) < 0.26f, "with both hands on it");
		PersonState l;
		l.Hold = Holding::Load;
		l.Velocity = { 0.0f, 0.0f, 1.6f };
		const auto load = after(i, l, 0.5f, false);
		const glm::vec3 at = load->Load()[3];
		Check(at.y > 0.85f && at.y < 1.35f && at.z > 0.2f && at.z < 0.6f, "the load lies on the forearms, before the chest");
		PersonState d;
		d.Act = "chop";
		d.ActSeconds = 0.5f;
		const auto done = after(i, d, 1.4f, true), rest = after(i, PersonState{}, 1.4f, false);
		Check(glm::length(bone(*done, "RightHand") - bone(*rest, "RightHand")) < 0.03f, "a blow done, the arms come back");
	}
	for (const char* act : { "chop", "mine", "saw", "reap", "work", "stoop", "cast", "fish", "haul", "light", "sit", "hang", "sow", "plant", "water", "pick", "pull", "kneel", "cheer", "nod" })
	{
		PersonState s;
		s.Act = act;
		for (float t : { 0.1f, 0.5f, 1.0f, 3.0f })
		{
			const auto p = after(1, s, t, true);
			const float head = bone(*p, "Head").y;
			Check(std::isfinite(head) && head > 0.5f && head < 1.75f, std::string("a pose of a person: ") + act);
		}
	}
	// ---- turning: the short way
	Person p(people, 0);
	PersonState s;
	s.Yaw = 3.0f;
	p.Update(s, 0.02f);
	s.Yaw = -3.0f;
	for (int k = 0; k < 3; ++k) { p.Update(s, 0.02f); Check(p.Root()[2].z < -0.9f, "it turns the short way"); }
	return failures ? 1 : 0;
}
