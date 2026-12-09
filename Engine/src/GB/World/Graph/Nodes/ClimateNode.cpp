#include "GB/World/Graph/Nodes/ClimateNode.h"
#include "GB/World/Climate.h"
#include "GB/World/Graph/TerrainGraph.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		float Smooth(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}
	}

	TgNodeSchema ClimateNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Biome";
		s.Summary = "Climate zones (temperate, taiga, steppe, desert, tundra, wetland) from a temperature gradient, broad noise, height and the wet "
			"lowland, with mixed bands between them; the forest line, the ground's layers and each zone's variant.";
		s.Color = 0x6E8CB4;
		s.Inputs = { { "height", TgPortKind::Field, false, "the ground (colder higher up)" }, { "moisture", TgPortKind::Field, true, "the local wetness (moisture node)" } };
		s.Outputs = { { "temperature", TgPortKind::Field }, { "variant", TgPortKind::Field } };
		for (int z = 0; z < kClimateZoneCount; ++z) s.Outputs.push_back({ ClimateZoneName(static_cast<ClimateZone>(z)), TgPortKind::Field });
		for (const char* name : { "forest_moisture", "dry", "frost", "sand", "mud", "grass_wet", "scree" }) s.Outputs.push_back({ name, TgPortKind::Field });
		const ClimateParams d;
		s.Params = {
			{ "Span", d.Span, 100, 20000, false, "metres from cold to hot along the seed's axis" },
			{ "Variation", d.Variation, 0, 1, false, "how much broad noise moves the temperature" },
			{ "Patch", d.Patch, 50, 5000, false, "metres of that noise" },
			{ "Lapse", d.Lapse, 0, 0.05, false, "colder per metre of height" },
			{ "Base", 0, -100, 500, false, "height of the lowland (the lapse counts from it)" },
			{ "Band", d.Band, 0.01, 0.3, false, "half-width (in temperature) of the mixed band between zones" },
			{ "TundraBelow", d.TundraBelow, 0, 1, false, "colder is tundra" },
			{ "TaigaBelow", d.TaigaBelow, 0, 1, false, "colder is taiga" },
			{ "SteppeAbove", d.SteppeAbove, 0, 1, false, "warmer is steppe (sooner where the country is dry)" },
			{ "DesertAbove", d.DesertAbove, 0, 1.5, false, "warmer is desert, in dry country" },
			{ "Wetland", 1, 0, 2, false, "how readily low, flat, wet ground turns to marsh (0 = none)" },
			{ "Offset", 0, -1, 1, false, "a warmer (+) or colder (-) world" },
			{ "Seed", 0, 0, 100, true, "" },
		};
		return s;
	}

	bool ClimateNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		const TgValue* height = inputs.size() > 0 && inputs[0] && inputs[0]->Kind == TgPortKind::Field ? inputs[0] : nullptr;
		const TgValue* moisture = inputs.size() > 1 && inputs[1] && inputs[1]->Kind == TgPortKind::Field ? inputs[1] : nullptr;
		if (!height || height->Field.N == 0) { error = "climate node '" + node.Id + "': input 'height' is not connected"; return false; }
		const TgField& h = height->Field;
		ClimateParams c;
		c.Span = static_cast<float>(TgParam(node, "Span", c.Span));
		c.Variation = static_cast<float>(TgParam(node, "Variation", c.Variation));
		c.Patch = static_cast<float>(TgParam(node, "Patch", c.Patch));
		c.Lapse = static_cast<float>(TgParam(node, "Lapse", c.Lapse));
		c.Band = static_cast<float>(TgParam(node, "Band", c.Band));
		c.TundraBelow = static_cast<float>(TgParam(node, "TundraBelow", c.TundraBelow));
		c.TaigaBelow = static_cast<float>(TgParam(node, "TaigaBelow", c.TaigaBelow));
		c.SteppeAbove = static_cast<float>(TgParam(node, "SteppeAbove", c.SteppeAbove));
		c.DesertAbove = static_cast<float>(TgParam(node, "DesertAbove", c.DesertAbove));
		c.Offset = static_cast<float>(TgParam(node, "Offset", 0.0));
		const float wetlandGain = static_cast<float>(TgParam(node, "Wetland", 1.0));
		const float base = static_cast<float>(TgParam(node, "Base", 0.0));
		const uint32_t seed = ctx.Seed + static_cast<uint32_t>(TgParam(node, "Seed", 0.0)) * 97u;
		auto field = [&](const char* name) -> TgField&
		{
			TgValue& v = outputs[name];
			v.Kind = TgPortKind::Field;
			v.Field.Resize(h.N, h.Size, h.Center);
			return v.Field;
		};
		TgField& temperature = field("temperature");
		TgField& variant = field("variant");
		TgField* zones[kClimateZoneCount];
		for (int z = 0; z < kClimateZoneCount; ++z) zones[z] = &field(ClimateZoneName(static_cast<ClimateZone>(z)));
		TgField& forest = field("forest_moisture");
		TgField& dry = field("dry");
		TgField& frost = field("frost");
		TgField& sand = field("sand");
		TgField& mud = field("mud");
		TgField& grassWet = field("grass_wet");
		TgField& scree = field("scree");
		const float spacing = h.N > 1 ? h.Size / static_cast<float>(h.N - 1) : 1.0f;
		const int n = static_cast<int>(h.N);
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const uint32_t ui = static_cast<uint32_t>(i), uj = static_cast<uint32_t>(j);
				const glm::vec2 p = h.SamplePosition(ui, uj);
				ClimateSample s = SampleClimate(p, h.At(ui, uj) - base, seed, c);
				const float m = moisture && moisture->Field.N == h.N ? moisture->Field.At(ui, uj) : 0.5f;
				// a marsh: wet, flat ground, in the broad patches of marsh country, where the country is not dry (TERRENO: no streaks along every
				// drainage line: the patches of 300 m decide where, the moisture and the flat only shape it)
				const auto at = [&](int a, int b) { return h.At(static_cast<uint32_t>(std::clamp(a, 0, n - 1)), static_cast<uint32_t>(std::clamp(b, 0, n - 1))); };
				const float gx = (at(i + 1, j) - at(i - 1, j)) / (2.0f * spacing), gz = (at(i, j + 1) - at(i, j - 1)) / (2.0f * spacing);
				const float slope = std::sqrt(gx * gx + gz * gz);
				const float country = Smooth(0.5f, 0.68f, TerrainNoise::Fbm(p.x / 300.0f, p.y / 300.0f, 3, seed * 43u + 17u));
				const float marsh = wetlandGain * country * Smooth(0.5f, 0.68f, m) * (1.0f - Smooth(0.05f, 0.12f, slope)) * (1.0f - Smooth(0.45f, 0.75f, s.Dryness));
				AddWetland(s, std::min(marsh * 1.3f, 1.0f));
				temperature.At(ui, uj) = s.Temperature;
				variant.At(ui, uj) = s.Variant;
				for (int z = 0; z < kClimateZoneCount; ++z) zones[z]->At(ui, uj) = s.Weights[static_cast<size_t>(z)];
				const float taiga = s.Of(ClimateZone::Taiga), steppe = s.Of(ClimateZone::Steppe), desert = s.Of(ClimateZone::Desert);
				const float tundra = s.Of(ClimateZone::Tundra), wetland = s.Of(ClimateZone::Wetland);
				// the forest line: dense in the taiga; in the steppe only the wettest ground holds trees; none in the desert and the tundra (their
				// few trees are scattered by the world), few in the marsh (alders and willows in clumps)
				forest.At(ui, uj) = std::clamp(m + 0.12f * taiga - (0.24f + 0.12f * s.Dryness) * steppe - 0.8f * desert - 0.6f * tundra - 0.12f * wetland, 0.0f, 1.0f);
				// the ground: the steppe's sun-dried grass, the desert's sand (a little dry grass at its edge), the tundra's stones and frost, the
				// marsh's wet grass with mud in its wettest hollows
				const float grain = TerrainNoise::Fbm(p.x / 18.0f, p.y / 18.0f, 3, seed * 47u + 19u);
				// (the tundra: brown, dry turf, stony patches, frost only in drifts: the snow layer lies over everything, so it is kept patchy)
				dry.At(ui, uj) = steppe * std::clamp(0.55f + 0.6f * (s.Dryness - 0.5f) + 0.5f * (0.5f - m), 0.0f, 1.0f) + 0.6f * desert * (1.0f - desert) + 0.9f * tundra;
				sand.At(ui, uj) = Smooth(0.25f, 0.65f, desert + 0.15f * (grain - 0.5f));
				scree.At(ui, uj) = tundra * Smooth(0.62f, 0.82f, grain) * 0.8f;   // (stones in patches: the turf is the rule)
				const float drift = Smooth(0.52f, 0.7f, 1.0f - grain);
				frost.At(ui, uj) = std::max(Smooth(c.TaigaBelow - 0.12f, c.TaigaBelow - 0.28f, s.Temperature) * 0.5f * drift, tundra * 0.85f * drift);
				grassWet.At(ui, uj) = Smooth(0.2f, 0.6f, wetland);
				mud.At(ui, uj) = wetland * Smooth(0.6f, 0.8f, m + 0.25f * (grain - 0.5f));
			}
		return true;
	}

	// ------------------------------------------------------------------ zone_relief
	TgNodeSchema ZoneReliefNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Biome";
		s.Summary = "Each climate zone's own ground: flat plains in the steppe, hummocks in the taiga, stony ridges in the tundra, dunes in the desert.";
		s.Color = 0x6E8CB4;
		s.Inputs = { { "height", TgPortKind::Field, false, "the ground" }, { "taiga", TgPortKind::Field, true, "" }, { "steppe", TgPortKind::Field, true, "" },
			{ "desert", TgPortKind::Field, true, "" }, { "tundra", TgPortKind::Field, true, "" },
			{ "mask", TgPortKind::Field, true, "where the relief applies (0 keeps the ground: by the water)" } };
		s.Outputs = { { "height", TgPortKind::Field }, { "outcrop", TgPortKind::Field } };
		s.Params = {
			{ "Flatten", 0.55, 0, 1, false, "how much of its hills the steppe loses (toward the mean of the country around)" },
			{ "Reach", 45, 5, 200, false, "metres of that mean" },
			{ "Swell", 1.6, 0, 10, false, "metres of the steppe's long low swells" },
			{ "Hummock", 1.4, 0, 10, false, "metres of the taiga's hummocks" },
			{ "Ridge", 7, 0, 30, false, "metres of the tundra's ridges" },
			{ "Knob", 1.6, 0, 10, false, "metres of the tundra's stony knobs" },
			{ "Dune", 3.5, 0, 20, false, "metres of the desert's dunes" },
			{ "Seed", 0, 0, 100, true, "" },
		};
		return s;
	}

	float ZoneReliefAt(glm::vec2 p, float h0, float mean, float taiga, float steppe, float desert, float tundra, const ZoneReliefParams& params,
		uint32_t seed, float* outcrop)
	{
		const float flatten = params.Flatten, swell = params.Swell, hummock = params.Hummock, ridge = params.Ridge, knob = params.Knob, dune = params.Dune;
		float v = h0;
		// the steppe: the hills worn down toward the plain (only what stands above it: the valleys and their drainage stay), long low swells
		v += -flatten * (steppe + 0.6f * desert) * std::max(v - mean, 0.0f) + steppe * swell * 2.0f * (TerrainNoise::Fbm(p.x / 140.0f, p.y / 140.0f, 2, seed * 53u + 3u) - 0.5f);
		// the taiga: hummocks and the low mounds of old moraine
		v += taiga * hummock * 2.0f * (TerrainNoise::Fbm(p.x / 48.0f, p.y / 48.0f, 2, seed * 59u + 5u) - 0.5f);
		// the tundra: sharp ridges (folded noise), stony knobs on them and between
		const float fold = 1.0f - std::abs(2.0f * TerrainNoise::Fbm(p.x / 85.0f, p.y / 85.0f, 3, seed * 61u + 7u) - 1.0f);
		const float crest = fold * fold * fold;
		v += tundra * (ridge * crest + knob * 2.0f * (TerrainNoise::Fbm(p.x / 11.0f, p.y / 11.0f, 2, seed * 67u + 11u) - 0.5f));
		// the desert: dunes over the worn-down country, a second train crossing the first and long swells under them
		if (desert > 0.01f)
		{
			TerrainNoise::DuneFieldParams f;
			f.WindAngle = 0.6f; f.Wavelength = 38.0f; f.Height = dune; f.Warp = 0.7f; f.SizeVariation = 0.55f; f.BaseHills = 0.0f;
			f.CrossHeight = 0.5f; f.Draa = dune * 0.8f;
			v += desert * TerrainNoise::DuneField(p, f, seed * 71u + 13u);
		}
		if (outcrop) *outcrop = tundra * glm::smoothstep(0.45f, 0.75f, crest);
		return v;
	}

	bool ZoneReliefNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		const TgValue* height = inputs.size() > 0 && inputs[0] && inputs[0]->Kind == TgPortKind::Field ? inputs[0] : nullptr;
		if (!height || height->Field.N == 0) { error = "zone_relief node '" + node.Id + "': input 'height' is not connected"; return false; }
		const TgField& h = height->Field;
		const TgField* zone[4] = {};
		for (size_t k = 0; k < 4; ++k)
			if (inputs.size() > k + 1 && inputs[k + 1] && inputs[k + 1]->Kind == TgPortKind::Field && inputs[k + 1]->Field.N == h.N) zone[k] = &inputs[k + 1]->Field;
		const TgField* mask = inputs.size() > 5 && inputs[5] && inputs[5]->Kind == TgPortKind::Field && inputs[5]->Field.N == h.N ? &inputs[5]->Field : nullptr;
		const float reach = static_cast<float>(TgParam(node, "Reach", 45.0));
		ZoneReliefParams params;
		params.Flatten = static_cast<float>(TgParam(node, "Flatten", 0.55));
		params.Swell = static_cast<float>(TgParam(node, "Swell", 1.6)); params.Hummock = static_cast<float>(TgParam(node, "Hummock", 1.4));
		params.Ridge = static_cast<float>(TgParam(node, "Ridge", 7.0)); params.Knob = static_cast<float>(TgParam(node, "Knob", 1.6));
		params.Dune = static_cast<float>(TgParam(node, "Dune", 3.5));
		const uint32_t seed = ctx.Seed + static_cast<uint32_t>(TgParam(node, "Seed", 0.0)) * 97u;
		const int n = static_cast<int>(h.N);
		const float spacing = h.N > 1 ? h.Size / static_cast<float>(h.N - 1) : 1.0f;

		// the mean of the country around each sample (a separable box, twice: near a gaussian)
		std::vector<float> mean(h.Values), tmp(h.Values.size());
		const int r = std::max(1, static_cast<int>(reach / spacing * 0.5f));
		for (int pass = 0; pass < 4; ++pass)
		{
			const bool rows = pass % 2 == 0;
			for (int j = 0; j < n; ++j)
			{
				float sum = 0.0f; int cnt = 0;
				auto at = [&](int k) { const int c = std::clamp(k, 0, n - 1); return rows ? mean[static_cast<size_t>(j) * n + c] : mean[static_cast<size_t>(c) * n + j]; };
				for (int k = -r; k <= r; ++k) { sum += at(k); ++cnt; }
				for (int i = 0; i < n; ++i)
				{
					(rows ? tmp[static_cast<size_t>(j) * n + i] : tmp[static_cast<size_t>(i) * n + j]) = sum / static_cast<float>(cnt);
					sum += at(i + r + 1) - at(i - r);
				}
			}
			mean.swap(tmp);
		}

		TgValue& outH = outputs["height"];
		outH.Kind = TgPortKind::Field;
		outH.Field.Resize(h.N, h.Size, h.Center);
		TgValue& outR = outputs["outcrop"];
		outR.Kind = TgPortKind::Field;
		outR.Field.Resize(h.N, h.Size, h.Center);
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const uint32_t ui = static_cast<uint32_t>(i), uj = static_cast<uint32_t>(j);
				const size_t c = static_cast<size_t>(j) * n + static_cast<size_t>(i);
				const glm::vec2 p = h.SamplePosition(ui, uj);
				const float taiga = zone[0] ? zone[0]->Values[c] : 0.0f, steppe = zone[1] ? zone[1]->Values[c] : 0.0f;
				const float desert = zone[2] ? zone[2]->Values[c] : 0.0f, tundra = zone[3] ? zone[3]->Values[c] : 0.0f;
				const float h0 = h.Values[c];
				float outcrop = 0.0f;
				const float v = ZoneReliefAt(p, h0, mean[c], taiga, steppe, desert, tundra, params, seed, &outcrop);
				outH.Field.At(ui, uj) = mask ? h0 + (v - h0) * mask->Values[c] : v;
				outR.Field.At(ui, uj) = outcrop;
			}
		return true;
	}
}
