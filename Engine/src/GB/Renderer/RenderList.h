#pragma once
// T78 (render M5a): the frame's objects as a compact list, built once at the start of Renderer::Render, and the culling of the camera and
// of the shadow map done in one walk over it (DESACOPLE_MATERIALES §2.6 and §3). Before, the scene pass and the shadow pass each walked
// scene.Objects, computed every bounding sphere again and grouped the instanced objects in a std::map made each frame.
//
// Plain CPU code (no GPU type is touched: the mesh pointer is only a sort key), so it runs without a window and can be tested on its own.
// The buffers are kept between frames: after the first frames nothing is allocated.
#include "RenderObject.h"
#include "GB/Core/Jobs.h"
#include "Occlusion.h"
#include "Visibility.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>
#include <glm/geometric.hpp>

namespace GB
{
	// One object of the scene, as the culling needs it.
	struct RenderItem
	{
		enum Flag : uint32_t
		{
			Bounded = 1u << 0,       // has a bounding sphere (BoundsOf): without one it is never culled
			Batched = 1u << 1,       // drawn in its mesh's instanced batch (Instanced, not skinned, the whole mesh)
			Boxed = 1u << 6,         // Low, High are its box in the world
			Skinned = 1u << 2,       // has joint matrices
			Blend = 1u << 3,         // translucent: drawn back to front after the opaque objects, casts no shadow (but see T101 below)
			Masked = 1u << 4,        // alpha-tested
			CastsShadow = 1u << 5,   // drawn into the shadow map (everything but the translucent objects; T101: and the transmissive ones with a
			                         // shadow density)
			LampShadow = 1u << 8,    // ... and into the lamps' (RenderObject::LampShadow)
			Sways = 1u << 7,         // the wind moves it (Material::WindSway)
		};

		glm::vec3 Center{ 0.0f };   // the bounding sphere in world space (when Bounded)
		float Radius = 0.0f;
		float MaxDistance = 0.0f;   // the effective draw distance from the camera: the object's and the scene's, the smaller; 0 = no limit
		float MinDistance = 0.0f;   // the object's: nearer than this the camera does not draw it
		uint32_t Object = 0;        // its index in scene.Objects
		uint32_t Flags = 0;
		const MeshLods* Lods = nullptr;   // its mesh's lighter versions (null: none)
		float Scale = 1.0f;               // the largest of its transform's
		glm::vec3 Low{ 0.0f }, High{ 0.0f };   // with Boxed, its box in the world
		uint8_t ViewLod = 0, ShadowLod = 0;   // the versions this frame draws (Cull)
		uint8_t Told = 0;                 // what Cull said of it
		float Fall = -1.0f;               // how far its shadow goes until it is under the ground (RenderList::ShadowInView; under 0: not known yet)
		float Away = 0.0f;                // metres from the camera to its bounds, 0 inside them (Cull)

		bool Has(Flag f) const { return (Flags & f) != 0; }
	};

	// An instanced object waiting for its batch: the batches are drawn by mesh address, and inside one in scene order (what the std::map
	// keyed by mesh pointer gave before T78, so the draw order and the image are the same).
	// T128: first by Program, the PBR program the scene pass draws it with (0 base, 1 foliage, 2 terrain layers; the shadow pass leaves it
	// at 0): all the trunks, then all the crowns. A forest drawn tree by tree switched program twice per kind of tree, and measured ~5% of
	// the objects pass slower than with the crowns together (GB_TREE_BENCH, vegetation_test).
	struct BatchEntry
	{
		const Mesh* MeshPtr = nullptr;
		uint32_t Object = 0;
		uint32_t Program = 0;
		uint32_t Lod = 0;       // the version of the mesh: another range of its indices, so another batch
		float Away = 0.0f;
	};

	inline void SortBatches(std::vector<BatchEntry>& entries)
	{
		std::sort(entries.begin(), entries.end(), [](const BatchEntry& a, const BatchEntry& b)
		{
			if (a.Program != b.Program) return a.Program < b.Program;
			if (a.MeshPtr != b.MeshPtr) return std::less<const Mesh*>()(a.MeshPtr, b.MeshPtr);
			if (a.Lod != b.Lod) return a.Lod < b.Lod;
			return a.Object < b.Object;
		});
	}

