#include "GB/Gameplay/Ecology.h"
#include "GB/Core/Seed.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/Resources.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>
#include <vector>

namespace GB
{
	Season SeasonClock::At(double seconds) const
	{
		if (!(SeasonSeconds > 0.0f)) return Season::Spring;   // (a season of no length would divide by zero)
		const double s = seconds < 0.0 ? 0.0 : seconds;
		return static_cast<Season>(static_cast<long long>(s / static_cast<double>(SeasonSeconds)) % 4);
	}

	double SeasonClock::GrowthUntil(double seconds) const
	{
		if (!(SeasonSeconds > 0.0f) || !(seconds > 0.0)) return 0.0;
		const double season = static_cast<double>(SeasonSeconds);
		const long long whole = static_cast<long long>(seconds / season);
		double year = 0.0;
		for (int k = 0; k < 4; ++k) year += static_cast<double>(GrowthRate(static_cast<Season>(k)));
		double growth = static_cast<double>(whole / 4) * year * season;
		for (long long k = 0; k < whole % 4; ++k) growth += static_cast<double>(GrowthRate(static_cast<Season>(k))) * season;
		return growth + static_cast<double>(GrowthRate(static_cast<Season>(whole % 4))) * (seconds - static_cast<double>(whole) * season);
	}

	float SeasonClock::Progress(double seconds) const
	{
		if (!(SeasonSeconds > 0.0f)) return 0.0f;
		const double s = seconds < 0.0 ? 0.0 : seconds;
		return static_cast<float>(std::fmod(s, static_cast<double>(SeasonSeconds)) / static_cast<double>(SeasonSeconds));
	}

	const char* SeasonClock::Name(Season s)
	{
		switch (s)
		{
		case Season::Spring: return "spring";
		case Season::Summer: return "summer";
		case Season::Autumn: return "autumn";
		default: return "winter";
		}
	}

	float SeasonClock::GrowthRate(Season s)
	{
		switch (s)
		{
		case Season::Spring: return 1.2f;
		case Season::Summer: return 1.0f;
		case Season::Autumn: return 0.6f;
		default: return 0.0f;
		}
	}

	float SeasonClock::HungerRate(Season s)
	{
		return s == Season::Winter ? 1.5f : s == Season::Autumn ? 1.1f : 1.0f;
	}

	float SeasonClock::SnowCover(Season s, float progress)
	{
		const float p = std::max(0.0f, std::min(1.0f, progress));
		switch (s)
		{
		// it falls over the first 15% of winter and melts over its last 25%: spring starts green (T235: the game starts on spring's first day)
		case Season::Winter: return 0.95f * std::min(1.0f, p / 0.15f) * std::min(1.0f, (1.0f - p) / 0.25f);		case Season::Autumn: return p > 0.9f ? (p - 0.9f) / 0.1f * 0.3f : 0.0f;   // a first dusting just before winter
		default: return 0.0f;
		}
	}

	namespace
	{
		glm::vec3 FoliageBase(Season s)
		{
			switch (s)
			{
			case Season::Spring: return { 0.36f, 0.64f, 0.24f };
			case Season::Summer: return { 0.2f, 0.45f, 0.16f };
			case Season::Autumn: return { 0.78f, 0.42f, 0.1f };
			default: return { 0.7f, 0.74f, 0.78f };   // frosted
			}
		}
	}

	glm::vec3 SeasonClock::Foliage(Season s, float progress)
	{
		const float p = std::max(0.0f, std::min(1.0f, progress));
		const float t = std::max(0.0f, std::min(1.0f, (p - 0.7f) / 0.3f));   // the last 30% turns into the next season
		const float k = t * t * (3.0f - 2.0f * t);
		return FoliageBase(s) * (1.0f - k) + FoliageBase(static_cast<Season>((static_cast<int>(s) + 1) % 4)) * k;
	}

	const char* SeasonClock::Weather(Season s, float progress)
	{
		switch (s)
		{
		case Season::Spring: return progress < 0.2f ? "lightrain" : "clear";
		case Season::Summer: return progress > 0.45f && progress < 0.55f ? "storm" : "clear";
		case Season::Autumn: return progress > 0.65f ? "rain" : "clear";
		default: return progress < 0.9f ? "snow" : "clear";
		}
	}

	namespace
	{
		// T14: a number in [0, 1) from a seed, a stream and an index (T0: from the game's seed, never rand() nor the clock).
		double ClimateDraw(uint64_t parent, std::string_view stream, uint64_t index)
		{
			return static_cast<double>(DeriveSeed(parent, stream, index) >> 11) * (1.0 / 9007199254740992.0);
		}
		double Clamp01(double v) { return std::max(0.0, std::min(1.0, v)); }
	}

	float SeasonClock::WetnessAt(double seconds) const
	{
		const SeasonWeather& w = Climate.Seasons[static_cast<size_t>(At(seconds))];
		if (Climate.Seed == 0u || !(SeasonSeconds > 0.0f)) return w.Wet;
		const double s = seconds < 0.0 ? 0.0 : seconds;
		const uint64_t season = static_cast<uint64_t>(s / static_cast<double>(SeasonSeconds));   // the seasons since the start (four a year)
		const double year = 2.0 * ClimateDraw(Climate.Seed, "climate.year", season / 4u) - 1.0;      // -1 a dry year .. +1 a wet one
		const double own = 2.0 * ClimateDraw(Climate.Seed, "climate.season", season) - 1.0;
		return static_cast<float>(Clamp01(static_cast<double>(w.Wet) * (1.0 + static_cast<double>(Climate.YearSpread) * year) * (1.0 + static_cast<double>(Climate.SeasonSpread) * own)));
	}

	const char* SeasonClock::WeatherAt(double seconds) const
	{
		if (Climate.Seed == 0u || !(SeasonSeconds > 0.0f) || !(Climate.DaySeconds > 0.0f)) return Weather(At(seconds), Progress(seconds));
		const double s = seconds < 0.0 ? 0.0 : seconds;
		const uint64_t season = static_cast<uint64_t>(s / static_cast<double>(SeasonSeconds));
		const double into = s - static_cast<double>(season) * static_cast<double>(SeasonSeconds);
		const int day = std::max(0, static_cast<int>(into / static_cast<double>(Climate.DaySeconds)));   // the day of the season
		const SeasonWeather& w = Climate.Seasons[static_cast<size_t>(season % 4u)];
		const double p = static_cast<double>(WetnessAt(seconds));
		const double keep = Clamp01(static_cast<double>(w.Persist));
		// the days of the season as a chain from its first: a wet day makes the next wetter, a dry one drier, and over the season p of them are wet
		const uint64_t days = DeriveSeed(Climate.Seed, "climate.day", season);
		bool wet = ClimateDraw(days, "wet", 0) < p;
		for (int d = 1; d <= day; ++d)
			wet = ClimateDraw(days, "wet", static_cast<uint64_t>(d)) < (wet ? p + keep * (1.0 - p) : p * (1.0 - keep));
		if (!wet) return "clear";
		const uint64_t d = static_cast<uint64_t>(day);
		const bool snow = ClimateDraw(days, "snow", d) < static_cast<double>(w.Snow);
		if (ClimateDraw(days, "storm", d) < static_cast<double>(w.Storm)) return snow ? "blizzard" : "storm";
		if (snow) return "snow";
		return ClimateDraw(days, "heavy", d) < static_cast<double>(w.Heavy) ? "rain" : "lightrain";
	}

