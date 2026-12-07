#include "GB/World/Graph/Nodes/ClimateNode.h"
#include "GB/World/Climate.h"
#include "GB/World/Graph/TerrainGraph.h"
#include <algorithm>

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
		s.Summary = "Climate zones (temperate, taiga, steppe) from a temperature gradient, broad noise and height, with mixed bands between them.";
		s.Color = 0x6E8CB4;
		s.Inputs = { { "height", TgPortKind::Field, false, "the ground (colder higher up)" }, { "moisture", TgPortKind::Field, true, "the local wetness (moisture node)" } };
		s.Outputs = { { "temperature", TgPortKind::Field }, { "temperate", TgPortKind::Field }, { "taiga", TgPortKind::Field }, { "steppe", TgPortKind::Field },
			{ "forest_moisture", TgPortKind::Field }, { "dry", TgPortKind::Field }, { "frost", TgPortKind::Field } };
		const ClimateParams d;
		s.Params = {
			{ "Span", d.Span, 100, 20000, false, "metres from cold to hot along the seed's axis" },
			{ "Variation", d.Variation, 0, 1, false, "how much broad noise moves the temperature" },
			{ "Patch", d.Patch, 50, 5000, false, "metres of that noise" },
			{ "Lapse", d.Lapse, 0, 0.05, false, "colder per metre of height" },
			{ "Base", 0, -100, 500, false, "height of the lowland (the lapse counts from it)" },
			{ "Band", d.Band, 0.01, 0.3, false, "half-width (in temperature) of the mixed band between zones" },
			{ "TaigaBelow", d.TaigaBelow, 0, 1, false, "colder is taiga" },
			{ "SteppeAbove", d.SteppeAbove, 0, 1, false, "warmer is steppe (sooner where the country is dry)" },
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
		c.TaigaBelow = static_cast<float>(TgParam(node, "TaigaBelow", c.TaigaBelow));
		c.SteppeAbove = static_cast<float>(TgParam(node, "SteppeAbove", c.SteppeAbove));
		c.Offset = static_cast<float>(TgParam(node, "Offset", 0.0));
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
		TgField& temperate = field("temperate");
		TgField& taiga = field("taiga");
		TgField& steppe = field("steppe");
		TgField& forest = field("forest_moisture");
		TgField& dry = field("dry");
		TgField& frost = field("frost");
		for (uint32_t j = 0; j < h.N; ++j)
			for (uint32_t i = 0; i < h.N; ++i)
			{
				const glm::vec2 p = h.SamplePosition(i, j);
				const ClimateSample s = SampleClimate(p, h.At(i, j) - base, seed, c);
				temperature.At(i, j) = s.Temperature;
				temperate.At(i, j) = s.Weights.x;
				taiga.At(i, j) = s.Weights.y;
				steppe.At(i, j) = s.Weights.z;
				const float m = moisture && moisture->Field.N == h.N ? moisture->Field.At(i, j) : 0.5f;
				// the taiga is a dense forest; in the steppe only the wettest ground holds trees (the drier the country, the fewer)
				forest.At(i, j) = std::clamp(m + 0.12f * s.Weights.y - (0.24f + 0.12f * s.Dryness) * s.Weights.z, 0.0f, 1.0f);
				dry.At(i, j) = s.Weights.z * std::clamp(0.55f + 0.6f * (s.Dryness - 0.5f) + 0.5f * (0.5f - m), 0.0f, 1.0f);
				frost.At(i, j) = Smooth(c.TaigaBelow - 0.12f, c.TaigaBelow - 0.28f, s.Temperature);
			}
		return true;
	}
}