	// What a frame sees and may save (ScenePerformance), for RenderList::Cull.
	struct CullView
	{
		Frustum Camera;
		glm::vec3 Eye{ 0.0f };
		const Frustum* Light = nullptr;              // the shadow map's box; null without shadows
		// With Tight, a caster also has to throw its shadow into the view: its bounds swept along the light reach the camera's frustum before they
		// are under `Lowest`, the lowest place that can take a shadow.
		bool Tight = false;
		glm::vec3 LightDirection{ 0.0f, -1.0f, 0.0f };   // where the light goes (unit)
		glm::vec3 LightCentre{ 0.0f };                   // of the shadow map's box, and the radius of the ball round it (0: not said)
		float LightBall = 0.0f;
		float LightReach = 0.0f;                         // metres across the shadow map's box: the farthest a shadow goes
		float Lowest = -1e30f;
		float Margin = 0.0f;                             // metres round a shadow its softened edge takes
		const OcclusionBuffer* Hidden = nullptr;
		const GroundOccluder* Ground = nullptr;          // ... and the ground it was drawn from: a shadow ends where it goes into it
		float MetresPerPixel = 0.0f;                     // the error a version may have at one metre (0: always the full mesh)
		float ShadowError = 0.0f;                        // metres, in the shadow map
	};

	class RenderList
	{
	public:
		// The objects with a mesh, in scene order. `drawDistance` is Scene::DrawDistance.
		// `still`, `stamp`: the first `still` objects have not changed since the last call with the same stamp (ScenePerformance::StaticObjects).
		void Build(const std::vector<RenderObject>& objects, float drawDistance, size_t still = 0, uint64_t stamp = 0)
		{
			size_t from = 0;
			still = std::min(still, objects.size());
			if (still > 0 && still == m_Still && stamp == m_Stamp && drawDistance == m_StillDistance)
			{
				m_Items.resize(m_StillItems);
				from = still;
			}
			else m_Items.clear();
			m_Still = still;
			m_Stamp = stamp;
			m_StillDistance = drawDistance;
			if (still == 0) m_StillItems = 0;
			m_Items.reserve(objects.size());
			for (size_t i = from; i < objects.size(); ++i)
			{
				const RenderObject& obj = objects[i];
				if (i + 1 == still) m_StillItems = m_Items.size() + (obj.MeshPtr ? 1 : 0);
				if (!obj.MeshPtr)
					continue;
				RenderItem item;
				item.Object = static_cast<uint32_t>(i);
				if (BoundsOf(obj, item.Center, item.Radius))
				{
					item.Flags |= RenderItem::Bounded;
					if (!obj.JointMatrices) item.Lods = obj.MeshPtr->Lods(obj.IndexCount > 0 ? obj.IndexFirst : Mesh::WholeMesh);
					if (item.Lods)
					{
						item.Scale = item.Radius / obj.BoundingRadius;
						if (item.Radius > 6.0f)   // (a small one's sphere will do)
						{
							const glm::vec3 half = 0.5f * (item.Lods->High - item.Lods->Low), middle = glm::vec3(obj.Transform * glm::vec4(item.Lods->Low + half, 1.0f));
							const glm::vec3 reach = glm::abs(glm::vec3(obj.Transform[0])) * half.x + glm::abs(glm::vec3(obj.Transform[1])) * half.y + glm::abs(glm::vec3(obj.Transform[2])) * half.z;
							item.Low = middle - reach;
							item.High = middle + reach;
							item.Flags |= RenderItem::Boxed;
						}
					}
				}
				float maxDistance = obj.MaxDistance;
				if (drawDistance > 0.0f) maxDistance = maxDistance > 0.0f ? std::min(maxDistance, drawDistance) : drawDistance;
				item.MaxDistance = maxDistance;
				item.MinDistance = obj.MinDistance;
				if (obj.Instanced && !obj.JointMatrices && obj.IndexCount == 0) item.Flags |= RenderItem::Batched;
				if (obj.JointMatrices) item.Flags |= RenderItem::Skinned;
				if (obj.Mat.WindSway > 0.0f) item.Flags |= RenderItem::Sways;
				if (obj.Mat.Alpha == AlphaMode::Blend)
				{
					item.Flags |= RenderItem::Blend;
					// T101: a transmissive surface with a shadow density casts a faint, dithered shadow (ShadowFS); any other Blend casts none
					if (obj.Mat.Transmission > 0.0f && obj.Mat.ShadowDensity > 0.0f) item.Flags |= RenderItem::CastsShadow;
				}
				else item.Flags |= RenderItem::CastsShadow;
				if (obj.LampShadow) item.Flags |= RenderItem::LampShadow;
				if (!obj.CastsShadow) item.Flags &= ~static_cast<uint32_t>(RenderItem::CastsShadow);
				if (obj.Mat.Alpha == AlphaMode::Mask) item.Flags |= RenderItem::Masked;
				m_Items.push_back(item);
			}
		}