	bool SeasonClock::Rains(const std::string& weather)
	{
		return weather == "rain" || weather == "lightrain" || weather == "storm";
	}

	namespace
	{
		const char* const kSeasonNames[4] = { "spring", "summer", "autumn", "winter" };

		std::string Share(const nlohmann::json& o, const char* key, float& out)
		{
			const auto it = o.find(key);
			if (it == o.end()) return {};
			if (!it->is_number() || it->get<double>() < 0.0 || it->get<double>() > 1.0) return std::string(key) + " must be a number from 0 to 1";
			out = it->get<float>();
			return {};
		}
	}

	std::string LoadClimate(const std::string& json, ClimateRules& rules)
	{
		using Json = nlohmann::json;
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return "the content is not a JSON object";
		const auto section = j.find("climate");
		if (section == j.end()) return {};
		if (!section->is_object()) return "climate: expected an object";
		ClimateRules read = rules;
		for (const auto& [key, v] : section->items())
		{
			if (key == "note") continue;
			if (key == "daySeconds")
			{
				if (!v.is_number() || v.get<double>() <= 0.0) return "climate: daySeconds must be a number above 0";
				read.DaySeconds = v.get<float>();
			}
			else if (key == "seasonDays")   // T395
			{
				if (!v.is_number() || v.get<double>() < 1.0 || v.get<double>() > 1000.0) return "climate: seasonDays must be a number from 1 to 1000";
				read.SeasonDays = v.get<float>();
			}
			else if (key == "yearSpread" || key == "seasonSpread")
			{
				if (const std::string e = Share(*section, key.c_str(), key == "yearSpread" ? read.YearSpread : read.SeasonSpread); !e.empty()) return "climate: " + e;
			}
			else if (key == "seasons")
			{
				if (!v.is_object()) return "climate: seasons must be an object of season -> weather";
				for (const auto& [name, o] : v.items())
				{
					const auto at = std::find_if(std::begin(kSeasonNames), std::end(kSeasonNames), [&](const char* n) { return name == n; });
					if (at == std::end(kSeasonNames)) return "climate: '" + name + "' is not a season (spring, summer, autumn, winter)";
					if (!o.is_object()) return "climate: " + name + " must be an object";
					SeasonWeather& w = read.Seasons[static_cast<size_t>(at - std::begin(kSeasonNames))];
					for (const auto& [field, x] : o.items())
					{
						(void)x;
						if (field == "note") continue;
						float* target = field == "wet" ? &w.Wet : field == "persist" ? &w.Persist : field == "storm" ? &w.Storm : field == "snow" ? &w.Snow : field == "heavy" ? &w.Heavy : nullptr;
						if (!target) return "climate: " + name + ": unknown field '" + field + "' (wet, persist, storm, snow, heavy)";
						if (const std::string e = Share(o, field.c_str(), *target); !e.empty()) return "climate: " + name + ": " + e;
					}
				}
			}
			else return "climate: unknown field '" + key + "' (daySeconds, seasonDays, yearSpread, seasonSpread, seasons)";
		}
		read.Seed = rules.Seed;   // (the seed is the game's, not the data's)
		rules = read;
		return {};
	}

	std::string ClimateToJson(const ClimateRules& rules)
	{
		using Json = nlohmann::json;
		auto round3 = [](float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; };
		Json seasons = Json::object();
		for (size_t i = 0; i < 4; ++i)
		{
			const SeasonWeather& w = rules.Seasons[i];
			seasons[kSeasonNames[i]] = { { "wet", round3(w.Wet) }, { "persist", round3(w.Persist) }, { "storm", round3(w.Storm) }, { "snow", round3(w.Snow) }, { "heavy", round3(w.Heavy) } };
		}
		return Json{ { "daySeconds", round3(rules.DaySeconds) }, { "seasonDays", round3(rules.SeasonDays) }, { "yearSpread", round3(rules.YearSpread) }, { "seasonSpread", round3(rules.SeasonSpread) }, { "seasons", seasons } }.dump(2);
	}

	ClimateRules DefaultClimate()
	{
		static const ClimateRules rules = ShippedSection<ClimateRules>([](const std::string& doc, ClimateRules& r) { return LoadClimate(doc, r); });
		return rules;
	}

	float SeasonSecondsOf(const ClimateRules& rules)
	{
		return std::max(1.0f, rules.SeasonDays) * std::max(1.0f, rules.DaySeconds);
	}

	float DefaultSeasonSeconds()
	{
		static const float seconds = SeasonSecondsOf(DefaultClimate());
		return seconds;
	}

	float DefaultDaySeconds()
	{
		static const float seconds = DefaultClimate().DaySeconds;
		return seconds;
	}

	namespace
	{
		EntityId Part(EntityWorld& w, EntityId parent, const std::string& name, MeshShape shape, const glm::vec3& pos, const glm::vec3& scale, const glm::vec3& color)
		{
			const EntityId id = w.Create(name, parent);
			Entity* e = w.Find(id);
			e->Transform.Position = pos;
			e->Transform.Scale = scale;
			e->Mesh.emplace();
			e->Mesh->Shape = shape;
			e->Mesh->Size = 1.0f;
			e->Mesh->Albedo = color;
			e->Mesh->Roughness = 0.95f;
			return id;
		}
	}

	std::map<std::string, SpeciesDef> DefaultSpecies()
	{
		return Shipped().Species;   // what the data says ("species": world.json and social.json)
	}

	namespace
	{
		using Json = nlohmann::json;

		double Round3(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }

		std::string Number(const Json& o, const char* key, float& out, float least, bool strict)
		{
			const auto it = o.find(key);
			if (it == o.end()) return {};
			if (!it->is_number() || (strict ? it->get<float>() <= least : it->get<float>() < least))
				return std::string(key) + " must be a number " + (strict ? "above " : "of at least ") + std::to_string(least);
			out = it->get<float>();
			return {};
		}

		std::string ReadHabitat(const Json& o, HabitatDef& h)
		{
			if (!o.is_object()) return "expected an object";
			h = HabitatDef{};
			for (const auto& [key, v] : o.items())
			{
				if (key == "note") continue;
				if (key == "biomes" || key == "zones")
				{
					const bool biomes = key == "biomes";
					if (!v.is_array()) return key + " must be a list of names";
					std::vector<std::string>& out = biomes ? h.Biomes : h.Zones;
					for (const Json& n : v)
					{
						if (!n.is_string()) return key + ": bad name " + n.dump();
						const std::string name = n.get<std::string>();
						bool known = false;
						if (biomes) for (int b = 0; b <= static_cast<int>(Biome::Dunes); ++b) known = known || name == BiomeName(static_cast<Biome>(b));
						else for (int z = 0; z < kClimateZoneCount; ++z) known = known || name == ClimateZoneName(static_cast<ClimateZone>(z));
						if (!known) return "'" + name + "' is not a " + (biomes ? "biome (Water, Shore, Meadow, Forest, Rock, Snow, Dunes)" : "climate zone (temperate, taiga, steppe, desert, tundra, wetland)");
						out.push_back(name);
					}
				}
				else if (key != "zoneShare" && key != "waterWithin" && key != "waterBeyond" && key != "minSlope" && key != "maxSlope" && key != "search")
					return "unknown field '" + key + "' (biomes, zones, zoneShare, waterWithin, waterBeyond, minSlope, maxSlope, search)";
			}
			std::string e;
			if (!(e = Number(o, "zoneShare", h.ZoneShare, 0.0f, true)).empty() || !(e = Number(o, "waterWithin", h.WaterWithin, 0.0f, false)).empty()
				|| !(e = Number(o, "waterBeyond", h.WaterBeyond, 0.0f, false)).empty() || !(e = Number(o, "minSlope", h.MinSlope, 0.0f, false)).empty()
				|| !(e = Number(o, "maxSlope", h.MaxSlope, 0.0f, false)).empty() || !(e = Number(o, "search", h.Search, 0.0f, false)).empty()) return e;
			if (h.ZoneShare > 1.0f) return "zoneShare is a part (0..1]";
			if (h.WaterWithin > 0.0f && h.WaterBeyond >= h.WaterWithin) return "waterBeyond must be nearer than waterWithin";
			if (h.MaxSlope > 0.0f && h.MinSlope >= h.MaxSlope) return "minSlope must be under maxSlope";
			return {};
		}

