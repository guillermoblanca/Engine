#include "GB/World/Plan/WorldBiomes.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace GB
{
	const char* WorldEnvVarName(WorldEnvVar v)
	{
		switch (v)
		{
		case WorldEnvVar::Temperature: return "temperature";
		case WorldEnvVar::Precipitation: return "precipitation";
		case WorldEnvVar::Height: return "height";
		case WorldEnvVar::Slope: return "slope";
		case WorldEnvVar::Wetness: return "wetness";
		case WorldEnvVar::Coast: return "coast";
		}
		return "temperature";
	}

	const char* WorldResourceName(WorldResource r)
	{
		switch (r)
		{
		case WorldResource::Plants: return "plants";
		case WorldResource::Game: return "game";
		case WorldResource::Fish: return "fish";
		case WorldResource::Wood: return "wood";
		}
		return "plants";
	}

	float EnvRange::Of(float x) const
	{
		if (!On) return 1.0f;
		if (x < A || x > D) return 0.0f;
		if (x < B) return B > A ? (x - A) / (B - A) : 1.0f;
		if (x > C) return D > C ? (D - x) / (D - C) : 1.0f;
		return 1.0f;
	}

	int WorldBiomeCatalog::Find(const std::string& id) const
	{
		for (size_t k = 0; k < Biomes.size(); ++k)
			if (Biomes[k].Id == id) return static_cast<int>(k);
		return -1;
	}

	BiomeMix WorldBiomeCatalog::Classify(const WorldEnv& env) const
	{
		BiomeMix mix;
		float best = -1.0f, second = -1.0f;
		for (size_t k = 0; k < Biomes.size(); ++k)
		{
			const WorldBiomeDef& b = Biomes[k];
			float s = b.Priority;
			for (int v = 0; v < kWorldEnvVarCount && s > 0.0f; ++v)
				s *= b.Envelope[static_cast<size_t>(v)].Of(env.Values[static_cast<size_t>(v)]);
			if (s > best)
			{
				second = best; mix.Second = mix.First;
				best = s; mix.First = static_cast<uint8_t>(k);
			}
			else if (s > second)
			{
				second = s; mix.Second = static_cast<uint8_t>(k);
			}
		}
		if (best <= 0.0f)
		{
			// nothing suits the cell at all (a gap between envelopes): the nearest by the temperature alone, so every cell has a biome
			float bestGap = 1e30f;
			for (size_t k = 0; k < Biomes.size(); ++k)
			{
				const EnvRange& t = Biomes[k].Envelope[static_cast<size_t>(WorldEnvVar::Temperature)];
				const float x = env[WorldEnvVar::Temperature];
				const float gap = !t.On ? 0.0f : (x < t.B ? t.B - x : (x > t.C ? x - t.C : 0.0f));
				if (gap < bestGap) { bestGap = gap; mix.First = static_cast<uint8_t>(k); }
			}
			mix.Second = mix.First;
			mix.FirstWeight = 1.0f;
			return mix;
		}
		const float s2 = std::max(second, 0.0f);
		mix.FirstWeight = best / (best + s2);
		if (s2 <= 0.0f) mix.Second = mix.First;
		return mix;
	}

	float WorldBiomeCatalog::SeasonAmplitude(float meanTemperature) const
	{
		return std::clamp(SeasonBase + SeasonPerDegree * std::max(0.0f, SeasonPivot - meanTemperature), SeasonMin, SeasonMax);
	}

	namespace
	{
		using Json = nlohmann::json;

		bool ReadSeasons(const Json& j, SeasonValues& out)
		{
			if (!j.is_array() || j.size() != kWorldSeasonCount) return false;
			for (size_t s = 0; s < kWorldSeasonCount; ++s)
			{
				if (!j[s].is_number()) return false;
				out[s] = j[s].get<float>();
			}
			return true;
		}
	}

	std::string LoadWorldBiomes(const std::string& text, WorldBiomeCatalog& out)
	{
		out = {};
		Json root;
		try { root = Json::parse(text); }
		catch (const std::exception& e) { return std::string("not JSON: ") + e.what(); }
		WorldBiomeCatalog c;
		if (root.contains("seasonAmplitude"))
		{
			const Json& s = root["seasonAmplitude"];
			c.SeasonBase = s.value("base", c.SeasonBase);
			c.SeasonPerDegree = s.value("perDegreeBelow", c.SeasonPerDegree);
			c.SeasonPivot = s.value("pivot", c.SeasonPivot);
			c.SeasonMin = s.value("min", c.SeasonMin);
			c.SeasonMax = s.value("max", c.SeasonMax);
		}
		if (root.contains("fishing"))
		{
			const Json& f = root["fishing"];
			c.FishRiver = f.value("river", c.FishRiver);
			c.FishLake = f.value("lake", c.FishLake);
			c.FishCoast = f.value("coast", c.FishCoast);
		}
		if (!root.contains("biomes") || !root["biomes"].is_array() || root["biomes"].empty()) return "no \"biomes\" list";
		if (root["biomes"].size() > 255) return "more than 255 biomes";
		for (const Json& jb : root["biomes"])
		{
			WorldBiomeDef b;
			b.Id = jb.value("id", std::string());
			if (b.Id.empty()) return "a biome without \"id\"";
			if (c.Find(b.Id) >= 0) return "biome \"" + b.Id + "\" twice";
			b.Name = jb.value("name", b.Id);
			b.Reference = jb.value("reference", std::string());
			if (jb.contains("color"))
			{
				const Json& col = jb["color"];
				if (!col.is_array() || col.size() != 3) return b.Id + ": \"color\" is [r, g, b]";
				for (size_t k = 0; k < 3; ++k) b.Color[k] = static_cast<uint8_t>(std::clamp(col[k].get<int>(), 0, 255));
			}
			if (jb.contains("envelope"))
			{
				for (auto it = jb["envelope"].begin(); it != jb["envelope"].end(); ++it)
				{
					int var = -1;
					for (int v = 0; v < kWorldEnvVarCount; ++v)
						if (it.key() == WorldEnvVarName(static_cast<WorldEnvVar>(v))) var = v;
					if (var < 0) return b.Id + ": unknown envelope variable \"" + it.key() + "\"";
					const Json& r = it.value();
					if (!r.is_array() || r.size() != 4) return b.Id + ": envelope \"" + it.key() + "\" is [a, b, c, d]";
					EnvRange& e = b.Envelope[static_cast<size_t>(var)];
					e.On = true;
					e.A = r[0].get<float>(); e.B = r[1].get<float>(); e.C = r[2].get<float>(); e.D = r[3].get<float>();
					if (!(e.A <= e.B && e.B <= e.C && e.C <= e.D)) return b.Id + ": envelope \"" + it.key() + "\" must rise: a <= b <= c <= d";
				}
			}
			b.Priority = jb.value("priority", 1.0f);
			if (!jb.contains("yields")) return b.Id + ": no \"yields\"";
			const Json& y = jb["yields"];
			if (!y.contains("plants") || !ReadSeasons(y["plants"], b.Plants)) return b.Id + ": yields.plants is four numbers (spring..winter)";
			if (!y.contains("game") || !ReadSeasons(y["game"], b.Game)) return b.Id + ": yields.game is four numbers (spring..winter)";
			b.Fish = jb.value("fish", 1.0f);
			b.Wood = jb.value("wood", 0.0f);
			b.Travel = jb.value("travel", 1.0f);
			if (jb.contains("zone"))
			{
				const std::string zone = jb.value("zone", std::string());
				bool found = false;
				for (int z = 0; z < kClimateZoneCount && !found; ++z)
					if (zone == ClimateZoneName(static_cast<ClimateZone>(z))) { b.Zone = static_cast<ClimateZone>(z); found = true; }
				if (!found) return b.Id + ": unknown zone \"" + zone + "\" (temperate, taiga, steppe, desert, tundra, wetland)";
			}
			if (b.Priority < 0.0f || b.Fish < 0.0f || b.Wood < 0.0f || b.Travel <= 0.0f) return b.Id + ": priority, fish and wood are >= 0, travel > 0";
			c.Biomes.push_back(std::move(b));
		}
		c.PopulationScale = root.value("populationScale", c.PopulationScale);
		if (c.PopulationScale < 1000.0f) return "populationScale must be 1000 m or more";
		if (root.contains("lineages"))
		{
			if (!root["lineages"].is_array()) return "\"lineages\" is a list";
			for (const Json& jl : root["lineages"])
			{
				LineageDef l;
				l.Id = jl.value("id", std::string());
				if (l.Id.empty()) return "a lineage without \"id\"";
				for (const LineageDef& o : c.Lineages)
					if (o.Id == l.Id) return "lineage \"" + l.Id + "\" twice";
				l.Name = jl.value("name", l.Id);
				const std::string kind = jl.value("kind", std::string("game"));
				bool known = false;
				for (int k = 0; k < kLineageKindCount; ++k)
					if (kind == LineageKindName(static_cast<LineageKind>(k))) { l.Kind = static_cast<LineageKind>(k); known = true; }
				if (!known) return l.Id + ": kind is game, fish or grain";
				if (!jl.contains("biomes") || !jl["biomes"].is_array() || jl["biomes"].empty()) return l.Id + ": no \"biomes\"";
				for (const Json& b : jl["biomes"])
				{
					const int k = c.Find(b.get<std::string>());
					if (k < 0) return l.Id + ": unknown biome \"" + b.get<std::string>() + "\"";
					l.Biomes.push_back(static_cast<uint8_t>(k));
				}
				l.Feminine = jl.value("feminine", false);
				l.Nutrition = jl.value("nutrition", l.Nutrition);
				l.ColdSize = jl.value("coldSize", l.ColdSize);
				l.DrySize = jl.value("drySize", l.DrySize);
				l.ColdFat = jl.value("coldFat", l.ColdFat);
				l.BestTemperature = jl.value("bestTemperature", l.BestTemperature);
				l.TemperatureWidth = jl.value("temperatureWidth", l.TemperatureWidth);
				l.BestRain = jl.value("bestRain", l.BestRain);
				l.RainWidth = jl.value("rainWidth", l.RainWidth);
				l.Drift = jl.value("drift", l.Drift);
				if (l.Nutrition <= 0.0f || l.TemperatureWidth <= 0.0f || l.RainWidth <= 0.0f || l.Drift < 0.0f || l.Drift > 0.5f)
					return l.Id + ": nutrition and the widths are > 0, drift 0..0.5";
				c.Lineages.push_back(std::move(l));
			}
		}
		out = std::move(c);
		return {};
	}

	int WorldBiomeCatalog::FindLineage(const std::string& id) const
	{
		for (size_t k = 0; k < Lineages.size(); ++k)
			if (Lineages[k].Id == id) return static_cast<int>(k);
		return -1;
	}

	const char* LineageKindName(LineageKind kind)
	{
		switch (kind)
		{
		case LineageKind::Fish: return "fish";
		case LineageKind::Grain: return "grain";
		default: return "game";
		}
	}

	std::string LoadWorldBiomesFile(const std::string& path, WorldBiomeCatalog& out)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file) { out = {}; return "cannot open " + path; }
		std::stringstream text;
		text << file.rdbuf();
		return LoadWorldBiomes(text.str(), out);
	}
}
