#include "Rides.h"
#include "Game.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace GB::Incremental
{
	namespace
	{
		float Smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
	}

	std::string RidesDef::Load(const std::string& dir)
	{
		std::ifstream f(dir + "/rides.json");
		if (!f) return "";
		try
		{
			const nlohmann::json j = nlohmann::json::parse(f);
			const auto at = [](const nlohmann::json& v) { return glm::vec2(v.at("x").get<float>(), -v.at("y").get<float>()); };   // (PlanToWorld)
			const auto read = [&](const nlohmann::json& v, RideDef& d)
			{
				d.Hang = v.at("hang").get<float>();
				d.Eye = v.at("eye").get<float>();
				d.Ahead = v.value("ahead", 0.0f);
				d.Start = v.at("start").get<float>();
				d.Speed = v.at("speed").get<float>();
				d.Gather = v.at("gather").get<float>();
				d.Brake = v.at("brake").get<float>();
				d.Board = v.at("board").get<float>();
				d.Leave = v.at("leave").get<float>();
				d.From = v.value("from", 0.0f);
				d.Short = v.value("short", 0.0f);
				d.Land = at(v.at("land"));
				return d.Start > 0.0f && d.Speed >= d.Start && d.Gather > 0.0f && d.Brake > 0.0f && d.Board > 0.0f && d.Leave > 0.0f && d.From >= 0.0f && d.Short >= 0.0f;
			};
			const nlohmann::json& z = j.at("zip");
			if (!read(j.at("flume"), Flume) || !read(z, Zip)) return "rides.json: speeds and seconds over 0";
			After = z.at("after").get<std::string>();
			Cost = z.at("cost").get<std::map<std::string, int>>();
			for (const nlohmann::json& p : z.at("posts")) Posts.push_back({ at(p), p.at("height").get<float>(), p.at("model").get<std::string>() });
			Sag = z.value("sag", 0.02f);
			Opened = z.value("opened", "");
		}
		catch (const nlohmann::json::exception& e) { return std::string("rides.json: ") + e.what(); }
		if (Posts.size() < 2 || Cost.empty()) return "rides.json: the zip line needs two posts and its cost";
		return "";
	}

	// ---- the lines

	float RideLine::Length() const
	{
		float l = 0.0f;
		for (size_t i = 1; i < Points.size(); ++i) l += glm::distance(Points[i], Points[i - 1]);
		return l;
	}

	glm::vec3 RideLine::At(float s) const
	{
		if (Points.empty()) return glm::vec3(0.0f);
		s = std::max(s, 0.0f);
		for (size_t i = 1; i < Points.size(); ++i)
		{
			const float seg = glm::distance(Points[i], Points[i - 1]);
			if (s <= seg) return glm::mix(Points[i - 1], Points[i], s / std::max(seg, 1e-4f));
			s -= seg;
		}
		return Points.back();
	}

	glm::vec3 RideLine::Dir(float s) const
	{
		// over a metre each way: it turns with the line, not at its corners
		const float l = Length(), a = std::clamp(s - 1.0f, 0.0f, std::max(l - 0.5f, 0.0f)), b = std::clamp(s + 1.0f, std::min(0.5f, l), l);
		const glm::vec3 d = At(b) - At(a);
		return glm::length(d) > 1e-4f ? glm::normalize(d) : glm::vec3(0.0f, 0.0f, 1.0f);
	}

	RideLine FlumeRideLine(const FlumeRun& run) { return { run.Line }; }

	RideLine ZipRideLine(const RidesDef& def, const std::function<float(float, float)>& ground)
	{
		RideLine out;
		if (!ground) return out;
		const auto top = [&](const RidesDef::Post& p) { return glm::vec3(p.At.x, ground(p.At.x, p.At.y) + p.Height, p.At.y); };
		for (size_t i = 1; i < def.Posts.size(); ++i)
		{
			const glm::vec3 a = top(def.Posts[i - 1]), b = top(def.Posts[i]);
			const float length = glm::distance(a, b);
			const int n = std::max(2, static_cast<int>(std::ceil(length / 2.0f)));
			for (int k = i == 1 ? 0 : 1; k <= n; ++k)
			{
				const float t = static_cast<float>(k) / static_cast<float>(n);
				glm::vec3 p = glm::mix(a, b, t);
				p.y -= 4.0f * def.Sag * length * t * (1.0f - t);
				out.Points.push_back(p);
			}
		}
		return out;
	}

	float PostYaw(const RidesDef& def, size_t i)
	{
		if (def.Posts.size() < 2 || i >= def.Posts.size()) return 0.0f;
		const glm::vec2 d = def.Posts[std::min(i + 1, def.Posts.size() - 1)].At - def.Posts[i > 0 ? i - 1 : 0].At;
		return glm::degrees(std::atan2(d.x, d.y));
	}

	// ---- the zip line's cable, bought once

	bool Game::ZipOpen() const { return Data && Data->Rides.There && !Data->Rides.Posts.empty() && GateOpen(Data->Rides.After); }

	bool Game::BuyZip()
	{
		const Ordered said(*this, "buyZip", {});
		if (!ZipOpen() || ZipBuilt || !CanAfford(Data->Rides.Cost)) return false;
		Pay(Data->Rides.Cost);
		ZipBuilt = true;
		return true;
	}

	bool Game::CanRideFlume() const
	{
		const std::string& mouth = Data->Hand.Flume.Element;
		return !mouth.empty() && std::any_of(Sites.begin(), Sites.end(), [&](const SiteInstance& s) { return s.Built && s.Def->Id == mouth; });
	}

	void Game::PushFloating(float share, float gap)
	{
		const Ordered said(*this, "pushFloating", { share, gap });
		const float seconds = Data->Hand.Flume.Seconds;
		std::vector<std::pair<float, size_t>> ahead;   // (their share of the way, which)
		for (size_t i = 0; i < Floating.size(); ++i)
			if (const float at = 1.0f - Floating[i] / seconds; at >= share - 0.5f * gap) ahead.push_back({ at, i });
		std::sort(ahead.begin(), ahead.end());
		float least = share + gap;
		for (const auto& [at, i] : ahead)
		{
			if (at < least) Floating[i] = seconds * (1.0f - least);
			least = std::max(at, least) + gap;
		}
	}

	// ---- who rides

	void Ride::Begin(Kind kind, const RideDef& def, const RideLine& line, const glm::vec3& feet, float landHeight)
	{
		if (line.Points.size() < 2) return;
		What = kind;
		Now = Phase::Board;
		m_Def = &def;
		m_Line = &line;
		m_From = feet;
		m_To = { def.Land.x, landHeight, def.Land.y };
		m_S = def.From;
		m_Clock = 0.0f;
		V = 0.0f;
	}

	bool Ride::Step(float dt)
	{
		if (!On()) return false;
		m_Clock += dt;
		if (Now == Phase::Board)
		{
			if (m_Clock >= m_Def->Board) { Now = Phase::Go; V = m_Def->Start; }
			return true;
		}
		if (Now == Phase::Go)
		{
			const float end = m_Line->Length() - m_Def->Short;
			V = std::min({ V + m_Def->Gather * dt, m_Def->Speed, std::sqrt(2.0f * m_Def->Brake * std::max(end - m_S, 0.0f)) + 1.0f });
			m_S += V * dt;
			if (m_S >= end) { m_S = end; Now = Phase::Leave; m_Clock = 0.0f; }
			return true;
		}
		if (m_Clock < m_Def->Leave) return true;
		What = Kind::None;
		return false;
	}

	glm::vec3 Ride::Feet() const
	{
		if (!m_Line) return m_To;
		if (!On()) return m_To;
		const glm::vec3 on = m_Line->At(m_S) - glm::vec3(0.0f, m_Def->Hang, 0.0f);
		if (Now == Phase::Board)
		{
			// up first, then onto it
			const float t = m_Clock / m_Def->Board, up = Smooth(1.5f * t), over = Smooth(1.6f * t - 0.6f);
			return { glm::mix(m_From.x, on.x, over), glm::mix(m_From.y, on.y, up), glm::mix(m_From.z, on.z, over) };
		}
		if (Now == Phase::Go) return on;
		const float t = std::clamp(m_Clock / m_Def->Leave, 0.0f, 1.0f);
		return glm::mix(on, m_To, glm::vec3(t, t * t, t)) + glm::vec3(0.0f, 0.8f * t * (1.0f - t), 0.0f);
	}

	float Ride::Yaw() const
	{
		if (!m_Line) return 0.0f;
		const glm::vec3 d = m_Line->Dir(m_S);
		return std::atan2(-d.x, -d.z);
	}

	float Ride::EyeHeight(float standing) const
	{
		if (!On()) return standing;
		const float t = Now == Phase::Board ? Smooth(m_Clock / m_Def->Board) : Now == Phase::Leave ? 1.0f - Smooth(m_Clock / m_Def->Leave) : 1.0f;
		return glm::mix(standing, m_Def->Eye, t);
	}
}