		// One walk over the list: what the camera sees (its frustum and the draw distance from `cameraPos`) and, with `light` (the shadow
		// map's box; null without shadows), what casts into the shadow map. The criteria are not the same: an object out of the camera's
		// view or past its draw distance can still throw its shadow into view, so the shadow test is the light's frustum alone.
		void Cull(const Frustum& camera, const glm::vec3& cameraPos, const Frustum* light)
		{
			CullView view;
			view.Camera = camera;
			view.Eye = cameraPos;
			view.Light = light;
			Cull(view);
		}

		void Cull(const CullView& view)
		{
			// (how far a shadow falls does not change with the camera: it is kept while the light and the ground are the same)
			if (view.LightDirection != m_FallLight || view.Ground != m_FallGround)
			{
				m_FallLight = view.LightDirection;
				m_FallGround = view.Ground;
				for (RenderItem& item : m_Items) item.Fall = -1.0f;
			}
			const auto block = [&](size_t begin, size_t end) { for (size_t i = begin; i < end; ++i) CullOne(view, m_Items[i]); };
			if (view.Tight) Jobs::ParallelFor(m_Items.size(), block, 1024);   // (each item writes only itself)
			else block(0, m_Items.size());
			m_Hidden = 0;
			m_Visible.clear();
			m_Casters.clear();
			for (uint32_t i = 0; i < static_cast<uint32_t>(m_Items.size()); ++i)
			{
				const uint8_t told = m_Items[i].Told;
				if (told & Seen) m_Visible.push_back(i);
				if (told & Casts) m_Casters.push_back(i);
				if (told & Behind) ++m_Hidden;
			}
			m_Culled = static_cast<uint32_t>(m_Items.size() - m_Visible.size());
		}

		const std::vector<RenderItem>& Items() const { return m_Items; }
		const std::vector<uint32_t>& Visible() const { return m_Visible; }   // indices into Items(), in scene order
		const std::vector<uint32_t>& Casters() const { return m_Casters; }   // ... the same, for the shadow map
		uint32_t Hidden() const { return m_Hidden; }                         // ... of them, in the view but behind the ground (OcclusionBuffer)
		uint32_t Culled() const { return m_Culled; }                         // the objects with a mesh the camera does not draw

