// The colony's tool Works (GB/Game/Earthworks.h): the player marks an area of ground point by point, as a field (ColonyZones.cpp: the same
// clicks and keys), and chooses what the clan's people do there: level it to a height (the mean of its ground, or one chosen with a slider, with
// an edge that blends it into the ground round it over some metres, and the grass back or not), clear it (what stands there is gathered and the
// grass cut) or plant a wood (saplings some metres apart). While it is drawn a label tells its area, the ground under it and what it takes (the
// ground to dig and to fill, the things to clear, the saplings), the ground inside shows dots where it is dug (ochre) or filled (blue), and the
// level's perimeter is drawn a second time at the height it will have, with posts down to the ground. The works already marked show their
// outline and how far they are; a click inside one picks it, to change its height or remove it.
// The UI decides nothing: every click and key queues a `colony works ...` command, and those only run `game works ...` (EditorEarthworks.cpp).
#include "EditorApp.h"
#include "GameTheme.h"
#include "GB/Game/Earthworks.h"
#include "GB/Game/TechVerbs.h"
#include "GB/Game/Tribe.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <imgui.h>
#include <imgui_internal.h>

namespace GB::Editor
{
	namespace
	{
		// (as ColonyZones.cpp's) a coordinate in a command: two decimals at most, no trailing zeros
		std::string Coord(float v)
		{
			char s[32];
			std::snprintf(s, sizeof s, "%.2f", static_cast<double>(v));
			std::string out = s;
			while (!out.empty() && out.back() == '0') out.pop_back();
			if (!out.empty() && out.back() == '.') out.pop_back();
			return out == "-0" ? "0" : out;
		}

		bool SegmentsCross(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d)
		{
			auto side = [](glm::vec2 p, glm::vec2 q, glm::vec2 r) { const float v = (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); return v > 1e-6f ? 1 : v < -1e-6f ? -1 : 0; };
			return side(a, b, c) * side(a, b, d) < 0 && side(c, d, a) * side(c, d, b) < 0;
		}

		bool Crosses(const std::vector<glm::vec2>& p)
		{
			const size_t n = p.size();
			if (n < 4) return false;
			for (size_t i = 0; i < n; ++i)
				for (size_t j = i + 2; j < n; ++j)
					if (!(i == 0 && j == n - 1) && SegmentsCross(p[i], p[(i + 1) % n], p[j], p[(j + 1) % n])) return true;
			return false;
		}

