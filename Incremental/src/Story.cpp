#include "Story.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <nlohmann/json.hpp>

namespace GB::Incremental
{
	std::string Story::Load(const std::string& path)
	{
		using Json = nlohmann::json;
		std::ifstream in(path);
		if (!in) return path + ": cannot be read";
		Story next;
		try
		{
			const Json j = Json::parse(in);
			for (const Json& v : j.at("props"))
			{
				StoryProp p;
				p.Id = v.at("id").get<std::string>();
				p.Model = v.at("model").get<std::string>();
				p.Mine = v.value("mine", false);
				const glm::vec2 plan(v.at("x").get<float>(), v.at("y").get<float>());
				p.At = p.Mine ? plan : PlanToWorld(plan);
				p.Lift = v.value("lift", 0.0f);
				p.Yaw = v.value("yaw", 0.0f);
				p.Scale = v.value("scale", 1.0f);
				p.Turned = v.value("turned", 0.0f);
				p.From = v.value("from", "");
				if (const auto e = v.find("eye"); e != v.end()) p.Eye = { e->at(0).get<float>(), e->at(1).get<float>(), e->at(2).get<float>() };
				if (p.Id.empty() || next.FindProp(p.Id)) return "story.json: empty or repeated prop '" + p.Id + "'";
				if (!(p.Scale > 0.0f)) return "story.json: " + p.Id + ": the scale is over 0";
				if (p.Turned != 0.0f && p.From.empty()) return "story.json: " + p.Id + " turns with no beat (from)";
				next.Props.push_back(p);
			}
			std::set<std::string> ids;
			for (const Json& v : j.at("beats"))
			{
				StoryBeat b;
				b.Id = v.at("id").get<std::string>();
				b.Line = v.value("line", "");
				b.After = v.value("after", "");
				b.Look = v.value("look", std::vector<std::string>{});
				b.Reach = v.value("reach", b.Reach);
				b.When = v.value("when", "");
				b.Section = v.value("section", "");
				if (const auto e = v.find("enter"); e != v.end()) b.Enter = { e->at(0).get<float>(), e->at(1).get<float>(), e->at(2).get<float>(), e->at(3).get<float>() };
				if (const auto a = v.find("away"); a != v.end()) b.Away = { a->at(0).get<float>(), a->at(1).get<float>(), a->at(2).get<float>() };
				if (b.Id.empty() || (!b.After.empty() && !ids.count(b.After)) || !ids.insert(b.Id).second) return "story.json: beat '" + b.Id + "' is empty, repeated or after one that does not come before it";
				const int ways = (b.Look.empty() ? 0 : 1) + (b.When.empty() ? 0 : 1) + (b.Section.empty() ? 0 : 1) + (b.Enter.z > b.Enter.x && b.Enter.w > b.Enter.y ? 1 : 0);
				if (ways != 1) return "story.json: beat " + b.Id + " needs one of look, enter, when or section";
				if (!b.When.empty() && b.When != "firstBot" && b.When != "chargers" && b.When != "end") return "story.json: beat " + b.Id + ": unknown when '" + b.When + "'";
				for (const std::string& id : b.Look) if (!next.FindProp(id)) return "story.json: beat " + b.Id + " looks at an unknown prop '" + id + "'";
				// (a line and no more: the story is not read)
				if (b.Line.size() > 90) return "story.json: the line of " + b.Id + " is over 90 letters";
				next.Beats.push_back(b);
			}
			for (const StoryProp& p : next.Props)
				if (!p.From.empty() && !ids.count(p.From)) return "story.json: " + p.Id + " comes with an unknown beat '" + p.From + "'";
		}
		catch (const Json::exception& e)
		{
			return std::string("story.json: ") + e.what();
		}
		*this = std::move(next);
		return "";
	}

	const StoryProp* Story::FindProp(const std::string& id) const
	{
		const auto it = std::find_if(Props.begin(), Props.end(), [&](const StoryProp& p) { return p.Id == id; });
		return it == Props.end() ? nullptr : &*it;
	}

	void Story::Begin(const Game& game)
	{
		m_BotsBefore = game.Bots.size();
		m_Quiet = 0.0f;
	}

	bool Story::Sees(const StoryView& view, const glm::vec3& at, float reach)
	{
		const glm::vec3 to = at - view.Eye;
		const float far = glm::length(to);
		return far < reach && (far < 0.5f || glm::dot(to / far, glm::normalize(view.Direction)) > 0.8f);   // (within some 37 degrees of the crosshair)
	}

	bool Story::Comes(const StoryBeat& b, const Game& game, const StoryView& view) const
	{
		const glm::vec2 plan = WorldToPlan(view.Eye.x, view.Eye.z);
		if (b.Away.z > 0.0f && !view.Mine && glm::length(plan - glm::vec2(b.Away)) < b.Away.z) return false;
		if (b.When == "firstBot") return m_BotsBefore == 0 && !game.Bots.empty();
		if (b.When == "chargers") return !game.Posts.empty() && std::all_of(game.Posts.begin(), game.Posts.end(), [](const PostInstance& p) { return p.Built; });
		if (b.When == "end") return game.Data && game.CurrentMeta().What == Meta::Kind::End;
		if (!b.Section.empty()) return game.Mine.Restored.count(b.Section) > 0;
		return !view.Mine && plan.x > b.Enter.x && plan.y > b.Enter.y && plan.x < b.Enter.z && plan.y < b.Enter.w;
	}
}
