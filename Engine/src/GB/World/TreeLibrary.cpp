#include "GB/World/TreeLibrary.h"
#include "GB/Log.h"
#include "GB/World/Biome.h"
#include "GB/World/Climate.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace GB
{
	using Json = nlohmann::json;

	const std::vector<TreeVariantDef>* TreeLibrary::Kit(const std::string& name) const
	{
		const auto it = Kits.find(name);
		return it == Kits.end() ? nullptr : &it->second;
	}

	size_t TreeKitSize(const std::string& kit)
	{
		// (WorldGen.cpp chooses the variant of each placement by these indexes: the woods of each zone of a continent, the coast's palms)
		if (kit == "desert") return 3;
		if (kit == "common") return 7;
		if (kit == "temperate") return 3;
		if (kit == "sea") return 3;
		if (kit == "continent") return 16;
		return 0;
	}

	const char* TreeArchetypeName(TreeSpecies archetype)
	{
		switch (archetype)
		{
		case TreeSpecies::Broadleaf: return "broadleaf";
		case TreeSpecies::Conifer: return "conifer";
		case TreeSpecies::Palm: return "palm";
		case TreeSpecies::Bare: return "bare";
		}
		return "broadleaf";
	}

	bool ParseTreeArchetype(const std::string& name, TreeSpecies& out)
	{
		for (const TreeSpecies s : { TreeSpecies::Broadleaf, TreeSpecies::Conifer, TreeSpecies::Palm, TreeSpecies::Bare })
			if (name == TreeArchetypeName(s)) { out = s; return true; }
		return false;
	}

	namespace
	{
		bool KnownZone(const std::string& name)
		{
			for (int k = 0; k < kClimateZoneCount; ++k) if (name == ClimateZoneName(static_cast<ClimateZone>(k))) return true;
			return false;
		}

		bool KnownBiome(const std::string& name)
		{
			for (const Biome b : { Biome::Water, Biome::Shore, Biome::Meadow, Biome::Forest, Biome::Rock, Biome::Snow, Biome::Dunes })
				if (name == BiomeName(b)) return true;
			return false;
		}

		std::string ReadVec3(const Json& v, glm::vec3& out)
		{
			if (!v.is_array() || v.size() != 3 || !v[0].is_number() || !v[1].is_number() || !v[2].is_number()) return "is not an array of three numbers";
			out = { v[0].get<float>(), v[1].get<float>(), v[2].get<float>() };
			return "";
		}

		std::string ReadNames(const Json& v, std::vector<std::string>& out, bool (*known)(const std::string&), const char* what)
		{
			if (!v.is_array()) return "is not an array";
			out.clear();
			for (const Json& n : v)
			{
				if (!n.is_string()) return "holds something that is not a name";
				if (!known(n.get<std::string>())) return "names '" + n.get<std::string>() + "', which is not a " + what;
				out.push_back(n.get<std::string>());
			}
			return "";
		}

		std::string ReadSpecies(const std::string& id, const Json& o, TreeSpeciesDef& s)
		{
			if (!o.is_object()) return "is not an object";
			s.Id = id;
			bool archetype = false;
			for (const auto& [key, v] : o.items())
			{
				std::string e;
				if (key == "archetype")
				{
					if (!v.is_string() || !ParseTreeArchetype(v.get<std::string>(), s.Archetype)) e = "is not broadleaf, conifer, palm or bare";
					archetype = true;
				}
				else if (key == "style") { if (!v.is_number_integer() || v.get<int>() < -1 || v.get<int>() > 8) e = "is not a whole number from -1 to 8"; else s.Style = v.get<int>(); }
				else if (key == "tint") e = ReadVec3(v, s.LeafTint);
				else if (key == "leaves") { if (!v.is_number() || v.get<float>() < 0.0f || v.get<float>() > 1.0f) e = "is not a number from 0 to 1"; else s.LeafDensity = v.get<float>(); }
				else if (key == "zones") e = ReadNames(v, s.Zones, KnownZone, "climate zone (temperate, taiga, steppe, desert, tundra, wetland)");
				else if (key == "biomes") e = ReadNames(v, s.Biomes, KnownBiome, "biome (Water, Shore, Meadow, Forest, Rock, Snow, Dunes)");
				else if (key == "node") { if (!v.is_string()) e = "is not a node id"; else s.Node = v.get<std::string>(); }
				else if (key == "yield") { if (!v.is_string()) e = "is not a node id"; else s.Yield = v.get<std::string>(); }
				else if (key == "warmth")
				{
					if (!v.is_array() || v.size() != 2 || !v[0].is_number() || !v[1].is_number() || v[0].get<float>() > v[1].get<float>()) e = "is not [min, max] from 0 to 1";
					else { s.WarmthMin = v[0].get<float>(); s.WarmthMax = v[1].get<float>(); }
				}
				else if (key != "note") return "'" + key + "' is not a key of a tree species";
				if (!e.empty()) return "'" + key + "' " + e;
			}
			if (!archetype) return "has no 'archetype'";
			return "";
		}

		// A recipe of a species: its look, with the height and the seed of the variant (and its own tint or crown when it gives them).
		TreeParams RecipeOf(const TreeSpeciesDef& s, float height, uint32_t seed)
		{
			TreeParams tp;
			tp.Species = s.Archetype;
			tp.Style = s.Style;
			tp.Height = height;
			tp.Seed = seed;
			tp.LeafTint = s.LeafTint;
			tp.LeafDensity = s.LeafDensity;
			return tp;
		}
	}

	std::string LoadTreeLibrary(const std::string& text, TreeLibrary& out)
	{
		Json doc;
		try { doc = Json::parse(text); }
		catch (const std::exception& e) { return std::string("not valid JSON: ") + e.what(); }
		if (!doc.is_object()) return "the document is not an object";
		TreeLibrary lib;
		for (const auto& [key, v] : doc.items())
			if (key != "species" && key != "kits" && key != "note") return "'" + key + "' is not a section of a trees document (species, kits)";
		if (const auto it = doc.find("species"); it != doc.end())
		{
			if (!it->is_object()) return "'species' is not an object";
			for (const auto& [id, o] : it->items())
			{
				TreeSpeciesDef s;
				if (std::string e = ReadSpecies(id, o, s); !e.empty()) return "species '" + id + "': " + e;
				lib.Species[id] = s;
			}
		}
		if (const auto it = doc.find("kits"); it != doc.end())
		{
			if (!it->is_object()) return "'kits' is not an object";
			for (const auto& [id, list] : it->items())
			{
				if (!list.is_array() || list.empty()) return "kit '" + id + "' is not a non-empty array";
				std::vector<TreeVariantDef>& kit = lib.Kits[id];
				for (size_t i = 0; i < list.size(); ++i)
				{
					const Json& o = list[i];
					const std::string where = "kit '" + id + "', variant " + std::to_string(i);
					if (!o.is_object()) return where + " is not an object";
					const auto species = o.find("species");
					if (species == o.end() || !species->is_string()) return where + " has no 'species'";
					TreeVariantDef def;
					def.Species = species->get<std::string>();
					const auto sp = lib.Species.find(def.Species);
					if (sp == lib.Species.end()) return where + ": species '" + def.Species + "' does not exist";
					def.Params = RecipeOf(sp->second, 8.0f, 1u);
					bool height = false, seed = false;
					for (const auto& [key, v] : o.items())
					{
						std::string e;
						if (key == "species" || key == "note") continue;
						if (key == "height") { if (!v.is_number() || v.get<float>() <= 0.0f) e = "is not a number above 0"; else def.Params.Height = v.get<float>(); height = true; }
						else if (key == "seed") { if (!v.is_number_unsigned()) e = "is not a whole number of 0 or more"; else def.Params.Seed = v.get<uint32_t>(); seed = true; }
						else if (key == "tint") e = ReadVec3(v, def.Params.LeafTint);
						else if (key == "leaves") { if (!v.is_number() || v.get<float>() < 0.0f || v.get<float>() > 1.0f) e = "is not a number from 0 to 1"; else def.Params.LeafDensity = v.get<float>(); }
						else return where + ": '" + key + "' is not a key of a tree variant (species, height, seed, tint, leaves)";
						if (!e.empty()) return where + ": '" + key + "' " + e;
					}
					if (!height || !seed) return where + " needs a 'height' and a 'seed'";
					kit.push_back(std::move(def));
				}
				// (the generator picks the variants of its kits by index: another count would change every world made)
				if (const size_t want = TreeKitSize(id); want > 0 && kit.size() != want)
					return "kit '" + id + "' has " + std::to_string(kit.size()) + " variants; the generator reads " + std::to_string(want) + " from it";
			}
		}
		out = std::move(lib);
		return "";
	}

	std::string LoadTreeLibraryFile(const std::string& path, TreeLibrary& out)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file) return "cannot open " + path;
		std::stringstream ss;
		ss << file.rdbuf();
		TreeLibrary lib;
		if (std::string e = LoadTreeLibrary(ss.str(), lib); !e.empty()) return path + ": " + e;
		lib.Source = path;
		out = std::move(lib);
		return "";
	}

	const TreeLibrary& BuiltinTreeLibrary()
	{
		// Exactly the recipes WorldGen.cpp made in code until 2026-12-09, in the same order (the heights as the code computed them: 6.5 + 1.6 = 8.1
		// and the like give the same float written as a decimal)
		static const TreeLibrary lib = []
		{
			TreeLibrary l;
			auto species = [&l](const char* id, TreeSpecies archetype, int style, glm::vec3 tint, float leaves, std::vector<std::string> zones, std::vector<std::string> biomes)
			{
				TreeSpeciesDef s;
				s.Id = id;
				s.Archetype = archetype;
				s.Style = style;
				s.LeafTint = tint;
				s.LeafDensity = leaves;
				s.Zones = std::move(zones);
				s.Biomes = std::move(biomes);
				l.Species[id] = s;
			};
			species("oak", TreeSpecies::Broadleaf, -1, glm::vec3(1.0f), 1.0f, { "temperate" }, { "Forest", "Meadow" });
			species("beech", TreeSpecies::Broadleaf, -1, glm::vec3(1.0f), 1.0f, { "temperate" }, { "Forest" });
			species("fir", TreeSpecies::Conifer, -1, glm::vec3(1.0f), 1.0f, { "temperate" }, { "Forest", "Rock" });
			species("dead_tree", TreeSpecies::Bare, -1, glm::vec3(1.0f), 1.0f, { "desert", "tundra" }, { "Rock", "Forest" });
			species("birch", TreeSpecies::Broadleaf, 2, { 1.0f, 1.04f, 0.68f }, 0.75f, { "temperate", "taiga", "wetland" }, { "Forest", "Meadow" });
			species("lime", TreeSpecies::Broadleaf, 1, glm::vec3(1.0f), 1.0f, { "temperate" }, { "Forest", "Meadow" });
			species("coconut_palm", TreeSpecies::Palm, -1, glm::vec3(1.0f), 1.0f, {}, { "Meadow", "Forest" });
			species("acacia", TreeSpecies::Broadleaf, 4, { 0.8f, 0.76f, 0.4f }, 0.85f, { "steppe" }, { "Meadow" });
			species("spruce", TreeSpecies::Conifer, 0, { 0.85f, 0.95f, 0.9f }, 1.0f, { "taiga" }, { "Forest" });
			species("pine", TreeSpecies::Conifer, 1, glm::vec3(1.0f), 0.9f, { "taiga", "temperate" }, { "Forest", "Rock" });
			species("dwarf_conifer", TreeSpecies::Conifer, 0, { 0.8f, 0.88f, 0.78f }, 0.8f, { "tundra" }, { "Meadow", "Rock" });
			species("swamp_tree", TreeSpecies::Broadleaf, 0, { 0.74f, 0.82f, 0.6f }, 0.7f, { "wetland" }, { "Forest" });
			species("date_palm", TreeSpecies::Palm, 1, glm::vec3(1.0f), 1.0f, { "desert" }, { "Meadow", "Dunes" });
			species("palm", TreeSpecies::Palm, -1, glm::vec3(1.0f), 1.0f, { "desert" }, { "Dunes", "Meadow" });
			for (const auto& [id, node] : std::map<std::string, std::string>{ { "oak", "oak_tree" }, { "beech", "beech_tree" }, { "fir", "fir_tree" },
				{ "dead_tree", "dead_tree" }, { "birch", "birch_tree" }, { "lime", "lime_tree" }, { "coconut_palm", "palm_tree" }, { "acacia", "acacia_tree" },
				{ "spruce", "spruce_tree" }, { "pine", "pine_tree" }, { "dwarf_conifer", "dwarf_conifer" }, { "swamp_tree", "swamp_tree" },
				{ "date_palm", "palm_tree" }, { "palm", "palm_tree" } })
				l.Species[id].Node = node;   // (the nodes of nodes.json each species is when it is worked)
			for (const auto& [id, yield] : std::map<std::string, std::string>{ { "oak", "tree_acorns" }, { "beech", "tree_nuts" }, { "fir", "tree_resin" },
				{ "dead_tree", "dead_wood" }, { "birch", "tree_resin" }, { "lime", "tree_bast" }, { "coconut_palm", "tree_coconuts" }, { "acacia", "tree_resin" },
				{ "spruce", "tree_resin" }, { "pine", "tree_resin" }, { "dwarf_conifer", "tree_resin" }, { "swamp_tree", "tree_fungus" },
				{ "date_palm", "palm_fronds" }, { "palm", "palm_fronds" } })
				l.Species[id].Yield = yield;   // (what each gives besides its wood)
			for (const char* id : { "spruce", "pine", "fir" }) l.Species[id].WarmthMax = 0.66f;   // (the conifers: none past ~16 degrees a year)
			auto add = [&l](const char* kit, const char* id, float height, uint32_t seed)
			{
				TreeVariantDef v;
				v.Species = id;
				v.Params = RecipeOf(l.Species.at(id), height, seed);
				l.Kits[kit].push_back(v);
				return &l.Kits[kit].back();
			};
			add("desert", "palm", 6.0f, 1u); add("desert", "palm", 7.5f, 2u); add("desert", "palm", 9.0f, 3u);
			add("common", "oak", 8.0f, 1u); add("common", "beech", 10.5f, 2u);
			add("common", "oak", 7.0f, 3u)->Params.LeafTint = { 1.15f, 1.0f, 0.7f };   // (an oak turning: the third broadleaf of before)
			add("common", "fir", 11.0f, 4u); add("common", "fir", 14.0f, 5u); add("common", "fir", 8.5f, 6u);
			add("common", "dead_tree", 8.0f, 7u);
			add("temperate", "birch", 10.0f, 60u); add("temperate", "birch", 12.0f, 61u); add("temperate", "lime", 9.0f, 62u);
			add("sea", "coconut_palm", 6.5f, 20u); add("sea", "coconut_palm", 8.1f, 21u); add("sea", "coconut_palm", 9.7f, 22u);
			add("continent", "acacia", 6.0f, 50u); add("continent", "acacia", 7.2f, 51u); add("continent", "acacia", 8.4f, 52u);
			add("continent", "birch", 10.0f, 60u); add("continent", "birch", 12.0f, 61u);
			add("continent", "spruce", 18.0f, 70u); add("continent", "spruce", 24.0f, 71u);
			add("continent", "pine", 12.5f, 80u); add("continent", "pine", 15.0f, 81u);
			add("continent", "dwarf_conifer", 3.2f, 90u); add("continent", "dwarf_conifer", 4.3f, 91u);
			add("continent", "swamp_tree", 16.0f, 100u); add("continent", "swamp_tree", 20.0f, 101u);
			add("continent", "date_palm", 7.0f, 110u); add("continent", "date_palm", 8.5f, 111u); add("continent", "date_palm", 10.0f, 112u);
			return l;
		}();
		return lib;
	}

	namespace
	{
		struct ShippedTrees
		{
			std::mutex Lock;
			std::string Dir;
			std::shared_ptr<const TreeLibrary> Library;
			std::filesystem::file_time_type Stamp{};
			bool Loaded = false, Missing = false;
		};
		ShippedTrees& ShippedTreeState() { static ShippedTrees s; return s; }
	}

	void SetTreeLibraryDir(const std::string& dir)
	{
		ShippedTrees& s = ShippedTreeState();
		std::lock_guard<std::mutex> lock(s.Lock);
		s.Dir = dir;
		s.Loaded = false;
		s.Library.reset();
	}

	std::shared_ptr<const TreeLibrary> ShippedTreeLibrary()
	{
		ShippedTrees& s = ShippedTreeState();
		std::lock_guard<std::mutex> lock(s.Lock);
		std::string dir = s.Dir;
		if (dir.empty()) dir = std::filesystem::exists(GB_CONTENT_DIR) ? std::string(GB_CONTENT_DIR) : std::string("assets/data");
		const std::string path = dir + "/trees.json";
		std::error_code ec;
		const auto stamp = std::filesystem::last_write_time(path, ec);
		if (ec)
		{
			if (!s.Missing) GB_CORE_WARN("trees: {} not found; the world's trees use the built-in recipes", path);
			s.Missing = true;
			s.Loaded = false;
			return std::shared_ptr<const TreeLibrary>(std::shared_ptr<const TreeLibrary>(), &BuiltinTreeLibrary());
		}
		s.Missing = false;
		if (!s.Loaded || stamp != s.Stamp)
		{
			s.Loaded = true;
			s.Stamp = stamp;
			auto lib = std::make_shared<TreeLibrary>();
			if (std::string e = LoadTreeLibraryFile(path, *lib); !e.empty())
			{
				GB_CORE_ERROR("trees: {}; the world's trees use the built-in recipes", e);
				s.Library.reset();
			}
			else
			{
				if (s.Library) GB_CORE_INFO("trees: {} reloaded ({} species, {} kits)", path, lib->Species.size(), lib->Kits.size());
				s.Library = std::move(lib);
			}
		}
		if (!s.Library) return std::shared_ptr<const TreeLibrary>(std::shared_ptr<const TreeLibrary>(), &BuiltinTreeLibrary());
		return s.Library;
	}

	std::string TreeNodeOf(const std::string& species)
	{
		const std::shared_ptr<const TreeLibrary> lib = ShippedTreeLibrary();
		const auto it = lib->Species.find(species);
		return it != lib->Species.end() ? it->second.Node : std::string();
	}

	std::string TreeYieldOf(const std::string& species)
	{
		const std::shared_ptr<const TreeLibrary> lib = ShippedTreeLibrary();
		const auto it = lib->Species.find(species);
		return it != lib->Species.end() ? it->second.Yield : std::string();
	}
}
