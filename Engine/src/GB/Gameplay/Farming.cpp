#include "GB/Gameplay/Farming.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	bool CropDef::SowsIn(Season s) const
	{
		if (Sow.empty()) return s != Season::Winter;
		const std::string name = SeasonClock::Name(s);
		return std::find(Sow.begin(), Sow.end(), name) != Sow.end();
	}

	float CropDef::Rate(Season s) const
	{
		const auto it = Seasons.find(SeasonClock::Name(s));
		return it != Seasons.end() ? it->second : SeasonClock::GrowthRate(s);
	}

	float SoilRules::Growth(float fertility) const { return GrowthPoor + (GrowthRich - GrowthPoor) * std::clamp(fertility, 0.0f, 1.0f); }
	float SoilRules::Yield(float fertility) const { return YieldPoor + (YieldRich - YieldPoor) * std::clamp(fertility, 0.0f, 1.0f); }

	void SoilRules::Amended(float gain, float& soil, float& land) const
	{
		gain = std::clamp(gain, 0.0f, 1.0f);
		// the plot: lifted by the gain of what is left to 1, up to Above over its land
		const float cap = std::min(1.0f, land + Above);
		if (soil < cap) soil = std::min(cap, soil + gain * (1.0f - soil));
		// the land: a little of it stays, less the poorer it is (humus builds on humus), and nearly none once it is as rich as land gets
		land = std::min(1.0f, land + gain * Improve * (land + 0.1f) * (1.0f - land * land * land));
	}

	void Field::SetLand(const std::function<float(float, float)>& fertility)
	{
		Soil.assign(Plots.size(), 0.5f);
		Land.assign(Plots.size(), 0.5f);
		if (!fertility) { Soil.clear(); Land.clear(); return; }
		for (size_t i = 0; i < Plots.size(); ++i)
		{
			const glm::vec2 p = PlotPos(i);
			Soil[i] = Land[i] = std::clamp(fertility(p.x, p.y), 0.0f, 1.0f);
		}
	}

	float Field::MeanSoil() const
	{
		if (!HasSoil()) return 0.5f;
		float sum = 0.0f;
		for (const float s : Soil) sum += s;
		return sum / static_cast<float>(Soil.size());
	}

	void Field::Harvested(size_t plot, const CropDef& crop, const SoilRules& soil)
	{
		if (!soil.On || !HasSoil() || plot >= Soil.size()) return;
		// a legume (Draw < 0) gives back, but no more than an amendment would
		Soil[plot] = std::clamp(Soil[plot] - crop.Draw, 0.0f, crop.Draw < 0.0f ? std::max(Soil[plot], std::min(1.0f, Land[plot] + soil.Above)) : 1.0f);
	}

	int Field::YieldOf(size_t plot, int n, const SoilRules& soil) const
	{
		if (!soil.On || !HasSoil() || n <= 0) return n;
		return std::max(1, static_cast<int>(std::lround(static_cast<float>(n) * soil.Yield(Soil[plot]))));
	}

	int Field::CareYield(size_t plot, int n, float most)
	{
		if (plot >= Plots.size() || n <= 0 || most <= 0.0f || Plots[plot].Care <= 0.0f) return n;
		const float exact = static_cast<float>(n) * (1.0f + most * std::clamp(Plots[plot].Care, 0.0f, 1.0f)) + CareRest;
		const int whole = static_cast<int>(std::floor(exact + 1e-4f));
		CareRest = std::clamp(exact - static_cast<float>(whole), 0.0f, 0.9999f);
		return std::max(n, whole);
	}

	std::vector<size_t> Field::Uncared(size_t most, float below) const
	{
		std::vector<size_t> all;
		for (size_t i = 0; i < Plots.size(); ++i)
			if ((Plots[i].State == "sown" || Plots[i].State == "sprout") && Plots[i].Care < below) all.push_back(i);
		std::stable_sort(all.begin(), all.end(), [&](size_t a, size_t b) { return Plots[a].Care < Plots[b].Care; });
		if (all.size() > most) all.resize(most);
		return all;
	}

	float Field::MeanCare() const
	{
		float sum = 0.0f;
		int n = 0;
		for (const FieldPlot& p : Plots)
			if (p.State == "sown" || p.State == "sprout" || p.State == "grown") { sum += p.Care; ++n; }
		return n ? sum / static_cast<float>(n) : -1.0f;
	}

	Field::Field(const std::string& name, const glm::vec2& origin, int plots, int columns, float spacing)
		: Name(name), Origin(origin), Columns(std::max(1, columns)), Spacing(spacing), Plots(static_cast<size_t>(std::max(0, plots)))
	{
	}

	glm::vec2 Field::PlotPos(size_t i) const
	{
		const int c = std::max(1, Columns);
		const int cell = Cells.empty() || i >= Cells.size() ? static_cast<int>(i) : Cells[i];
		return Origin + glm::vec2(static_cast<float>(cell % c), static_cast<float>(cell / c)) * Spacing;
	}

	glm::vec2 Field::Centre() const
	{
		if (Plots.empty()) return Origin;
		return (PlotPos(0) + PlotPos(Plots.size() - 1)) * 0.5f;
	}

	FieldEvents Field::Update(float dt, Season season, bool rain, float moistureSeconds, const std::map<std::string, CropDef>& crops, const SoilRules* soil, float careFade)
	{
		FieldEvents ev;
		const bool soiled = soil && soil->On && HasSoil();
		for (size_t i = 0; i < Plots.size(); ++i)
		{
			FieldPlot& p = Plots[i];
			if (soiled)   // the soil drifts back to its land's own: at its pace while fallow, half of it under a crop
			{
				const bool growing = p.State == "sown" || p.State == "sprout" || p.State == "grown";
				const float k = std::min(1.0f, dt / std::max(soil->RecoverSeconds, 1.0f) * (growing ? 0.5f : 1.0f));
				Soil[i] += (Land[i] - Soil[i]) * k;
			}
			const bool growing = p.State == "sown" || p.State == "sprout" || p.State == "grown";
			if (season == Season::Winter && growing)
			{
				// the frost: what is in the ground (or ripe and left there) is lost; the soil stays dug for the spring
				p = FieldPlot{ "dug", "", 0.0f, 0.0f };
				++ev.Ruined;
				continue;
			}
			if (p.Care > 0.0f) p.Care = careFade > 0.0f ? std::max(0.0f, p.Care - dt / careFade) : p.Care;   // T431: nobody's care lasts
			if (rain && p.State != "grass") p.Moisture = std::max(p.Moisture, moistureSeconds);
			if (p.State != "sown" && p.State != "sprout") { p.Moisture = std::max(0.0f, p.Moisture - dt); continue; }
			const auto crop = crops.find(p.Crop);
			if (crop == crops.end()) continue;
			if (p.Moisture > 0.0f)
			{
				p.Growth += dt * crop->second.Rate(season) * (soiled ? soil->Growth(Soil[i]) : 1.0f) / std::max(crop->second.StageSeconds, 0.01f);
				if (p.Growth >= 1.0f)
				{
					p.Growth = 0.0f;
					if (p.State == "sown") { p.State = "sprout"; ++ev.Sprouted; }
					else { p.State = "grown"; ++ev.Ripened; }
				}
			}
			p.Moisture = std::max(0.0f, p.Moisture - dt);
		}
		return ev;
	}

	int Field::Count(const std::string& state) const
	{
		return static_cast<int>(std::count_if(Plots.begin(), Plots.end(), [&](const FieldPlot& p) { return p.State == state; }));
	}

	std::vector<size_t> Field::Find(const std::string& state, size_t most) const
	{
		std::vector<size_t> out;
		for (size_t i = 0; i < Plots.size() && out.size() < most; ++i) if (Plots[i].State == state) out.push_back(i);
		return out;
	}

	std::vector<size_t> Field::Dry(size_t most) const
	{
		std::vector<size_t> out;
		for (size_t i = 0; i < Plots.size() && out.size() < most; ++i)
			if ((Plots[i].State == "sown" || Plots[i].State == "sprout") && Plots[i].Moisture <= 0.0f) out.push_back(i);
		return out;
	}

	std::string Field::Report() const
	{
		char head[96];
		std::snprintf(head, sizeof head, "%s at %.0f, %.0f: %d plots:", Name.c_str(), static_cast<double>(Origin.x), static_cast<double>(Origin.y), static_cast<int>(Plots.size()));
		std::string s = head;
		for (const char* state : { "grass", "dug", "sown", "sprout", "grown" })
		{
			const int n = Count(state);
			if (!n) continue;
			s += " " + std::to_string(n) + " " + state;
			std::string crops;
			for (const FieldPlot& p : Plots)
				if (p.State == state && !p.Crop.empty() && crops.find(p.Crop) == std::string::npos) crops += (crops.empty() ? "" : ", ") + p.Crop;
			if (!crops.empty()) s += " (" + crops + ")";
			s += ",";
		}
		if (s.back() == ',') s.pop_back();
		int dry = static_cast<int>(Dry(Plots.size()).size());
		if (dry) s += "; " + std::to_string(dry) + " need water";
		if (const float care = MeanCare(); care > 0.0f)   // T431 (only when someone cares for it)
		{
			char cared[48];
			std::snprintf(cared, sizeof cared, "; care %d%%", static_cast<int>(std::lround(care * 100.0f)));
			s += cared;
		}
		if (HasSoil())
		{
			char soil[48];
			std::snprintf(soil, sizeof soil, "; soil %.2f", static_cast<double>(MeanSoil()));
			s += soil;
		}
		return s;
	}

	std::string FieldsToJson(const std::vector<Field>& fields)
	{
		Json a = Json::array();
		for (const Field& f : fields)
		{
			Json plots = Json::array();
			for (const FieldPlot& p : f.Plots) plots.push_back(Json::array({ p.State, p.Crop, p.Growth, p.Moisture }));
			a.push_back(Json{ { "name", f.Name }, { "origin", Json::array({ f.Origin.x, f.Origin.y }) }, { "columns", f.Columns }, { "spacing", f.Spacing }, { "plots", plots } });
			if (!f.Cells.empty()) a.back()["cells"] = f.Cells;   // T280 (only a shaped field)
			if (f.HasSoil()) { a.back()["soil"] = f.Soil; a.back()["land"] = f.Land; }   // (only a field of known soil)
			if (std::any_of(f.Plots.begin(), f.Plots.end(), [](const FieldPlot& p) { return p.Care > 0.0f; }))   // T431 (only a field someone cares for)
			{
				Json care = Json::array();
				for (const FieldPlot& p : f.Plots) care.push_back(p.Care);
				a.back()["care"] = care;
			}
			if (f.CareRest > 0.0f) a.back()["careRest"] = f.CareRest;
		}
		return a.dump();
	}

	bool FieldsFromJson(const std::string& json, std::vector<Field>& out)
	{
		const Json a = Json::parse(json, nullptr, false);
		if (a.is_discarded() || !a.is_array()) return false;
		std::vector<Field> fields;
		try
		{
			for (const Json& o : a)
			{
				if (!o.is_object() || !o.contains("plots") || !o["plots"].is_array() || !o.contains("origin") || !o["origin"].is_array() || o["origin"].size() != 2) return false;
				Field f;
				f.Name = o.value("name", std::string("field"));
				f.Origin = { o["origin"][0].get<float>(), o["origin"][1].get<float>() };
				f.Columns = std::max(1, o.value("columns", 3));
				f.Spacing = o.value("spacing", 2.0f);
				for (const Json& p : o["plots"])
				{
					if (!p.is_array() || p.size() != 4) return false;
					FieldPlot plot{ p[0].get<std::string>(), p[1].get<std::string>(), p[2].get<float>(), p[3].get<float>() };
					if (plot.State != "grass" && plot.State != "dug" && plot.State != "sown" && plot.State != "sprout" && plot.State != "grown") return false;
					f.Plots.push_back(plot);
				}
				if (o.contains("cells"))   // T280: a shaped field: one cell per plot, ascending
				{
					if (!o["cells"].is_array() || o["cells"].size() != f.Plots.size()) return false;
					for (const Json& c : o["cells"])
					{
						if (!c.is_number_integer() || c.get<int>() < 0 || (!f.Cells.empty() && c.get<int>() <= f.Cells.back())) return false;
						f.Cells.push_back(c.get<int>());
					}
				}
				if (o.contains("soil") || o.contains("land"))
				{
					if (!o.contains("soil") || !o.contains("land") || !o["soil"].is_array() || !o["land"].is_array() || o["soil"].size() != f.Plots.size() || o["land"].size() != f.Plots.size()) return false;
					for (const Json& v : o["soil"]) { if (!v.is_number()) return false; f.Soil.push_back(std::clamp(v.get<float>(), 0.0f, 1.0f)); }
					for (const Json& v : o["land"]) { if (!v.is_number()) return false; f.Land.push_back(std::clamp(v.get<float>(), 0.0f, 1.0f)); }
				}
				if (o.contains("care"))   // T431
				{
					if (!o["care"].is_array() || o["care"].size() != f.Plots.size()) return false;
					for (size_t i = 0; i < f.Plots.size(); ++i) { if (!o["care"][i].is_number()) return false; f.Plots[i].Care = std::clamp(o["care"][i].get<float>(), 0.0f, 1.0f); }
				}
				if (o.contains("careRest")) { if (!o["careRest"].is_number()) return false; f.CareRest = std::clamp(o["careRest"].get<float>(), 0.0f, 0.9999f); }
				fields.push_back(std::move(f));
			}
		}
		catch (const Json::exception&)
		{
			return false;
		}
		out = std::move(fields);
		return true;
	}
}
