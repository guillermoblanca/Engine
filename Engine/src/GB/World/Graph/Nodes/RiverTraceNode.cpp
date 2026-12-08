#include "GB/World/Graph/Nodes/RiverTraceNode.h"
#include "GB/World/FlowAccumulation.h"
#include "GB/World/Graph/TerrainGraph.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace GB
{
	namespace
	{

		struct Course
		{
			std::vector<uint32_t> Cells;   // flat indices, source first
			std::vector<std::vector<uint32_t>> Tributaries;   // each from its source to the cell where it joins a course before it
		};

		bool Follow(const TgNode& node, const std::vector<const TgField*>& inputs, Course& course, std::string& error)
		{
			const std::string who = "river_trace node '" + node.Id + "'";
			if (inputs.size() < 2 || inputs[0] == nullptr || inputs[1] == nullptr) { error = who + " needs the height field and its flow accumulation connected"; return false; }
			const TgField& height = *inputs[0];
			const TgField& flow = *inputs[1];
			const TgField* outlets = inputs.size() > 2 ? inputs[2] : nullptr;
			if (height.N < 3 || flow.N != height.N) { error = who + ": the height and flow fields must be the same size (and at least 3x3)"; return false; }
			if (outlets && outlets->N != height.N) { error = who + ": the outlet mask is not the size of the height field"; return false; }

			const uint32_t n = height.N;
			const size_t count = height.Values.size();
			const float spacing = height.Spacing();
			const std::vector<int> down = FlowAccumulation::Directions(height.Values.data(), n);
			auto isOutlet = [&](size_t c) { return outlets && outlets->Values[c] > 0.5f; };

			// Cells from the lowest up: a cell's downstream neighbour is strictly lower, so it is settled before the cell is.
			std::vector<uint32_t> order(count);
			std::iota(order.begin(), order.end(), 0u);
			std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b)
			{
				return height.Values[a] != height.Values[b] ? height.Values[a] < height.Values[b] : a < b;
			});
			std::vector<int> target(count, -1);   // the cell where the water of this one ends: an outlet cell, or -1 when it leaves the map elsewhere
			std::vector<float> length(count, 0.0f);   // metres of flow line between the cell and that end
			for (uint32_t c : order)
			{
				if (isOutlet(c)) { target[c] = static_cast<int>(c); length[c] = 0.0f; continue; }
				const int d = down[c];
				if (d < 0) continue;   // drains off the map (a border cell): target -1, length 0
				const int di = static_cast<int>(c % n) - d % static_cast<int>(n), dj = static_cast<int>(c / n) - d / static_cast<int>(n);
				target[c] = target[static_cast<size_t>(d)];
				length[c] = length[static_cast<size_t>(d)] + spacing * std::sqrt(static_cast<float>(di * di + dj * dj));
			}

			// The source: the cell with the longest flow line to an outlet (to anywhere, without one) that is far enough from where it ends. The
			// outlets may be many cells (an island's sea and the site of its lake): each flow line ends at its own; with one cell (a lake's site)
			// this is the longest line to it.
			bool anyOutlet = false;
			for (size_t c = 0; c < count && !anyOutlet; ++c) anyOutlet = isOutlet(c);
			const float minDistance = static_cast<float>(TgParam(node, "MinStartDistance", 0.3)) * height.Size;
			auto pick = [&](float farEnough)
			{
				int best = -1;
				float bestLength = 0.0f;
				for (size_t c = 0; c < count; ++c)
				{
					if (anyOutlet ? target[c] < 0 : target[c] != -1) continue;
					if (isOutlet(c) || down[c] < 0) continue;
					if (anyOutlet)
					{
						const uint32_t t = static_cast<uint32_t>(target[c]);
						if (glm::distance(height.SamplePosition(static_cast<uint32_t>(c) % n, static_cast<uint32_t>(c) / n), height.SamplePosition(t % n, t / n)) < farEnough) continue;
					}
					if (length[c] > bestLength) { bestLength = length[c]; best = static_cast<int>(c); }
				}
				return best;
			};
			int source = pick(minDistance);
			if (source < 0) source = pick(0.0f);   // nothing far enough: the longest there is
			if (source < 0) { error = who + ": no flow line reaches the outlet (is the field filled?)"; return false; }

			course.Cells.clear();
			for (int c = source; c >= 0; c = isOutlet(static_cast<size_t>(c)) ? -1 : down[static_cast<size_t>(c)])
			{
				course.Cells.push_back(static_cast<uint32_t>(c));
				if (course.Cells.size() > count) { error = who + ": the flow lines loop"; return false; }
			}
			if (course.Cells.size() < 2) { error = who + ": the river has fewer than two cells"; return false; }

			// Tributaries: the longest flow lines that join a course already traced (the main one, then the tributaries before), each long
			// enough and starting away from the others (a course claims a band of Gap metres on each side: a line inside it joins at once).
			const int tributaries = std::max(0, static_cast<int>(TgParam(node, "Tributaries", 0.0)));
			if (tributaries > 0)
			{
				const float minLength = static_cast<float>(TgParam(node, "TributaryMinLength", 0.15)) * height.Size;
				const int gap = std::max(1, static_cast<int>(std::ceil(static_cast<float>(TgParam(node, "TributaryGap", 24.0)) / spacing)));
				std::vector<uint8_t> claimed(count, 0), onCourse(count, 0);
				auto claim = [&](const std::vector<uint32_t>& cells, size_t skipLast)
				{
					for (size_t k = 0; k + skipLast < cells.size(); ++k)
					{
						const uint32_t c = cells[k];
						onCourse[c] = 1;
						const int ci = static_cast<int>(c % n), cj = static_cast<int>(c / n);
						for (int dj = -gap; dj <= gap; ++dj)
							for (int di = -gap; di <= gap; ++di)
							{
								const int i = ci + di, j = cj + dj;
								if (i < 0 || j < 0 || i >= static_cast<int>(n) || j >= static_cast<int>(n) || di * di + dj * dj > gap * gap) continue;
								claimed[static_cast<size_t>(j) * n + static_cast<size_t>(i)] = 1;
							}
					}
				};
				claim(course.Cells, 3);   // (not the last cells: a tributary does not join the main river in its mouth)
				std::vector<int> joins(count);
				std::vector<float> toJoin(count);
				for (int t = 0; t < tributaries; ++t)
				{
					// where each cell's water reaches a course, and how far it flows before it does (from the lowest up, as above)
					for (uint32_t c : order)
					{
						joins[c] = -1; toJoin[c] = 0.0f;
						if (onCourse[c]) { joins[c] = static_cast<int>(c); continue; }
						if (isOutlet(c)) continue;
						const int d = down[c];
						if (d < 0) continue;
						const int di = static_cast<int>(c % n) - d % static_cast<int>(n), dj = static_cast<int>(c / n) - d / static_cast<int>(n);
						joins[c] = joins[static_cast<size_t>(d)];
						toJoin[c] = toJoin[static_cast<size_t>(d)] + spacing * std::sqrt(static_cast<float>(di * di + dj * dj));
					}
					int best = -1;
					float bestLength = minLength;
					for (size_t c = 0; c < count; ++c)
					{
						if (claimed[c] || joins[c] < 0 || down[c] < 0) continue;
						// (the length it flows outside the claimed band: a line running along a course inside its band is not a tributary)
						if (toJoin[c] > bestLength) { bestLength = toJoin[c]; best = static_cast<int>(c); }
					}
					if (best < 0) break;
					std::vector<uint32_t> cells;
					for (int c = best; c >= 0; c = onCourse[static_cast<size_t>(c)] ? -1 : down[static_cast<size_t>(c)])
					{
						cells.push_back(static_cast<uint32_t>(c));
						if (cells.size() > count) break;
					}
					if (cells.size() < 3) break;
					claim(cells, 1);
					course.Tributaries.push_back(std::move(cells));
				}
			}
			return true;
		}
	}

	bool RiverTraceNode::Evaluate(const TgNode& node, const TgContext&, const std::vector<const TgField*>& inputs, TgField& out, std::string& error) const
	{
		Course course;
		if (!Follow(node, inputs, course, error)) return false;
		const TgField& flow = *inputs[1];
		out.Resize(flow.N, flow.Size, flow.Center);
		for (uint32_t c : course.Cells) out.Values[c] = flow.Values[c];
		return true;
	}

	bool RiverTraceNode::Trace(const TgNode& node, const TgContext&, const std::vector<const TgField*>& inputs, TgPaths& out, std::string& error) const
	{
		Course course;
		if (!Follow(node, inputs, course, error)) return false;
		const TgField& height = *inputs[0];
		const TgField& flow = *inputs[1];
		const uint32_t n = height.N;

		const int window = std::max(0, static_cast<int>(TgParam(node, "Smooth", 3.0)));
		const float spacing = std::max(0.5f, static_cast<float>(TgParam(node, "Spacing", 6.0)));
		auto pathOf = [&](const std::vector<uint32_t>& cells)
		{
			std::vector<glm::vec2> raw;
			raw.reserve(cells.size());
			for (uint32_t c : cells) raw.push_back(height.SamplePosition(c % n, c / n));
			// Round the staircase of the D8 steps with a moving average whose window shrinks toward the ends, so the source and the outlet stay put.
			const int m = static_cast<int>(raw.size());
			std::vector<glm::vec2> smooth(raw.size());
			for (int i = 0; i < m; ++i)
			{
				const int w = std::min({ window, i, m - 1 - i });
				glm::vec2 sum(0.0f);
				for (int k = i - w; k <= i + w; ++k) sum += raw[static_cast<size_t>(k)];
				smooth[static_cast<size_t>(i)] = sum / static_cast<float>(2 * w + 1);
			}
			// One point every `Spacing` metres of course, and the last one.
			TgPath path;
			auto keep = [&](int i) { path.Points.push_back(smooth[static_cast<size_t>(i)]); path.Values.push_back(flow.Values[cells[static_cast<size_t>(i)]]); };
			keep(0);
			float sinceKept = 0.0f;
			for (int i = 1; i < m; ++i)
			{
				sinceKept += glm::distance(smooth[static_cast<size_t>(i)], smooth[static_cast<size_t>(i) - 1]);
				if (i == m - 1) { keep(i); break; }
				if (sinceKept >= spacing) { keep(i); sinceKept = 0.0f; }
			}
			return path;
		};
		TgPath path = pathOf(course.Cells);
		if (path.Points.size() < 2) { error = "river_trace node '" + node.Id + "': the course is shorter than its spacing"; return false; }
		out.Items.push_back(std::move(path));
		// the tributaries after it, in the order they were found (each joins the main river or one before it at its last point)
		for (const std::vector<uint32_t>& cells : course.Tributaries)
		{
			TgPath tributary = pathOf(cells);
			if (tributary.Points.size() >= 3) out.Items.push_back(std::move(tributary));
		}
		return true;
	}

	TgNodeSchema RiverTraceNode::Describe() const
	{
		TgNodeSchema s;
		s.Category = "Water";
		s.Summary = "The main river: the longest flow line (to the lake when an outlet is given), with the drainage at each point; and its tributaries.";
		s.Color = 0x288282;
		s.Inputs = { { "height", TgPortKind::Field, false, "filled (depression_fill)" }, { "flow", TgPortKind::Field, false, "its flow accumulation" },
			{ "outlets", TgPortKind::Field, true, "the lake site: the river ends there" } };
		s.Outputs = { { "flow", TgPortKind::Field }, { "river", TgPortKind::Paths } };
		s.Params = {
			{ "MinStartDistance", 0.3, 0, 1, false, "the source is at least this fraction of the map from the outlet" },
			{ "Smooth", 3, 0, 12, true, "cells of the moving average that rounds the D8 staircase" },
			{ "Spacing", 6, 1, 30, false, "metres between points of the course" },
			{ "Tributaries", 0, 0, 12, true, "more courses after the main one: the longest flow lines that join it (or a tributary before)" },
			{ "TributaryMinLength", 0.15, 0, 1, false, "the least length of a tributary, as a fraction of the map" },
			{ "TributaryGap", 24, 2, 200, false, "metres on each side of a course where no other starts (lines in that band join at once)" },
		};
		return s;
	}
}
