#include "GB/World/Graph/Nodes/SoilNodes.h"
#include "GB/World/Graph/TerrainGraph.h"
#include "GB/World/TerrainNoise.h"
#include <algorithm>
#include <cmath>

namespace GB
{
	namespace
	{
		std::string Who(const TgNode& node) { return node.Type + " node '" + node.Id + "'"; }

		const TgField* FieldIn(const std::vector<const TgValue*>& inputs, size_t slot)
		{
			return inputs.size() > slot && inputs[slot] && inputs[slot]->Kind == TgPortKind::Field && inputs[slot]->Field.N > 0 ? &inputs[slot]->Field : nullptr;
		}

		float Param(const TgNode& node, const char* key, double fallback) { return static_cast<float>(TgParam(node, key, fallback)); }

		float Smoothstep(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		// A box blur of an n x n grid, `radius` cells, `passes` times (three passes are close to a gaussian); clamped at the border.
		void Blur(std::vector<float>& v, uint32_t n, int radius, int passes)
		{
			if (radius <= 0 || n < 2) return;
			std::vector<float> tmp(v.size());
			const int last = static_cast<int>(n) - 1;
			for (int pass = 0; pass < passes; ++pass)
				for (int axis = 0; axis < 2; ++axis)
				{
					for (int j = 0; j <= last; ++j)
						for (int i = 0; i <= last; ++i)
						{
							float sum = 0.0f;
							for (int k = -radius; k <= radius; ++k)
							{
								const int a = std::clamp((axis == 0 ? i : j) + k, 0, last);
								sum += axis == 0 ? v[static_cast<size_t>(j) * n + static_cast<size_t>(a)] : v[static_cast<size_t>(a) * n + static_cast<size_t>(i)];
							}
							tmp[static_cast<size_t>(j) * n + static_cast<size_t>(i)] = sum / static_cast<float>(2 * radius + 1);
						}
					v.swap(tmp);
				}
		}
	}

	TgNodeSchema FertilityNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Biome";
		s.Summary = "0..1 soil fertility: rich by the water and in moist valley bottoms, poor on slopes, high up and on sand; patchy.";
		s.Color = 0x6E8C28;
		s.Inputs = { { "height", TgPortKind::Field, false, "the ground: the footprint, the slope and the altitude" },
			{ "moisture", TgPortKind::Field, true, "0..1: moister is richer" },
			{ "flow", TgPortKind::Field, true, "flow accumulation: the valley bottoms gather soil" },
			{ "water_mask", TgPortKind::Field, true, "a mask_water (0 at the water, 1 far): the silt by lakes and rivers" },
			{ "poor", TgPortKind::Field, true, "0..1 taken off (sand, beaches)" } };
		s.Outputs = { { "fertility", TgPortKind::Field, false, "" } };
		s.Params = {
			{ "Base", 0.55, 0, 1, false, "the fertility of an ordinary place" },
			{ "Patches", 0.28, 0, 1, false, "how much the patches move it up and down" },
			{ "Scale", 40, 5, 500, false, "metres of the patches" },
			{ "Moisture", 0.35, 0, 1, false, "how much the moisture adds (around its middle)" },
			{ "Flow", 0.2, 0, 1, false, "how much a valley bottom adds" },
			{ "Silt", 0.35, 0, 1, false, "how much the water's silt adds at the bank" },
			{ "SlopeFrom", 8, 0, 60, false, "degrees from which the slope starts to thin the soil" },
			{ "SlopeTo", 32, 1, 90, false, "degrees at which only a fifth of it is left" },
			{ "Altitude", 0.25, 0, 1, false, "how much poorer the top of the height range is" },
			{ "Seed", 0, 0, 100, true, "" },
			{ "Revision", 1, 1, 1, true, "behaviour version (1)" },
		};
		return s;
	}

