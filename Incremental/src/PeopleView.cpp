#include "PeopleView.h"
#include "GB/Core/Log.h"
#include "GB/Renderer/ModelGpu.h"

namespace GB::Incremental
{
	bool PeopleView::Load(const std::string& contentDir, const std::string& assets)
	{
		if (!m_Tried)
		{
			m_Tried = true;
			if (const std::string error = m_People.Load(contentDir, assets); !error.empty()) GB_CLIENT_ERROR("Incremental: nobody else can be seen: {}", error);
		}
		return m_People.Ready();
	}

	void PeopleView::Update(size_t place, const PersonState& state, float dt, size_t body)
	{
		if (!m_People.Ready()) return;
		if (place >= m_Persons.size()) m_Persons.resize(place + 1);
		if (!m_Persons[place]) m_Persons[place] = std::make_unique<Person>(m_People, body);
		m_Persons[place]->Update(state, dt);
	}

	void PeopleView::Draw(GB::Scene& scene) const
	{
		for (const std::unique_ptr<Person>& p : m_Persons) if (p) GB::AddToScene(p->Instance(), scene, p->Root());
	}
}