		// Whether the shadow of a caster can fall on something the camera sees (never no when it could).
		static bool ShadowInView(const CullView& view, RenderItem& item)
		{
			if (item.Has(RenderItem::Boxed))   // (a mountain far away: its sphere, and even its box against each plane, reach the light's)
			{
				if (!BoxInFrustum(*view.Light, item.Low, item.High)) return false;
				if (view.LightBall > 0.0f && glm::distance(view.LightCentre, glm::clamp(view.LightCentre, item.Low, item.High)) > view.LightBall) return false;
			}
			const float r = item.Radius + view.Margin;
			float reach = view.LightReach;
			if (view.LightDirection.y < -1e-3f) reach = std::min(reach, std::max((item.Center.y + r - view.Lowest) / -view.LightDirection.y, 0.0f));
			// (in spheres that cover the shadow; a small caster takes the steps of a larger one: a fern's over a cliff would be hundreds)
			const float step = std::max(r, 1.5f), ball = 1.12f * step;
			const bool walk = view.Hidden && view.Ground && r <= 8.0f;
			if (walk)
			{
				if (item.Fall < 0.0f)
				{
					item.Fall = 0.0f;
					for (;; item.Fall += step)
					{
						const glm::vec3 centre = item.Center + view.LightDirection * std::min(item.Fall, reach);
						if (item.Fall >= reach || centre.y + ball < view.Ground->LowestIn(centre.x, centre.z, ball)) break;
					}
				}
				reach = std::min(reach, item.Fall);
			}
			const glm::vec3 end = item.Center + view.LightDirection * reach;
			for (const glm::vec4& plane : view.Camera.Planes)
				if (glm::dot(glm::vec3(plane), item.Center) + plane.w < -r && glm::dot(glm::vec3(plane), end) + plane.w < -r) return false;
			if (!walk) return true;
			for (float at = 0.0f;; at += step)   // seen if a part of it is in the view and not behind a hill
			{
				const glm::vec3 centre = item.Center + view.LightDirection * std::min(at, reach);
				if (InFrustum(view.Camera, centre, ball) && !view.Hidden->Hidden(centre, ball)) return true;
				if (at >= reach) return false;
			}
		}

		// ... of an item of the list: with the light and the ground of the last Cull.
		bool ShadowSeen(const CullView& view, uint32_t item) { return ShadowInView(view, m_Items[item]); }

	private:
		enum : uint8_t { Seen = 1, Casts = 2, Behind = 4 };   // RenderItem::Told
		static void CullOne(const CullView& view, RenderItem& item)
		{
			item.ViewLod = item.ShadowLod = 0;
			item.Away = 0.0f;
			item.Told = 0;
			const bool bounded = item.Has(RenderItem::Bounded);
			bool seen = true;
			if (bounded)
			{
				const float distance = glm::distance(item.Center, view.Eye) - item.Radius;
				item.Away = std::max(distance, 0.0f);
				const bool tooFar = item.MaxDistance > 0.0f && distance > item.MaxDistance, tooNear = item.MinDistance > 0.0f && distance <= item.MinDistance;
				seen = !tooFar && !tooNear && InFrustum(view.Camera, item.Center, item.Radius);
				if (view.Tight && item.Has(RenderItem::Boxed))
				{
					seen = seen && BoxInFrustum(view.Camera, item.Low, item.High);
					item.Away = std::max(item.Away, glm::distance(view.Eye, glm::clamp(view.Eye, item.Low, item.High)));
				}
				if (seen && view.Hidden && (view.Hidden->Hidden(item.Center, item.Radius) || (item.Has(RenderItem::Boxed) && view.Hidden->HiddenBox(item.Low, item.High))))
				{
					seen = false;
					item.Told |= Behind;
				}
				if (seen && item.Lods && view.MetresPerPixel > 0.0f) item.ViewLod = static_cast<uint8_t>(MeshLods::Pick(item.Lods->View, view.MetresPerPixel * item.Away / item.Scale));
			}
			if (seen) item.Told |= Seen;
			if (!view.Light || !item.Has(RenderItem::CastsShadow) || (bounded && !(InFrustum(*view.Light, item.Center, item.Radius) && (!view.Tight || ShadowInView(view, item))))) return;
			item.Told |= Casts;
			if (item.Lods && view.ShadowError > 0.0f)
			{
				// (a masked caster needs its texture coordinates: the versions of the view)
				const std::vector<MeshLod>& levels = item.Has(RenderItem::Masked) ? item.Lods->View : item.Lods->Shadow;
				item.ShadowLod = static_cast<uint8_t>(MeshLods::Pick(levels, view.ShadowError / item.Scale));
			}
		}

		glm::vec3 m_FallLight{ 0.0f };
		const GroundOccluder* m_FallGround = nullptr;
		size_t m_Still = 0, m_StillItems = 0;   // the objects Build does not look at again, and the items they made
		uint64_t m_Stamp = 0;
		float m_StillDistance = 0.0f;
		uint32_t m_Hidden = 0;
		std::vector<RenderItem> m_Items;
		std::vector<uint32_t> m_Visible, m_Casters;
		uint32_t m_Culled = 0;
	};
}
