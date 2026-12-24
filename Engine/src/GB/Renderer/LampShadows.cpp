#include "LampShadows.h"
#include "MeshLod.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace GB
{
	namespace
	{
		const std::array<glm::vec3, LampShadows::Faces> kWay{ { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } } };

		glm::mat4 FaceMatrix(const glm::vec3& at, float radius, uint32_t face)
		{
			const glm::vec3 up = face == 2 || face == 3 ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
			constexpr float kEdge = 4.0f;   // (texels round the 90 degrees)
			const float open = 2.0f * std::atan(static_cast<float>(LampShadows::Tile) / (static_cast<float>(LampShadows::Tile) - 2.0f * kEdge));
			return glm::perspective(open, 1.0f, 0.05f, std::max(radius, 0.1f)) * glm::lookAt(at, at + kWay[face], up);
		}
	}

	void LampShadows::Update(const void* scene, const std::vector<PointLight>& lights, size_t count, const glm::vec3& eye, const std::vector<RenderObject>& objects, const RenderList& list, float lodTexels, const Frustum* camera)
	{
		++m_Frame;
		m_Redrawn = 0;
		m_Any = false;
		m_Given.assign(std::min(count, lights.size()), {});
		if (scene != m_Scene) 
		{
			for (Slot& s : m_Slots) s.Used = false;
			m_Records.clear();
			m_Restless.clear();
		}
		m_Scene = scene;

		// the nearest, and where the shadows end: at the first with no place
		struct Near { float Away; uint32_t Light; };
		std::vector<Near> near;
		for (uint32_t i = 0; i < m_Given.size(); ++i)
			if (const PointLight& l = lights[i]; l.CastsShadow && l.Radius > 0.0f && l.Intensity > 0.0f)
				if (const float away = std::max(glm::distance(l.Position, eye) - l.Radius, 0.1f * (glm::distance(l.Position, eye) / l.Radius)); away < Farthest) near.push_back({ away, i });
		std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.Away != b.Away ? a.Away < b.Away : a.Light < b.Light; });
		const float end = near.size() > Count ? near[Count].Away : Farthest;
		const float fade = near.size() > Count ? std::clamp(end - near.front().Away, 1e-3f, Fade) : Fade;
		if (near.size() > Count) near.resize(Count);

		// each keeps the faces it had: the lamp that is where it was, or else one that went a little on
		std::array<bool, Count> taken{};
		for (const float reach : { 1e-4f, 1.0f })
			for (const Near& n : near)
			{
				if (m_Given[n.Light].Slot >= 0) continue;
				for (uint32_t s = 0; s < Count; ++s)
					if (m_Slots[s].Used && !taken[s] && m_Slots[s].Radius == lights[n.Light].Radius && glm::distance(m_Slots[s].At, lights[n.Light].Position) <= reach)
					{
						m_Given[n.Light].Slot = static_cast<int32_t>(s);
						taken[s] = true;
						break;
					}
			}
		for (const Near& n : near)
		{
			Given& g = m_Given[n.Light];
			g.Weight = glm::smoothstep(0.0f, 1.0f, std::clamp((end - n.Away) / fade, 0.0f, 1.0f));
			if (g.Slot >= 0) continue;
			const auto free = std::find(taken.begin(), taken.end(), false);
			g.Slot = static_cast<int32_t>(free - taken.begin());
			*free = true;
			m_Slots[static_cast<size_t>(g.Slot)].Used = false;
		}
		for (uint32_t s = 0; s < Count; ++s)
		{
			if (!taken[s]) m_Slots[s].Used = false;
			for (Face& f : m_Slots[s].Sides) f.Redraw = f.RedrawStill = f.Direct = false;
		}

		// what each reaches, and what of it moves
		const std::vector<RenderItem>& items = list.Items();
		std::array<std::vector<uint32_t>, Count> reached;
		std::vector<uint64_t> keys(near.empty() ? 0 : items.size(), 0);
		for (const Near& n : near)
		{
			const PointLight& light = lights[n.Light];
			std::vector<uint32_t>& in = reached[static_cast<size_t>(m_Given[n.Light].Slot)];
			for (uint32_t i = 0; i < items.size(); ++i)
			{
				const RenderItem& item = items[i];
				if (!item.Has(RenderItem::CastsShadow) || !item.Has(RenderItem::LampShadow)) continue;
				if (item.Has(RenderItem::Bounded))
				{
					const float away = glm::distance(item.Center, light.Position);
					if (away - item.Radius > light.Radius) continue;
					if (item.Has(RenderItem::Boxed) && glm::distance(light.Position, glm::clamp(light.Position, item.Low, item.High)) > light.Radius) continue;
					if (item.Radius < 0.8f && away < item.Radius) continue;   // (the lantern the light is in)
				}
				in.push_back(i);
				if (keys[i] != 0) continue;
				keys[i] = ShadowCascades::KeyOf(objects[item.Object]) | 1u;
				Record& r = m_Records[keys[i]];
				r.Of = objects[item.Object].MeshPtr;
				r.Frame = m_Frame;
			}
		}
		for (auto it = m_Records.begin(); it != m_Records.end();)
		{
			if (it->second.Frame == m_Frame) { ++it; continue; }
			m_Restless[it->second.Of] = m_Frame;
			it = m_Records.erase(it);
		}
		std::erase_if(m_Restless, [&](const auto& r) { return m_Frame - r.second > Settled; });

		std::vector<Face*> waiting;
		const auto draw = [&](Face& face, uint64_t key, uint64_t still, bool direct)
		{
			face.Redraw = true;
			face.Direct = direct;
			face.RedrawStill = !direct && (!face.StillValid || face.StillKey != still);
			if (direct) { face.Moving.insert(face.Moving.end(), face.Still.begin(), face.Still.end()); face.StillValid = false; }
			else { face.StillValid = true; face.StillKey = still; }
			face.Key = key;
			face.Valid = true;
			face.Waited = 0;
			++m_Redrawn;
		};
		struct Want { uint64_t Key, Still; };
		std::unordered_map<Face*, Want> wants;
		for (const Near& n : near)
		{
			const PointLight& light = lights[n.Light];
			const size_t s = static_cast<size_t>(m_Given[n.Light].Slot);
			Slot& slot = m_Slots[s];
			const bool fresh = !slot.Used, moved = !fresh && slot.At != light.Position;
			slot.Used = true;
			slot.At = light.Position;
			slot.Radius = light.Radius;
			m_Any = true;
			for (uint32_t k = 0; k < Faces; ++k)
			{
				Face& face = slot.Sides[k];
				if (fresh || moved)
				{
					face.Valid = face.StillValid = false;
					face.ViewProj = FaceMatrix(light.Position, light.Radius, k);
				}
				// (a ball round the sixth of the lamp's reach that is the face's)
				if (camera && !InFrustum(*camera, light.Position + kWay[k] * (0.62f * light.Radius), 0.83f * light.Radius)) continue;
				const Frustum view = MakeFrustum(face.ViewProj);
				face.Still.clear();
				face.Moving.clear();
				uint64_t key = 1469598103934665603ull, still = key;
				const auto mix = [](uint64_t& to, uint64_t v) { to = (to ^ v) * 1099511628211ull; to ^= to >> 29; };
				for (const uint32_t i : reached[s])
				{
					const RenderItem& item = items[i];
					if (item.Has(RenderItem::Bounded) && !InFrustum(view, item.Center, item.Radius)) continue;
					if (item.Has(RenderItem::Boxed) && !BoxInFrustum(view, item.Low, item.High)) continue;
					uint32_t lod = 0;
					if (item.Lods && lodTexels > 0.0f)
					{
						// (twice what the sun's map may be off: a lamp's edges are soft, and it is a light among others)
						const float away = item.Has(RenderItem::Boxed) ? glm::distance(light.Position, glm::clamp(light.Position, item.Low, item.High)) : glm::distance(item.Center, light.Position) - item.Radius;
						const float metres = 2.0f * std::max(away, 1.0f) / static_cast<float>(Tile);
						lod = MeshLods::Pick(item.Has(RenderItem::Masked) ? item.Lods->View : item.Lods->Shadow, 2.0f * lodTexels * metres / item.Scale);
					}
					const bool moves = item.Has(RenderItem::Skinned) || m_Restless.count(objects[item.Object].MeshPtr) > 0;
					(moves ? face.Moving : face.Still).push_back({ i, lod });
					mix(key, keys[i] + lod);
					if (!moves) mix(still, keys[i] + lod);
					if (item.Has(RenderItem::Skinned)) mix(key, m_Frame);   // (its bones are not in the key)
				}
				if (!face.Valid) draw(face, key, still, moved);
				else if (key != face.Key)
				{
					wants[&face] = { key, still };
					waiting.push_back(&face);
				}
			}
		}
		std::stable_sort(waiting.begin(), waiting.end(), [](const Face* a, const Face* b) { return a->Waited > b->Waited; });
		for (size_t i = 0; i < waiting.size(); ++i)
		{
			if (i >= Budget) { ++waiting[i]->Waited; continue; }
			draw(*waiting[i], wants[waiting[i]].Key, wants[waiting[i]].Still, false);
		}
	}
}
