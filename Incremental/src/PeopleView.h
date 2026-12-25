#pragma once
#include "People.h"
#include "GB/Renderer/Scene.h"
#include <memory>
#include <string>
#include <vector>

namespace GB::Incremental
{
	// The people of a shared game in the scene: People moves them, this draws them.
	class PeopleView
	{
	public:
		// Reads the bodies and their clips the first time they are wanted; false when they are not there (said once in the log).
		bool Load(const std::string& contentDir, const std::string& assets);
		// The person of a place as they are now; `dt` since the last time.
		void Update(size_t place, const PersonState& state, float dt) { Update(place, state, dt, place); }
		void Update(size_t place, const PersonState& state, float dt, size_t body);   // (somebody of the village: whose body it is)
		bool Is(size_t place) const { return place < m_Persons.size() && m_Persons[place]; }
		void Remove(size_t place) { if (place < m_Persons.size()) m_Persons[place].reset(); }
		void Draw(GB::Scene& scene) const;
		const Person* At(size_t place) const { return place < m_Persons.size() ? m_Persons[place].get() : nullptr; }

	private:
		People m_People;
		bool m_Tried = false;
		std::vector<std::unique_ptr<Person>> m_Persons;   // (the scene keeps pointers to their bones: they stay where they are)
	};
}