		Json HabitatToJson(const HabitatDef& h)
		{
			Json out = Json::object();
			if (!h.Biomes.empty()) out["biomes"] = h.Biomes;
			if (!h.Zones.empty()) out["zones"] = h.Zones;
			if (h.ZoneShare != HabitatDef{}.ZoneShare) out["zoneShare"] = Round3(h.ZoneShare);
			if (h.WaterWithin > 0.0f) out["waterWithin"] = Round3(h.WaterWithin);
			if (h.WaterBeyond > 0.0f) out["waterBeyond"] = Round3(h.WaterBeyond);
			if (h.MinSlope > 0.0f) out["minSlope"] = Round3(h.MinSlope);
			if (h.MaxSlope > 0.0f) out["maxSlope"] = Round3(h.MaxSlope);
			if (h.Search != HabitatDef{}.Search) out["search"] = Round3(h.Search);
			return out;
		}

		// T411: { "perHectare": f, "max": n, "herd": [min, max], "apart": m }
		std::string ReadWorld(const Json& o, WorldFaunaDef& w)
		{
			if (!o.is_object()) return "expected an object";
			w = WorldFaunaDef{};
			for (const auto& [key, v] : o.items())
				if (key != "perHectare" && key != "max" && key != "herd" && key != "apart") return "unknown field '" + key + "' (perHectare, max, herd, apart)";
			float most = 0.0f;
			std::string e;
			if (!(e = Number(o, "perHectare", w.PerHectare, 0.0f, false)).empty() || !(e = Number(o, "max", most, 0.0f, false)).empty() || !(e = Number(o, "apart", w.Apart, 0.0f, false)).empty()) return e;
			w.Max = static_cast<int>(most);
			if (const auto it = o.find("herd"); it != o.end())
			{
				if (!it->is_array() || it->size() != 2 || !(*it)[0].is_number_integer() || !(*it)[1].is_number_integer()) return "herd must be [least, most]";
				w.HerdMin = (*it)[0].get<int>();
				w.HerdMax = (*it)[1].get<int>();
				if (w.HerdMin < 1 || w.HerdMax < w.HerdMin) return "herd must be [least, most] with 1 <= least <= most";
			}
			return {};
		}

		std::string ReadSpecies(const std::string& id, const Json& o, SpeciesDef& d)
		{
			if (!o.is_object()) return "expected an object";
			d.Id = id;
			for (const auto& [key, field] : { std::pair<const char*, std::string*>{ "name", &d.Name }, { "plural", &d.Plural }, { "tag", &d.Tag }, { "body", &d.Body } })
				if (const auto it = o.find(key); it != o.end())
				{
					if (!it->is_string()) return std::string(key) + " must be text";
					*field = it->get<std::string>();
				}
			if (d.Name.empty() || d.Plural.empty()) return "it needs a name and a plural";
			if (!GameplayTag::IsValidTagName(d.Tag) || d.Tag.rfind("Animal.", 0) != 0) return "its tag must be Animal.<something>, not '" + d.Tag + "'";
			if (d.Body != "rabbit" && d.Body != "quadruped") return "body must be rabbit or quadruped";
			if (const auto it = o.find("color"); it != o.end())
			{
				if (!it->is_array() || it->size() != 3 || !(*it)[0].is_number() || !(*it)[1].is_number() || !(*it)[2].is_number()) return "color must be [r, g, b]";
				d.Color = { (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
			}
			if (const auto it = o.find("eats"); it != o.end())
			{
				if (!it->is_array() || it->empty()) return "eats must be a list of tags";
				d.Eats.clear();
				for (const Json& t : *it)
				{
					if (!t.is_string() || !GameplayTag::IsValidTagName(t.get<std::string>())) return "eats: bad tag " + t.dump();
					d.Eats.push_back(t.get<std::string>());
				}
			}
			const bool hunts = d.Hunts();
			for (const std::string& t : d.Eats)
			{
				if ((t.rfind("Animal.", 0) == 0) != hunts) return "it eats plants or animals, not both";
				if (GameplayTag(d.Tag).Matches(t) || GameplayTag(t).Matches(d.Tag)) return "it would eat its own kind";
			}
			float maxAnimals = static_cast<float>(d.Life.MaxAnimals);
			std::string e;
			if (!(e = Number(o, "size", d.Size, 0.0f, true)).empty() || !(e = Number(o, "sight", d.Sight, 0.0f, true)).empty() || !(e = Number(o, "breedCost", d.BreedCost, 0.0f, false)).empty()
				|| !(e = Number(o, "newbornFood", d.NewbornFood, 0.0f, true)).empty() || !(e = Number(o, "spawnFood", d.SpawnFood, 0.0f, true)).empty() || !(e = Number(o, "legSeconds", d.LegSeconds, 0.0f, true)).empty()
				|| !(e = Number(o, "maxAnimals", maxAnimals, 0.0f, false)).empty() || !(e = Number(o, "speed", d.Life.Speed, 0.0f, true)).empty() || !(e = Number(o, "wanderRadius", d.Life.WanderRadius, 0.0f, false)).empty()
				|| !(e = Number(o, "foodMax", d.Life.FoodMax, 0.0f, true)).empty() || !(e = Number(o, "hungerPerSecond", d.Life.HungerPerSecond, 0.0f, false)).empty() || !(e = Number(o, "hungryBelow", d.Life.HungryBelow, 0.0f, false)).empty()
				|| !(e = Number(o, "eatReach", d.Life.EatReach, 0.0f, true)).empty() || !(e = Number(o, "eatSeconds", d.Life.EatSeconds, 0.0f, false)).empty() || !(e = Number(o, "foodPerMeal", d.Life.FoodPerPlant, 0.0f, true)).empty()
				|| !(e = Number(o, "breedAbove", d.Life.BreedAbove, 0.0f, false)).empty() || !(e = Number(o, "adultSeconds", d.Life.AdultSeconds, 0.0f, false)).empty() || !(e = Number(o, "breedCooldown", d.Life.BreedCooldown, 0.0f, false)).empty()
				|| !(e = Number(o, "starveSeconds", d.Life.StarveSeconds, 0.0f, false)).empty()) return e;
			d.Life.MaxAnimals = static_cast<int>(maxAnimals);
			if (const auto it = o.find("habitat"); it != o.end())
				if (const std::string h = ReadHabitat(*it, d.Habitat); !h.empty()) return "habitat: " + h;
			if (const auto it = o.find("world"); it != o.end())
				if (const std::string w = ReadWorld(*it, d.World); !w.empty()) return "world: " + w;
			if (d.SpawnFood > 1.0f || d.NewbornFood > d.Life.FoodMax || d.Life.HungryBelow > d.Life.FoodMax) return "spawnFood is a part of foodMax (0..1), and newbornFood and hungryBelow cannot pass foodMax";
			return {};
		}
	}

	std::string LoadSpecies(const std::string& json, std::map<std::string, SpeciesDef>& species)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return "the content is not a JSON object";
		const auto section = j.find("species");
		if (section == j.end()) return {};
		if (!section->is_object()) return "species: expected an object of id -> species";
		std::map<std::string, SpeciesDef> read;
		for (const auto& [id, o] : section->items())
		{
			if (id.empty()) return "species: an empty id";
			SpeciesDef d;
			if (const std::string e = ReadSpecies(id, o, d); !e.empty()) return "species '" + id + "': " + e;
			read[id] = std::move(d);
		}
		std::map<std::string, SpeciesDef> all = species;
		for (auto& [id, d] : read) all[id] = d;
		std::map<std::string, std::string> byTag, byName;   // two species may not share a tag or a name (the system tells them apart by both)
		for (const auto& [id, d] : all)
		{
			if (!byTag.emplace(d.Tag, id).second) return "species '" + id + "' and '" + byTag[d.Tag] + "' have the same tag " + d.Tag;
			if (!byName.emplace(d.Name, id).second) return "species '" + id + "' and '" + byName[d.Name] + "' have the same name " + d.Name;
		}
		species = std::move(all);
		return {};
	}

