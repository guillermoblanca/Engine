#include "ShadowCascades.h"
#include "MeshLod.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <glm/gtc/matrix_transform.hpp>

namespace GB
{
	uint64_t ShadowCascades::KeyOf(const RenderObject& object)
	{
		uint64_t h = 1469598103934665603ull;
		const auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; };
		mix(reinterpret_cast<uintptr_t>(object.MeshPtr));
		uint64_t transform[8];
		static_assert(sizeof(transform) == sizeof(glm::mat4));
		std::memcpy(transform, &object.Transform, sizeof(transform));
		for (const uint64_t v : transform) mix(v);
		mix((static_cast<uint64_t>(object.IndexFirst) << 32) | object.IndexCount);
		mix(reinterpret_cast<uintptr_t>(object.Mat.AlbedoMap));
		mix(reinterpret_cast<uintptr_t>(object.Mat.HeightMap));
		mix(static_cast<uint64_t>(object.Mat.Alpha) | (object.CastsShadow ? 256u : 0u));
		return h;
	}

	void ShadowCascades::Update(const Input& in, const std::vector<RenderObject>& objects, RenderList& list, CullView view)
	{
		++m_Frame;
		const std::vector<RenderItem>& items = list.Items();
		const bool turned = in.Turn > 0.0f ? glm::dot(in.LightDirection, m_Last.LightDirection) < 0.9995f : in.LightDirection != m_Last.LightDirection;   // (2 degrees at once: another light)
		const bool same = in.Scene == m_Last.Scene && !turned && in.Radius == m_Last.Radius && in.MapSize == m_Last.MapSize &&
			in.Keep == m_Last.Keep && in.StaticObjects == m_Last.StaticObjects && in.StaticStamp == m_Last.StaticStamp && in.LodTexels == m_Last.LodTexels;
		m_Last = in;
		if (!same)
		{
			for (Cascade& c : m_Cascades) c.Valid = false;
			m_Records.clear();
			m_Restless.clear();
		}

		// What changes, by its key: one that is not there any more takes the kept maps that had it with it.
		m_ItemRecords.assign(items.size(), nullptr);
		if (in.Keep)
		{
			for (size_t i = 0; i < items.size(); ++i)
			{
				if (items[i].Object < in.StaticObjects || !items[i].Has(RenderItem::CastsShadow) || items[i].Has(RenderItem::Skinned)) continue;
				const auto [at, fresh] = m_Records.try_emplace(KeyOf(objects[items[i].Object]));
				if (fresh)
				{
					at->second.Since = m_Frame;
					at->second.Of = objects[items[i].Object].MeshPtr;
				}
				at->second.Frame = m_Frame;
				m_ItemRecords[i] = &at->second;
			}
			std::vector<const Mesh*> moved;
			for (auto it = m_Records.begin(); it != m_Records.end();)
			{
				if (it->second.Frame == m_Frame) { ++it; continue; }
				for (uint32_t c = 0; c < Count; ++c) if (it->second.Kept & (1u << c)) m_Cascades[c].Stale = true;
				if (it->second.Kept != 0) moved.push_back(it->second.Of);
				it = m_Records.erase(it);
			}
			std::sort(moved.begin(), moved.end(), std::less<const Mesh*>());   // (many of one mesh in a frame are once)
			moved.erase(std::unique(moved.begin(), moved.end()), moved.end());
			for (const Mesh* mesh : moved)
			{
				uint32_t& frames = m_Restless.try_emplace(mesh, SettleFrames).first->second;
				frames = std::min(frames * 4u, SettleMost);
			}
		}

		const auto rest = [&](const Record& r) { const auto at = m_Restless.find(r.Of); return at == m_Restless.end() ? SettleFrames : at->second; };

		// The light's axes: turning only, so a texel is the same place in the world wherever the centre is.
		const auto axesOf = [](const glm::vec3& way) { return glm::lookAt(glm::vec3(0.0f), way, std::abs(way.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0)); };
		const float depth = Depth(in);

		bool drawn = false;   // one kept map a frame, unless it has to be: the cost of a walk is spread
		for (uint32_t c = 0; c < Count; ++c)
		{
			Cascade& cascade = m_Cascades[c];
			const float radius = in.Radius[c];
			const float behind = in.Turn > 0.0f ? glm::length(in.LightDirection - cascade.Way) / (in.Turn * std::clamp(radius / in.Radius[0], 1.0f, 4.0f)) : 0.0f;
			// (the sine of so small an angle; the far ones, seen from farther and with larger texels, go in longer steps)
			glm::mat4 axes = axesOf(cascade.Way);
			glm::vec3 centre = glm::vec3(axes * glm::vec4(in.Centre, 1.0f));
			const glm::vec3 gone = glm::abs(centre - cascade.At);
			const float away = std::max({ gone.x, gone.y, 0.25f * gone.z }) / radius;   // (the depth has room to spare)
			cascade.Redraw = !cascade.Valid || away > 2.0f * Slack || behind > 6.0f || ((cascade.Stale || away > Slack || behind > 1.0f) && !drawn);
			if (cascade.Redraw)
			{
				drawn = true;
				cascade.Way = in.LightDirection;
				axes = axesOf(cascade.Way);
				centre = glm::vec3(axes * glm::vec4(in.Centre, 1.0f));
				cascade.Valid = true;
				cascade.Stale = false;
				cascade.Texel = 2.0f * radius / static_cast<float>(std::max(in.MapSize, 1u));
				cascade.At = glm::vec3(glm::round(glm::vec2(centre) / cascade.Texel) * cascade.Texel, centre.z);
				cascade.ViewProj = glm::ortho(cascade.At.x - radius, cascade.At.x + radius, cascade.At.y - radius, cascade.At.y + radius,
					-cascade.At.z - 0.5f * depth, -cascade.At.z + 0.5f * depth) * axes;
				cascade.Box = MakeFrustum(cascade.ViewProj);
				for (auto& [key, record] : m_Records) record.Kept &= ~(1u << c);
			}
			view.Light = &cascade.Box;
			view.Margin = 8.0f * cascade.Texel;
			view.LightBall = 0.0f;
			view.LightReach = depth;
			const float error = in.LodTexels * cascade.Texel;

			cascade.Still.clear();
			cascade.Moving.clear();
			for (uint32_t i = 0; i < static_cast<uint32_t>(items.size()); ++i)
			{
				const RenderItem& item = items[i];
				if (!item.Has(RenderItem::CastsShadow)) continue;
				// (the leaves sway in the near cascade only: in the others a texel is as large as what they move)
				bool still = in.Keep && !item.Has(RenderItem::Skinned) && !(c == 0 && item.Has(RenderItem::Sways));
				Record* record = m_ItemRecords[i];
				if (still && item.Object >= in.StaticObjects) still = record && ((record->Kept & (1u << c)) != 0 || m_Frame - record->Since >= rest(*record));
				if (still && !cascade.Redraw && (!record || (record->Kept & (1u << c)) != 0)) continue;   // (the kept map has it)
				if (item.Has(RenderItem::Bounded) && !InFrustum(cascade.Box, item.Center, item.Radius)) continue;
				// a kept caster stays whatever the camera sees; one that moves only if its shadow is in the view
				if (!still && view.Tight && item.Has(RenderItem::Bounded) && !list.ShadowSeen(view, i)) continue;
				ShadowDraw draw{ i, 0 };
				if (item.Lods && error > 0.0f)
					draw.Lod = static_cast<uint32_t>(MeshLods::Pick(item.Has(RenderItem::Masked) ? item.Lods->View : item.Lods->Shadow, error / item.Scale));
				if (still && record) record->Kept |= 1u << c;
				(still ? cascade.Still : cascade.Moving).push_back(draw);
			}
			cascade.Compose = cascade.Redraw || !cascade.Still.empty() || !cascade.Moving.empty() || cascade.HadMoving;
			cascade.HadMoving = !cascade.Moving.empty();
		}
	}
}
