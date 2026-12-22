// T88: the player's settings file over player.json (UserSettings.h).
#include "UserSettings.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <nlohmann/json.hpp>

namespace GB::Editor
{
	namespace
	{
		bool ReadText(const std::string& path, std::string& text)
		{
			std::ifstream in(path, std::ios::binary);
			if (!in) return false;
			std::ostringstream all;
			all << in.rdbuf();
			text = all.str();
			return true;
		}

		// The file as an object ({} when there is none); returns why it cannot be read.
		std::string OpenSettings(const std::string& path, nlohmann::json& doc)
		{
			doc = nlohmann::json::object();
			std::error_code ec;
			if (path.empty()) return "no settings file";
			if (!std::filesystem::exists(path, ec)) return {};
			std::string text;
			if (!ReadText(path, text)) return "cannot read " + path;
			doc = nlohmann::json::parse(text, nullptr, false);
			if (doc.is_discarded() || !doc.is_object()) return path + " is not a JSON object (fix it or delete it)";
			return {};
		}

		// Written beside it and moved over it: a crash mid-write never leaves half a file.
		std::string WriteSettings(const std::string& path, const std::string& changed)
		{
			namespace fs = std::filesystem;
			std::error_code ec;
			const fs::path target(path), temp = fs::path(path + ".tmp");
			if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
			{
				std::ofstream out(temp, std::ios::binary | std::ios::trunc);
				if (!out) return "cannot write " + temp.generic_string();
				out << changed;
				if (!out) return "cannot write " + temp.generic_string();
			}
			fs::rename(temp, target, ec);
			if (ec) { fs::remove(temp, ec); return "cannot write " + path; }
			return {};
		}
	}

	UserSettingsLoad ApplyUserSettings(const std::string& path, ControlRules& controls)
	{
		UserSettingsLoad r;
		std::error_code ec;
		if (path.empty() || !std::filesystem::exists(path, ec)) return r;
		r.Found = true;
		std::string text;
		if (!ReadText(path, text)) { r.Error = "cannot read " + path; return r; }
		// which quality the file itself names: read it over a blank one, so a file that repeats player.json's value still counts as saved
		ControlRules probe = controls;
		probe.Game.Quality.clear();
		if (const std::string e = LoadControls(text, probe); !e.empty()) { r.Error = e; return r; }
		r.Quality = probe.Game.Quality;
		LoadControls(text, controls);   // (the same text loaded above: it cannot fail now)
		return r;
	}

	std::string SaveUserQuality(const std::string& path, const std::string& level)
	{
		namespace fs = std::filesystem;
		using Json = nlohmann::json;
		if (path.empty()) return "no settings file";
		Json doc = Json::object();
		std::error_code ec;
		if (fs::exists(path, ec))
		{
			std::string text;
			if (!ReadText(path, text)) return "cannot read " + path;
			doc = Json::parse(text, nullptr, false);
			if (doc.is_discarded() || !doc.is_object()) return path + " is not a JSON object (fix it or delete it)";
		}
		Json& controls = doc["controls"];
		if (!controls.is_object()) controls = Json::object();
		Json& game = controls["game"];
		if (!game.is_object()) game = Json::object();
		game["quality"] = level;
		const std::string changed = doc.dump(2) + "\n";
		ControlRules check = DefaultControls();
		if (const std::string e = LoadControls(changed, check); !e.empty()) return path + ": " + e;
		if (check.Game.Quality != level) return "the quality of " + path + " did not read back";
		return WriteSettings(path, changed);
	}

	std::map<std::string, std::pair<float, float>> LoadUserPanels(const std::string& path)
	{
		std::map<std::string, std::pair<float, float>> out;
		std::error_code ec;
		std::string text;
		if (path.empty() || !std::filesystem::exists(path, ec) || !ReadText(path, text)) return out;
		const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
		if (doc.is_discarded() || !doc.is_object()) return out;
		const auto panels = doc.find("panels");
		if (panels == doc.end() || !panels->is_object()) return out;
		for (const auto& [id, v] : panels->items())
			if (v.is_array() && v.size() == 2 && v[0].is_number() && v[1].is_number())
				out[id] = { std::clamp(v[0].get<float>(), 0.0f, 1.0f), std::clamp(v[1].get<float>(), 0.0f, 1.0f) };
		return out;
	}

	std::string SaveUserPanels(const std::string& path, const std::map<std::string, std::pair<float, float>>& panels)
	{
		namespace fs = std::filesystem;
		using Json = nlohmann::json;
		if (path.empty()) return "no settings file";
		Json doc = Json::object();
		std::error_code ec;
		if (fs::exists(path, ec))
		{
			std::string text;
			if (!ReadText(path, text)) return "cannot read " + path;
			doc = Json::parse(text, nullptr, false);
			if (doc.is_discarded() || !doc.is_object()) return path + " is not a JSON object (fix it or delete it)";
		}
		else if (panels.empty()) return {};   // (nothing to keep and no file: none is made)
		if (panels.empty()) doc.erase("panels");
		else
		{
			Json& out = doc["panels"];
			out = Json::object();
			for (const auto& [id, at] : panels) out[id] = Json::array({ at.first, at.second });
		}
		const std::string changed = doc.dump(2) + "\n";
		return WriteSettings(path, changed);
	}

	uint32_t LoadUserTextureSize(const std::string& path)
	{
		nlohmann::json doc;
		if (!OpenSettings(path, doc).empty()) return 0;
		const auto textures = doc.find("textures");
		if (textures == doc.end() || !textures->is_object()) return 0;
		const auto size = textures->find("size");
		if (size == textures->end() || !size->is_number_unsigned()) return 0;
		const uint64_t px = size->get<uint64_t>();
		return px >= 16 && px <= 4096 && (px & (px - 1)) == 0 ? static_cast<uint32_t>(px) : 0;
	}

	std::string SaveUserTextureSize(const std::string& path, uint32_t size)
	{
		nlohmann::json doc;
		if (const std::string error = OpenSettings(path, doc); !error.empty()) return error;
		if (size == 0 && !doc.contains("textures")) return {};
		nlohmann::json& textures = doc["textures"];
		if (!textures.is_object()) textures = nlohmann::json::object();
		if (size > 0) textures["size"] = size;
		else textures.erase("size");
		if (textures.empty()) doc.erase("textures");
		return WriteSettings(path, doc.dump(2) + "\n");
	}
}
