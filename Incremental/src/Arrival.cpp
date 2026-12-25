#include "Arrival.h"
#include "IslandShape.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	std::string Arrival::Read(const std::string& path)
	{
		using Json = nlohmann::json;
		Arrival next;
		try
		{
			std::ifstream file(path);
			if (!file) return "cannot open " + path;
			const Json whole = Json::parse(file);
			const auto found = whole.find("arrival");
			if (found == whole.end()) { *this = {}; return ""; }
			const Json& j = *found;
			next.Seconds = j.at("seconds").get<float>();
			for (const Json& p : j.at("way")) next.Way.push_back({ p.at(0).get<float>(), p.at(1).get<float>() });
			const Json& seat = j.at("seat");
			next.Seat = { seat.at(0).get<float>(), seat.at(1).get<float>(), seat.at(2).get<float>() };
			if (const auto l = j.find("look"); l != j.end()) next.Look = { l->at(0).get<float>(), l->at(1).get<float>() };
			const auto said = [](const Json& lines, std::vector<Said>& to) { for (const Json& l : lines) to.push_back({ l.at("at").get<float>(), l.at("line").get<std::string>() }); };
			said(j.at("lines"), next.Lines);
			if (const auto a = j.find("again"); a != j.end()) { said(a->at("lines"), next.AgainLines); next.AgainLanded = a->at("landed").get<std::string>(); }
			if (const auto l = j.find("leave"); l != j.end())
			{
				next.LeaveSeconds = l->at("seconds").get<float>();
				const Json& at = l->at("seat");
				next.LeaveSeat = { at.at(0).get<float>(), at.at(1).get<float>(), at.at(2).get<float>() };
				next.LeaveLook = { l->at("look").at(0).get<float>(), l->at("look").at(1).get<float>() };
				said(l->at("lines"), next.LeaveLines);
				for (const Json& p : l->at("sit")) next.Sit.push_back({ p.at(0).get<float>(), p.at(1).get<float>(), p.at(2).get<float>(), p.at(3).get<float>() });
			}
			if (const auto l = j.find("seats"); l != j.end()) for (const Json& p : *l) next.Seats.push_back({ p.at(0).get<float>(), p.at(1).get<float>(), p.at(2).get<float>(), p.at(3).get<float>() });
			next.Title = j.value("title", "");
			if (const auto m = j.find("menu"); m != j.end()) next.Menu = { { m->at(0).get<float>(), m->at(1).get<float>(), m->at(2).get<float>() }, m->at(3).get<float>(), m->at(4).get<float>() };
			next.TitleAt = j.value("titleAt", 0.0f);
			next.TitleFor = j.value("titleFor", next.TitleFor);
			const Json& land = j.at("land");
			next.Land = { land.at(0).get<float>(), land.at(1).get<float>() };
			next.LandYaw = land.at(2).get<float>();
			next.Landed = j.value("landed", "");
		}
		catch (const Json::exception& e)
		{
			return std::string("story.json: arrival: ") + e.what();
		}
		if (next.Way.size() < 3 || next.Seconds < 10.0f) return "story.json: the arrival needs three points and ten seconds";
		for (const std::vector<Said>* lines : { &next.Lines, &next.AgainLines, &next.LeaveLines })
			for (const Said& l : *lines) if (l.Line.empty() || l.Line.size() > 90) return "story.json: a line of the arrival is empty or over 90 letters";
		if (next.LeaveSeconds != 0.0f && (next.LeaveSeconds < 10.0f || next.LeaveSeconds > next.Seconds)) return "story.json: one leaves in ten seconds at least, and in no more than one arrives";
		if (next.Landed.size() > 90 || next.AgainLanded.size() > 90) return "story.json: a line of the arrival is over 90 letters";
		// the course as a curve through its points
		const auto at = [&](int i) { return PlanToWorld(next.Way[static_cast<size_t>(std::clamp(i, 0, static_cast<int>(next.Way.size()) - 1))]); };
		for (int i = 0; i + 1 < static_cast<int>(next.Way.size()); ++i)
			for (int k = 0; k < 24; ++k)
			{
				const float t = static_cast<float>(k) / 24.0f;
				const glm::vec2 a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
				next.m_Fine.push_back(0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t));
			}
		next.m_Fine.push_back(at(static_cast<int>(next.Way.size()) - 1));
		next.m_Along.push_back(0.0f);
		for (size_t i = 1; i < next.m_Fine.size(); ++i) next.m_Along.push_back(next.m_Along.back() + glm::length(next.m_Fine[i] - next.m_Fine[i - 1]));
		*this = std::move(next);
		return "";
	}

	glm::vec2 Arrival::Point(float along) const
	{
		along = std::clamp(along, 0.0f, m_Along.back());
		const size_t i = std::clamp<size_t>(static_cast<size_t>(std::upper_bound(m_Along.begin(), m_Along.end(), along) - m_Along.begin()), 1, m_Along.size() - 1);
		const float step = std::max(m_Along[i] - m_Along[i - 1], 1e-5f);
		return glm::mix(m_Fine[i - 1], m_Fine[i], (along - m_Along[i - 1]) / step);
	}

	Arrival::Pose Arrival::At(float seconds) const
	{
		if (Empty()) return {};
		// an even pace until the sail spills its wind; from there it only slows, and is still two seconds before the end
		const float end = std::max(Seconds - kFade - 2.0f, 1.0f), turn = 0.62f * end, whole = Length();
		const float pace = whole / (turn + (end - turn) / 2.2f), t = std::clamp(seconds, 0.0f, end);
		float along = pace * std::min(t, turn), speed = t < end ? pace : 0.0f;
		if (t > turn)
		{
			const float left = 1.0f - (t - turn) / (end - turn);
			along += pace * (end - turn) / 2.2f * (1.0f - std::pow(left, 2.2f));
			speed = pace * std::pow(left, 1.2f);
		}
		Pose p;
		p.At = Point(along);
		p.Speed = speed;
		// (its yaw looks a boat's length ahead and behind: a hull does not turn on a point)
		const float half = 2.6f;
		const glm::vec2 way = Point(std::min(along + half, whole)) - Point(std::max(std::min(along + half, whole) - 2.0f * half, 0.0f));
		p.Yaw = std::atan2(way.x, way.y);
		return p;
	}

	Arrival::Pose Arrival::Leaving(float seconds) const
	{
		Pose p = At(Seconds - kFade - 2.0f - std::max(seconds - 2.0f, 0.0f));
		p.Yaw += 3.14159265f;
		return p;
	}

	float Arrival::Black(float seconds, float whole)
	{
		return std::clamp(std::max(1.0f - (seconds - 0.6f) / (2.0f * kFade), (seconds - (whole - kFade)) / (0.8f * kFade)), 0.0f, 1.0f);
	}

	const std::string* Arrival::Line(const std::vector<Said>& lines, float seconds, float& strength)
	{
		constexpr float life = 5.5f;
		for (const Said& l : lines)
			if (const float age = seconds - l.At; age >= 0.0f && age < life)
			{
				strength = std::clamp(std::min(age / 0.9f, (life - age) / 1.2f), 0.0f, 1.0f);
				return &l.Line;
			}
		return nullptr;
	}
}