		bool InsidePolygon(const std::vector<glm::vec2>& poly, glm::vec2 p)
		{
			bool in = false;
			for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
			{
				const glm::vec2 a = poly[j], b = poly[i];
				if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y)) in = !in;
			}
			return in;
		}

		float EdgeDistance(const std::vector<glm::vec2>& poly, glm::vec2 p)
		{
			float best = 1e30f;
			for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
			{
				const glm::vec2 a = poly[j], ab = poly[i] - a;
				const float len2 = glm::dot(ab, ab);
				const float t = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
				best = std::min(best, glm::distance(p, a + t * ab));
			}
			return best;
		}

		std::string WorkId(const std::string& name)
		{
			const std::string prefix = Earthworks::kPrefix;
			return name.rfind(prefix, 0) == 0 ? name.substr(prefix.size()) : name;
		}

		bool ParseKind(const std::string& k) { Earthworks::Kind out; return Earthworks::ParseKind(k, out); }

		const char* KindIcon(const std::string& k) { return k == "level" ? "stone_hoe" : k == "clear" ? "chop" : "sow"; }
		const char* KindWord(const std::string& k) { return k == "level" ? "Level" : k == "clear" ? "Clear" : "Plant a wood"; }

		constexpr ImU32 kFill = IM_COL32(110, 170, 232, 255);   // ground to fill (the dig is ochre)
	}

	// ------------------------------------------------------------------ state
	void EditorApp::WorksEvaluate(const Tribe& t, const std::vector<glm::vec2>& outline)
	{
		ColonyUiState::WorksTool& w = m_Colony.Works;
		std::string key = w.Kind + (w.Mean ? std::string("|mean|") : "|" + Coord(w.Height) + "|") + Coord(w.Edge) + "|" + Coord(w.Spacing) + "|";
		for (const glm::vec2& p : outline) key += Coord(p.x) + "," + Coord(p.y) + ";";
		if (key == w.Key) return;
		w.Key = key;
		w.Ok = false;
		w.Why.clear();
		w.Crosses = Crosses(outline);
		w.Area = w.Low = w.High = w.MeanGround = w.Cut = w.Fill = 0.0f;
		w.Clear = w.Saplings = 0;
		if (outline.size() < 3) return;
		Earthworks::Kind kind;
		if (!Earthworks::ParseKind(w.Kind, kind)) return;
		Earthworks::Survey s;
		if (kind == Earthworks::Kind::Level && w.Mean)
		{
			Earthworks::Check(t, kind, outline, 0.0f, w.Edge, w.Spacing, &s);   // (the mean of the ground, whatever 0 m is refused for)
			w.Target = std::round(s.Mean * 10.0f) / 10.0f;
		}
		else w.Target = w.Height;
		const Earthworks::Reply r = Earthworks::Check(t, kind, outline, w.Target, w.Edge, w.Spacing, &s);
		w.Ok = r.Ok && !w.Crosses;
		w.Why = r.Ok ? std::string() : r.Text;
		w.Area = s.Area;
		w.Low = s.Low;
		w.High = s.High;
		w.MeanGround = s.Mean;
		w.Cut = s.Cut;
		w.Fill = s.Fill;
		w.Clear = s.Clear;
		w.Saplings = s.Saplings;
	}

	void EditorApp::WorksKeys()
	{
		const ColonyUiState::WorksTool& w = m_Colony.Works;
		if (w.Painting && w.Points.size() >= 3 && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))) m_UiCommands.push_back("colony works close");
		if ((w.Painting && !w.Points.empty()) || w.Closed)
		{
			if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) m_UiCommands.push_back("colony works undo");
			if (!m_Colony.Open && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
			{
				m_UiCommands.push_back("colony works cancel");
				ImGui::SetKeyOwner(ImGuiKey_Escape, ImHashStr("colony_works"), ImGuiInputFlags_LockThisFrame);
			}
		}
	}

	// ------------------------------------------------------------------ on the ground
	void EditorApp::DrawWorksWorld(float ox, float oy, float w, float h)
	{
		ColonyUiState::WorksTool& k = m_Colony.Works;
		const Tribe* tp = ColonyTribe();
		if (!tp) return;
		const Tribe& t = *tp;
		namespace T = GameTheme;
		const Lang& L = m_Lang;
		ImGuiIO& io = ImGui::GetIO();
		const glm::vec2 size(w, h);
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const bool built = m_World.IsBuilt();
		auto ground = [&](glm::vec2 g) { return built ? m_World.GetTerrain().GetHeight(g.x, g.y) : 0.0f; };
		auto project = [&](glm::vec3 p, ImVec2& s)
		{
			glm::vec2 v;
			if (!ProjectToScreen(viewProj, p, size, v)) return false;
			s = ImVec2(ox + v.x, oy + v.y);
			return true;
		};
		auto screen = [&](glm::vec2 g, ImVec2& s) { return project(glm::vec3(g.x, ground(g) + 0.12f, g.y), s); };
		auto edge = [&](glm::vec2 a, glm::vec2 b, ImU32 colour, float thick, const float* at = nullptr)
		{
			const int steps = std::clamp(static_cast<int>(std::ceil(glm::distance(a, b))), 1, 64);
			std::vector<ImVec2> line;
			for (int i = 0; i <= steps; ++i)
			{
				const glm::vec2 g = glm::mix(a, b, static_cast<float>(i) / static_cast<float>(steps));
				ImVec2 s;
				if (!project(glm::vec3(g.x, at ? *at : ground(g) + 0.12f, g.y), s)) { line.clear(); break; }
				line.push_back(s);
			}
			if (line.size() < 2) return;
			dl->AddPolyline(line.data(), static_cast<int>(line.size()), T::Outline, 0, thick + 2.0f);
			dl->AddPolyline(line.data(), static_cast<int>(line.size()), colour, 0, thick);
		};
		auto label = [&](ImVec2 at, const std::vector<std::pair<std::string, ImU32>>& lines, ImU32 accent)
		{
			float tw = 0.0f, th = 0.0f;
			for (const auto& [text, colour] : lines) { const ImVec2 s = ImGui::CalcTextSize(text.c_str()); tw = std::max(tw, s.x); th += s.y + 2.0f; }
			ImVec2 min(std::clamp(at.x, ox + 4.0f, std::max(ox + 4.0f, ox + w - tw - 2.0f * T::Pad - 4.0f)), at.y);
			const ColonyUiState::Box& tab = m_Colony.TabBox;
			const bool overTab = tab.X1 > tab.X0 && min.x < tab.X1 && min.x + tw + 2.0f * T::Pad > tab.X0;
			const float floor = overTab ? std::min(oy + h, tab.Y0 - 4.0f) : oy + h - 4.0f;
			min.y = std::clamp(min.y, oy + 4.0f, std::max(oy + 4.0f, floor - th - T::Pad));
			const ImVec2 max(min.x + tw + 2.0f * T::Pad, min.y + th + T::Pad);
			dl->AddRectFilled(min, max, T::HidePanel, T::Radius);
			T::Card(dl, min, max, accent);
			float y = min.y + T::Pad * 0.5f;
			for (const auto& [text, colour] : lines) { dl->AddText(ImVec2(min.x + T::Pad + 2.0f, y), colour, text.c_str()); y += ImGui::CalcTextSize(text.c_str()).y + 2.0f; }
		};
		// the ground of a level: a dot every ~1.5 m inside, ochre where it is dug, blue where it is filled, its size as much as is left
		auto dots = [&](const std::vector<glm::vec2>& outline, float edgeM, const std::function<float(glm::vec2)>& target)
		{
			glm::vec2 lo = outline[0], hi = outline[0];
			for (const glm::vec2& p : outline) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
			const float step = std::max(1.5f, std::sqrt((hi.x - lo.x) * (hi.y - lo.y) / 900.0f));
			for (float z = lo.y + 0.5f * step; z < hi.y; z += step)
				for (float x = lo.x + 0.5f * step; x < hi.x; x += step)
				{
					const glm::vec2 p(x, z);
					if (!InsidePolygon(outline, p)) continue;
					const float gap = target(p) - ground(p);
					(void)edgeM;
					if (std::abs(gap) <= Earthworks::kTolerance) continue;
					ImVec2 s;
					if (!screen(p, s)) continue;
					const float r = std::clamp(1.5f + std::abs(gap) * 1.5f, 1.5f, 5.0f);
					dl->AddCircleFilled(s, r, T::Faded(gap > 0.0f ? kFill : T::Ochre, 0.85f), 8);
				}
		};
		// the level's perimeter at the height it will have, with posts down to the ground at its points
		auto heightRing = [&](const std::vector<glm::vec2>& outline, float height, ImU32 colour)
		{
			const float y = height + 0.05f;
			for (size_t i = 0; i < outline.size(); ++i) edge(outline[i], outline[(i + 1) % outline.size()], T::Faded(colour, 0.8f), 1.5f, &y);
			for (const glm::vec2& p : outline)
			{
				ImVec2 a, b;
				if (project(glm::vec3(p.x, y, p.y), a) && screen(p, b)) dl->AddLine(a, b, T::Faded(colour, 0.7f), 1.5f);
			}
		};

		// ---- the works of the clan: outline, and a card with what and how far
		for (const auto& [name, zone] : t.Works().All())
		{
			if (zone.Outline.size() < 3) continue;
			const bool chosen = name == k.Selected;
			const ImU32 colour = chosen ? T::Ochre : zone.Done ? T::Faded(T::Good, 0.8f) : T::Faded(T::Bone, 0.8f);
			for (size_t i = 0; i < zone.Outline.size(); ++i) edge(zone.Outline[i], zone.Outline[(i + 1) % zone.Outline.size()], colour, chosen ? 3.0f : 1.5f);
			if (chosen && zone.What == Earthworks::Kind::Level && !zone.Done)
			{
				const Earthworks::Zone* zz = &zone;
				dots(zone.Outline, zone.Edge, [zz](glm::vec2 p) { return Earthworks::Target(*zz, p.x, p.y); });
				heightRing(zone.Outline, zone.Height, T::Ochre);
			}
			glm::vec2 mid(0.0f);
			for (const glm::vec2& p : zone.Outline) mid += p;
			mid /= static_cast<float>(zone.Outline.size());
			ImVec2 at;
			if (!screen(mid, at)) continue;
			const std::string kind = zone.What == Earthworks::Kind::Level ? L.Text("Level to {0} m", L.Num(zone.Height, 1)) : L.Text(KindWord(Earthworks::KindName(zone.What)));
			const std::string text = L.Text("Work {0}", WorkId(name)) + " \xC2\xB7 " + kind + " \xC2\xB7 "
				+ (zone.Done ? L.Text("done") : L.Text("{0} %", static_cast<int>(std::lround(100.0f * t.Works().Progress(t, name)))));
			const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
			label(ImVec2(at.x - ts.x * 0.5f - T::Pad, at.y - ts.y * 0.5f - T::Pad * 0.5f), { { text, chosen ? T::Ochre : T::Bone } }, chosen ? T::Ochre : 0);
		}

		// ---- the cursor (or the point a script holds there)
		glm::vec2 cursor(0.0f);
		bool hasCursor = false;
		if (k.HeldCursor) { cursor = k.Cursor; hasCursor = true; }
		else if (glm::vec3 g; m_ViewportHovered && GroundUnderCursor(g)) { cursor = { g.x, g.z }; hasCursor = true; }
		const ImVec2 mouse = io.MousePos;
		bool closing = false;
		if (ImVec2 first; k.Painting && k.Points.size() >= 3 && screen(k.Points.front(), first))
		{
			ImVec2 c = mouse;
			if (!k.HeldCursor || screen(cursor, c)) closing = (c.x - first.x) * (c.x - first.x) + (c.y - first.y) * (c.y - first.y) <= 12.0f * 12.0f;
		}

		// ---- the perimeter being drawn (or closed)
		if (k.Painting || k.Closed)
		{
			std::vector<glm::vec2> outline = k.Points;
			const bool rubber = k.Painting && hasCursor && !closing;
			if (rubber) outline.push_back(cursor);
			WorksEvaluate(t, outline);
			const bool judged = outline.size() >= 3;
			const ImU32 colour = !judged ? T::Ochre : k.Ok ? T::Good : T::Bad;
			if (judged && k.Kind == "level" && !k.Crosses)
			{
				const float height = k.Target, edgeM = std::clamp(k.Edge, 0.0f, Earthworks::kMostEdge);
				dots(outline, edgeM, [&](glm::vec2 p)
				{
					const float g = ground(p), wgt = edgeM > 0.0f ? glm::smoothstep(0.0f, edgeM, EdgeDistance(outline, p)) : 1.0f;
					return g + wgt * (height - g);
				});
				heightRing(outline, height, colour);
			}
			const size_t n = outline.size();
			for (size_t i = 0; i + 1 < n; ++i) edge(outline[i], outline[i + 1], rubber && i + 2 == n ? T::Faded(colour, 0.7f) : colour, 3.0f);
			if (n >= 3) edge(outline.back(), outline.front(), k.Closed ? colour : T::Faded(colour, 0.45f), k.Closed ? 2.5f : 1.5f);
			for (size_t i = 0; i < k.Points.size(); ++i)
			{
				ImVec2 s;
				if (!screen(k.Points[i], s)) continue;
				const bool head = i == 0;
				const float r = head ? (closing ? 9.0f : 7.0f) : 5.0f;
				dl->AddCircleFilled(s, r + 2.0f, T::Outline, 16);
				dl->AddCircleFilled(s, r, head && closing ? T::Good : T::Parchment, 16);
				dl->AddCircle(s, r, head ? T::Ochre : colour, 16, head ? 2.5f : 1.5f);
			}
			ImVec2 at;
			const glm::vec2 near = rubber ? cursor : k.Points.empty() ? cursor : k.Points.back();
			if ((!k.Points.empty() || hasCursor) && screen(near, at))
			{
				std::vector<std::pair<std::string, ImU32>> lines;
				if (!judged) lines.push_back({ k.Points.empty() ? L.Text("Click to put the first point") : L.Text("{0} points: put at least 3", static_cast<int>(k.Points.size())), T::Bone });
				else if (k.Crosses) lines.push_back({ L.Text("The edges cross"), T::Bad });
				else
				{
					lines.push_back({ L.Text("{0} m\xC2\xB2", L.Num(k.Area, 0)) + " \xC2\xB7 " + L.Text("ground {0} to {1} m", L.Num(k.Low, 1), L.Num(k.High, 1)), T::Bone });
					if (k.Kind == "level")
						lines.push_back({ L.Text("To {0} m: {1} m\xC2\xB3 to dig, {2} m\xC2\xB3 to fill", L.Num(k.Target, 1), L.Num(k.Cut, 0), L.Num(k.Fill, 0)), T::Bone });
					if (k.Kind != "forest" && k.Clear > 0) lines.push_back({ L.Text(k.Clear == 1 ? "{0} thing to clear first" : "{0} things to clear first", k.Clear), T::Ochre });
					if (k.Kind == "forest") lines.push_back({ L.Text(k.Saplings == 1 ? "{0} sapling" : "{0} saplings", k.Saplings), T::Bone });
					if (!k.Why.empty())
					{
						const std::string& why = k.Why;
						const std::string shown = why.find("under the water") != std::string::npos ? L.Text("Too low: the water would cover it")
							: why.find("overlaps") != std::string::npos ? L.Text("It overlaps another work not done yet")
							: why.find("too big") != std::string::npos ? L.Text("Too big: at most {0} m\xC2\xB2", L.Num(Earthworks::kMostArea, 0))
							: why.find("too small") != std::string::npos ? L.Text("Too small")
							: why.find("no sapling fits") != std::string::npos ? L.Text("No sapling fits: something stands everywhere")
							: why.find("does not know") != std::string::npos || why.find("cannot") != std::string::npos ? L.Text("The clan does not know how yet")
							: why.find("would stand on") != std::string::npos || why.find("stands on") != std::string::npos ? L.Text("It takes ground already used: a building or a field")
							: Lang::Cap(L.Line(why));
						lines.push_back({ shown, T::Bad });
					}
					if (closing) lines.push_back({ L.Text("Click: close the area"), T::Good });
				}
				label(ImVec2(at.x + 16.0f, at.y + 12.0f), lines, colour);
			}
		}

		// ---- the clicks
		auto press = [&](int button, bool& down, glm::vec2& pressAt)
		{
			if (m_ViewportHovered && ImGui::IsMouseClicked(button)) { down = true; pressAt = { mouse.x, mouse.y }; }
			if (!down || !ImGui::IsMouseReleased(button)) return false;
			down = false;
			return m_ViewportHovered && glm::distance(pressAt, glm::vec2(mouse.x, mouse.y)) < 5.0f;
		};
		const bool left = press(0, k.DownL, k.PressL), right = press(1, k.DownR, k.PressR);
		if (k.Painting)
		{
			if (left && closing) m_UiCommands.push_back("colony works close");
			else if (left && hasCursor && !k.HeldCursor) m_UiCommands.push_back("colony works point " + Coord(cursor.x) + " " + Coord(cursor.y));
			if (right) m_UiCommands.push_back(k.Points.empty() ? "colony works cancel" : "colony works undo");
		}
		else if (!k.Closed && left)
		{
			std::string hit;
			if (hasCursor)
				for (const auto& [name, zone] : t.Works().All())
					if (zone.Outline.size() >= 3 && InsidePolygon(zone.Outline, cursor)) hit = name;
			m_UiCommands.push_back(hit.empty() ? std::string("colony works select off") : "colony works select " + WorkId(hit));
		}
	}

	// ------------------------------------------------------------------ the panel over the bar
	void EditorApp::DrawWorksTab(const Tribe& t, float width)
	{
		namespace T = GameTheme;
		const Lang& L = m_Lang;
		ColonyUiState::WorksTool& k = m_Colony.Works;
		auto run = [&](const std::string& command) { m_UiCommands.push_back(command); };
		auto tip = [&](const std::string& text) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", text.c_str()); };
		const std::string help = k.Painting ? L.Text("Click on the ground to put the points of its edge")
			: k.Closed ? L.Text("What the clan does in it, and how")
			: L.Text("The clan's works on the ground: click on one to change it");
		ColonyTabTitle(L.Text("Works"), help);
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(width, 320.0f));
		const bool tills = TechVerbs::Allows(t, "farm", "till"), plants = TechVerbs::Allows(t, "transplant", "");
		auto kinds = [&]()
		{
			ImGui::TextDisabled("%s", L.Text("Work").c_str());
			static const std::pair<const char*, const char*> kKinds[] = {
				{ "level", "The ground goes to one height, blending into the ground round it: to build on, out of the shallows, a cut in a slope" },
				{ "clear", "What stands in it is gathered and the grass is cut: bare ground for a yard" },
				{ "forest", "Saplings are planted in it, some metres apart: a wood grows" } };
			for (const auto& [id, help2] : kKinds)
			{
				ImGui::SameLine(0.0f, 8.0f);
				const bool can = std::string(id) == "forest" ? plants : tills;
				ImGui::BeginDisabled(!can);
				if (IconLabelButton(std::string("works_kind_") + id, KindIcon(id), L.Text(KindWord(id)), k.Kind == id, !can)) run(std::string("colony works kind ") + id);
				ImGui::EndDisabled();
				tip(can ? L.Text(help2) : L.Text("The clan does not know how yet"));
			}
		};
		auto survey = [&]()
		{
			std::string line = L.Text("{0} m\xC2\xB2", L.Num(k.Area, 0)) + " \xC2\xB7 " + L.Text("ground {0} to {1} m", L.Num(k.Low, 1), L.Num(k.High, 1));
			if (k.Kind == "level") line += " \xC2\xB7 " + L.Text("{0} m\xC2\xB3 to dig, {1} m\xC2\xB3 to fill", L.Num(k.Cut, 0), L.Num(k.Fill, 0));
			if (k.Kind != "forest" && k.Clear > 0) line += " \xC2\xB7 " + L.Text(k.Clear == 1 ? "{0} thing to clear first" : "{0} things to clear first", k.Clear);
			if (k.Kind == "forest") line += " \xC2\xB7 " + L.Text(k.Saplings == 1 ? "{0} sapling" : "{0} saplings", k.Saplings);
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(k.Ok ? T::Bone : T::Bad), "%s", line.c_str());
			if (!k.Ok && !k.Why.empty()) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Bad), "%s", Lang::Cap(L.Line(k.Why)).c_str());
		};
		auto slider = [&](const char* id, const std::string& text, float value, float lo, float hi, const char* format, const std::string& command, const std::string& help2)
		{
			ImGui::TextDisabled("%s", text.c_str());
			ImGui::SameLine(0.0f, 10.0f);
			ImGui::SetNextItemWidth(std::min(260.0f, width * 0.5f));
			float v = value;
			if (ImGui::SliderFloat(id, &v, lo, hi, format) && std::abs(v - value) > 1e-3f) run(command + Coord(v));
			tip(help2);
		};

		if (k.Painting || k.Closed)
		{
			kinds();
			if (k.Points.size() >= 3) survey();
			if (k.Kind == "level" && k.Closed)
			{
				const float lo = std::floor(k.Low - 3.0f), hi = std::ceil(k.High + 3.0f);
				slider("###worksheight", L.Text("Height"), k.Target, lo, hi, "%.1f m", "colony works height ", L.Text("The height of its ground; the water must stay below it"));
				ImGui::SameLine();
				if (IconLabelButton("works_mean", "", L.Text("Mean"), k.Mean)) run("colony works height mean");
				tip(L.Text("The mean of the ground under it: as much to dig as to fill"));
				slider("###worksedge", L.Text("Edge"), k.Edge, 0.0f, Earthworks::kMostEdge, "%.1f m", "colony works edge ", L.Text("Metres over which its edge blends into the ground round it (0: a step)"));
				bool grass = k.Grass;
				if (ImGui::Checkbox((L.Text("The grass grows back") + "###worksgrass").c_str(), &grass)) run(std::string("colony works grass ") + (grass ? "on" : "off"));
				tip(L.Text("Without it the ground stays bare"));
			}
			if (k.Kind == "forest" && k.Closed)
				slider("###worksspacing", L.Text("Spacing"), k.Spacing, Earthworks::kMinSpacing, Earthworks::kMaxSpacing, "%.1f m", "colony works spacing ", L.Text("Metres between the saplings"));
			if (k.Painting)
			{
				ImGui::TextDisabled("%s", L.Text("[Click] a point  [Click on the first] or [Enter] close  [Right click] or [Backspace] take the last away  [Esc] drop it").c_str());
				ImGui::BeginDisabled(k.Points.size() < 3);
				if (ImGui::Button((L.Text("Close the area") + "###worksclose").c_str())) run("colony works close");
				ImGui::EndDisabled();
				if (!k.Points.empty()) { ImGui::SameLine(); if (ImGui::Button((L.Text("Drop it") + "###workscancel").c_str())) run("colony works cancel"); }
			}
			else
			{
				ImGui::Separator();
				ImGui::BeginDisabled(!k.Ok);
				{
					const T::PrimaryScope primary;
					if (ImGui::Button((L.Text("Mark the work") + "###worksconfirm").c_str())) run("colony works confirm");
				}
				ImGui::EndDisabled();
				tip(L.Text("The clan's people do it when they have nothing more urgent, a few square metres at a time"));
				ImGui::SameLine();
				if (ImGui::Button((L.Text("Change the edge") + "###worksedit").c_str())) run("colony works undo");
				ImGui::SameLine();
				if (ImGui::Button((L.Text("Drop it") + "###workscancel").c_str())) run("colony works cancel");
			}
		}
		else
		{
			const Earthworks::Zone* zone = k.Selected.empty() ? nullptr : t.Works().Of(k.Selected);
			if (zone)
			{
				const std::string id = WorkId(k.Selected);
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text("Work {0}", id).c_str());
				ImGui::SameLine(0.0f, 12.0f);
				const std::string kind = Earthworks::KindName(zone->What);
				ImGui::TextUnformatted(L.Text(KindWord(kind)).c_str());
				const float done = zone->Done ? 1.0f : t.Works().Progress(t, k.Selected);
				ImGui::ProgressBar(done, ImVec2(std::min(260.0f, width * 0.5f), 0.0f), zone->Done ? L.Text("done").c_str() : L.Text("{0} %", static_cast<int>(std::lround(100.0f * done))).c_str());
				if (zone->What == Earthworks::Kind::Level)
				{
					ImGui::SameLine(0.0f, 12.0f);
					ImGui::TextDisabled("%s", L.Text("{0} m\xC2\xB3 moved", L.Num(zone->Moved, 0)).c_str());
					if (!zone->Done)
					{
						if (!ImGui::IsAnyItemActive()) k.DragHeight = zone->Height;
						ImGui::TextDisabled("%s", L.Text("Height").c_str());
						ImGui::SameLine(0.0f, 10.0f);
						ImGui::SetNextItemWidth(std::min(260.0f, width * 0.5f));
						ImGui::SliderFloat("###workssetheight", &k.DragHeight, std::floor(zone->Height - 5.0f), std::ceil(zone->Height + 5.0f), "%.1f m");
						if (ImGui::IsItemDeactivatedAfterEdit()) run("game works " + id + " height " + Coord(k.DragHeight));
						tip(L.Text("What was moved stays moved: the people go on from there"));
					}
				}
				else if (zone->What == Earthworks::Kind::Forest)
				{
					ImGui::SameLine(0.0f, 12.0f);
					ImGui::TextDisabled("%s", L.Text("{0} of {1} saplings", static_cast<int>(zone->Planted.size()), static_cast<int>(zone->Spots.size())).c_str());
					// T419: why it waits (no arboriculture, or neither tree seed nor sapling in the store); `game works` says the same
					if (const std::string why = t.Works().Waits(t.Context(), k.Selected); !why.empty())
						ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", L.Text("Waits: {0}", L.Text(why)).c_str());
				}
				ImGui::Separator();
				if (ImGui::Button((L.Text("Remove the work") + "###worksremove").c_str())) { run("game works " + id + " remove"); run("colony works select off"); }
				tip(L.Text("The work goes: the ground stays as it is"));
				ImGui::SameLine();
				if (ImGui::Button((L.Text("Done") + "###worksdone").c_str())) run("colony works select off");
				ImGui::SameLine();
			}
			else
			{
				int listed = 0;
				for (const auto& [name, z] : t.Works().All())
				{
					if (listed++ > 0) ImGui::SameLine();
					const std::string kind = Earthworks::KindName(z.What);
					if (IconLabelButton("pick_" + name, KindIcon(kind), L.Text("Work {0}", WorkId(name)), false, z.Done)) run("colony works select " + WorkId(name));
					tip(L.Text(KindWord(kind)) + " \xC2\xB7 " + (z.Done ? L.Text("done") : L.Text("{0} %", static_cast<int>(std::lround(100.0f * t.Works().Progress(t, name))))));
				}
				if (listed == 0) ImGui::TextDisabled("%s", L.Text("The clan has no work of yours yet").c_str());
			}
			{
				const T::PrimaryScope primary;
				if (ImGui::Button((L.Text("New work") + "###worksnew").c_str())) run("colony works start");
			}
			tip(L.Text("Mark out an area on the ground, point by point"));
		}
		ImGui::PopTextWrapPos();
	}

	// ------------------------------------------------------------------ `colony works ...`
	std::string EditorApp::WorksStatus()
	{
		ColonyUiState::WorksTool& k = m_Colony.Works;
		const Tribe* t = ColonyTribe();
		std::string s = "works tool: ";
		s += !ZoneTakesClicks() || m_Colony.Tab != "works" ? "off" : k.Painting ? "painting" : k.Closed ? "closed" : "idle";
		std::vector<glm::vec2> outline = k.Points;
		if (k.Painting && k.HeldCursor) outline.push_back(k.Cursor);
		if (t) WorksEvaluate(*t, outline);
		s += "; " + k.Kind + "; " + std::to_string(k.Points.size()) + " points";
		if (outline.size() >= 3)
		{
			char line[192];
			std::snprintf(line, sizeof line, "; area %.0f m2; ground %.2f..%.2f; ", static_cast<double>(k.Area), static_cast<double>(k.Low), static_cast<double>(k.High));
			s += line;
			if (k.Kind == "level")
			{
				std::snprintf(line, sizeof line, "height %.1f%s, edge %.1f, %.0f m3 to dig, %.0f m3 to fill; ", static_cast<double>(k.Target), k.Mean ? " (mean)" : "", static_cast<double>(k.Edge),
					static_cast<double>(k.Cut), static_cast<double>(k.Fill));
				s += line;
			}
			if (k.Kind == "forest") s += std::to_string(k.Saplings) + " saplings; ";
			if (k.Kind != "forest") s += std::to_string(k.Clear) + " to clear; ";
			s += k.Crosses ? std::string("the edges cross") : k.Ok ? std::string("ok") : "refused: " + k.Why;
		}
		s += "; selected " + (k.Selected.empty() ? std::string("none") : k.Selected);
		return s;
	}

	CommandResult EditorApp::WorksCommand(const std::vector<std::string>& a)
	{
		static const char* kUsage = "usage: colony works [status] | start [level|clear|forest] | kind <level|clear|forest> | point <x> <z> | undo | close | cancel | height <m>|mean | edge <m> | grass on|off"
			" | spacing <m> | confirm | select <id|off> | cursor <x> <z>|off";
		ColonyUiState::WorksTool& k = m_Colony.Works;
		const std::string sub = a.size() > 1 ? a[1] : "status";
		if (sub == "status") return { true, WorksStatus() };
		Tribe* t = const_cast<Tribe*>(ColonyTribe());
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		auto open = [&]()
		{
			if (!m_Hand.Menu.empty() || !m_Hand.Building.empty()) Execute("director hand off");
			m_Colony.Tab = "works";
			m_Colony.Open = false;
		};
		auto number = [](const std::string& s, float& v) { char* end = nullptr; v = std::strtof(s.c_str(), &end); return end && *end == '\0' && end != s.c_str(); };
		auto allowed = [&](const std::string& kind) { return kind == "forest" ? TechVerbs::WhyNot(*t, "transplant", "") : TechVerbs::WhyNot(*t, "farm", "till"); };
		if (sub == "start")
		{
			std::string kind = a.size() > 2 ? a[2] : k.Kind;
			if (!ParseKind(kind)) return { false, kUsage };
			if (!allowed(kind).empty() && a.size() <= 2) kind = allowed("level").empty() ? "level" : "forest";   // (the first the clan can do)
			if (const std::string why = allowed(kind); !why.empty()) return { false, "cannot mark a work: the clan " + why };
			open();
			ColonyUiState::WorksTool fresh;
			fresh.Kind = kind;
			fresh.Edge = k.Edge;
			fresh.Spacing = k.Spacing;
			fresh.Grass = k.Grass;
			fresh.Painting = true;
			k = fresh;
			return { true, "marking a work: " + WorksStatus() };
		}
		if (sub == "kind" && a.size() == 3)
		{
			if (!ParseKind(a[2])) return { false, kUsage };
			if (const std::string why = allowed(a[2]); !why.empty()) return { false, "the clan " + why };
			k.Kind = a[2];
			return { true, WorksStatus() };
		}
		if (sub == "point" && a.size() == 4)
		{
			float x = 0.0f, zz = 0.0f;
			if (!number(a[2], x) || !number(a[3], zz)) return { false, kUsage };
			if (!k.Painting || k.Closed || m_Colony.Tab != "works")
			{
				const CommandResult r = WorksCommand({ "works", "start", k.Kind });
				if (!r.Ok) return r;
			}
			k.Points.push_back({ x, zz });
			return { true, WorksStatus() };
		}
		if (sub == "undo")
		{
			if (k.Closed) { k.Closed = false; k.Painting = true; return { true, "the perimeter is open again: " + WorksStatus() }; }
			if (k.Points.empty()) return { false, "no point to take away" };
			k.Points.pop_back();
			return { true, WorksStatus() };
		}
		if (sub == "close")
		{
			if (!k.Painting || k.Points.size() < 3) return { false, "a work needs 3 points or more" };
			WorksEvaluate(*t, k.Points);
			if (k.Crosses) return { false, "cannot close it: the edges cross" };
			if (!k.Ok && k.Why.find("water") == std::string::npos) return { false, "cannot close it: " + k.Why };   // (a level under the water: its height is chosen next)
			k.Painting = false;
			k.Closed = true;
			return { true, "closed: " + WorksStatus() };
		}
		if (sub == "cancel")
		{
			if (k.Closed || !k.Points.empty()) { k.Points.clear(); k.Closed = false; k.Painting = true; return { true, "the perimeter is dropped: " + WorksStatus() }; }
			k.Painting = false;
			return { true, "the tool stops marking: " + WorksStatus() };
		}
		if (sub == "height" && a.size() == 3)
		{
			float v = 0.0f;
			if (a[2] == "mean") k.Mean = true;
			else if (number(a[2], v)) { k.Mean = false; k.Height = v; }
			else return { false, kUsage };
			return { true, WorksStatus() };
		}
		if (sub == "edge" && a.size() == 3)
		{
			float v = 0.0f;
			if (!number(a[2], v)) return { false, kUsage };
			k.Edge = std::clamp(v, 0.0f, Earthworks::kMostEdge);
			return { true, WorksStatus() };
		}
		if (sub == "spacing" && a.size() == 3)
		{
			float v = 0.0f;
			if (!number(a[2], v)) return { false, kUsage };
			k.Spacing = std::clamp(v, Earthworks::kMinSpacing, Earthworks::kMaxSpacing);
			return { true, WorksStatus() };
		}
		if (sub == "grass" && a.size() == 3 && (a[2] == "on" || a[2] == "off")) { k.Grass = a[2] == "on"; return { true, std::string("grass ") + a[2] }; }
		if (sub == "confirm")
		{
			if (!k.Closed) return { false, "close the perimeter first (colony works close)" };
			std::string command = "game works " + k.Kind + " poly";
			for (const glm::vec2& p : k.Points) command += " " + Coord(p.x) + " " + Coord(p.y);
			if (k.Kind == "level") command += " height " + (k.Mean ? std::string("mean") : Coord(k.Height)) + " edge " + Coord(k.Edge) + (k.Grass ? " grass" : "");
			if (k.Kind == "forest") command += " spacing " + Coord(k.Spacing);
			const CommandResult r = Execute(command);
			const std::string done = command + " -> " + r.Message;
			if (!r.Ok) return { false, done };
			const size_t marked = r.Message.find(" marked");
			ColonyUiState::WorksTool fresh;
			fresh.Kind = k.Kind;
			fresh.Edge = k.Edge;
			fresh.Spacing = k.Spacing;
			fresh.Grass = k.Grass;
			fresh.Selected = marked == std::string::npos ? std::string() : r.Message.substr(0, marked);
			k = fresh;
			return { true, done };
		}
		if (sub == "select" && a.size() == 3)
		{
			if (a[2] == "off" || a[2] == "none") { k.Selected.clear(); return { true, "no work chosen" }; }
			const std::string name = t->Works().Find(a[2]);
			if (name.empty()) return { false, "the clan has no work " + a[2] };
			open();
			k.Painting = k.Closed = false;
			k.Points.clear();
			k.Selected = name;
			return { true, "chosen: " + t->Works().Report(*t, name) };
		}
		if (sub == "cursor" && a.size() == 3 && a[2] == "off") { k.HeldCursor = false; return { true, "the cursor is the mouse's" }; }
		if (sub == "cursor" && a.size() == 4)
		{
			float x = 0.0f, zz = 0.0f;
			if (!number(a[2], x) || !number(a[3], zz)) return { false, kUsage };
			k.HeldCursor = true;
			k.Cursor = { x, zz };
			return { true, WorksStatus() };
		}
		return { false, kUsage };
	}
}
