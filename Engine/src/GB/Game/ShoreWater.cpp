// T396: drinking at the shore (GB/Game/ShoreWater.h). Deterministic: fixed rays in a fixed order, ties to the first, no randomness.
#include "GB/Game/ShoreWater.h"
#include "GB/AI/Needs.h"
#include "GB/Game/Tribe.h"
#include "GB/Gameplay/Items.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <tuple>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		constexpr float kCell = 10.0f;        // the cell the search is kept by (metres)
		constexpr float kDrinkDepth = 0.15f;  // water this deep is water to drink from (a wet meadow or a reed bed is not)
		constexpr float kDryDepth = 0.05f;    // ... and ground this shallow is dry to stand on (SettlementPlanner's kWetDepth)
		constexpr int kRays = 16;
		constexpr float kStep = 2.0f;         // along a ray
		constexpr float kBack = 0.5f;         // back from the first water, to dry ground
	}

	std::string LoadShoreRules(const std::string& tribeSection, ShoreRules& live)
	{
		const Json t = Json::parse(tribeSection, nullptr, false);
		if (t.is_discarded() || !t.is_object()) return "tribe: expected an object";
		const auto s = t.find("shore");
		if (s == t.end()) return {};
		if (!s->is_object()) return "tribe: shore must be an object { reach, seconds, fill, maxDistance }";
		ShoreRules r = live;
		r.On = true;
		for (const auto& [key, field, lo, hi] : { std::tuple<const char*, float*, float, float>{ "reach", &r.Reach, 0.1f, 20.0f },
			std::tuple<const char*, float*, float, float>{ "seconds", &r.Seconds, 0.0f, 600.0f }, std::tuple<const char*, float*, float, float>{ "maxDistance", &r.MaxDistance, 1.0f, 2000.0f } })
			if (const auto v = s->find(key); v != s->end())
			{
				if (!v->is_number() || v->get<float>() < lo || v->get<float>() > hi) return std::string("tribe: shore.") + key + " must be a number from " + Json(lo).dump() + " to " + Json(hi).dump();
				*field = v->get<float>();
			}
		if (const auto v = s->find("fill"); v != s->end())
		{
			if (!v->is_number_integer() || v->get<int>() < 0 || v->get<int>() > 100) return "tribe: shore.fill must be a whole number from 0 to 100";
			r.Fill = v->get<int>();
		}
		live = r;
		return {};
	}

	bool ShoreWater::Find(const ITribeBody& body, const glm::vec2& from, const ShoreRules& rules, glm::vec2& spot) const
	{
		if (!rules.On) return false;
		const std::pair<int, int> cell{ static_cast<int>(std::floor(from.x / kCell)), static_cast<int>(std::floor(from.y / kCell)) };
		if (const auto it = m_Cells.find(cell); it != m_Cells.end())
		{
			spot = it->second.second;
			return it->second.first;
		}
		const glm::vec2 origin = (glm::vec2(static_cast<float>(cell.first), static_cast<float>(cell.second)) + 0.5f) * kCell;
		bool found = false;
		float best = 0.0f;
		glm::vec2 at{ 0.0f };
		for (int k = 0; k < kRays; ++k)
		{
			const float a = static_cast<float>(k) * 6.2831853f / static_cast<float>(kRays);
			const glm::vec2 dir(std::cos(a), std::sin(a));
			for (float d = kStep; d <= rules.MaxDistance && (!found || d < best); d += kStep)
			{
				if (body.WaterDepthAt(origin + dir * d) <= kDrinkDepth) continue;
				// the first water on this ray: back to the dry ground before it that a member can stand on
				for (float b = d - kBack; b > d - kStep - 2.0f && b > 0.0f; b -= kBack)
				{
					const glm::vec2 p = origin + dir * b;
					if (body.WaterDepthAt(p) > kDryDepth || !body.CanStandAt(p)) continue;
					if (!found || b < best) { found = true; best = b; at = p; }
					break;
				}
				break;
			}
		}
		m_Cells[cell] = { found, at };
		spot = at;
		return found;
	}

	bool ShoreWater::AtWater(const ITribeBody& body, const glm::vec2& at, const ShoreRules& rules)
	{
		const float most = rules.Reach + 1.0f;
		for (float r = 0.5f; r <= most + 1e-3f; r += 0.5f)
			for (int k = 0; k < kRays; ++k)
			{
				const float a = static_cast<float>(k) * 6.2831853f / static_cast<float>(kRays);
				if (body.WaterDepthAt(at + glm::vec2(std::cos(a), std::sin(a)) * r) > kDrinkDepth) return true;
			}
		return false;
	}

	int ShoreWater::Drink(AbilitySystemComponent& who, Inventory& bag, const ItemLibrary& items, const ShoreRules& rules, int waterThirst)
	{
		int sips = 0;
		const float sip = static_cast<float>(std::max(waterThirst, 1));
		while (who.Attribute(NeedName::Thirst) <= 100.0f - sip * 0.7f && sips < 20)   // (as Tribe::Drink drinks a unit of water)
		{
			SatisfyNeed(who, NeedName::Thirst, sip);
			++sips;
		}
		if (const int lack = rules.Fill - bag.Count("water"); lack > 0) bag.Add(items, "water", lack);
		return sips;
	}
}
