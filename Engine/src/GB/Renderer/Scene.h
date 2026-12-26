#pragma once
#include "AirSettings.h"
#include "Environment.h"
#include "Light.h"
#include "LightField.h"
#include "PostSettings.h"
#include "RenderObject.h"
#include "RenderStats.h"
#include "GB/Renderer/Particles.h"
#include "GB/World/Water.h"
#include <memory>
#include <vector>

namespace GB
{
	struct LakeMesh;           // GB/World/Water/LakeMesh.h: every lake of a WaterField as one mesh on the terrain grid
	struct GroundOccluder;       // GB/Renderer/Occlusion.h
	class GrassGpu;           // GB/Renderer/GrassGpu.h: the GPU side of a GrassField
	class LawnGpu;             // GB/Renderer/LawnGpu.h: a dense lawn, its blades worked out on the GPU
	class GroundInteraction;   // GB/Renderer/GroundInteraction.h: the marks feet and wheels leave in the ground
	class WaterRipples;        // GB/Renderer/WaterRipples.h: the ripples on the water around the camera

	// What the renderer may save in a scene without the picture changing to the eye. All off by default: the draws are then the ones of always, in the
	// order of always (the editor, the golden images).
	struct ScenePerformance
	{
		// Only what can be seen: the shadow map takes what throws its shadow into the view, the grass and the big sheets of water are cut to the view,
		// and what is opaque is drawn from near to far, so what is hidden behind costs no shading.
		bool Tight = false;
		// The ground under which nothing is seen (Occlusion.h); null: nothing is hidden. It must outlive the scene.
		const GroundOccluder* Occluder = nullptr;
		// The meshes that have lighter versions (MeshLod.h) are drawn with the lightest one less than this many pixels (texels of the shadow map) away
		// from the full one, where the object stands. 0: always the full one.
		float LodPixels = 0.0f, LodTexels = 0.0f;
		// The first StaticObjects of Scene::Objects are the same from one frame to the next while StaticStamp is: their bounds are not worked out again.
		size_t StaticObjects = 0;
		uint64_t StaticStamp = 0;
		// With the shadows in cascades (Environment::ShadowFar): what stands still stays drawn from one frame to the next (ShadowCascades.h). The
		// leaves then sway only in the near cascade's shadow.
		bool KeepShadows = false;
		// A sun that moves (radians, over 0): the kept shadows follow it in steps of this, one cascade a frame, instead of all at any turn.
		float ShadowTurn = 0.0f;
	};

	struct Scene
	{
		ScenePerformance Performance;
		// The light that bounces and the sky each place sees (LightField.h); null: the same sky everywhere. It must outlive the scene.
		const LightField* Field = nullptr;
		PostSettings Post;
		AirSettings Air;   // mist and dust that the lights shine through (AirVolume.h)
		std::vector<RenderObject> Objects;
		DirectionalLight Sun;
		std::vector<PointLight> PointLights;
		std::vector<const ParticleSystem*> Particles;
		std::vector<ParticleBatch> ParticleBatches;
		glm::vec3 ParticleLight{ 1.0f };   // times the colour of the blended ones, which take no light (smoke, dust, mist); the additive ones glow on their own
		const GroundInteraction* Ground = nullptr;
		// A45: the bodies that push the pushable plants (Material::Pushable): x, z, radius (m), strength 0..1; the first
		// FrameConstants::MaxPushers are sent (put the nearest the camera first). PushBend: metres a tip moves at full lean; PushDown: how much it sinks.
		std::vector<glm::vec4> Pushers;
		float PushBend = 0.0f, PushDown = 0.0f;
		// 22-12: how hard the Pushers part and flatten the grass blades (0..1; 0, the default, leaves the grass to the wind and Ground's marks)
		float GrassPush = 0.0f;
		bool GrassLamps = false;   // the point lights light the grass too
		std::vector<const GrassGpu*> Grass;
		std::vector<const LawnGpu*> Lawns;
		std::vector<const WaterSurface*> Water;
		// T138: the lakes as their real mesh (GB/World/Water/LakeMesh.h: the shore, the depth and the distance to the shore per vertex).
		// When set, every lake it has triangles for is drawn from it, and the lake surfaces of Water that stand for one of those (a disc
		// with the same centre and level) are skipped; a lake surface it has no triangles for is still drawn as a disc. Shared and
		// immutable: the renderer keys its GPU buffers on it.
		std::shared_ptr<const LakeMesh> Lakes;
		const WaterRipples* Ripples = nullptr;
		bool ScreenSpaceReflections = true;
		// How far off (m) the surfaces whose maps hold a height (Material::ParallaxDepth) are looked into, not only shaded: the joints and the
		// cracks go in and throw their shadow. It fades out over its farther half. 0, the default: never.
		float ReliefReach = 0.0f;
		// Quality knobs for slow GPUs (the editor's `quality minimum`): how far things are drawn. The defaults change nothing.
		float DrawDistance = 0.0f;                      // > 0: objects with bounds (trees, rocks, props) farther than this are skipped, on top of their own MaxDistance
		float GrassDistanceScale = 1.0f;                // multiplies the draw distance of every grass field
		Environment Env;
	};
}
