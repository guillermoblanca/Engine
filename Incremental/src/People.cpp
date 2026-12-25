#include "People.h"
#include "GB/Assets/Pose.h"
#include <nlohmann/json.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace GB::Incremental
{
	namespace
	{
		constexpr float kPi = 3.14159265f;
		const char* const kHips = "mixamorig:Hips";
		float Toward(float from, float to, float dt, float seconds) { return from + (to - from) * (1.0f - std::exp(-dt / std::max(seconds, 1e-4f))); }
		float Smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
	}

	std::string People::Load(const std::string& contentDir, const std::string& assets)
	{
		m_Models.clear();
		m_Clips.clear();
		std::ifstream file(contentDir + "/people.json");
		const nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
		if (j.is_discarded() || !j.contains("people")) return "people.json: cannot be read";
		const std::string dir = assets + "/" + j.value("models", "realistic/models");
		const std::unique_ptr<Model> takes = Model::Load(dir + "/people_clips.gltf");
		if (!takes) return "people.json: no clips in " + dir;
		const int takeHips = takes->FindNode(kHips);
		if (takeHips < 0) return "people_clips.gltf: no hips";
		std::vector<std::unique_ptr<Model>> models;
		for (const nlohmann::json& id : j["people"])
		{
			std::unique_ptr<Model> body = Model::Load(dir + "/" + id.get<std::string>() + ".gltf");
			const int hips = body ? body->FindNode(kHips) : -1;
			if (hips < 0) return "people.json: no body " + id.get<std::string>();
			// The skeletons are one and the same but for their lengths: the turns as they are, the hips' way at the height of these.
			const glm::vec3 rest = body->GetNodes()[static_cast<size_t>(hips)].Translation, from = takes->GetNodes()[static_cast<size_t>(takeHips)].Translation;
			const float scale = rest.y / from.y;
			std::vector<int> node(takes->GetNodes().size(), -1);
			for (size_t n = 0; n < node.size(); ++n) node[n] = body->FindNode(takes->GetNodes()[n].Name);
			for (AnimationClip clip : takes->GetClips())
			{
				std::erase_if(clip.Channels, [&](const AnimationChannel& c) { return node[static_cast<size_t>(c.Node)] < 0; });
				for (AnimationChannel& c : clip.Channels)
				{
					if (c.Target == AnimationTarget::Translation && c.Node == takeHips)
						for (size_t k = 0; k + 2 < c.Values.size(); k += 3)
							for (int a = 0; a < 3; ++a) c.Values[k + static_cast<size_t>(a)] = rest[a] + (c.Values[k + static_cast<size_t>(a)] - from[a]) * scale;
					c.Node = node[static_cast<size_t>(c.Node)];
				}
				body->AddClip(std::move(clip));
			}
			models.push_back(std::move(body));
		}
		if (models.empty()) return "people.json: nobody";
		const Model& first = *models.front();
		const int footL = first.FindNode("mixamorig:LeftFoot"), footR = first.FindNode("mixamorig:RightFoot");
		for (size_t i = 0; i < first.GetClips().size(); ++i)
		{
			Clip c;
			c.Index = static_cast<int>(i);
			c.Duration = first.GetClips()[i].Duration;
			const std::string& name = first.GetClips()[i].Name;
			if (const auto d = j["clips"].find(name); d != j["clips"].end())
			{
				c.Speed = d->value("speed", 0.0f);
				c.Loop = d->value("loop", true);
				c.Hit = d->value("hit", 0.0f);
			}
			if (c.Speed > 0.0f && footL >= 0 && footR >= 0)
			{
				// the feet of every gait in step: each clip begins where the left foot is farthest ahead of the right one, along the way it goes
				glm::vec3 way{ 0.0f, 0.0f, name.find("back") != std::string::npos ? -1.0f : 1.0f };
				if (name.find("left") != std::string::npos) way = { 1.0f, 0.0f, 0.0f };
				if (name.find("right") != std::string::npos) way = { -1.0f, 0.0f, 0.0f };
				float best = -1e9f;
				Pose pose;
				std::vector<glm::mat4> world;
				for (int k = 0; k < 48; ++k)
				{
					SampleClip(first, c.Index, c.Duration * static_cast<float>(k) / 48.0f, pose);
					PoseToWorld(first, pose, world);
					const float ahead = glm::dot(glm::vec3(world[static_cast<size_t>(footL)][3] - world[static_cast<size_t>(footR)][3]), way);
					if (ahead > best) { best = ahead; c.Phase = static_cast<float>(k) / 48.0f; }
				}
			}
			m_Clips[name] = c;
		}
		m_Walk = j.value("walk", std::vector<std::string>{});
		m_Run = j.value("run", std::vector<std::string>{});
		for (const auto& [act, clip] : j["acts"].items())
		{
			m_Acts[act] = clip.get<std::string>();
			if (!m_Clips.count(m_Acts[act])) return "people.json: no clip " + m_Acts[act];
		}
		for (const std::vector<std::string>* ring : { &m_Walk, &m_Run })
		{
			if (ring->size() != 4) return "people.json: walk and run are four clips each";
			for (const std::string& c : *ring) if (!m_Clips.count(c) || m_Clips[c].Speed <= 0.0f) return "people.json: no speed for the clip " + c;
		}
		for (const char* c : { "idle", "jump", "load", "barrow_idle", "barrow_walk", "grip" }) if (!m_Clips.count(c)) return std::string("people_clips.gltf: no clip ") + c;
		m_Models = std::move(models);
		return "";
	}

	const People::Clip* People::Find(const std::string& name) const
	{
		const auto it = m_Clips.find(name);
		return it == m_Clips.end() ? nullptr : &it->second;
	}

	std::string People::ActClip(const std::string& act) const
	{
		const auto it = m_Acts.find(act);
		return it == m_Acts.end() ? "" : it->second;
	}

	Person::Person(const People& people, size_t who) : m_People(people), m_Model(people.Body(who)), m_Instance(m_Model)
	{
		m_Pose = m_A = m_B = m_Instance.GetRestPose();
		m_Upper = MakeBoneMask(m_Model, "mixamorig:Spine");
		if (const int low = m_Model.FindNode("mixamorig:Spine"); low >= 0) m_Upper[static_cast<size_t>(low)] = 0.5f;
		m_Fist = MakeBoneMask(m_Model, "mixamorig:RightHand");
		if (const int wrist = m_Model.FindNode("mixamorig:RightHand"); wrist >= 0) m_Fist[static_cast<size_t>(wrist)] = 0.0f;
		m_Hips = m_Model.FindNode(kHips);
		m_FootL = m_Model.FindNode("mixamorig:LeftFoot");
		m_FootR = m_Model.FindNode("mixamorig:RightFoot");
		m_Leg = m_Instance.GetRestPose()[static_cast<size_t>(m_Hips)].T.y / people.Body(0).GetNodes()[static_cast<size_t>(people.Body(0).FindNode(kHips))].Translation.y;
		for (const char* bone : { "mixamorig:LeftFoot", "mixamorig:RightFoot", "mixamorig:LeftToeBase", "mixamorig:RightToeBase" })
			if (const int n = m_Model.FindNode(bone); n >= 0) m_Soles.emplace_back(n, m_Instance.GetNodeWorld(n)[3].y);
	}

	void Person::Sample(const std::string& clip, float phase, Pose& out) const
	{
		const People::Clip& c = m_People.m_Clips.at(clip);
		phase += c.Phase;
		SampleClip(m_Model, c.Index, (phase - std::floor(phase)) * c.Duration, out);
	}

	// Standing, walking and running any way: the clips round the way it goes, in step, at the pace the ground goes by.
	void Person::Gait(const PersonState& state, float dt, Pose& out)
	{
		const float speed = glm::length(m_Move);
		Sample("idle", m_Clock / m_People.m_Clips.at("idle").Duration, out);
		const float moving = Smooth(speed / 0.7f);
		if (moving <= 0.001f) { m_Phase = 0.0f; return; }
		const glm::vec2 d = m_Move / speed;
		const float weight[4] = { std::max(d.y, 0.0f), std::max(-d.y, 0.0f), std::max(d.x, 0.0f), std::max(-d.x, 0.0f) };
		const float all = weight[0] + weight[1] + weight[2] + weight[3];
		float walkSpeed = 0.0f, runSpeed = 0.0f, walkStride = 0.0f, runStride = 0.0f;
		for (int k = 0; k < 4; ++k)
		{
			const People::Clip &w = m_People.m_Clips.at(m_People.m_Walk[static_cast<size_t>(k)]), &r = m_People.m_Clips.at(m_People.m_Run[static_cast<size_t>(k)]);
			walkSpeed += weight[k] / all * w.Speed * m_Leg;
			runSpeed += weight[k] / all * r.Speed * m_Leg;
			walkStride += weight[k] / all * w.Speed * w.Duration * m_Leg;
			runStride += weight[k] / all * r.Speed * r.Duration * m_Leg;
		}
		const float run = Smooth((speed - walkSpeed * 1.15f) / std::max(runSpeed - walkSpeed * 1.15f, 0.1f));
		m_Phase += dt * std::min(speed / glm::mix(walkStride, runStride, run), 2.6f);   // (cycles a second)
		m_Phase -= std::floor(m_Phase);
		Pose gait = out;
		float sum = 0.0f;
		for (int k = 0; k < 4; ++k)
			for (int ring = 0; ring < 2; ++ring)
			{
				const float w = weight[k] / all * (ring ? run : 1.0f - run);
				if (w < 0.01f) continue;
				Sample((ring ? m_People.m_Run : m_People.m_Walk)[static_cast<size_t>(k)], m_Phase, m_A);
				sum += w;
				if (sum == w) gait = m_A;
				else BlendPoses(gait, m_A, w / sum, gait);
			}
		if (m_Barrow > 0.001f)
		{
			Sample("barrow_walk", m_Phase, m_A);
			BlendPoses(gait, m_A, m_Barrow, gait);
		}
		BlendPoses(out, gait, moving, out);
		(void)state;
	}

	void Person::Update(const PersonState& s, float dt)
	{
		dt = std::clamp(dt, 0.0f, 0.25f);
		if (m_First) { m_Yaw = s.Yaw; m_ActCount = s.ActCount; m_Clock = static_cast<float>(m_Model.GetTriangleCount() % 97) * 0.07f; }
		float turn = s.Yaw - m_Yaw;
		turn -= 2.0f * kPi * std::round(turn / (2.0f * kPi));
		m_Yaw += turn * (m_First ? 1.0f : 1.0f - std::exp(-dt / 0.08f));
		const glm::vec3 ahead{ std::sin(m_Yaw), 0.0f, std::cos(m_Yaw) }, left{ std::cos(m_Yaw), 0.0f, -std::sin(m_Yaw) };
		const glm::vec2 move{ glm::dot(s.Velocity, left), glm::dot(s.Velocity, ahead) };
		m_Move = m_First ? move : glm::mix(m_Move, move, 1.0f - std::exp(-dt / 0.1f));
		m_Clock += dt;
		m_Load = Toward(m_Load, s.Hold == Holding::Load ? 1.0f : 0.0f, dt, 0.12f);
		m_Barrow = Toward(m_Barrow, s.Hold == Holding::Barrow ? 1.0f : 0.0f, dt, 0.12f);
		if (m_First) { m_Load = s.Hold == Holding::Load ? 1.0f : 0.0f; m_Barrow = s.Hold == Holding::Barrow ? 1.0f : 0.0f; }
		const bool leftBefore = m_Phase < 0.5f;
		Gait(s, dt, m_Pose);
		const float moving = Smooth(glm::length(m_Move) / 0.7f);
		if (m_Barrow > 0.001f && moving < 0.999f)
		{
			Sample("barrow_idle", m_Clock / m_People.m_Clips.at("barrow_idle").Duration, m_A);
			BlendPoses(m_Pose, m_A, m_Barrow * (1.0f - moving), m_Pose);
		}
		if (m_Load > 0.001f)
		{
			// the load before the chest over whatever the legs do
			Sample("load", m_Clock / m_People.m_Clips.at("load").Duration, m_A);
			BlendPosesMasked(m_Pose, m_A, m_Load, m_Upper, m_Pose);
		}
		if (s.Grips)   // the fist closed on the tool, whatever the arm does
		{
			SampleClip(m_Model, m_People.m_Clips.at("grip").Index, 0.0f, m_A);
			BlendPosesMasked(m_Pose, m_A, 1.0f, m_Fist, m_Pose);
		}
		// in the air: up and over in the middle of the jump, held there while it lasts
		m_AirClock = s.Air ? m_AirClock + dt : 0.0f;
		m_Air = Toward(m_Air, s.Air && m_AirClock > 0.06f ? 1.0f : 0.0f, dt, 0.07f);
		if (m_Air > 0.001f)
		{
			const People::Clip& c = m_People.m_Clips.at("jump");
			SampleClip(m_Model, c.Index, c.Duration * std::min(0.36f + 0.12f * m_AirClock, 0.5f), m_A);
			if (m_Hips >= 0) m_A[static_cast<size_t>(m_Hips)].T = m_Instance.GetRestPose()[static_cast<size_t>(m_Hips)].T;   // (the height is the body's own)
			BlendPoses(m_Pose, m_A, m_Air, m_Pose);
		}
		// what they do: its clip once for each time, over everything when standing and from the waist up when walking
		if (s.ActCount != m_ActCount || s.Act != m_Act)
		{
			const bool again = s.ActCount != m_ActCount && !s.Act.empty();
			if (again || !s.Act.empty() || m_ActTime < 0.0f)
			{
				const std::string clip = m_People.ActClip(s.Act);
				if (!clip.empty())
				{
					m_ActBefore = m_ActWeight > 0.05f ? m_People.ActClip(m_Act) : "";
					m_BeforeTime = m_ActTime;
					m_BeforeMix = m_ActBefore.empty() ? 0.0f : 1.0f;
					m_ActTime = 0.0f;
					m_ActRate = s.ActSeconds > 0.0f ? m_People.m_Clips.at(clip).Duration / s.ActSeconds : 1.0f;
				}
			}
			m_ActCount = s.ActCount;
			if (!s.Act.empty()) m_Act = s.Act;
		}
		if (const std::string clip = m_People.ActClip(m_Act); !clip.empty())
		{
			const People::Clip& c = m_People.m_Clips.at(clip);
			m_ActTime += dt * m_ActRate;
			const bool on = !s.Act.empty() && (c.Loop || m_ActTime < c.Duration - 0.12f * m_ActRate);
			m_ActWeight = Toward(m_ActWeight, on ? 1.0f : 0.0f, dt, on ? 0.05f : 0.12f);
			if (m_ActWeight > 0.002f)
			{
				SampleClip(m_Model, c.Index, c.Loop ? std::fmod(m_ActTime, c.Duration) : std::min(m_ActTime, c.Duration), m_A);
				if (m_BeforeMix > 0.01f)
				{
					m_BeforeMix = Toward(m_BeforeMix, 0.0f, dt, 0.05f);
					SampleClip(m_Model, m_People.m_Clips.at(m_ActBefore).Index, std::min(m_BeforeTime, m_People.m_Clips.at(m_ActBefore).Duration), m_B);
					BlendPoses(m_A, m_B, m_BeforeMix, m_A);
				}
				std::vector<float> mask(m_Upper.size());
				for (size_t i = 0; i < mask.size(); ++i) mask[i] = std::max(m_Upper[i], 1.0f - moving);
				BlendPosesMasked(m_Pose, m_A, m_ActWeight, mask, m_Pose);
			}
		}
		m_Instance.SetPose(m_Pose);
		// (a clip made for other legs may put a shoe a finger into the ground: the body rides that much higher)
		float sunk = 0.0f;
		if (!s.Air) for (const auto& [node, rest] : m_Soles) sunk = std::max(sunk, rest - m_Instance.GetNodeWorld(node)[3].y);
		const bool lies = s.Act == "lie";
		m_Root = glm::rotate(glm::translate(glm::mat4(1.0f), s.At + glm::vec3(0.0f, lies ? 0.0f : std::min(sunk, 0.12f), 0.0f)), m_Yaw, glm::vec3(0.0f, 1.0f, 0.0f));
		if (lies) m_Root = glm::rotate(m_Root, -0.5f * kPi, glm::vec3(1.0f, 0.0f, 0.0f));
		// a foot lands just after it is farthest ahead: the left one at the start of the cycle, the right one half way
		const bool leftNow = m_Phase < 0.5f;
		m_Step = !m_First && !s.Air && moving > 0.5f && leftNow != leftBefore;
		if (const int foot = leftNow ? m_FootL : m_FootR; m_Step && foot >= 0) m_StepAt = glm::vec3(m_Root * m_Instance.GetNodeWorld(foot)[3]);
		m_First = false;
	}

	glm::mat4 Person::Hand(bool right) const
	{
		const std::string side = right ? "mixamorig:Right" : "mixamorig:Left";
		const auto at = [&](const char* bone) { const int n = m_Model.FindNode(side + bone); return n < 0 ? glm::vec3(0.0f) : glm::vec3(m_Instance.GetNodeWorld(n)[3]); };
		const glm::vec3 wrist = at("Hand"), index = at("HandIndex1"), little = at("HandPinky1"), middle = at("HandMiddle1");
		const glm::vec3 y = glm::normalize(index - little);
		glm::vec3 z = middle - wrist;
		z = glm::normalize(z - y * glm::dot(z, y));
		const glm::vec3 x = glm::cross(y, z);
		// (the palm: under the knuckles, on the side the fingers close to)
		const glm::vec3 palm = glm::mix(wrist, middle, 0.85f) + x * (right ? 0.028f : -0.028f);
		return m_Root * glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(palm, 1.0f));
	}

	glm::mat4 Person::Load() const
	{
		glm::mat4 at = m_Root;
		at[3] = glm::vec4(0.5f * glm::vec3(Hand(true)[3] + Hand(false)[3]) + glm::vec3(0.0f, 0.03f, 0.0f) - 0.05f * glm::vec3(m_Root[2]), 1.0f);
		return at;
	}

	glm::mat4 Person::Tool() const
	{
		// (tools.py: y up along the handle, the edge toward -x, the fist at 0.22 m)
		const glm::mat4 turn{ { 0.0f, 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } };
		return Hand(true) * glm::translate(turn, glm::vec3(0.0f, -0.22f, 0.0f));
	}
}
