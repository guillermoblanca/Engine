#include "HoloUi.h"
#include <algorithm>
#include <cmath>

namespace GB::Incremental
{
	namespace
	{
		ImVec2 V(glm::vec2 p) { return { p.x, p.y }; }
		glm::vec2 G(ImVec2 p) { return { p.x, p.y }; }
		constexpr float kPi = 3.14159265f;
	}

	void HoloUi::Frame(float w, float h, float fov, float scale, float time, const glm::mat4& viewProjection, const glm::vec3& eye, float yaw, float pitch, float sway)
	{
		m_Eye = HoloEye::Of(w, h, fov);
		m_Size = { w, h };
		m_Scale = scale;
		m_ViewProjection = viewProjection;
		m_Eyes = eye;
		const glm::vec3 ahead(-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
		m_Right = glm::normalize(glm::cross(ahead, glm::vec3(0.0f, 1.0f, 0.0f)));
		m_Up = glm::cross(m_Right, ahead);
		const float dt = time - m_Time;
		if (m_First || dt < 0.0f || dt > 0.25f) m_Lag = glm::vec2(0.0f);
		else if (dt > 0.0f)
		{
			const glm::vec2 turned(std::remainder(yaw - m_Yaw, 2.0f * kPi), pitch - m_Pitch);
			const glm::vec2 want = glm::clamp(turned / dt * 0.28f, glm::vec2(-1.0f), glm::vec2(1.0f)) * sway;
			m_Lag += (want - m_Lag) * (1.0f - std::exp(-9.0f * dt));
		}
		m_First = false;
		m_Time = time;
		m_Yaw = yaw;
		m_Pitch = pitch;
	}

	void HoloUi::Begin(ImDrawList* dl, HoloPlane plane, int order, bool lag)
	{
		m_Flat = m_Look == Look::Flat || (m_Look == Look::Mixed && !plane.InWorld);
		if (m_Flat) { plane.Yaw = plane.Pitch = plane.Near = plane.Curve = 0.0f; lag = false; }
		if (lag)
		{
			// behind the head's turn, and breathing a little when it is still
			const float k = static_cast<float>(order), breath = m_Still ? 0.0f : 1.0f;
			plane.Shift += m_Lag * glm::vec2(26.0f, 18.0f) * m_Scale + glm::vec2(std::sin(0.7f * m_Time + k), std::sin(0.9f * m_Time + 2.0f * k)) * 0.8f * breath * m_Scale;
			plane.Yaw += 0.10f * m_Lag.x + 0.006f * breath * std::sin(0.6f * m_Time + k);
			plane.Pitch += 0.08f * m_Lag.y;
		}
		m_Plane = plane;
		m_List = dl;
		m_Vertex = dl->VtxBuffer.Size;
		m_Command = dl->CmdBuffer.Size;
		m_Layers.clear();
		m_Reveal = std::clamp((m_Time - m_BootAt - 0.22f * static_cast<float>(order)) / 0.7f, 0.0f, 1.0f);
	}

	void HoloUi::Lift(float pixels) { if (m_List) m_Layers.push_back({ m_List->VtxBuffer.Size, m_Flat ? 0.0f : pixels * m_Scale }); }

	void HoloUi::TakeMouse()
	{
		ImGuiIO& io = ImGui::GetIO();
		m_MouseWas = io.MousePos;
		m_Mouse = true;
		if (ImGui::IsMousePosValid(&io.MousePos)) io.MousePos = V(m_Plane.Unproject(G(io.MousePos), m_Flat ? 0.0f : 10.0f * m_Scale, m_Eye));
	}

	void HoloUi::End()
	{
		if (!m_List) return;
		// unfolding: first a line of light, then the pane opens; it flickers as it catches
		const float open = m_Reveal * m_Reveal * (3.0f - 2.0f * m_Reveal), tall = std::max(open, 0.02f);
		const float light = m_Reveal >= 1.0f ? 1.0f : open * (0.75f + 0.25f * std::sin(m_Time * 61.0f));
		const auto place = [&](glm::vec2 p, float lift)
		{
			if (m_Reveal < 1.0f) p.y = m_Plane.Pivot.y + (p.y - m_Plane.Pivot.y) * tall;
			return m_Plane.Project(p, lift, m_Eye);
		};
		size_t layer = 0;
		float lift = 0.0f;
		for (int i = m_Vertex; i < m_List->VtxBuffer.Size; ++i)
		{
			while (layer < m_Layers.size() && m_Layers[layer].Vertex <= i) lift = m_Layers[layer++].Lift;
			ImDrawVert& v = m_List->VtxBuffer[i];
			v.pos = V(place(G(v.pos), lift));
			if (light < 1.0f) v.col = Holo::Fade(v.col, light);
		}
		// what was cut to a rectangle of the pane is cut to where that rectangle went
		for (int i = std::max(m_Command - 1, 0); i < m_List->CmdBuffer.Size; ++i)
		{
			ImVec4& c = m_List->CmdBuffer[i].ClipRect;
			if (c.x <= 0.0f && c.y <= 0.0f && c.z >= m_Size.x && c.w >= m_Size.y) continue;
			glm::vec2 lo(1e9f), hi(-1e9f);
			for (const glm::vec2 p : { glm::vec2(c.x, c.y), glm::vec2(c.z, c.y), glm::vec2(c.x, c.w), glm::vec2(c.z, c.w) })
				for (const float at : { 0.0f, lift }) { const glm::vec2 q = place(p, at); lo = glm::min(lo, q); hi = glm::max(hi, q); }
			lo = glm::clamp(lo, glm::vec2(0.0f), m_Size);
			hi = glm::clamp(hi, lo, glm::max(m_Size, lo));
			c = { lo.x, lo.y, hi.x, hi.y };
		}
		m_List = nullptr;
		if (m_Mouse) ImGui::GetIO().MousePos = m_MouseWas;
		m_Mouse = false;
	}

	void HoloUi::Glow(ImDrawList* dl, const ImVec2* points, int count, ImU32 colour, float width, bool closed)
	{
		const ImDrawFlags flags = closed ? ImDrawFlags_Closed : ImDrawFlags_None;
		dl->AddPolyline(points, count, Holo::Fade(colour, 0.10f), flags, width * 7.0f);
		dl->AddPolyline(points, count, Holo::Fade(colour, 0.22f), flags, width * 3.2f);
		dl->AddPolyline(points, count, colour, flags, width);
	}

	void HoloUi::Glass(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 light, float strength)
	{
		const float s = m_Scale, w = b.x - a.x, h = b.y - a.y, cut = std::min(9.0f * s, 0.32f * h);
		// its shade on what is behind: the bright sea must not eat the letters
		Lift(-10.0f);
		const ImU32 top = Holo::Fade(Holo::Colour(6, 24, 36, 222), strength), foot = Holo::Fade(Holo::Colour(8, 36, 50, 204), strength);
		const int slices = std::clamp(static_cast<int>(w / (42.0f * s)) + 1, 2, 48);
		Lift(0.0f);
		for (int i = 0; i < slices; ++i)
		{
			// (in slices, so a bent pane bends; the first and the last with their corner cut)
			const float x0 = a.x + w * static_cast<float>(i) / static_cast<float>(slices), x1 = a.x + w * static_cast<float>(i + 1) / static_cast<float>(slices);
			const float y0 = a.y + std::max(cut - (x0 - a.x), 0.0f), y1 = a.y + std::max(cut - (x1 - a.x), 0.0f);
			const float z0 = b.y - std::max(cut - (b.x - x0), 0.0f), z1 = b.y - std::max(cut - (b.x - x1), 0.0f);
			dl->PrimReserve(6, 4);
			const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
			const ImDrawIdx first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
			for (const int k : { 0, 1, 2, 0, 2, 3 }) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + k));
			dl->PrimWriteVtx({ x0, y0 }, uv, top);
			dl->PrimWriteVtx({ x1, y1 }, uv, top);
			dl->PrimWriteVtx({ x1, z1 }, uv, foot);
			dl->PrimWriteVtx({ x0, z0 }, uv, foot);
		}
		// the pattern in the glass: a net of small triangles, brighter toward its foot, and a band of light that goes down it
		dl->PushClipRect(a, b, true);
		const float cell = 13.0f * s;
		const int columns = std::min(static_cast<int>(w / cell) + 1, 120);
		const float deep = std::min(h, 5.0f * cell);
		for (int i = 0; i <= columns; ++i)
		{
			const float x = a.x + cell * static_cast<float>(i);
			for (int j = 0; static_cast<float>(j) * cell * 0.86f < deep; ++j)
			{
				const float y = b.y - cell * 0.86f * static_cast<float>(j), k = 1.0f - static_cast<float>(j) * cell * 0.86f / (deep + 1.0f);
				if (((i * 7 + j * 13) % 5) == 0) continue;
				const float o = (j % 2) ? 0.5f * cell : 0.0f, r = 1.5f * s;
				dl->AddTriangleFilled({ x + o - r, y + r }, { x + o + r, y + r }, { x + o, y - r }, Holo::Fade(light, 0.11f * k * strength));
			}
		}
		const float band = a.y + std::fmod(m_Time * 46.0f * s + 0.37f * (a.x + a.y), h + 160.0f * s) - 40.0f * s;
		dl->AddRectFilledMultiColor({ a.x, band - 26.0f * s }, { b.x, band }, Holo::Fade(light, 0.0f), Holo::Fade(light, 0.0f), Holo::Fade(light, 0.12f * strength), Holo::Fade(light, 0.12f * strength));
		dl->PopClipRect();
		// its edge, before the glass, and the marks of its corners before that
		Lift(5.0f);
		std::vector<ImVec2> rim;
		const auto side = [&](ImVec2 p, ImVec2 q)
		{
			const int n = std::max(static_cast<int>(std::fabs(q.x - p.x) / (42.0f * s)), 1);
			for (int i = 0; i < n; ++i) { const float t = static_cast<float>(i) / static_cast<float>(n); rim.push_back({ p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t }); }
		};
		side({ a.x + cut, a.y }, { b.x, a.y });
		side({ b.x, a.y }, { b.x, b.y - cut });
		side({ b.x, b.y - cut }, { b.x - cut, b.y });
		side({ b.x - cut, b.y }, { a.x, b.y });
		side({ a.x, b.y }, { a.x, a.y + cut });
		side({ a.x, a.y + cut }, { a.x + cut, a.y });
		dl->AddPolyline(rim.data(), static_cast<int>(rim.size()), Holo::Fade(light, 0.42f * strength), ImDrawFlags_Closed, 1.1f * s);
		Lift(12.0f);
		const float arm = std::min({ 18.0f * s, 0.35f * w, 0.4f * h });
		const ImVec2 corner[3] = { { b.x - arm, a.y }, { b.x, a.y }, { b.x, a.y + arm } }, other[3] = { { a.x + arm, b.y }, { a.x, b.y }, { a.x, b.y - arm } };
		const ImVec2 slant[2] = { { a.x, a.y + cut }, { a.x + cut, a.y } }, slant2[2] = { { b.x, b.y - cut }, { b.x - cut, b.y } };
		const ImU32 bright = Holo::Fade(light, 0.95f * strength);
		Glow(dl, corner, 3, bright, 1.6f * s, false);
		Glow(dl, other, 3, bright, 1.6f * s, false);
		Glow(dl, slant, 2, bright, 1.6f * s, false);
		Glow(dl, slant2, 2, bright, 1.6f * s, false);
		Lift(16.0f);
	}

	void HoloUi::Bar(ImDrawList* dl, ImVec2 a, ImVec2 b, float share, ImU32 light) const
	{
		// cells of light, one after another
		share = std::clamp(share, 0.0f, 1.0f);
		const float w = b.x - a.x, gap = 1.6f * m_Scale;
		const int cells = std::clamp(static_cast<int>(w / (9.0f * m_Scale)), 6, 60);
		for (int i = 0; i < cells; ++i)
		{
			const float x0 = a.x + w * static_cast<float>(i) / static_cast<float>(cells), x1 = a.x + w * static_cast<float>(i + 1) / static_cast<float>(cells) - gap;
			const float k = std::clamp(share * static_cast<float>(cells) - static_cast<float>(i), 0.0f, 1.0f);
			dl->AddRectFilled({ x0, a.y }, { x1, b.y }, Holo::Fade(light, 0.16f));
			if (k <= 0.0f) continue;
			dl->AddRectFilled({ x0 - gap, a.y - 2.0f * m_Scale }, { x0 + (x1 - x0) * k + gap, b.y + 2.0f * m_Scale }, Holo::Fade(light, 0.18f));
			dl->AddRectFilled({ x0, a.y }, { x0 + (x1 - x0) * k, b.y }, light);
		}
	}

	void HoloUi::Label(ImDrawList* dl, ImVec2 at, ImU32 colour, const char* text, ImFont* font, float size) const
	{
		if (!font) font = ImGui::GetFont();
		if (size <= 0.0f) size = font->FontSize;
		const float o = 1.3f * m_Scale;
		const ImU32 shade = Holo::Fade(Holo::Colour(0, 16, 28, 210), static_cast<float>(colour >> 24) / 255.0f);
		for (const ImVec2 d : { ImVec2(o, o), ImVec2(-o, o), ImVec2(o, -o), ImVec2(-o, -o) }) dl->AddText(font, size, { at.x + d.x, at.y + d.y }, shade, text);
		dl->AddText(font, size, at, colour, text);
	}

	bool HoloUi::World(const glm::vec3& at, ImVec2& out) const
	{
		const glm::vec4 clip = m_ViewProjection * glm::vec4(at, 1.0f);
		if (clip.w < 0.1f) return false;
		out = { (clip.x / clip.w * 0.5f + 0.5f) * m_Size.x, (0.5f - clip.y / clip.w * 0.5f) * m_Size.y };
		return true;
	}

	void HoloUi::Line(ImDrawList* dl, glm::vec3 a, glm::vec3 b, ImU32 colour, float width) const
	{
		// cut where it goes behind the eye
		const float wa = (m_ViewProjection * glm::vec4(a, 1.0f)).w, wb = (m_ViewProjection * glm::vec4(b, 1.0f)).w;
		constexpr float near = 0.15f;
		if (wa < near && wb < near) return;
		if (wa < near) a = glm::mix(a, b, (near - wa) / (wb - wa));
		else if (wb < near) b = glm::mix(b, a, (near - wb) / (wa - wb));
		ImVec2 p[2];
		if (!World(a, p[0]) || !World(b, p[1])) return;
		dl->AddPolyline(p, 2, Holo::Fade(colour, 0.22f), ImDrawFlags_None, width * 3.4f);
		dl->AddPolyline(p, 2, colour, ImDrawFlags_None, width);
	}

	void HoloUi::Ring(ImDrawList* dl, const glm::vec3& centre, float radius, ImU32 colour, float width, int dashes, float turn) const
	{
		constexpr int kSides = 48;
		for (int i = 0; i < kSides; ++i)
		{
			if (dashes > 0 && (i * dashes / kSides * 2 + (i * dashes * 2 / kSides) % 2) % 2) continue;
			const float t0 = turn + 2.0f * kPi * static_cast<float>(i) / kSides, t1 = turn + 2.0f * kPi * static_cast<float>(i + 1) / kSides;
			Line(dl, centre + radius * glm::vec3(std::cos(t0), 0.0f, std::sin(t0)), centre + radius * glm::vec3(std::cos(t1), 0.0f, std::sin(t1)), colour, width);
		}
	}

	void HoloUi::Diamond(ImDrawList* dl, const glm::vec3& centre, float size, float turn, ImU32 colour) const
	{
		glm::vec3 round[4];
		for (int i = 0; i < 4; ++i) round[i] = centre + 0.62f * size * glm::vec3(std::cos(turn + 0.5f * kPi * static_cast<float>(i)), 0.0f, std::sin(turn + 0.5f * kPi * static_cast<float>(i)));
		const glm::vec3 up = centre + glm::vec3(0.0f, size, 0.0f), down = centre - glm::vec3(0.0f, size, 0.0f);
		ImVec2 r[4], u, d;
		if (!World(up, u) || !World(down, d)) return;
		for (int i = 0; i < 4; ++i) if (!World(round[i], r[i])) return;
		for (int i = 0; i < 4; ++i)
		{
			// its faces, lit by how they look at the eye
			const glm::vec3 face = glm::normalize(0.5f * (round[i] + round[(i + 1) % 4]) - centre);
			const float lit = 0.16f + 0.34f * std::max(glm::dot(face, glm::normalize(m_Eyes - centre)), 0.0f);
			dl->AddTriangleFilled(u, r[i], r[(i + 1) % 4], Holo::Fade(colour, lit + 0.10f));
			dl->AddTriangleFilled(d, r[i], r[(i + 1) % 4], Holo::Fade(colour, lit));
		}
		const float wide = 1.5f * m_Scale;
		for (int i = 0; i < 4; ++i)
		{
			const ImVec2 belt[2] = { r[i], r[(i + 1) % 4] }, high[2] = { u, r[i] }, low[2] = { d, r[i] };
			Glow(dl, belt, 2, colour, wide, false);
			Glow(dl, high, 2, colour, wide, false);
			Glow(dl, low, 2, colour, wide, false);
		}
	}

	void HoloUi::Column(ImDrawList* dl, const glm::vec3& foot, float height, float width, ImU32 colour) const
	{
		const glm::vec3 side = 0.5f * width * m_Right, top = foot + glm::vec3(0.0f, height, 0.0f);
		ImVec2 f, t, a, b, c, d;
		if (!World(foot, f) || !World(top, t) || !World(foot - side, a) || !World(foot + side, b) || !World(top + side, c) || !World(top - side, d)) return;
		const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
		const ImU32 heart = Holo::Fade(colour, 0.55f), none = Holo::Fade(colour, 0.0f);
		for (const auto& [p, q] : { std::pair(a, d), std::pair(b, c) })
		{
			dl->PrimReserve(6, 4);
			const ImDrawIdx first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
			for (const int k : { 0, 1, 2, 0, 2, 3 }) dl->PrimWriteIdx(static_cast<ImDrawIdx>(first + k));
			dl->PrimWriteVtx(f, uv, heart);
			dl->PrimWriteVtx(p, uv, none);
			dl->PrimWriteVtx(q, uv, none);
			dl->PrimWriteVtx(t, uv, none);
		}
	}

	void HoloUi::Corners(ImDrawList* dl, const glm::mat4& frame, const glm::vec3& size, ImU32 colour, float width) const
	{
		const float arm = std::clamp(0.16f * std::min({ size.x, size.y, size.z }), 0.18f, 0.8f);
		for (int i = 0; i < 8; ++i)
		{
			const glm::vec3 sign((i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f);
			const glm::vec3 at(0.5f * sign.x * size.x, (0.5f + 0.5f * sign.y) * size.y, 0.5f * sign.z * size.z);
			const auto world = [&](glm::vec3 p) { return glm::vec3(frame * glm::vec4(p, 1.0f)); };
			for (const glm::vec3 way : { glm::vec3(sign.x, 0, 0), glm::vec3(0, sign.y, 0), glm::vec3(0, 0, sign.z) }) Line(dl, world(at), world(at - way * arm), colour, width);
		}
	}

	void HoloUi::Brackets(ImDrawList* dl, const glm::vec3& centre, float radius, ImU32 colour, float width) const
	{
		for (int i = 0; i < 4; ++i)
		{
			const float x = (i & 1) ? 1.0f : -1.0f, y = (i & 2) ? 1.0f : -1.0f, arm = 0.42f;
			const auto at = [&](float u, float v) { return centre + radius * (m_Right * u + m_Up * v); };
			ImVec2 p[3];
			if (!World(at(x * (1.0f - arm), y), p[0]) || !World(at(x, y), p[1]) || !World(at(x, y * (1.0f - arm)), p[2])) return;
			Glow(dl, p, 3, colour, width, false);
		}
	}
}