	std::string LoadSpeciesFile(const std::string& path, std::map<std::string, SpeciesDef>& species)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in) return "cannot open " + path;
		std::stringstream ss;
		ss << in.rdbuf();
		const std::string error = LoadSpecies(ss.str(), species);
		return error.empty() ? error : path + ": " + error;
	}

	std::string SpeciesToJson(const std::map<std::string, SpeciesDef>& species)
	{
		Json out = Json::object();
		for (const auto& [id, d] : species)
		{
			const EcologyConfig& l = d.Life;
			out[id] = { { "name", d.Name }, { "plural", d.Plural }, { "tag", d.Tag }, { "body", d.Body }, { "color", { Round3(d.Color.x), Round3(d.Color.y), Round3(d.Color.z) } },
				{ "size", Round3(d.Size) }, { "eats", d.Eats }, { "sight", Round3(d.Sight) }, { "breedCost", Round3(d.BreedCost) }, { "newbornFood", Round3(d.NewbornFood) },
				{ "spawnFood", Round3(d.SpawnFood) }, { "legSeconds", Round3(d.LegSeconds) }, { "maxAnimals", l.MaxAnimals }, { "speed", Round3(l.Speed) },
				{ "wanderRadius", Round3(l.WanderRadius) }, { "foodMax", Round3(l.FoodMax) }, { "hungerPerSecond", Round3(l.HungerPerSecond) }, { "hungryBelow", Round3(l.HungryBelow) },
				{ "eatReach", Round3(l.EatReach) }, { "eatSeconds", Round3(l.EatSeconds) }, { "foodPerMeal", Round3(l.FoodPerPlant) }, { "breedAbove", Round3(l.BreedAbove) },
				{ "adultSeconds", Round3(l.AdultSeconds) }, { "breedCooldown", Round3(l.BreedCooldown) }, { "starveSeconds", Round3(l.StarveSeconds) } };
			if (d.Habitat.Any() || d.Habitat != HabitatDef{}) out[id]["habitat"] = HabitatToJson(d.Habitat);
			if (d.World != WorldFaunaDef{})
				out[id]["world"] = { { "perHectare", Round3(d.World.PerHectare) }, { "max", d.World.Max }, { "herd", { d.World.HerdMin, d.World.HerdMax } }, { "apart", Round3(d.World.Apart) } };
		}
		return out.dump(2);
	}

	bool EcologySystem::Sample(glm::vec2 at, HabitatSample& out) const
	{
		if (!m_Place) return false;
		out = HabitatSample{};
		if (!m_Place(at.x, at.y, out)) return false;
		// the slope over two metres each way, from the ground the animals walk on
		const float dx = GroundAt(at.x + 1.0f, at.y) - GroundAt(at.x - 1.0f, at.y), dz = GroundAt(at.x, at.y + 1.0f) - GroundAt(at.x, at.y - 1.0f);
		out.Slope = glm::degrees(std::atan(0.5f * std::sqrt(dx * dx + dz * dz)));
		return true;
	}

	bool EcologySystem::InHabitat(const SpeciesDef& s, glm::vec2 at) const
	{
		if (!Restricted(s)) return true;
		HabitatSample sample;
		return !Sample(at, sample) || HabitatAccepts(s.Habitat, sample);
	}

	bool EcologySystem::FindHabitat(const SpeciesDef& s, glm::vec2 near, float radius, glm::vec2& out) const
	{
		if (InHabitat(s, near)) { out = near; return true; }
		for (float r = 4.0f; r <= radius + 1e-3f; r += 4.0f)
		{
			const int steps = std::max(8, static_cast<int>(6.2831853f * r / 4.0f));
			for (int k = 0; k < steps; ++k)
			{
				const float angle = 6.2831853f * static_cast<float>(k) / static_cast<float>(steps);
				const glm::vec2 p = near + glm::vec2(std::sin(angle), std::cos(angle)) * r;
				if (InHabitat(s, p)) { out = p; return true; }
			}
		}
		return false;
	}

	const SpeciesDef* EcologySystem::SpeciesOf(const AbilitySystemComponent& a) const
	{
		for (const auto& [id, s] : Species) if (a.Tags().HasExact(s.Tag)) return &s;
		return nullptr;
	}

	void EcologySystem::Bind(EntityWorld& entities, GameplayWorld& gameplay, Ground ground)
	{
		m_Entities = &entities;
		m_Gameplay = &gameplay;
		m_Ground = std::move(ground);
		m_Walks.clear();
		m_Serials.clear();
		m_Plants.clear();
		bool animals = false;
		for (const std::string& name : gameplay.Names())
		{
			const AbilitySystemComponent* a = gameplay.Find(name);
			const SpeciesDef* s = a ? SpeciesOf(*a) : nullptr;
			if (!s) continue;
			animals = true;
			const std::string prefix = s->Name + " ";
			if (name.rfind(prefix, 0) == 0) m_Serials[s->Id] = std::max(m_Serials[s->Id], std::atoi(name.c_str() + prefix.size()));
			Walk& w = m_Walks[name];
			if (const EntityId id = entities.FindByName(name); id != NullEntity)
			{
				const glm::vec3 p = entities.Find(id)->Transform.Position;
				w.Home = { p.x, p.z };
				w.Target = w.Home;
			}
		}
		// T411: a scene with no animals is a new world (its map not seeded yet); one with animals keeps what it was (a bind in the middle of a
		// game, or after a load, whose FromJson said it)
		if (!animals) m_WorldSeeded = false;
	}

	EntityId EcologySystem::Make(const SpeciesDef& s, const glm::vec3& at, float food, float age)
	{
		EntityId root = m_Entities->FindByName("Wildlife");
		if (root == NullEntity) root = m_Entities->Create("Wildlife");
		const std::string name = s.Name + " " + std::to_string(++m_Serials[s.Id]);
		const EntityId id = m_Entities->Create(name, root);
		Entity& e = *m_Entities->Find(id);
		e.Transform.Position = { at.x, GroundAt(at.x, at.z), at.z };
		e.Gameplay.emplace();
		e.Gameplay->Tags = { s.Tag };
		e.Gameplay->Attributes = { { "Food", food, 0.0f, s.Life.FoodMax }, { "Age", age, 0.0f, 1e9f }, { "Cooldown", 0.0f, 0.0f, 1e6f }, { "Starving", 0.0f, 0.0f, 1e6f } };
		const glm::vec3 fur = s.Color;
		const float k = s.Size;
		if (s.Body == "quadruped")
		{
			Part(*m_Entities, id, name + " Body", MeshShape::Sphere, glm::vec3(0.0f, 0.38f, 0.0f) * k, glm::vec3(0.3f, 0.28f, 0.7f) * k, fur);
			Part(*m_Entities, id, name + " Head", MeshShape::Sphere, glm::vec3(0.0f, 0.52f, 0.4f) * k, glm::vec3(0.22f, 0.2f, 0.24f) * k, fur);
			Part(*m_Entities, id, name + " Snout", MeshShape::Sphere, glm::vec3(0.0f, 0.48f, 0.55f) * k, glm::vec3(0.09f, 0.08f, 0.16f) * k, fur * 0.8f);
			Part(*m_Entities, id, name + " Ear L", MeshShape::Cube, glm::vec3(-0.07f, 0.66f, 0.38f) * k, glm::vec3(0.05f, 0.12f, 0.04f) * k, fur * 0.6f);
			Part(*m_Entities, id, name + " Ear R", MeshShape::Cube, glm::vec3(0.07f, 0.66f, 0.38f) * k, glm::vec3(0.05f, 0.12f, 0.04f) * k, fur * 0.6f);
			for (int leg = 0; leg < 4; ++leg)
				Part(*m_Entities, id, name + " Leg " + std::to_string(leg + 1), MeshShape::Cube, glm::vec3(leg % 2 ? 0.1f : -0.1f, 0.13f, leg < 2 ? 0.22f : -0.22f) * k, glm::vec3(0.06f, 0.26f, 0.06f) * k, fur * 0.5f);
			Part(*m_Entities, id, name + " Tail", MeshShape::Sphere, glm::vec3(0.0f, 0.4f, -0.45f) * k, glm::vec3(0.12f, 0.12f, 0.32f) * k, { 0.95f, 0.95f, 0.92f });
		}
		else
		{
			Part(*m_Entities, id, name + " Body", MeshShape::Sphere, glm::vec3(0.0f, 0.22f, 0.0f) * k, glm::vec3(0.3f, 0.26f, 0.45f) * k, fur);
			Part(*m_Entities, id, name + " Head", MeshShape::Sphere, glm::vec3(0.0f, 0.34f, 0.24f) * k, glm::vec3(0.2f, 0.18f, 0.2f) * k, fur);
			Part(*m_Entities, id, name + " Ear L", MeshShape::Cube, glm::vec3(-0.05f, 0.52f, 0.22f) * k, glm::vec3(0.04f, 0.2f, 0.06f) * k, fur);
			Part(*m_Entities, id, name + " Ear R", MeshShape::Cube, glm::vec3(0.05f, 0.52f, 0.22f) * k, glm::vec3(0.04f, 0.2f, 0.06f) * k, fur);
			Part(*m_Entities, id, name + " Tail", MeshShape::Sphere, glm::vec3(0.0f, 0.24f, -0.26f) * k, glm::vec3(0.1f) * k, { 0.95f, 0.95f, 0.92f });
		}

		AbilitySystemComponent* a = m_Gameplay->Create(name);
		a->Tags().Add(s.Tag);
		a->Attributes().Define("Food", food, 0.0f, s.Life.FoodMax);
		a->Attributes().Define("Age", age, 0.0f, 1e9f);
		a->Attributes().Define("Cooldown", 0.0f, 0.0f, 1e6f);
		a->Attributes().Define("Starving", 0.0f, 0.0f, 1e6f);
		Walk& w = m_Walks[name];
		w.Home = { at.x, at.z };
		w.Target = w.Home;
		return id;
	}

	int EcologySystem::Spawn(const glm::vec3& at, int count, const std::string& species)
	{
		if (!m_Entities || !m_Gameplay) return 0;
		const auto it = Species.find(species);
		if (it == Species.end()) return 0;
		const SpeciesDef& s = it->second;
		glm::vec2 centre(at.x, at.z);
		if (Restricted(s) && !FindHabitat(s, centre, s.Habitat.Search, centre)) return 0;   // nowhere for it here
		int made = 0;
		const int present = Count(species);
		for (int i = 0; i < count && present + made < CapOf(s); ++i, ++made)
		{
			const float angle = static_cast<float>(i) * 2.399963f;   // the golden angle: they do not pile up
			const float r = 0.6f * std::sqrt(static_cast<float>(i) + 1.0f);
			glm::vec2 p = centre + glm::vec2(std::cos(angle), std::sin(angle)) * r;
			if (!InHabitat(s, p)) p = centre;
			Make(s, { p.x, 0.0f, p.y }, s.Life.FoodMax * s.SpawnFood, s.Life.AdultSeconds);
		}
		return made;
	}

	int EcologySystem::Count() const
	{
		int n = 0;
		if (!m_Gameplay) return 0;
		for (const TaggedSystems::Entry& a : m_Animals.Of(*m_Gameplay))
			if (SpeciesOf(*a.System)) ++n;
		return n;
	}

	int EcologySystem::Count(const std::string& species) const
	{
		const auto it = Species.find(species);
		if (!m_Gameplay || it == Species.end()) return 0;
		int n = 0;
		for (const TaggedSystems::Entry& a : m_Animals.Of(*m_Gameplay))
			if (a.System->Tags().HasExact(it->second.Tag)) ++n;
		return n;
	}

	int EcologySystem::Born() const { int n = 0; for (const auto& [id, c] : m_Counts) n += c.Born; return n; }
	int EcologySystem::Starved() const { int n = 0; for (const auto& [id, c] : m_Counts) n += c.Starved; return n; }
	int EcologySystem::Eaten() const { int n = 0; for (const auto& [id, c] : m_Counts) n += c.Eaten; return n; }
	int EcologySystem::Killed() const { int n = 0; for (const auto& [id, c] : m_Counts) n += c.Killed; return n; }

	float EcologySystem::Hash01(const std::string& name, int n, int salt) const
	{
		uint32_t h = 2166136261u ^ Seed;   // (T0: Seed 0 gives the hash of before)
		for (const char c : name) h = (h ^ static_cast<uint32_t>(static_cast<unsigned char>(c))) * 16777619u;
		h = (h ^ static_cast<uint32_t>(n)) * 16777619u;
		h = (h ^ static_cast<uint32_t>(salt)) * 2654435761u;
		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;
		return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
	}

	// An animal caught by a hunter: it goes from the scene and the systems.
	void EcologySystem::Kill(const std::string& name)
	{
		if (const EntityId id = m_Entities->FindByName(name); id != NullEntity) m_Entities->Destroy(id);
		if (const AbilitySystemComponent* a = m_Gameplay->Find(name))
			if (const SpeciesDef* s = SpeciesOf(*a)) ++m_Counts[s->Id].Killed;
		m_Gameplay->Remove(name);
		m_Walks.erase(name);
	}

	uint64_t EcologySystem::PlantSignature(const SpeciesDef& s) const
	{
		// how many plants each tag of the diet lists, and which (the names live in the world's map: their addresses are the systems')
		uint64_t h = 1469598103934665603ull;
		for (const std::string& t : s.Eats)
		{
			const std::vector<GameplayWorld::Tagged>& list = m_Gameplay->WithTag(t);
			h = (h ^ static_cast<uint64_t>(list.size())) * 1099511628211ull;
			for (const GameplayWorld::Tagged& p : list) h = (h ^ static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p.Name))) * 1099511628211ull;
		}
		return h;
	}

	bool EcologySystem::SeedWorld(glm::vec2 min, glm::vec2 max, std::string* report)
	{
		if (report) report->clear();
		if (!m_Entities || !m_Gameplay || !m_Place || (m_WorldSeeded && Count() > 0)) return false;   // (once a game: a world emptied of animals may be seeded again)
		m_WorldSeeded = true;
		auto hash = [this](uint32_t a, uint32_t b, uint32_t c)
		{
			uint32_t h = 2166136261u ^ Seed ^ 0x5EEDFA0Au;
			h = (h ^ a) * 16777619u;
			h = (h ^ b) * 16777619u;
			h = (h ^ c) * 2654435761u;
			h ^= h >> 15;
			h *= 2246822519u;
			h ^= h >> 13;
			return h;
		};
		auto unit = [](uint32_t h) { return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f; };
		auto idOf = [](const std::string& id) { uint32_t h = 2166136261u; for (const char c : id) h = (h ^ static_cast<uint32_t>(static_cast<unsigned char>(c))) * 16777619u; return h; };

		// every cell of the map asked once: a spot jittered in it, and what it is to the habitats
		struct Cell { glm::vec2 At; HabitatSample Spot; };
		std::vector<Cell> cells;
		const int nx = std::max(1, static_cast<int>((max.x - min.x) / kWorldCell)), nz = std::max(1, static_cast<int>((max.y - min.y) / kWorldCell));
		cells.reserve(static_cast<size_t>(nx) * static_cast<size_t>(nz));
		for (int ix = 0; ix < nx; ++ix)
			for (int iz = 0; iz < nz; ++iz)
			{
				const uint32_t h = hash(static_cast<uint32_t>(ix), static_cast<uint32_t>(iz), 1u);
				const glm::vec2 at = min + glm::vec2((static_cast<float>(ix) + 0.2f + 0.6f * unit(h)) * kWorldCell, (static_cast<float>(iz) + 0.2f + 0.6f * unit(h >> 7 ^ h << 9)) * kWorldCell);
				Cell c{ at, {} };
				if (!Sample(at, c.Spot) || c.Spot.Cover == Biome::Water) continue;   // (nothing grazes in the lake)
				cells.push_back(c);
			}
		const float cellHectares = kWorldCell * kWorldCell / 10000.0f;
		std::map<std::string, int> made;
		int total = 0;
		for (const auto& [id, s] : Species)   // (in id order: the same map, seed and data always give the same herds)
		{
			if (!s.World.Any()) continue;
			std::vector<std::pair<uint32_t, size_t>> fit;   // (its hash, the cell)
			const uint32_t sid = idOf(id);
			for (size_t i = 0; i < cells.size(); ++i)
				if (!s.Habitat.Any() || HabitatAccepts(s.Habitat, cells[i].Spot)) fit.push_back({ hash(sid, static_cast<uint32_t>(i), 2u), i });
			if (fit.empty()) continue;
			const int present = Count(id);
			const int want = std::min(s.World.Max - present, static_cast<int>(std::lround(s.World.PerHectare * cellHectares * static_cast<float>(fit.size()))));
			if (want <= 0) continue;
			std::sort(fit.begin(), fit.end());
			std::vector<glm::vec2> homes;
			int n = 0;
			for (const auto& [h, i] : fit)
			{
				if (n >= want) break;
				const glm::vec2 home = cells[i].At;
				if (std::any_of(homes.begin(), homes.end(), [&](const glm::vec2& o) { return glm::distance(o, home) < s.World.Apart; })) continue;
				homes.push_back(home);
				const int herd = std::min(want - n, s.World.HerdMin + static_cast<int>(unit(h >> 3) * static_cast<float>(s.World.HerdMax - s.World.HerdMin + 1) * 0.999f));
				for (int k = 0; k < herd; ++k, ++n)
				{
					const float angle = static_cast<float>(k) * 2.399963f + 6.2831853f * unit(h >> 5);
					glm::vec2 p = home + glm::vec2(std::cos(angle), std::sin(angle)) * (1.5f * std::sqrt(static_cast<float>(k) + 1.0f));
					if (!InHabitat(s, p)) p = home;
					// not all of a kind hungry, nor ready to breed, at the same moment
					const uint32_t ha = hash(sid, static_cast<uint32_t>(n), 3u);
					const EntityId e = Make(s, { p.x, 0.0f, p.y }, s.Life.FoodMax * s.SpawnFood * (0.75f + 0.25f * unit(ha)), s.Life.AdultSeconds * (1.0f + unit(ha >> 8)));
					if (const Entity* ent = m_Entities->Find(e))
					{
						if (AbilitySystemComponent* a = m_Gameplay->Find(ent->Name)) a->Attributes().SetBase("Cooldown", s.Life.BreedCooldown * unit(ha >> 4));
						if (const auto w = m_Walks.find(ent->Name); w != m_Walks.end()) w->second.Home = home;   // (the herd keeps one home range)
					}
				}
			}
			made[s.Plural] = n;
			total += n;
		}
		if (report)
		{
			std::string out;
			for (const auto& [plural, n] : made) if (n > 0) out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + plural;
			*report = std::to_string(total) + " animals over the map" + (out.empty() ? std::string() : ": " + out);
		}
		return true;
	}

	void EcologySystem::Update(double clock, float dt)
	{
		if (!m_Entities || !m_Gameplay) return;
		const SeasonClock seasons;
		const Season season = seasons.At(clock);
		const float breeding = SeasonClock::GrowthRate(season);

		std::vector<std::string> names;
		std::map<std::string, int> population;   // species -> how many there are
		for (const TaggedSystems::Entry& a : m_Animals.Of(*m_Gameplay))
			if (const SpeciesDef* s = SpeciesOf(*a.System)) { names.push_back(*a.Name); ++population[s->Id]; }

		// The plants each grazer may eat and where they stand, listed the first time one looks for food and kept from update to update while the
		// scene's systems stay the same and its entities as many (the search by name is linear in the entities of the scene, and plants do not
		// move). Whether a plant still has something is asked again at the moment of choosing.
		// T411: a change of the systems (an animal born or dead is one) only asks whether the set of plants changed (PlantSignature, from the
		// world's lists by tag); their places are read again only then.
		const bool revised = m_PlantsRevision != m_Gameplay->Revision();
		m_PlantsRevision = m_Gameplay->Revision();
		std::map<std::string, PlantList>& plants = m_Plants;   // species -> the plants of its diet
		auto listPlants = [&](const SpeciesDef& s) -> const PlantList&
		{
			PlantList& list = plants[s.Id];
			if (list.Built && !revised) return list;
			const uint64_t signature = PlantSignature(s);
			if (list.Built && list.Signature == signature) return list;
			list = PlantList{};
			list.Built = true;
			list.Signature = signature;
			std::vector<std::pair<const std::string*, const AbilitySystemComponent*>> found;
			for (const std::string& t : s.Eats)
				for (const GameplayWorld::Tagged& p : m_Gameplay->WithTag(t)) found.push_back({ p.Name, p.System });
			std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return *a.first < *b.first; });   // (name order, as the scan of before)
			found.erase(std::unique(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first == b.first; }), found.end());
			for (const auto& [n, system] : found)
			{
				const EntityId pid = m_Entities->FindByName(*n);
				if (pid == NullEntity) continue;
				const glm::vec4 pp = m_Entities->WorldMatrix(pid)[3];
				list.Cells[{ static_cast<int>(std::floor(pp.x / kPlantCell)), static_cast<int>(std::floor(pp.z / kPlantCell)) }].push_back(static_cast<uint32_t>(list.All.size()));
				list.All.push_back({ *n, { pp.x, pp.z } });
			}
			return list;
		};
		// Where an animal stands now (prey moves: asked every time).
		auto whereIs = [&](const std::string& n, glm::vec2& out)
		{
			const auto it = m_Walks.find(n);
			const Entity* e = it != m_Walks.end() && it->second.Id != NullEntity ? m_Entities->Find(it->second.Id) : nullptr;
			if (!e || e->Name != n) { const EntityId id = m_Entities->FindByName(n); e = id == NullEntity ? nullptr : m_Entities->Find(id); }
			if (!e) return false;
			out = { e->Transform.Position.x, e->Transform.Position.z };
			return true;
		};

		for (const std::string& name : names)
		{
			AbilitySystemComponent* a = m_Gameplay->Find(name);
			if (!a) continue;   // caught earlier in this update
			const SpeciesDef& s = *SpeciesOf(*a);
			const EcologyConfig& life = s.Life;
			Walk& w = m_Walks[name];
			// The id is kept between frames (the search by name is linear in the entities of the scene); the name is checked in case the scene was replaced.
			const Entity* known = w.Id != NullEntity ? m_Entities->Find(w.Id) : nullptr;
			const EntityId id = known && known->Name == name ? w.Id : m_Entities->FindByName(name);
			if (id == NullEntity) continue;
			w.Id = id;
			Entity& e = *m_Entities->Find(id);
			AttributeSet& at = a->Attributes();
			if (!w.Has) { w.Has = true; w.Home = { e.Transform.Position.x, e.Transform.Position.z }; w.Target = w.Home; }

			at.AddBase("Food", -life.HungerPerSecond * SeasonClock::HungerRate(season) * dt);
			at.AddBase("Age", dt);
			at.AddBase("Cooldown", -dt * breeding);
			if (at.Current("Food") <= 0.0f) at.AddBase("Starving", dt); else at.SetBase("Starving", 0.0f);
			if (at.Current("Starving") > life.StarveSeconds)
			{
				m_Entities->Destroy(id);
				m_Gameplay->Remove(name);
				m_Walks.erase(name);
				++m_Counts[s.Id].Starved;
				--population[s.Id];
				continue;
			}

			// H14 (GB/Gameplay/Combat.h): an animal killed in a fight (a hunter's prey, a predator that lost) is taken away and counted as caught
			// by hunters; one held by a fight (it attacks, or flees from a hunter) is moved by the combat, not here.
			if (a->HasTag("State.Dead")) { --population[s.Id]; Kill(name); continue; }
			if (a->HasTag("State.Held")) { w.Plant.clear(); w.Eating = 0.0f; w.Target = { e.Transform.Position.x, e.Transform.Position.z }; continue; }

			glm::vec2 pos(e.Transform.Position.x, e.Transform.Position.z);
			const bool hunts = s.Hunts();

			// something to eat when hungry: the nearest plant with something left, or the nearest prey
			if (w.Plant.empty() && at.Current("Food") < life.HungryBelow)
			{
				float best = s.Sight;
				if (hunts)
				{
					for (const std::string& n : names)
					{
						const AbilitySystemComponent* prey = n == name ? nullptr : m_Gameplay->Find(n);
						glm::vec2 p;
						if (!prey || !std::any_of(s.Eats.begin(), s.Eats.end(), [&](const std::string& t) { return prey->HasTag(t); }) || !whereIs(n, p)) continue;
						const float d = glm::distance(pos, p);
						if (d < best) { best = d; w.Plant = n; w.Target = p; }
					}
				}
				else
				{
					// the cells within its sight (T411), each plant in the order it was listed: the nearest with something left
					const PlantList& list = listPlants(s);
					const int x0 = static_cast<int>(std::floor((pos.x - s.Sight) / kPlantCell)), x1 = static_cast<int>(std::floor((pos.x + s.Sight) / kPlantCell));
					const int z0 = static_cast<int>(std::floor((pos.y - s.Sight) / kPlantCell)), z1 = static_cast<int>(std::floor((pos.y + s.Sight) / kPlantCell));
					uint32_t chosen = UINT32_MAX;
					for (int cx = x0; cx <= x1; ++cx)
						for (int cz = z0; cz <= z1; ++cz)
						{
							const auto cell = list.Cells.find({ cx, cz });
							if (cell == list.Cells.end()) continue;
							for (const uint32_t i : cell->second)
							{
								const Plant& p = list.All[i];
								const float d = glm::distance(pos, p.At);
								if (d > best || (d == best && (chosen == UINT32_MAX || i > chosen))) continue;
								const AbilitySystemComponent* plant = m_Gameplay->Find(p.Name);
								if (!plant || ResourceSystem::Amount(*plant) <= 0) continue;
								best = d;
								chosen = i;
							}
						}
					if (chosen != UINT32_MAX) { w.Plant = list.All[chosen].Name; w.Target = list.All[chosen].At; }
				}
			}
			if (hunts && !w.Plant.empty())   // the prey runs on: follow it, or give up when it is gone (caught by another, starved) or out of sight
			{
				glm::vec2 p;
				if (!m_Gameplay->Find(w.Plant) || !whereIs(w.Plant, p) || glm::distance(pos, p) > s.Sight * 1.5f) { w.Plant.clear(); w.Eating = 0.0f; w.Target = pos; }
				else w.Target = p;
			}

			const glm::vec2 to = w.Target - pos;
			const float distance = glm::length(to);
			const bool atPlant = !w.Plant.empty() && distance <= life.EatReach;
			if (atPlant && hunts)
			{
				w.Eating += dt;   // the struggle: the prey is held for EatSeconds, then eaten
				if (w.Eating >= life.EatSeconds)
				{
					w.Eating = 0.0f;
					if (const AbilitySystemComponent* prey = m_Gameplay->Find(w.Plant))
						if (const SpeciesDef* ps = SpeciesOf(*prey)) --population[ps->Id];
					Kill(w.Plant);
					at.AddBase("Food", life.FoodPerPlant);
					++m_Counts[s.Id].Eaten;
					w.Plant.clear();
					w.Target = pos;
				}
			}
			else if (atPlant)
			{
				AbilitySystemComponent* plant = m_Gameplay->Find(w.Plant);
				if (!plant || ResourceSystem::Amount(*plant) <= 0) { w.Plant.clear(); w.Eating = 0.0f; }
				else
				{
					w.Eating += dt;
					if (w.Eating >= life.EatSeconds)
					{
						w.Eating = 0.0f;
						plant->Attributes().SetBase("Amount", static_cast<float>(ResourceSystem::Amount(*plant) - 1));
						at.AddBase("Food", life.FoodPerPlant);
						++m_Counts[s.Id].Eaten;
						if (at.Current("Food") >= life.BreedAbove + 10.0f) w.Plant.clear();   // it eats until it could breed
					}
				}
			}
			else if (distance > 0.2f)
			{
				const float step = std::min(distance, life.Speed * dt);
				pos += to / distance * step;
				e.Transform.Rotation.y = glm::degrees(std::atan2(to.x, to.y));
			}
			else if (w.Plant.empty())
			{
				// a new leg of the wander
				const int leg = static_cast<int>(at.Current("Age") / s.LegSeconds);
				const float angle = Hash01(name, leg, 1) * 6.2831853f;
				const float r = std::sqrt(Hash01(name, leg, 2)) * life.WanderRadius;
				w.Target = w.Home + glm::vec2(std::cos(angle), std::sin(angle)) * r;
				// it keeps to its habitat: a few other draws, and home when none of them is in it
				for (int k = 0; Restricted(s) && k < 4 && !InHabitat(s, w.Target); ++k)
				{
					const float a2 = Hash01(name, leg, 3 + 2 * k) * 6.2831853f;
					const float r2 = std::sqrt(Hash01(name, leg, 4 + 2 * k)) * life.WanderRadius;
					w.Target = w.Home + glm::vec2(std::cos(a2), std::sin(a2)) * r2;
				}
				if (Restricted(s) && !InHabitat(s, w.Target)) w.Target = w.Home;
			}
			e.Transform.Position = { pos.x, GroundAt(pos.x, pos.y), pos.y };

			// breeding
			if (population[s.Id] < CapOf(s) && season != Season::Winter && at.Current("Food") >= life.BreedAbove
				&& at.Current("Age") >= life.AdultSeconds && at.Current("Cooldown") <= 0.0f)
			{
				at.SetBase("Cooldown", life.BreedCooldown);
				at.AddBase("Food", -s.BreedCost);
				const EntityId young = Make(s, { pos.x, 0.0f, pos.y }, s.NewbornFood, 0.0f);
				if (Restricted(s) && young != NullEntity)   // a young born while its parent grazed outside shares the parent's home range
					if (const Entity* ye = m_Entities->Find(young))
						if (const auto yw = m_Walks.find(ye->Name); yw != m_Walks.end()) yw->second.Home = w.Home;
				++population[s.Id];
				++m_Counts[s.Id].Born;
			}
		}
	}

	std::string SeasonLook::ToJson() const
	{
		using Json = nlohmann::json;
		return Json{ { "enabled", Enabled }, { "weather", Weather }, { "snow", Snow }, { "leaf", Json::array({ Leaf.x, Leaf.y, Leaf.z }) } }.dump();
	}

	bool SeasonLook::FromJson(const std::string& text)
	{
		using Json = nlohmann::json;
		Json j = Json::parse(text, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return false;
		try
		{
			SeasonLook look;
			look.Enabled = j.at("enabled").get<bool>();
			look.Weather = j.at("weather").get<std::string>();
			look.Snow = j.at("snow").get<float>();
			look.Leaf = { j.at("leaf").at(0).get<float>(), j.at("leaf").at(1).get<float>(), j.at("leaf").at(2).get<float>() };
			*this = look;
		}
		catch (const Json::exception&)
		{
			return false;
		}
		return true;
	}

	std::string EcologySystem::ToJson() const
	{
		using Json = nlohmann::json;
		Json walks = Json::array();
		for (const auto& [name, w] : m_Walks)
		{
			if (!w.Has) continue;
			walks.push_back(Json{ { "name", name }, { "home", Json::array({ w.Home.x, w.Home.y }) }, { "target", Json::array({ w.Target.x, w.Target.y }) }, { "plant", w.Plant }, { "eating", w.Eating } });
		}
		// the totals as before (a save of rabbits alone reads the same), and each species' own counters when there is more than the rabbits
		Json j{ { "born", Born() }, { "starved", Starved() }, { "eaten", Eaten() }, { "walks", walks } };
		if (m_WorldSeeded) j["world"] = true;   // T411 (only when set: a save of before reads the same)
		const bool others = std::any_of(m_Counts.begin(), m_Counts.end(), [](const auto& c) { return c.first != "rabbit"; }) || Killed() > 0;
		if (others)
		{
			Json counts = Json::object();
			for (const auto& [id, c] : m_Counts) counts[id] = { { "born", c.Born }, { "starved", c.Starved }, { "eaten", c.Eaten }, { "killed", c.Killed } };
			j["species"] = counts;
		}
		return j.dump();
	}

	bool EcologySystem::FromJson(const std::string& text)
	{
		using Json = nlohmann::json;
		Json j = Json::parse(text, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return false;
		try
		{
			std::map<std::string, Walk> walks;
			for (const Json& o : j.at("walks"))
			{
				Walk w;
				w.Has = true;
				w.Home = { o.at("home").at(0).get<float>(), o.at("home").at(1).get<float>() };
				w.Target = { o.at("target").at(0).get<float>(), o.at("target").at(1).get<float>() };
				w.Plant = o.at("plant").get<std::string>();
				w.Eating = o.at("eating").get<float>();
				walks[o.at("name").get<std::string>()] = w;
			}
			std::map<std::string, Counts> counts;
			if (const auto it = j.find("species"); it != j.end())
				for (const auto& [id, c] : it->items()) counts[id] = { c.at("born").get<int>(), c.at("starved").get<int>(), c.at("eaten").get<int>(), c.at("killed").get<int>() };
			else
			{
				// a save from before the species: every animal was a rabbit
				Counts& c = counts["rabbit"];
				c.Born = j.at("born").get<int>();
				c.Starved = j.at("starved").get<int>();
				c.Eaten = j.at("eaten").get<int>();
				if (c.Born == 0 && c.Starved == 0 && c.Eaten == 0) counts.clear();
			}
			m_Counts = std::move(counts);
			m_WorldSeeded = j.value("world", false);
			for (auto& [name, w] : walks)
				if (const auto it = m_Walks.find(name); it != m_Walks.end()) it->second = w;   // (an animal the scene does not have is dropped)
		}
		catch (const Json::exception&)
		{
			return false;
		}
		return true;
	}

	std::string EcologySystem::Describe() const
	{
		// the grazers first (the rabbits: the line it always gave), then the hunters; a species with nobody and no history is left out, but there is always a line
		std::vector<const SpeciesDef*> order;
		for (const auto& [id, s] : Species) if (!s.Hunts()) order.push_back(&s);
		for (const auto& [id, s] : Species) if (s.Hunts()) order.push_back(&s);
		std::string out;
		for (const SpeciesDef* s : order)
		{
			const auto it = m_Counts.find(s->Id);
			const Counts c = it == m_Counts.end() ? Counts{} : it->second;
			const int n = Count(s->Id);
			if (!out.empty() && n == 0 && c.Born == 0 && c.Starved == 0 && c.Eaten == 0 && c.Killed == 0) continue;
			out += (out.empty() ? "" : "; ") + std::to_string(n) + " " + s->Plural + " (born " + std::to_string(c.Born) + ", starved " + std::to_string(c.Starved)
				+ (s->Hunts() ? ", caught " : ", plants eaten ") + std::to_string(c.Eaten) + (c.Killed ? ", caught by hunters " + std::to_string(c.Killed) : "") + ")";
		}
		return out;
	}
}
