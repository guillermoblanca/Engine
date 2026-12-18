// D112: the "needs" block of the "tribe" section (see NeedsRules.h).
#include "GB/Game/NeedsRules.h"
#include "GB/Gameplay/ShippedContent.h"
#include <nlohmann/json.hpp>
#include <tuple>

namespace GB
{
	using Json = nlohmann::json;

	std::string LoadNeedsRules(const std::string& json, NeedsConfig& live)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return "the content is not a JSON object";
		const auto t = j.find("tribe");
		if (t == j.end() || !t->is_object()) return {};
		const auto n = t->find("needs");
		if (n == t->end()) return {};
		if (!n->is_object()) return "tribe: needs must be an object";
		NeedsConfig r = live;
		using F = std::tuple<const char*, float*, float, float>;
		const F floats[] = {
			{ "hungerSeconds", &r.HungerSeconds, 10.0f, 1.0e6f }, { "thirstSeconds", &r.ThirstSeconds, 10.0f, 1.0e6f }, { "restSeconds", &r.RestSeconds, 10.0f, 1.0e6f },
			{ "sleepGain", &r.SleepGain, 0.0f, 100.0f }, { "warmGain", &r.WarmGain, 0.0f, 100.0f }, { "thirstDamage", &r.ThirstDamage, 0.0f, 100.0f },
			{ "coldDamage", &r.ColdDamage, 0.0f, 100.0f }, { "healPerSecond", &r.HealPerSecond, 0.0f, 100.0f }, { "nightFrom", &r.NightFrom, 0.0f, 24.0f },
			{ "nightTo", &r.NightTo, 0.0f, 24.0f }, { "hungryBelow", &r.HungryBelow, 0.0f, 100.0f }, { "eatBelow", &r.EatBelow, 0.0f, 100.0f },
			{ "drinkBelow", &r.DrinkBelow, 0.0f, 100.0f } };
		using I = std::tuple<const char*, int*>;
		const I ints[] = { { "foodHunger", &r.FoodHunger }, { "foodThirst", &r.FoodThirst }, { "waterThirst", &r.WaterThirst } };
		for (const auto& [key, v] : n->items())
		{
			bool known = false;
			for (const auto& [name, field, lo, hi] : floats)
			{
				if (key != name) continue;
				known = true;
				if (!v.is_number() || v.get<float>() < lo || v.get<float>() > hi) return std::string("tribe: needs.") + name + " must be a number from " + Json(lo).dump() + " to " + Json(hi).dump();
				*field = v.get<float>();
			}
			for (const auto& [name, field] : ints)
			{
				if (key != name) continue;
				known = true;
				if (!v.is_number_integer() || v.get<int>() < 0 || v.get<int>() > 100) return std::string("tribe: needs.") + name + " must be a whole number from 0 to 100";
				*field = v.get<int>();
			}
			if (!known) return "tribe: needs has no " + key;
		}
		if (r.EatBelow < r.HungryBelow) return "tribe: needs.eatBelow must not be under hungryBelow (a hungry member must be able to eat)";
		live = r;
		return {};
	}

	NeedsConfig DefaultNeedsConfig()
	{
		static const NeedsConfig needs = []
		{
			NeedsConfig n;
			for (const std::string& doc : ShippedDocuments()) if (!LoadNeedsRules(doc, n).empty()) break;
			return n;
		}();
		return needs;
	}
}
