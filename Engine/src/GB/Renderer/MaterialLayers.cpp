#include "GB/Renderer/MaterialLayers.h"
#include "GB/Renderer/Material.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		constexpr float kMossCurve = 0.683f;   // 0.4^0.683 = 0.535

		float Get(const MaterialLayerDef& layer, const MaterialLayerValues& values, const char* param) { return LayerParam(layer, values, param).x; }

		// Moss on the faces that look up, broken by world-space noise (PBRFS, "Procedural surface layers"): the mask uses the world position and
		// the world normal, so it changes with where a piece stands and how it is turned, and two copies of one glTF are not mossy alike.
		void ApplyMoss(const MaterialLayerValues& values, Material& m)
		{
			const MaterialLayerDef& self = *FindMaterialLayer("moss");
			// The shader's uMoss is not a coverage: on the era 1 rocks seen from above 0.4 covers ~0% of the stone, 0.55 ~30%, 0.7 ~64%
			// (measured, MATERIALES.md). The data's amount is remapped so 0.4 lands at ~0.535 (20-25%), keeping 0 and 1; the procedural rocks
			// (RocksGpu) set uMoss directly and do not go through here, so they look as before.
			const float amount = std::clamp(Get(self, values, "amount"), 0.0f, 1.0f);
			m.Moss = amount > 0.0f ? std::pow(amount, kMossCurve) : 0.0f;
			m.MossColor = LayerParam(self, values, "color");
		}

		// The renderer's noise bump and its albedo mottling (the same as a material's top-level "grain", which stays for the old data).
		void ApplyGrain(const MaterialLayerValues& values, Material& m)
		{
			const MaterialLayerDef& self = *FindMaterialLayer("grain");
			m.Grain = Get(self, values, "amount");
			m.GrainScale = Get(self, values, "scale");
		}

		// T34: glass and ice. Only a translucent surface (AlphaMode::Blend) transmits: on any other the values are kept but the packer leaves the
		// layer off (MaterialTable.h), and the data loader refuses a procedural material with the layer that is not "translucent".
		void ApplyTransmission(const MaterialLayerValues& values, Material& m)
		{
			const MaterialLayerDef& self = *FindMaterialLayer("transmission");
			m.Transmission = Get(self, values, "amount");
			m.Ior = Get(self, values, "ior");
			m.Absorption = LayerParam(self, values, "absorption");
			m.Thickness = Get(self, values, "thickness");
			m.Scatter = Get(self, values, "scatter");
			m.ShadowDensity = Get(self, values, "shadow");
			m.ThicknessVariation = Get(self, values, "thicknessVariation");
			m.InteriorDepth = Get(self, values, "interior.depth");
			m.InteriorStrength = Get(self, values, "interior.strength");
			m.InteriorTint = LayerParam(self, values, "interior.tint");
		}

		// T46: leaves, bushes and grass cards (opaque or "cutout"): the sun through the leaf, colour variation per instance, the crown normal and
		// the alpha mip scale of thin cards. Every value defaults to 0, so a layer without values draws as before.
		void ApplyFoliage(const MaterialLayerValues& values, Material& m)
		{
			const MaterialLayerDef& self = *FindMaterialLayer("foliage");
			m.Translucency = Get(self, values, "translucency");
			m.TransmissionTint = LayerParam(self, values, "transmissionTint");
			m.ColorVariation = Get(self, values, "colorVariation");
			m.MacroVariation = Get(self, values, "macroVariation");
			m.NormalBlend = Get(self, values, "normalBlend");
			m.AlphaMipScale = Get(self, values, "alphaMipScale");
			m.BaseOcclusion = Get(self, values, "baseOcclusion");
			m.OcclusionHeight = Get(self, values, "occlusionHeight");
			m.InteriorOcclusion = Get(self, values, "interiorOcclusion");
			m.BacklightSpread = Get(self, values, "backlightSpread");
		}

		// Crystals and gems (lib/glass): what one sees under the surface. Opaque or, with "transmission" too, clear.
		void ApplyCrystal(const MaterialLayerValues& values, Material& m)
		{
			const MaterialLayerDef& self = *FindMaterialLayer("crystal");
			m.Crystal = Get(self, values, "amount");
			m.CrystalScale = Get(self, values, "scale");
			m.CrystalFractures = Get(self, values, "fractures");
			m.CrystalGlow = Get(self, values, "glow");
			m.CrystalAbsorption = LayerParam(self, values, "absorption");
			m.CrystalDepth = Get(self, values, "depth");
			m.CrystalIris = Get(self, values, "iris");
			m.CrystalVeil = Get(self, values, "veil");
		}

		void ApplyReflection(const MaterialLayerValues& values, Material& m)
		{
			const MaterialLayerDef& self = *FindMaterialLayer("reflection");
			m.ScreenReflection = Get(self, values, "amount");
			m.ScreenReach = Get(self, values, "reach");
		}

		std::vector<MaterialLayerDef> MakeRegistry()
		{
			const Material d;   // the defaults are the render material's, so a layer at its defaults draws as before
			return {
				{ "moss", "moss on top of the piece, by orientation and world-space noise",
					{ { "amount", LayerParamType::Float, glm::vec3(0.4f), 0.0f, 1.0f, "Layer[SLOT_MOSS].w", "how much of the up-facing surface it covers (0 = none)" },
					  { "color", LayerParamType::Color, d.MossColor, 0.0f, 1.0f, "Layer[SLOT_MOSS].rgb", "linear RGB, mottled by the shader's fine noise" } },
					&ApplyMoss },
				{ "grain", "noise bump and mottling in world space (stone, bark)",
					{ { "amount", LayerParamType::Float, glm::vec3(0.35f), 0.0f, 1.0f, "Layer[SLOT_GRAIN].x", "strength of the bump and of the mottling" },
					  { "scale", LayerParamType::Float, glm::vec3(d.GrainScale), 0.1f, 50.0f, "Layer[SLOT_GRAIN].y", "noise frequency per metre" } },
					&ApplyGrain },
				{ "transmission", "glass, ice: the scene behind seen through the surface, refracted and absorbed (surface \"translucent\" only)",
					{ { "amount", LayerParamType::Float, glm::vec3(1.0f), 0.0f, 1.0f, "ModelParams.w", "how much of what is behind goes through (the rest is a diffuse surface)" },
					  { "ior", LayerParamType::Float, glm::vec3(d.Ior), 1.0f, 3.0f, "ModelParams.z", "index of refraction: the bend and the reflectance (glass 1.5, ice 1.31)" },
					  { "absorption", LayerParamType::Vec3, d.Absorption, 0.0f, 100.0f, "Layer[SLOT_TRANSMISSION].rgb", "absorbed per metre and channel (1/m): what is taken out, so bluish ice absorbs red" },
					  { "thickness", LayerParamType::Float, glm::vec3(d.Thickness), 0.0f, 10.0f, "Layer[SLOT_TRANSMISSION].w", "metres the light travels inside: the absorption's path and the refraction's offset" },
					  // T101. The "interior.*" parameters are written in the data as an object, "interior": {"depth", "strength", "tint",
					  // "map"} (VisualDefs flattens it; "map" names the interior texture and is not a number, so it is the material's)
					  { "scatter", LayerParamType::Float, glm::vec3(d.Scatter), 0.0f, 1.0f, "Layer[SLOT_TRANSMISSION_EXTRA].y", "sunlight through the thin parts (edges, back-lit) and a little wrap in the diffuse" },
					  { "shadow", LayerParamType::Float, glm::vec3(d.ShadowDensity), 0.0f, 1.0f, "Layer[SLOT_TRANSMISSION_EXTRA].z", "density of a faint, dithered shadow (0 = no shadow)" },
					  { "thicknessVariation", LayerParamType::Float, glm::vec3(d.ThicknessVariation), 0.0f, 1.0f, "Layer[SLOT_TRANSMISSION_EXTRA].w", "how much the height map (or the interior's density) changes the absorption's thickness" },
					  { "interior.depth", LayerParamType::Float, glm::vec3(d.InteriorDepth), 0.0f, 0.5f, "Layer[SLOT_TRANSMISSION_EXTRA].x", "how deep the interior map lies under the surface, in uv units (parallax)" },
					  { "interior.strength", LayerParamType::Float, glm::vec3(d.InteriorStrength), 0.0f, 1.0f, "Layer[SLOT_INTERIOR].w", "how much the interior (cracks, bubbles) covers what is behind" },
					  { "interior.tint", LayerParamType::Color, d.InteriorTint, 0.0f, 4.0f, "Layer[SLOT_INTERIOR].rgb", "multiplies the interior map's colour" } },
					&ApplyTransmission },
				{ "foliage", "leaves and grass cards: sun through the leaf, colour variation per instance, crown normals, alpha mip scale",
					{ { "translucency", LayerParamType::Float, glm::vec3(d.Translucency), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE].w", "the sun seen through the leaf: back light and the diffuse light of the face away from the sun, shadowed" },
					  { "transmissionTint", LayerParamType::Color, d.TransmissionTint, 0.0f, 2.0f, "Layer[SLOT_FOLIAGE].rgb", "the colour of that light, times the albedo (a light yellow-green: warmer than the reflected)" },
					  { "colorVariation", LayerParamType::Float, glm::vec3(d.ColorVariation), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE_EXTRA].x", "hue (toward yellow), saturation (toward olive) and brightness per instance, by a hash of its position" },
					  { "normalBlend", LayerParamType::Float, glm::vec3(d.NormalBlend), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE_EXTRA].y", "the card's normal mixed with a sphere's around the object's pivot: no black inside the bush" },
					  { "macroVariation", LayerParamType::Float, glm::vec3(d.MacroVariation), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE_EXTRA].z", "low-frequency world patches between a yellowish and an olive green" },
					  { "alphaMipScale", LayerParamType::Float, glm::vec3(d.AlphaMipScale), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE_EXTRA].w", "\"cutout\" only: the mask's alpha raised by mip level x scale, so thin cards keep their coverage far away" },
					  // T107
					  { "baseOcclusion", LayerParamType::Float, glm::vec3(d.BaseOcclusion), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE_SHADE].x", "how dark the plant is where it meets the ground (at its pivot), fading out by occlusionHeight above it" },
					  { "occlusionHeight", LayerParamType::Float, glm::vec3(d.OcclusionHeight), 0.0f, 10.0f, "Layer[SLOT_FOLIAGE_SHADE].y", "metres over the pivot the base occlusion fades over; also the radius of the interior's core (0: no occlusion)" },
					  { "interiorOcclusion", LayerParamType::Float, glm::vec3(d.InteriorOcclusion), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE_SHADE].z", "how dark the core is near the vertical axis through the pivot (within occlusionHeight; fades out by 3x it up)" },
					  { "backlightSpread", LayerParamType::Float, glm::vec3(d.BacklightSpread), 0.0f, 1.0f, "Layer[SLOT_FOLIAGE_SHADE].w", "widens the light through the leaf (bent by the normal) and makes the grazing edges glow: it shows with the sun high or to a side (0: as T46)" } },
					&ApplyFoliage },
				{ "crystal", "the inside of a crystal or a gem: broken planes and veils under the surface, lit by the lamps (opaque, or clear with \"transmission\")",
					{ { "amount", LayerParamType::Float, glm::vec3(1.0f), 0.0f, 1.0f, "Layer[SLOT_CRYSTAL].x", "how much of the surface's own colour gives way to the inside" },
					  { "scale", LayerParamType::Float, glm::vec3(d.CrystalScale), 0.1f, 200.0f, "Layer[SLOT_CRYSTAL].y", "broken planes per metre" },
					  { "fractures", LayerParamType::Float, glm::vec3(d.CrystalFractures), 0.0f, 1.0f, "Layer[SLOT_CRYSTAL].z", "how many broken planes, and how much light they give back" },
					  { "glow", LayerParamType::Float, glm::vec3(d.CrystalGlow), 0.0f, 8.0f, "Layer[SLOT_CRYSTAL].w", "how much of the light that gets in comes out again" },
					  { "absorption", LayerParamType::Vec3, d.CrystalAbsorption, 0.0f, 200.0f, "Layer[SLOT_CRYSTAL_TINT].rgb", "absorbed per metre and channel (1/m): what is taken out, so a green stone absorbs red and blue" },
					  { "depth", LayerParamType::Float, glm::vec3(d.CrystalDepth), 0.001f, 10.0f, "Layer[SLOT_CRYSTAL_TINT].w", "metres one sees into it" },
					  { "iris", LayerParamType::Float, glm::vec3(d.CrystalIris), 0.0f, 1.0f, "Layer[SLOT_GLASS_EXTRA].z", "the colours of a thin film on the broken planes" },
					  { "veil", LayerParamType::Float, glm::vec3(d.CrystalVeil), 0.0f, 1.0f, "Layer[SLOT_GLASS_EXTRA].w", "clouds inside" } },
					&ApplyCrystal },
				{ "reflection", "a pool, a wet floor: mirrors the scene on the screen (surface \"translucent\" only)",
					{ { "amount", LayerParamType::Float, glm::vec3(1.0f), 0.0f, 1.0f, "Layer[SLOT_GLASS_EXTRA].x", "how much of the mirrored light is the screen's, where it is on it (else the sky's)" },
					  { "reach", LayerParamType::Float, glm::vec3(d.ScreenReach), 0.1f, 100.0f, "Layer[SLOT_GLASS_EXTRA].y", "metres the ray is followed" } },
					&ApplyReflection },
			};
		}
	}

	const std::vector<MaterialLayerDef>& MaterialLayerRegistry()
	{
		static const std::vector<MaterialLayerDef> registry = MakeRegistry();
		return registry;
	}

	const MaterialLayerDef* FindMaterialLayer(const std::string& name)
	{
		for (const MaterialLayerDef& l : MaterialLayerRegistry()) if (name == l.Name) return &l;
		return nullptr;
	}

	const MaterialLayerParam* FindLayerParam(const MaterialLayerDef& layer, const std::string& param)
	{
		for (const MaterialLayerParam& p : layer.Params) if (param == p.Name) return &p;
		return nullptr;
	}

	std::string SetLayerParam(const MaterialLayerDef& layer, MaterialLayerValues& values, const std::string& param, const std::vector<float>& numbers)
	{
		const MaterialLayerParam* p = FindLayerParam(layer, param);
		const std::string where = std::string("layer '") + layer.Name + "'";
		if (!p)
		{
			std::string known;
			for (const MaterialLayerParam& q : layer.Params) known += (known.empty() ? "" : ", ") + std::string(q.Name);
			return where + ": unknown parameter '" + param + "' (" + known + ")";
		}
		const bool scalar = p->Type == LayerParamType::Float;
		if (numbers.size() != (scalar ? 1u : 3u))
			return where + ", '" + param + "': " + (scalar ? "a number" : p->Type == LayerParamType::Color ? "a colour [r, g, b]" : "[x, y, z]");
		glm::vec3 v = scalar ? glm::vec3(numbers[0], 0.0f, 0.0f) : glm::vec3(numbers[0], numbers[1], numbers[2]);
		for (int i = 0; i < (scalar ? 1 : 3); ++i)
			if (!(v[i] >= p->Min && v[i] <= p->Max))
				return where + ", '" + param + "': out of range [" + std::to_string(p->Min) + ", " + std::to_string(p->Max) + "]";
		values[param] = v;
		return "";
	}

	glm::vec3 LayerParam(const MaterialLayerDef& layer, const MaterialLayerValues& values, const std::string& param)
	{
		if (const auto it = values.find(param); it != values.end()) return it->second;
		const MaterialLayerParam* p = FindLayerParam(layer, param);
		return p ? p->Default : glm::vec3(0.0f);
	}

	void ApplyMaterialLayers(const MaterialLayers& layers, Material& material)
	{
		for (const MaterialLayerDef& def : MaterialLayerRegistry())   // registry order, not the data's
			if (const auto it = layers.find(def.Name); it != layers.end()) def.Apply(it->second, material);
	}
}
