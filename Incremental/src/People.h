#pragma once
// The other people of a shared game as they are seen: a body of the pack (people.json, tools/realistic/people.py) moved by its clips from what is known
// of that person: where they are, how they move, what they do and what they carry. CPU only: the app adds the posed model to its scene.
#include "GB/Assets/Model.h"
#include "GB/Assets/ModelInstance.h"
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GB::Incremental
{
	enum class Holding { Nothing, Load, Barrow };   // what the arms are at: free, before the chest with a load, on the handles of a barrow

	// What everybody else's game says of a person.
	struct PersonState
	{
		glm::vec3 At{ 0.0f };         // their feet
		float Yaw = 0.0f;             // radians; 0 faces +z, a quarter turn +x
		glm::vec3 Velocity{ 0.0f };   // m/s, the world's
		bool Air = false;
		Holding Hold = Holding::Nothing;
		bool Grips = false;           // a tool in the right hand
		std::string Act;              // people.json acts; "" = nothing; "lie": on their back, At under their heels and Yaw the way the feet point
		int ActCount = 0;             // one more each time they do it again (a blow after another)
		float ActSeconds = 0.0f;      // how long this one lasts; 0 = as its clip
	};

	class People
	{
	public:
		struct Clip { int Index = -1; float Speed = 0.0f, Duration = 0.0f, Hit = 0.0f, Phase = 0.0f; bool Loop = true; };   // Phase: where in it the left foot is farthest ahead (0..1)

		// "" or what is wrong. `assets`: the folder of the pack.
		std::string Load(const std::string& contentDir, const std::string& assets);
		bool Ready() const { return !m_Models.empty(); }
		size_t Count() const { return m_Models.size(); }
		const Model& Body(size_t who) const { return *m_Models[who % m_Models.size()]; }
		const Clip* Find(const std::string& name) const;
		std::string ActClip(const std::string& act) const;

	private:
		friend class Person;
		std::vector<std::unique_ptr<Model>> m_Models;   // each with the clips, the hips' way at its height
		std::map<std::string, Clip> m_Clips;
		std::map<std::string, std::string> m_Acts;
		std::vector<std::string> m_Walk, m_Run;
	};

	class Person
	{
	public:
		Person(const People& people, size_t who);
		void Update(const PersonState& state, float dt);
		const ModelInstance& Instance() const { return m_Instance; }
		// Where the model stands (its feet at the origin, facing +z).
		const glm::mat4& Root() const { return m_Root; }
		// The palm of a hand in the world: y along what it grips, toward the thumb, z out of the fist.
		glm::mat4 Hand(bool right) const;
		// Where a tool of the pack is, in the right fist.
		glm::mat4 Tool() const;
		// Where what they carry lies, on their forearms: z ahead of them.
		glm::mat4 Load() const;
		// Whether a foot came down since the last update, and where.
		bool Stepped(glm::vec3& at) const { at = m_StepAt; return m_Step; }

	private:
		void Gait(const PersonState& state, float dt, Pose& out);
		void Sample(const std::string& clip, float phase, Pose& out) const;

		const People& m_People;
		const Model& m_Model;
		ModelInstance m_Instance;
		Pose m_Pose, m_A, m_B;
		std::vector<float> m_Upper, m_Fist;
		glm::mat4 m_Root{ 1.0f };
		glm::vec2 m_Move{ 0.0f };                 // the way it moves in its own frame (x to its left, y ahead), smoothed
		float m_Yaw = 0.0f, m_Phase = 0.0f, m_Clock = 0.0f, m_Air = 0.0f, m_AirClock = 0.0f, m_Load = 0.0f, m_Barrow = 0.0f;
		std::string m_Act, m_ActBefore;
		int m_ActCount = 0;
		float m_ActTime = 0.0f, m_ActRate = 1.0f, m_ActWeight = 0.0f, m_BeforeTime = 0.0f, m_BeforeMix = 0.0f;
		bool m_First = true, m_Step = false;
		glm::vec3 m_StepAt{ 0.0f };
		float m_Leg = 1.0f;                       // how long its legs are, of those the clips were made for
		std::vector<std::pair<int, float>> m_Soles;   // ankles and toes: how high they stand at rest
		int m_Hips = -1, m_FootL = -1, m_FootR = -1;
	};
}
