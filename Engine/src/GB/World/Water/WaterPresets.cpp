#include "GB/World/Water/WaterPresets.h"

namespace GB
{
	WaterGenParams DefaultWaterGen(bool alpine, bool organic)
	{
		WaterGenParams p;
		p.LakeRadius = alpine ? 26.0f : 22.0f;
		p.RiverWidth = alpine ? 5.0f : 6.5f;
		if (organic) p.LakeIrregularity = 0.2f;
		return p;
	}

	WaterLook DefaultWaterLook()
	{
		WaterLook look;
		look.Lake.WaveHeight = 0.05f;
		look.River.WaveHeight = 0.015f;
		look.River.Choppiness = 1.4f;
		look.River.Clarity = 1.6f;
		look.River.Foam = 0.4f;
		// the sea: a long swell from one side, blue-green over sand where it is shallow and a deep blue past the shelf, clear enough to see the
		// sand a few metres down, white water on the beaches
		look.Sea.WaveHeight = 0.22f;
		look.Sea.WaveLength = 16.0f;
		look.Sea.Steepness = 0.7f;
		look.Sea.Choppiness = 1.3f;
		look.Sea.Direction = { 0.8f, 0.6f };
		look.Sea.ShallowColor = { 0.05f, 0.5f, 0.5f };
		look.Sea.DeepColor = { 0.015f, 0.1f, 0.16f };   // (a teal sea, not navy)
		look.Sea.Clarity = 1.0f;   // (the reef flat a clear turquoise over its sand, not the sand itself: under a metre of water, half the colour is the water's)
		look.Sea.Roughness = 0.1f;
		look.Sea.Foam = 1.6f;
		look.Sea.FoamWidth = 0.9f;
		look.Sea.Caustics = 1.2f;
		return look;
	}

	std::unique_ptr<WaterSurface> MakeLakeSurface(const WaterField& field, const WaterLook& look)
	{
		if (!field.HasLake()) return nullptr;
		return MakeLakeSurface(field.Lake(), look);
	}

	std::vector<std::unique_ptr<WaterSurface>> MakeMoreLakeSurfaces(const WaterField& field, const WaterLook& look)
	{
		std::vector<std::unique_ptr<WaterSurface>> surfaces;
		for (const LakeBody& lake : field.MoreLakes())
			if (auto surface = MakeLakeSurface(lake, look)) surfaces.push_back(std::move(surface));
		return surfaces;
	}

	std::unique_ptr<WaterSurface> MakeLakeSurface(const LakeBody& lake, const WaterLook& look)
	{
		if (!lake.Present) return nullptr;
		if (!lake.Mask.Empty())
		{
			// a lake filled to its overflow level (lake_fill): its Radius already holds every cell of it, so the disc is that circle and no
			// more (the renderer masks by the disc alone: past the shore, ground below the level inside it would show water; TERRENO_V5 E1)
			auto surface = std::make_unique<WaterSurface>(lake.Radius * 2.1f, look.LakeSubdivisions);
			surface->Position = { lake.Center.x, lake.Level, lake.Center.y };
			surface->Radius = lake.Radius;
			surface->Params = lake.Sea ? look.Sea : look.Lake;
			return surface;
		}
		// a lobed shore reaches out to (1 + irregularity) radii: the grid and the disc that bounds the water cover it (a circle: exactly as before)
		const float reach = lake.Radius * (1.0f + lake.Outline.Irregularity);
		auto surface = std::make_unique<WaterSurface>(reach * look.LakeSurfaceScale, look.LakeSubdivisions);
		surface->Position = { lake.Center.x, lake.Level, lake.Center.y };
		surface->Radius = reach * look.LakeMaskScale;
		surface->Params = look.Lake;
		return surface;
	}

	const LakeBody* SeaOf(const WaterField& field)
	{
		if (field.HasLake() && field.Lake().Sea) return &field.Lake();   // (a world whose only water is the sea)
		for (const LakeBody& lake : field.MoreLakes())
			if (lake.Present && lake.Sea) return &lake;
		return nullptr;
	}

	std::unique_ptr<WaterSurface> MakeSeaHorizonSurface(const WaterField& field, const glm::vec2& min, const glm::vec2& max, float reach, const WaterLook& look)
	{
		const LakeBody* sea = SeaOf(field);
		if (!sea) return nullptr;
		// coarse cells (the waves only move vertices within ~120 m of the camera; past that the grid is only a plane)
		auto surface = std::make_unique<WaterSurface>(reach, 128u);
		const glm::vec2 centre = 0.5f * (min + max);
		surface->Position = { centre.x, sea->Level, centre.y };
		surface->Params = look.Sea;
		// the hole a little inside the map: the lake mesh reaches the map's last sample, so the two overlap by a hair instead of leaving a seam
		const float in = 1.0f;
		surface->Hole = { min.x + in, min.y + in, max.x - in, max.y - in };
		return surface;
	}

	std::unique_ptr<WaterSurface> MakeRiverSurface(const WaterField& field, const WaterLook& look)
	{
		const RiverData* river = field.River();
		if (!river) return nullptr;
		auto surface = std::make_unique<WaterSurface>(*river);
		surface->Params = look.River;
		return surface;
	}

	std::vector<std::unique_ptr<WaterSurface>> MakeMoreRiverSurfaces(const WaterField& field, const WaterLook& look)
	{
		std::vector<std::unique_ptr<WaterSurface>> surfaces;
		for (const RiverData& river : field.MoreRivers())
		{
			if (river.Points.size() < 2) continue;
			auto surface = std::make_unique<WaterSurface>(river);
			surface->Params = look.River;
			surfaces.push_back(std::move(surface));
		}
		return surfaces;
	}
}
