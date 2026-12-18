#include "GB/Game/Economy.h"
#include "GB/Gameplay/ShippedContent.h"
#include "GB/Gameplay/GameplayTag.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace GB
{
	using Json = nlohmann::json;

	namespace
	{
		double Rounded(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }

		// One part of the section: every key must be known, numbers in range; a mistake returns why.
		struct Reader
		{
			const Json& O;
			std::string Part;
			std::vector<std::string> Seen;

			bool Has(const char* key) { Seen.push_back(key); return O.contains(key); }
			std::string Float(const char* key, float& out, float lo, float hi)
			{
				if (!Has(key)) return {};
				const Json& v = O[key];
				if (!v.is_number() || !(v.get<float>() >= lo && v.get<float>() <= hi)) return "economy: " + Part + " " + key + " must be a number from " + Num(lo) + " to " + Num(hi);
				out = v.get<float>();
				return {};
			}
			std::string Int(const char* key, int& out, int lo, int hi)
			{
				if (!Has(key)) return {};
				const Json& v = O[key];
				if (!v.is_number_integer() || v.get<int>() < lo || v.get<int>() > hi) return "economy: " + Part + " " + key + " must be a whole number from " + std::to_string(lo) + " to " + std::to_string(hi);
				out = v.get<int>();
				return {};
			}
			std::string Bool(const char* key, bool& out)
			{
				if (!Has(key)) return {};
				if (!O[key].is_boolean()) return "economy: " + Part + " " + key + " must be true or false";
				out = O[key].get<bool>();
				return {};
			}
			std::string Text(const char* key, std::string& out)
			{
				if (!Has(key)) return {};
				if (!O[key].is_string()) return "economy: " + Part + " " + key + " must be a text";
				out = O[key].get<std::string>();
				return {};
			}
			std::string Words(const char* key, std::vector<std::string>& out)
			{
				if (!Has(key)) return {};
				if (!O[key].is_array()) return "economy: " + Part + " " + key + " must be a list of texts";
				out.clear();
				for (const Json& s : O[key])
				{
					if (!s.is_string() || s.get<std::string>().empty()) return "economy: " + Part + " " + key + " must be a list of texts";
					out.push_back(s.get<std::string>());
				}
				return {};
			}
			std::string Unknown() const
			{
				for (const auto& [key, v] : O.items())
					if (std::find(Seen.begin(), Seen.end(), key) == Seen.end()) return "economy: " + Part + " has no " + key;
				return {};
			}
			static std::string Num(float v)
			{
				std::ostringstream s;
				s << v;
				return s.str();
			}
		};

		bool IsSeason(const std::string& s) { return s == "spring" || s == "summer" || s == "autumn" || s == "winter"; }

		std::string ReadStore(const Json& o, const std::string& name, StoreKind& k)
		{
			if (!o.is_object()) return "economy: logistics store " + name + " must be an object";
			k = StoreKind();
			Reader r{ o, "logistics store " + name, {} };
			std::string e;
			if (!(e = r.Int("cap", k.Cap, 1, 1000000)).empty() || !(e = r.Int("slots", k.Slots, 1, 10000)).empty() || !(e = r.Float("spoilRate", k.SpoilRate, 0.0f, 100.0f)).empty()
				|| !(e = r.Words("accepts", k.Accepts)).empty() || !(e = r.Bool("haul", k.Haul)).empty()) return e;
			for (const std::string& t : k.Accepts) if (!GameplayTag::IsValidTagName(t)) return "economy: logistics store " + name + " accepts a bad tag " + t;
			return r.Unknown();
		}

		std::string ReadCrop(const Json& o, CropDef& c)
		{
			if (!o.is_object()) return "economy: a crop must be an object";
			c = CropDef();
			Reader r{ o, "crop", {} };
			std::string e;
			if (!(e = r.Text("id", c.Id)).empty() || !(e = r.Text("seed", c.Seed)).empty() || !(e = r.Float("stageSeconds", c.StageSeconds, 1.0f, 1e6f)).empty()
				|| !(e = r.Words("sow", c.Sow)).empty() || !(e = r.Text("tech", c.Tech)).empty() || !(e = r.Float("draw", c.Draw, -1.0f, 1.0f)).empty()) return e;   // (T344: tech, checked against the tree by the pack)
			if (c.Id.empty() || c.Seed.empty()) return "economy: a crop needs an id and a seed";
			for (const std::string& s : c.Sow) if (!IsSeason(s)) return "economy: crop " + c.Id + " is sown in an unknown season " + s;
			if (r.Has("yield"))
			{
				const Json& y = o["yield"];
				if (!y.is_object() || y.empty()) return "economy: crop " + c.Id + " yield must be an object of item -> units";
				for (const auto& [item, n] : y.items())
				{
					if (!n.is_number_integer() || n.get<int>() < 1) return "economy: crop " + c.Id + " yields a whole number of 1 or more of " + item;
					c.Yield[item] = n.get<int>();
				}
			}
			if (c.Yield.empty()) return "economy: crop " + c.Id + " yields nothing";
			if (r.Has("seasons"))   // T280 (P-F4): the crop's pace by season
			{
				const Json& ss = o["seasons"];
				if (!ss.is_object()) return "economy: crop " + c.Id + " seasons must be an object of season -> rate";
				for (const auto& [season, v] : ss.items())
				{
					if (!IsSeason(season)) return "economy: crop " + c.Id + " has a rate for an unknown season " + season;
					if (!v.is_number() || v.get<float>() < 0.0f || v.get<float>() > 10.0f) return "economy: crop " + c.Id + " seasons " + season + " must be a rate of 0 to 10";
					c.Seasons[season] = v.get<float>();
				}
			}
			return r.Unknown();
		}
	}

	const StoreKind& EconomyRules::Main() const
	{
		static const StoreKind kDefault;
		const auto it = Logistics.Stores.find("main");
		return it != Logistics.Stores.end() ? it->second : kDefault;
	}

	EconomyRules DefaultEconomyRules()
	{
		// the "economy" section of the game's data (rules/economy.json): production, spoilage, fields and crops, stores and hauling. Not a second copy here.
		static const EconomyRules rules = ShippedSection<EconomyRules>([](const std::string& doc, EconomyRules& r) { return LoadEconomyRules(doc, r); });
		return rules;
	}

	std::string LoadEconomyRules(const std::string& json, EconomyRules& live)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return "the content is not a JSON object";
		const auto section = j.find("economy");
		if (section == j.end()) return {};
		if (!section->is_object()) return "economy: expected an object";
		EconomyRules rules = live;
		std::string e;
		for (const auto& [key, v] : section->items())
			if (key != "production" && key != "spoilage" && key != "winterStock" && key != "farming" && key != "crops" && key != "logistics" && key != "construction" && key != "forestry" && key != "quarry" && key != "reach")
				return "economy: unknown part " + key;
		try
		{
			if (const auto p = section->find("production"); p != section->end())
			{
				if (!p->is_object()) return "economy: production must be an object";
				ProductionRules& x = rules.Production;
				x = ProductionRules();
				Reader r{ *p, "production", {} };
				if (!(e = r.Int("depth", x.Depth, 0, 8)).empty() || !(e = r.Int("maxBatches", x.MaxBatches, 1, 100)).empty() || !(e = r.Float("seconds", x.Seconds, 0.0f, 3600.0f)).empty()
					|| !(e = r.Float("priority", x.Priority, 0.0f, 100.0f)).empty() || !(e = r.Words("campStations", x.CampStations)).empty() || !(e = r.Bool("upgrade", x.Upgrade)).empty()
					|| !(e = r.Bool("experiment", x.Experiment)).empty() || !(e = r.Float("containersPerMember", x.ContainersPerMember, 0.0f, 10.0f)).empty()
					|| !(e = r.Float("preserveAbove", x.PreserveAbove, 0.0f, 100.0f)).empty() || !(e = r.Float("preserveDays", x.PreserveDays, 0.0f, 365.0f)).empty()) return e;
				if (r.Has("meals"))   // T300
				{
					const Json& m = (*p)["meals"];
					if (!m.is_object()) return "economy: production meals must be an object";
					Reader mr{ m, "production meals", {} };
					if (!(e = mr.Float("perMember", x.Meals.PerMember, 0.0f, 100.0f)).empty() || !(e = mr.Float("rawSoon", x.Meals.RawSoon, 0.0f, 1e6f)).empty()
						|| !(e = mr.Unknown()).empty()) return e;
				}
				if (r.Has("stock"))
				{
					const Json& s = (*p)["stock"];
					if (!s.is_object()) return "economy: production stock must be an object of item -> units";
					x.Stock.clear();
					for (const auto& [item, n] : s.items())
					{
						if (!n.is_number_integer() || n.get<int>() < 0) return "economy: production stock of " + item + " must be a whole number of 0 or more";
						x.Stock[item] = n.get<int>();
					}
				}
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("spoilage"); p != section->end())
			{
				if (!p->is_object()) return "economy: spoilage must be an object";
				SpoilageRules& x = rules.Spoilage;
				x = SpoilageRules();
				Reader r{ *p, "spoilage", {} };
				if (!(e = r.Float("step", x.Step, 0.1f, 3600.0f)).empty() || !(e = r.Float("bag", x.Bag, 0.0f, 100.0f)).empty()) return e;
				if (r.Has("seasons"))
				{
					const Json& s = (*p)["seasons"];
					if (!s.is_object()) return "economy: spoilage seasons must be an object of season -> factor";
					x.Seasons.clear();
					for (const auto& [season, f] : s.items())
					{
						if (!IsSeason(season)) return "economy: spoilage seasons: unknown season " + season;
						if (!f.is_number() || f.get<float>() < 0.0f) return "economy: spoilage factor of " + season + " must be a number of 0 or more";
						x.Seasons[season] = f.get<float>();
					}
				}
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("winterStock"); p != section->end())
			{
				if (!p->is_object()) return "economy: winterStock must be an object";
				WinterStockRules& x = rules.WinterStock;
				x = WinterStockRules();
				Reader r{ *p, "winterStock", {} };
				if (!(e = r.Float("days", x.Days, 0.0f, 365.0f)).empty() || !(e = r.Float("from", x.From, 0.0f, 1.0f)).empty()) return e;
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("farming"); p != section->end())
			{
				if (!p->is_object()) return "economy: farming must be an object";
				FarmRules& x = rules.Farming;
				x = FarmRules();
				Reader r{ *p, "farming", {} };
				if (!(e = r.Text("tech", x.Tech)).empty() || !(e = r.Text("tool", x.ToolTag)).empty() || !(e = r.Int("plots", x.Plots, 1, 400)).empty()
					|| !(e = r.Int("columns", x.Columns, 1, 100)).empty() || !(e = r.Float("spacing", x.Spacing, 0.5f, 20.0f)).empty()
					|| !(e = r.Float("moistureSeconds", x.MoistureSeconds, 1.0f, 1e6f)).empty() || !(e = r.Float("workSeconds", x.WorkSeconds, 0.0f, 600.0f)).empty()
					|| !(e = r.Int("plotsPerTrip", x.PlotsPerTrip, 1, 100)).empty() || !(e = r.Float("priority", x.Priority, 0.0f, 100.0f)).empty()
					|| !(e = r.Int("fields", x.Fields, 0, 64)).empty() || !(e = r.Int("membersPerField", x.MembersPerField, 0, 1000)).empty()
					|| !(e = r.Int("plotsPerMember", x.PlotsPerMember, 0, 100)).empty() || !(e = r.Int("clearPriority", x.ClearPriority, 1, 10)).empty()
					|| !(e = r.Float("clearReach", x.ClearReach, 0.0f, 50.0f)).empty() || !(e = r.Float("foodDays", x.FoodDays, 0.0f, 365.0f)).empty()
					|| !(e = r.Float("wildSeedReach", x.WildSeedReach, 0.0f, 2000.0f)).empty() || !(e = r.Float("transplantNear", x.TransplantNear, 0.0f, 500.0f)).empty()
					|| !(e = r.Int("workers", x.Workers, 1, 64)).empty() || !(e = r.Float("frostMargin", x.FrostMargin, 0.0f, 10.0f)).empty()
					|| !(e = r.Float("harvestRush", x.HarvestRush, 0.0f, 100.0f)).empty() || !(e = r.Float("careGain", x.CareGain, 0.0f, 1.0f)).empty()
					|| !(e = r.Float("careMost", x.CareMost, 0.0f, 5.0f)).empty() || !(e = r.Float("careFade", x.CareFade, 0.0f, 1e7f)).empty()) return e;
				if (r.Has("zonePlots"))   // T280: a number, or [min, max]
				{
					const Json& z = (*p)["zonePlots"];
					auto ok = [](const Json& v) { return v.is_number_integer() && v.get<int>() >= 1 && v.get<int>() <= 400; };
					if (ok(z)) x.ZonePlotsMin = x.ZonePlotsMax = z.get<int>();
					else if (z.is_array() && z.size() == 2 && ok(z[0]) && ok(z[1]) && z[0].get<int>() <= z[1].get<int>()) { x.ZonePlotsMin = z[0].get<int>(); x.ZonePlotsMax = z[1].get<int>(); }
					else return "economy: farming zonePlots must be a whole number from 1 to 400 or [min, max]";
				}
				if (!x.ToolTag.empty() && !GameplayTag::IsValidTagName(x.ToolTag)) return "economy: farming tool is a bad tag " + x.ToolTag;
				if (r.Has("soil"))   // the soil of the fields (SoilRules)
				{
					const Json& so = (*p)["soil"];
					if (!so.is_object()) return "economy: farming soil must be an object";
					SoilRules& k = x.Soil;
					k.On = true;
					Reader rs{ so, "farming soil", {} };
					if (!(e = rs.Bool("on", k.On)).empty() || !(e = rs.Float("growthPoor", k.GrowthPoor, 0.0f, 10.0f)).empty() || !(e = rs.Float("growthRich", k.GrowthRich, 0.0f, 10.0f)).empty()
						|| !(e = rs.Float("yieldPoor", k.YieldPoor, 0.0f, 10.0f)).empty() || !(e = rs.Float("yieldRich", k.YieldRich, 0.0f, 10.0f)).empty()
						|| !(e = rs.Float("recoverSeconds", k.RecoverSeconds, 1.0f, 1e8f)).empty() || !(e = rs.Float("above", k.Above, 0.0f, 1.0f)).empty()
						|| !(e = rs.Float("improve", k.Improve, 0.0f, 1.0f)).empty()) return e;
					if (rs.Has("amend"))
					{
						const Json& a = so["amend"];
						if (!a.is_object()) return "economy: farming soil amend must be an object of item -> gain";
						for (const auto& [item, g] : a.items())
						{
							if (!g.is_number() || g.get<float>() <= 0.0f || g.get<float>() > 1.0f) return "economy: farming soil amend " + item + " must be a number over 0 up to 1";
							k.Amend[item] = g.get<float>();
						}
					}
					if (!(e = rs.Unknown()).empty()) return e;
				}
				if (r.Has("forage"))   // D114 (ForageRules)
				{
					const Json& fo = (*p)["forage"];
					if (!fo.is_object()) return "economy: farming forage must be an object";
					ForageRules& k = x.Forage;
					Reader rf{ fo, "farming forage", {} };
					if (!(e = rf.Float("seconds", k.Seconds, 0.5f, 600.0f)).empty() || !(e = rf.Int("searches", k.Searches, 1, 50)).empty() || !(e = rf.Float("radius", k.Radius, 0.0f, 50.0f)).empty()) return e;
					if (rf.Has("biomes"))
					{
						const Json& b = fo["biomes"];
						if (!b.is_object()) return "economy: farming forage biomes must be an object of biome -> { seed: chance }";
						k.Biomes.clear();
						for (const auto& [biome, table] : b.items())
						{
							if (biome.empty() || !table.is_object()) return "economy: farming forage biomes " + biome + " must be an object of seed -> chance";
							float sum = 0.0f;
							for (const auto& [seed, c] : table.items())
							{
								if (seed.empty() || !c.is_number() || c.get<float>() <= 0.0f || c.get<float>() > 1.0f) return "economy: farming forage biomes " + biome + " " + seed + " must be a chance over 0 up to 1";
								k.Biomes[biome][seed] = c.get<float>();
								sum += c.get<float>();
							}
							if (sum > 1.0001f) return "economy: farming forage biomes " + biome + ": the chances sum over 1";
						}
					}
					if (!(e = rf.Unknown()).empty()) return e;
				}
				if (r.Has("offset"))
				{
					const Json& o = (*p)["offset"];
					if (!o.is_array() || o.size() != 2 || !o[0].is_number() || !o[1].is_number()) return "economy: farming offset must be [x, z]";
					x.Offset = { o[0].get<float>(), o[1].get<float>() };
				}
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("crops"); p != section->end())
			{
				if (!p->is_array()) return "economy: crops must be a list";
				std::map<std::string, CropDef> added;
				for (const Json& o : *p)
				{
					CropDef c;
					if (!(e = ReadCrop(o, c)).empty()) return e;
					if (added.count(c.Id)) return "economy: crop " + c.Id + " twice";
					added[c.Id] = c;
				}
				for (auto& [id, c] : added) rules.Crops[id] = c;
			}
			if (const auto p = section->find("logistics"); p != section->end())
			{
				if (!p->is_object()) return "economy: logistics must be an object";
				LogisticsRules& x = rules.Logistics;
				x = LogisticsRules();
				Reader r{ *p, "logistics", {} };
				if (!(e = r.Float("perBagSlot", x.PerBagSlot, 0.0f, 100.0f)).empty() || !(e = r.Float("priority", x.Priority, 0.0f, 100.0f)).empty()
					|| !(e = r.Int("haulAt", x.HaulAt, 1, 1000)).empty() || !(e = r.Text("fieldStore", x.FieldStore)).empty()
					|| !(e = r.Float("keepBestBelow", x.KeepBestBelow, 0.0f, 1e7f)).empty() || !(e = r.Int("foodStoreAt", x.FoodStoreAt, 0, 100000)).empty()
					|| !(e = r.Int("foodStoresPer", x.FoodStoresPer, 1, 1000)).empty() || !(e = r.Float("spoilMemory", x.SpoilMemory, 1.0f, 1e7f)).empty()) return e;
				if (r.Has("stores"))
				{
					const Json& s = (*p)["stores"];
					if (!s.is_object()) return "economy: logistics stores must be an object of kind -> store";
					x.Stores.clear();
					for (const auto& [name, o] : s.items())
					{
						StoreKind k;
						if (!(e = ReadStore(o, name, k)).empty()) return e;
						x.Stores[name] = k;
					}
				}
				if (r.Has("campReserve"))   // T255
				{
					const Json& c = (*p)["campReserve"];
					if (!c.is_object()) return "economy: logistics campReserve must be an object of item -> units";
					for (const auto& [item, n] : c.items())
					{
						if (!n.is_number_integer() || n.get<int>() < 0 || n.get<int>() > 10000) return "economy: logistics campReserve " + item + " must be a whole number from 0 to 10000";
						x.CampReserve[item] = n.get<int>();
					}
				}
				if (!x.Stores.count("main")) x.Stores["main"] = StoreKind();
				if (!x.FieldStore.empty() && !x.Stores.count(x.FieldStore)) return "economy: logistics fieldStore " + x.FieldStore + " is not a kind of store";
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("construction"); p != section->end())
			{
				if (!p->is_object()) return "economy: construction must be an object";
				ConstructionRules& x = rules.Construction;
				x = ConstructionRules();
				Reader r{ *p, "construction", {} };
				if (!(e = r.Int("maxSites", x.MaxSites, 1, 50)).empty() || !(e = r.Int("membersPerSite", x.MembersPerSite, 0, 1000)).empty()
					|| !(e = r.Float("ageSeconds", x.AgeSeconds, 1.0f, 1e6f)).empty() || !(e = r.Float("ageMax", x.AgeMax, 0.0f, 100.0f)).empty()) return e;
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("forestry"); p != section->end())
			{
				if (!p->is_object()) return "economy: forestry must be an object";
				ForestryRules& x = rules.Forestry;
				x = ForestryRules();
				Reader r{ *p, "forestry", {} };
				if (!(e = r.Float("reach", x.Reach, 0.0f, 2000.0f)).empty() || !(e = r.Int("want", x.Want, 0, 1000)).empty() || !(e = r.Int("batch", x.Batch, 1, 100)).empty()
					|| !(e = r.Float("every", x.Every, 1.0f, 1e6f)).empty() || !(e = r.Float("foodDays", x.FoodDays, 0.0f, 365.0f)).empty()) return e;
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("quarry"); p != section->end())   // D0 (Quarrying.h)
			{
				if (!p->is_object()) return "economy: quarry must be an object";
				QuarryRules& x = rules.Quarry;
				x = QuarryRules();
				Reader r{ *p, "quarry", {} };
				if (!(e = r.Float("reach", x.Reach, 0.0f, 2000.0f)).empty() || !(e = r.Int("want", x.Want, 0, 1000)).empty() || !(e = r.Int("batch", x.Batch, 1, 100)).empty()
					|| !(e = r.Float("every", x.Every, 1.0f, 1e6f)).empty()) return e;
				if (!(e = r.Unknown()).empty()) return e;
			}
			if (const auto p = section->find("reach"); p != section->end())   // O5 (WorkReach.h)
			{
				if (!p->is_object()) return "economy: reach must be an object";
				ReachRules& x = rules.Reach;
				x = ReachRules();
				x.Max = 90.0f;   // (a reach in the data is on unless it says max 0)
				Reader r{ *p, "reach", {} };
				if (!(e = r.Float("camp", x.Camp, 0.0f, 10000.0f)).empty() || !(e = r.Float("settled", x.Settled, 0.0f, 10000.0f)).empty()
					|| !(e = r.Float("perHome", x.PerHome, 0.0f, 1000.0f)).empty() || !(e = r.Int("homesMax", x.HomesMax, 0, 1000)).empty()
					|| !(e = r.Float("perPathCell", x.PerPathCell, 0.0f, 100.0f)).empty() || !(e = r.Float("pathMax", x.PathMax, 0.0f, 10000.0f)).empty()
					|| !(e = r.Float("max", x.Max, 0.0f, 100000.0f)).empty() || !(e = r.Float("huntBeyond", x.HuntBeyond, 0.0f, 10000.0f)).empty()
					|| !(e = r.Float("gatherBeyond", x.GatherBeyond, 0.0f, 10000.0f)).empty() || !(e = r.Float("gatherBeyondSettled", x.GatherBeyondSettled, 0.0f, 10000.0f)).empty()
					|| !(e = r.Float("perQuality", x.PerQuality, 0.0f, 10000.0f)).empty() || !(e = r.Float("qualityDays", x.QualityDays, 0.01f, 100000.0f)).empty()
					|| !(e = r.Float("perPerson", x.PerPerson, 0.0f, 1000.0f)).empty() || !(e = r.Int("peopleFrom", x.PeopleFrom, 0, 100000)).empty()
					|| !(e = r.Float("peopleMax", x.PeopleMax, 0.0f, 100000.0f)).empty()) return e;
				if (!(e = r.Unknown()).empty()) return e;
			}
		}
		catch (const Json::exception& ex)
		{
			return std::string("economy: a value of the wrong type (") + ex.what() + ")";
		}
		live = rules;
		return {};
	}

	std::string LoadEconomyRulesFile(const std::string& path, EconomyRules& rules)
	{
		std::ifstream f(path, std::ios::binary);
		if (!f) return "cannot open " + path;
		std::stringstream ss;
		ss << f.rdbuf();
		return LoadEconomyRules(ss.str(), rules);
	}

	std::string EconomyRulesToJson(const EconomyRules& r)
	{
		Json p = Json::object(), s = Json::object(), f = Json::object(), c = Json::array(), l = Json::object();
		const ProductionRules& x = r.Production;
		p["depth"] = x.Depth;
		p["maxBatches"] = x.MaxBatches;
		p["seconds"] = Rounded(x.Seconds);
		p["priority"] = Rounded(x.Priority);
		Json stock = Json::object();
		for (const auto& [item, n] : x.Stock) stock[item] = n;
		p["stock"] = stock;
		p["campStations"] = x.CampStations;
		p["upgrade"] = x.Upgrade;
		p["experiment"] = x.Experiment;
		p["containersPerMember"] = Rounded(x.ContainersPerMember);
		p["preserveAbove"] = Rounded(x.PreserveAbove);
		if (x.PreserveDays > 0.0f) p["preserveDays"] = Rounded(x.PreserveDays);   // T358 (only when the data says so)
		if (x.Meals != ProductionRules::MealRules()) p["meals"] = Json{ { "perMember", Rounded(x.Meals.PerMember) }, { "rawSoon", Rounded(x.Meals.RawSoon) } };   // T300
		s["step"] = Rounded(r.Spoilage.Step);
		s["bag"] = Rounded(r.Spoilage.Bag);
		Json seasons = Json::object();
		for (const auto& [season, k] : r.Spoilage.Seasons) seasons[season] = Rounded(k);
		s["seasons"] = seasons;
		const FarmRules& m = r.Farming;
		f["tech"] = m.Tech;
		f["tool"] = m.ToolTag;
		f["plots"] = m.Plots;
		f["columns"] = m.Columns;
		f["spacing"] = Rounded(m.Spacing);
		f["offset"] = Json::array({ Rounded(m.Offset.x), Rounded(m.Offset.y) });
		f["moistureSeconds"] = Rounded(m.MoistureSeconds);
		f["workSeconds"] = Rounded(m.WorkSeconds);
		f["plotsPerTrip"] = m.PlotsPerTrip;
		f["priority"] = Rounded(m.Priority);
		f["fields"] = m.Fields;
		f["membersPerField"] = m.MembersPerField;
		if (m.PlotsPerMember > 0) f["plotsPerMember"] = m.PlotsPerMember;   // T280 (only when the data says so)
		if (m.ZonePlotsMin > 0 || m.ZonePlotsMax > 0) f["zonePlots"] = Json::array({ m.ZonePlotsMin, m.ZonePlotsMax });
		if (m.ClearPriority != FarmRules().ClearPriority) f["clearPriority"] = m.ClearPriority;   // T337 (only when not the default)
		if (m.ClearReach != FarmRules().ClearReach) f["clearReach"] = Rounded(m.ClearReach);
		if (m.FoodDays > 0.0f) f["foodDays"] = Rounded(m.FoodDays);   // T344 (only when the data says so)
		if (m.WildSeedReach > 0.0f) f["wildSeedReach"] = Rounded(m.WildSeedReach);    // T328 (only when the data says so)
		if (m.TransplantNear > 0.0f) f["transplantNear"] = Rounded(m.TransplantNear);   // T335 (only when the data says so)
		if (m.Workers != FarmRules().Workers) f["workers"] = m.Workers;   // (only when not the default)
		if (m.FrostMargin > 0.0f) f["frostMargin"] = Rounded(m.FrostMargin);
		if (m.HarvestRush > 0.0f) f["harvestRush"] = Rounded(m.HarvestRush);
		if (m.CareGain > 0.0f) f["careGain"] = Rounded(m.CareGain);   // T431 (only when the data says so)
		if (m.CareMost > 0.0f) f["careMost"] = Rounded(m.CareMost);
		if (m.CareFade > 0.0f) f["careFade"] = Rounded(m.CareFade);
		if (m.Soil.On)   // (only when the data says so)
		{
			const SoilRules& k = m.Soil;
			f["soil"] = Json{ { "growthPoor", Rounded(k.GrowthPoor) }, { "growthRich", Rounded(k.GrowthRich) }, { "yieldPoor", Rounded(k.YieldPoor) },
				{ "yieldRich", Rounded(k.YieldRich) }, { "recoverSeconds", Rounded(k.RecoverSeconds) }, { "above", Rounded(k.Above) }, { "improve", Rounded(k.Improve) } };
			Json a = Json::object();
			for (const auto& [item, g] : k.Amend) a[item] = Rounded(g);
			f["soil"]["amend"] = a;
		}
		if (m.Forage.On())   // D114 (only when the data says so)
		{
			Json b = Json::object();
			for (const auto& [biome, table] : m.Forage.Biomes) { Json t = Json::object(); for (const auto& [seed, chance] : table) t[seed] = Rounded(chance); b[biome] = t; }
			f["forage"] = Json{ { "seconds", Rounded(m.Forage.Seconds) }, { "searches", m.Forage.Searches }, { "radius", Rounded(m.Forage.Radius) }, { "biomes", b } };
		}
		for (const auto& [id, crop] : r.Crops)
		{
			Json y = Json::object();
			for (const auto& [item, n] : crop.Yield) y[item] = n;
			c.push_back(Json{ { "id", crop.Id }, { "seed", crop.Seed }, { "yield", y }, { "stageSeconds", Rounded(crop.StageSeconds) }, { "sow", crop.Sow } });
			if (!crop.Seasons.empty())   // T280 (only a crop with its own pace)
			{
				Json ss = Json::object();
				for (const auto& [season, k] : crop.Seasons) ss[season] = Rounded(k);
				c.back()["seasons"] = ss;
			}
			if (!crop.Tech.empty()) c.back()["tech"] = crop.Tech;   // T344 (only a crop with its own technology)
			if (crop.Draw != 0.0f) c.back()["draw"] = Rounded(crop.Draw);   // (only a crop that takes from the soil or gives to it)
		}
		Json stores = Json::object();
		for (const auto& [name, k] : r.Logistics.Stores)
			stores[name] = Json{ { "cap", k.Cap }, { "slots", k.Slots }, { "spoilRate", Rounded(k.SpoilRate) }, { "accepts", k.Accepts }, { "haul", k.Haul } };
		l["stores"] = stores;
		l["perBagSlot"] = Rounded(r.Logistics.PerBagSlot);
		l["priority"] = Rounded(r.Logistics.Priority);
		l["haulAt"] = r.Logistics.HaulAt;
		l["fieldStore"] = r.Logistics.FieldStore;
		if (!r.Logistics.CampReserve.empty()) l["campReserve"] = r.Logistics.CampReserve;   // T255
		l["keepBestBelow"] = Rounded(r.Logistics.KeepBestBelow);
		if (r.Logistics.FoodStoreAt > 0)   // T256
		{
			l["foodStoreAt"] = r.Logistics.FoodStoreAt;
			l["foodStoresPer"] = r.Logistics.FoodStoresPer;
			l["spoilMemory"] = Rounded(r.Logistics.SpoilMemory);
		}
		const Json k = { { "maxSites", r.Construction.MaxSites }, { "membersPerSite", r.Construction.MembersPerSite }, { "ageSeconds", Rounded(r.Construction.AgeSeconds) },
			{ "ageMax", Rounded(r.Construction.AgeMax) } };
		const Json w = { { "days", Rounded(r.WinterStock.Days) }, { "from", Rounded(r.WinterStock.From) } };
		Json out{ { "production", p }, { "spoilage", s }, { "winterStock", w }, { "farming", f }, { "crops", c }, { "logistics", l }, { "construction", k } };
		if (r.Reach.On())   // O5 (only when the data has one: without it the dump is as before)
		{
			const ReachRules& rr = r.Reach;
			out["reach"] = Json{ { "camp", Rounded(rr.Camp) }, { "settled", Rounded(rr.Settled) }, { "perHome", Rounded(rr.PerHome) }, { "homesMax", rr.HomesMax },
				{ "perPathCell", Rounded(rr.PerPathCell) }, { "pathMax", Rounded(rr.PathMax) }, { "max", Rounded(rr.Max) }, { "huntBeyond", Rounded(rr.HuntBeyond) } };
			if (rr.GatherBeyond > 0.0f) out["reach"]["gatherBeyond"] = Rounded(rr.GatherBeyond);   // UNI-3 (only when the data says so)
			if (rr.GatherBeyondSettled >= 0.0f) out["reach"]["gatherBeyondSettled"] = Rounded(rr.GatherBeyondSettled);
			if (rr.PerQuality > 0.0f) { out["reach"]["perQuality"] = Rounded(rr.PerQuality); out["reach"]["qualityDays"] = Rounded(rr.QualityDays); }
			if (rr.PerPerson > 0.0f) { out["reach"]["perPerson"] = Rounded(rr.PerPerson); out["reach"]["peopleFrom"] = rr.PeopleFrom; out["reach"]["peopleMax"] = Rounded(rr.PeopleMax); }
		}
		if (r.Forestry.Reach > 0.0f)   // (only when it is on)
			out["forestry"] = Json{ { "reach", Rounded(r.Forestry.Reach) }, { "want", r.Forestry.Want }, { "batch", r.Forestry.Batch }, { "every", Rounded(r.Forestry.Every) }, { "foodDays", Rounded(r.Forestry.FoodDays) } };
		if (r.Quarry.Reach > 0.0f)   // D0 (only when it is on)
			out["quarry"] = Json{ { "reach", Rounded(r.Quarry.Reach) }, { "want", r.Quarry.Want }, { "batch", r.Quarry.Batch }, { "every", Rounded(r.Quarry.Every) } };
		return out.dump();
	}

	float WinterStockDays(const EconomyRules& rules, const SeasonClock& clock, double now, const ItemDef& food, float storeRate)
	{
		const WinterStockRules& w = rules.WinterStock;
		if (w.Days <= 0.0f || !(clock.SeasonSeconds > 0.0f)) return 0.0f;
		const Season season = clock.At(now);
		const Season next = static_cast<Season>((static_cast<int>(season) + 1) % 4);
		const float p = clock.Progress(now);
		const float length = clock.SeasonSeconds;
		auto cold = [&](Season s)
		{
			const auto f = rules.Spoilage.Seasons.find(SeasonClock::Name(s));
			return f != rules.Spoilage.Seasons.end() ? f->second : 1.0f;
		};
		// in the lean season itself nothing is to be found: gathering for the reserve only sent people to empty bushes in the snow
		if (SeasonClock::GrowthRate(season) <= 0.0f || SeasonClock::GrowthRate(next) > 0.0f || p < w.From) return 0.0f;
		const float rate = std::max(0.0f, storeRate);
		const float ageing = (1.0f - p) * length * rate * cold(season) + length * rate * cold(next);   // what a fresh unit ages until growth returns
		if (food.Perishable() && food.ShelfLife <= ageing) return 0.0f;   // (it would go off before spring: laid by, it is lost)
		return w.Days;
	}

	float WinterReserveDays(const EconomyRules& rules, const SeasonClock& clock, double now)
	{
		const WinterStockRules& w = rules.WinterStock;
		if (w.Days <= 0.0f || !(clock.SeasonSeconds > 0.0f)) return 0.0f;
		const Season season = clock.At(now);
		const float p = clock.Progress(now);
		if (SeasonClock::GrowthRate(season) <= 0.0f) return w.Days * (1.0f - p);   // in the lean season: what is left of it
		const Season next = static_cast<Season>((static_cast<int>(season) + 1) % 4);
		return SeasonClock::GrowthRate(next) <= 0.0f && p >= w.From ? w.Days : 0.0f;
	}

	std::string CheckEconomy(const EconomyRules& rules, const ItemLibrary& items)
	{
		std::string out;
		auto problem = [&](const std::string& p) { out += (out.empty() ? "" : "; ") + p; };
		for (const auto& [item, n] : rules.Production.Stock)
			if (!items.Find(item)) problem("economy: production stock names an unknown item " + item);
		for (const auto& [id, c] : rules.Crops)
		{
			if (!items.Find(c.Seed)) problem("economy: crop " + id + " is sown with an unknown item " + c.Seed);
			for (const auto& [item, n] : c.Yield) if (!items.Find(item)) problem("economy: crop " + id + " yields an unknown item " + item);
		}
		for (const auto& [item, gain] : rules.Farming.Soil.Amend)
			if (!items.Find(item)) problem("economy: farming soil is amended with an unknown item " + item);
		return out;
	}

	float TradeTarget(const TradeLedger& ledger, const std::string& item, float own)
	{
		float out = own;
		if (const auto r = ledger.Relied.find(item); r != ledger.Relied.end()) out *= 1.0f - std::clamp(r->second, 0.0f, 1.0f);
		if (const auto e = ledger.Export.find(item); e != ledger.Export.end()) out += std::max(e->second, 0.0f);
		if (const auto s = ledger.SelfSupply.find(item); s != ledger.SelfSupply.end()) out += std::max(s->second, 0.0f);
		return out;
	}

	// ------------------------------------------------------------------ the saved state
	std::string EconomyState::ToJson() const
	{
		Json j = Json::object();
		j["fields"] = Json::parse(FieldsToJson(Fields));
		Json piles = Json::array();
		for (const Stockpile& p : Stockpiles)
			piles.push_back(Json{ { "name", p.Name }, { "kind", p.Kind }, { "pos", Json::array({ p.Pos.x, p.Pos.y }) }, { "store", Json::parse(p.Store.ToJson()) } });
		j["stockpiles"] = piles;
		j["spoilTimer"] = SpoilTimer;
		auto counts = [](const std::map<std::string, int>& m) { Json o = Json::object(); for (const auto& [k, n] : m) o[k] = n; return o; };
		j["spoiled"] = counts(Spoiled);
		j["made"] = counts(Made);
		j["harvested"] = counts(Harvested);
		j["hauled"] = Hauled;
		j["ruined"] = Ruined;
		j["dayStart"] = DayStart;
		j["foodToday"] = FoodToday;
		j["foodYesterday"] = FoodYesterday;
		if (!Brought.empty()) j["brought"] = counts(Brought);
		if (!BroughtBy.empty())
		{
			Json by = Json::object();
			for (const auto& [id, m] : BroughtBy) by[id] = counts(m);
			j["broughtBy"] = by;
		}
		if (!Pantries.empty())
		{
			Json pantries = Json::object();
			for (const auto& [id, inv] : Pantries) pantries[id] = Json::parse(inv.ToJson());
			j["pantries"] = pantries;
		}
		if (!Trade.Empty())
		{
			auto floats = [](const std::map<std::string, float>& m) { Json o = Json::object(); for (const auto& [k, v] : m) o[k] = v; return o; };
			auto flows = [](const std::map<std::string, TradeFlow>& m)
			{
				Json o = Json::object();
				for (const auto& [k, f] : m) o[k] = Json::array({ f.Units, f.Deals, f.Last, f.Partner });
				return o;
			};
			j["trade"] = { { "export", floats(Trade.Export) }, { "relied", floats(Trade.Relied) }, { "selfSupply", floats(Trade.SelfSupply) },
				{ "in", flows(Trade.In) }, { "out", flows(Trade.Out) }, { "lost", counts(Trade.Lost) }, { "contracts", Trade.Contracts } };
		}
		return j.dump();
	}

	bool EconomyState::FromJson(const std::string& json)
	{
		const Json j = Json::parse(json, nullptr, false);
		if (j.is_discarded() || !j.is_object()) return false;
		EconomyState s;
		try
		{
			if (j.contains("fields") && !FieldsFromJson(j["fields"].dump(), s.Fields)) return false;
			if (j.contains("stockpiles"))
			{
				if (!j["stockpiles"].is_array()) return false;
				for (const Json& o : j["stockpiles"])
				{
					if (!o.is_object() || !o.contains("pos") || !o["pos"].is_array() || o["pos"].size() != 2 || !o.contains("store")) return false;
					Stockpile p;
					p.Name = o.value("name", std::string());
					p.Kind = o.value("kind", std::string("stockpile"));
					p.Pos = { o["pos"][0].get<float>(), o["pos"][1].get<float>() };
					if (p.Name.empty() || !p.Store.FromJson(o["store"].dump())) return false;
					s.Stockpiles.push_back(std::move(p));
				}
			}
			if (j.contains("pantries"))
			{
				if (!j["pantries"].is_object()) return false;
				for (const auto& [id, o] : j["pantries"].items())
				{
					Inventory inv(12, 0.0f);
					if (!inv.FromJson(o.dump())) return false;
					s.Pantries[id] = std::move(inv);
				}
			}
			auto counts = [&](const char* key, std::map<std::string, int>& m)
			{
				if (!j.contains(key)) return true;
				if (!j[key].is_object()) return false;
				for (const auto& [k, n] : j[key].items()) { if (!n.is_number_integer()) return false; m[k] = n.get<int>(); }
				return true;
			};
			if (!counts("spoiled", s.Spoiled) || !counts("made", s.Made) || !counts("harvested", s.Harvested) || !counts("brought", s.Brought)) return false;
			if (j.contains("broughtBy"))
			{
				if (!j["broughtBy"].is_object()) return false;
				for (const auto& [id, o] : j["broughtBy"].items())
				{
					if (!o.is_object()) return false;
					for (const auto& [k, n] : o.items()) { if (!n.is_number_integer()) return false; s.BroughtBy[id][k] = n.get<int>(); }
				}
			}
			s.SpoilTimer = j.value("spoilTimer", 0.0f);
			s.Hauled = j.value("hauled", 0);
			s.Ruined = j.value("ruined", 0);
			s.DayStart = j.value("dayStart", 0.0);
			s.FoodToday = j.value("foodToday", 0);
			s.FoodYesterday = j.value("foodYesterday", 0);
			if (j.contains("trade"))
			{
				const Json& t = j["trade"];
				if (!t.is_object()) return false;
				auto floats = [&](const char* key, std::map<std::string, float>& m)
				{
					if (!t.contains(key)) return true;
					if (!t[key].is_object()) return false;
					for (const auto& [k, v] : t[key].items()) { if (!v.is_number()) return false; m[k] = v.get<float>(); }
					return true;
				};
				auto flows = [&](const char* key, std::map<std::string, TradeFlow>& m)
				{
					if (!t.contains(key)) return true;
					if (!t[key].is_object()) return false;
					for (const auto& [k, v] : t[key].items())
					{
						if (!v.is_array() || v.size() != 4) return false;
						m[k] = { v[0].get<int>(), v[1].get<int>(), v[2].get<double>(), v[3].get<int>() };
					}
					return true;
				};
				if (!floats("export", s.Trade.Export) || !floats("relied", s.Trade.Relied) || !floats("selfSupply", s.Trade.SelfSupply)
					|| !flows("in", s.Trade.In) || !flows("out", s.Trade.Out)) return false;
				if (t.contains("lost"))
				{
					if (!t["lost"].is_object()) return false;
					for (const auto& [k, n] : t["lost"].items()) { if (!n.is_number_integer()) return false; s.Trade.Lost[k] = n.get<int>(); }
				}
				s.Trade.Contracts = t.value("contracts", 0);
			}
		}
		catch (const Json::exception&)
		{
			return false;
		}
		*this = std::move(s);
		return true;
	}
}