	bool FertilityNode::Run(const TgNode& node, const TgContext& ctx, const std::vector<const TgValue*>& inputs, std::map<std::string, TgValue>& outputs, std::string& error) const
	{
		if (const double revision = TgParam(node, "Revision", 1.0); revision != 1.0)
		{
			error = Who(node) + ": Revision " + std::to_string(revision) + " is unknown (this engine has 1)";
			return false;
		}
		const TgField* height = FieldIn(inputs, 0);
		if (!height) { error = Who(node) + ": input 'height' is not connected"; return false; }
		const TgField* moisture = FieldIn(inputs, 1);
		const TgField* flow = FieldIn(inputs, 2);
		const TgField* waterMask = FieldIn(inputs, 3);
		const TgField* poor = FieldIn(inputs, 4);
		const float base = Param(node, "Base", 0.55), patches = Param(node, "Patches", 0.28), scale = std::max(Param(node, "Scale", 40.0), 0.1f);
		const float wetW = Param(node, "Moisture", 0.35), flowW = Param(node, "Flow", 0.2), siltW = Param(node, "Silt", 0.35);
		const float slopeFrom = Param(node, "SlopeFrom", 8.0), slopeTo = std::max(Param(node, "SlopeTo", 32.0), slopeFrom + 0.1f), altW = Param(node, "Altitude", 0.25);
		const uint32_t seed = ctx.Seed * 6151u + 7u + static_cast<uint32_t>(std::max(0.0, TgParam(node, "Seed", 0.0))) * 977u;

		const TgField& h = *height;
		const auto [lo, hi] = std::minmax_element(h.Values.begin(), h.Values.end());
		const float low = *lo, range = std::max(*hi - *lo, 1e-6f);
		float flowMax = 2.0f;
		if (flow) flowMax = std::max(*std::max_element(flow->Values.begin(), flow->Values.end()), 2.0f);
		const float sp = h.Spacing();

		// the slope (from the central differences of the height, one-sided at the border) and the valley bottoms of the flow, each spread over a
		// few metres: the soil is no finer than that, and unspread the gullies of the rain speckle it and the drainage's grid lines streak it; the moisture
		// too
		const uint32_t n = h.N;
		std::vector<float> slopeKeep(static_cast<size_t>(n) * n, 1.0f), valley(static_cast<size_t>(n) * n, 0.0f), wet(static_cast<size_t>(n) * n, 0.5f);
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const uint32_t i0 = i > 0 ? i - 1 : i, i1 = i + 1 < n ? i + 1 : i, j0 = j > 0 ? j - 1 : j, j1 = j + 1 < n ? j + 1 : j;
				const float dx = (h.At(i1, j) - h.At(i0, j)) / (static_cast<float>(std::max(1u, i1 - i0)) * sp);
				const float dz = (h.At(i, j1) - h.At(i, j0)) / (static_cast<float>(std::max(1u, j1 - j0)) * sp);
				const float degrees = std::atan(std::sqrt(dx * dx + dz * dz)) * 57.29578f;
				slopeKeep[static_cast<size_t>(j) * n + i] = 1.0f - 0.8f * Smoothstep(slopeFrom, slopeTo, degrees);
				const glm::vec2 p = h.SamplePosition(i, j);
				if (moisture) wet[static_cast<size_t>(j) * n + i] = moisture->Sample(p.x, p.y);
				if (flow)
				{
					valley[static_cast<size_t>(j) * n + i] = Smoothstep(0.25f, 0.75f, std::log(std::max(flow->Sample(p.x, p.y), 1.0f)) / std::log(flowMax));
				}
			}
		Blur(slopeKeep, n, std::max(1, static_cast<int>(std::lround(2.5f / sp))), 2);
		if (flow) Blur(valley, n, std::max(1, static_cast<int>(std::lround(6.0f / sp))), 3);
		if (moisture) Blur(wet, n, std::max(1, static_cast<int>(std::lround(4.0f / sp))), 3);   // (a moisture node's own drainage lines too)

		TgValue& value = outputs["fertility"];
		value.Kind = TgPortKind::Field;
		value.Field.Resize(n, h.Size, h.Center);
		TgField& out = value.Field;
		for (uint32_t j = 0; j < n; ++j)
			for (uint32_t i = 0; i < n; ++i)
			{
				const glm::vec2 p = h.SamplePosition(i, j);
				const size_t k = static_cast<size_t>(j) * n + i;
				// patches: a broad noise and a finer one, so a meadow has richer and poorer corners
				const float noise = 0.7f * TerrainNoise::Fbm(p.x / scale, p.y / scale, 3, seed) + 0.3f * TerrainNoise::Fbm(p.x / (scale * 0.35f), p.y / (scale * 0.35f), 2, seed + 13u);
				float f = base + patches * (noise - 0.5f) * 2.0f;
				if (moisture) f += wetW * (wet[k] - 0.5f) * 2.0f;
				if (flow) f += flowW * valley[k];
				f -= altW * (h.At(i, j) - low) / range;
				f *= slopeKeep[k];
				// the silt the water lays on its banks (after the slope: a steep bank keeps some of it)
				if (waterMask) f += siltW * (1.0f - std::clamp(waterMask->Sample(p.x, p.y), 0.0f, 1.0f)) * (0.4f + 0.6f * slopeKeep[k]);
				if (poor) f -= std::clamp(poor->Sample(p.x, p.y), 0.0f, 1.0f);
				out.At(i, j) = std::clamp(f, 0.0f, 1.0f);
			}
		return true;
	}
}
