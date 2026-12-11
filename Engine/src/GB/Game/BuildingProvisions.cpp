// D90 B1 (T370): what a building gives, as data. See BuildingProvisions.h.
#include "GB/Game/BuildingProvisions.h"
#include <algorithm>
#include <cstdio>
#include <iterator>

namespace GB
{
	namespace
	{
		// the order a sheet shows them in: what a family feels first, then the clan's store, then the rest
		const char* const kOrder[] = { "beds", "rest", "warmth", "warmthNear", "foodCap", "storeCap", "keep", "store", "station", "dining", "defense", "healing",
			"culture", "trade", "well", "provides", "supersedes" };

		int Rank(const std::string& id)
		{
			for (size_t i = 0; i < std::size(kOrder); ++i) if (id == kOrder[i]) return static_cast<int>(i);
			return static_cast<int>(std::size(kOrder));
		}

		// a provision that only says "it has it" (its number is always 1): one per What, never added up
		bool Presence(const std::string& id) { return id == "store" || id == "station" || id == "dining" || id == "well" || id == "supersedes"; }

		void Sort(Provisions& list)
		{
			std::stable_sort(list.begin(), list.end(), [](const Provision& a, const Provision& b)
			{
				const int ra = Rank(a.Id), rb = Rank(b.Id);
				return ra != rb ? ra < rb : a.What < b.What;
			});
		}

		Provision* Find(Provisions& list, const std::string& id, const std::string& what)
		{
			for (Provision& p : list) if (p.Id == id && p.What == what) return &p;
			return nullptr;
		}
		const Provision* Find(const Provisions& list, const std::string& id, const std::string& what)
		{
			for (const Provision& p : list) if (p.Id == id && p.What == what) return &p;
			return nullptr;
		}

		std::string Number(float v)
		{
			char b[32];
			if (v == static_cast<float>(static_cast<int>(v))) std::snprintf(b, sizeof b, "%d", static_cast<int>(v));
			else std::snprintf(b, sizeof b, "%.2f", static_cast<double>(v));
			return b;
		}
	}

	Provisions ProvisionsOf(const BuildingDef& def)
	{
		Provisions out;
		auto add = [&](const char* id, float value, const std::string& what = std::string(), float reach = 0.0f) { out.push_back({ id, value, what, reach }); };
		if (def.Shelter > 0)
		{
			add("beds", static_cast<float>(def.Shelter));
			if (def.Rest > 0.0f) add("rest", def.Rest);
			if (def.Warmth > 0.0f) add("warmth", def.Warmth);
		}
		else if (def.Warmth > 0.0f) add("warmthNear", def.Warmth, std::string(), def.Reach());   // (Tribe: warmth with no beds reaches whoever is near)
		if (def.FoodCap > 0) add("foodCap", static_cast<float>(def.FoodCap));
		if (def.StoreCap > 0) add("storeCap", static_cast<float>(def.StoreCap));
		if (def.Keep < 1.0f) add("keep", def.Keep);
		if (!def.Store.empty()) add("store", 1.0f, def.Store);
		if (!def.Station.empty())
		{
			add("station", 1.0f, def.Station);
			out.back().Workers = def.Workshop.Workers;   // T389: a workshop's station (the sheet says "workshop"; any other, "station")
		}
		if (def.Dining) add("dining", 1.0f);   // T372: its household eats at home (GB/Game/HomeMeals.h)
		if (def.Defense > 0.0f) add("defense", def.Defense);
		if (def.Healing > 0.0f) add("healing", def.Healing, std::string(), def.Reach());
		if (def.Culture > 0.0f) add("culture", def.Culture, std::string(), def.Reach());
		if (def.Trade > 0.0f) add("trade", def.Trade);
		if (def.Well) add("well", 1.0f);
		for (const auto& [need, v] : def.Provides) if (v > 0.0f) add("provides", v, need);
		for (const std::string& old : def.Supersedes) add("supersedes", 1.0f, old);
		Sort(out);
		return out;
	}

	Provisions SumProvisions(const std::vector<Provisions>& parts)
	{
		Provisions out;
		for (const Provisions& part : parts)
			for (const Provision& p : part)
			{
				Provision* have = Find(out, p.Id, p.What);
				if (!have) { out.push_back(p); continue; }
				if (p.Id == "keep") have->Value = std::min(have->Value, p.Value);   // (Tribe: the lowest of the standing buildings counts)
				else if (Presence(p.Id)) { have->Workers = std::max(have->Workers, p.Workers); continue; }   // (T389: a workshop among them makes it one)
				else if (p.Id == "provides") have->Value = std::max(have->Value, p.Value);   // (a need's verb is done at one place: the best one)
				else have->Value += p.Value;
				have->Reach = std::max(have->Reach, p.Reach);
			}
		Sort(out);
		return out;
	}

	Provisions AddedProvisions(const Provisions& from, const Provisions& to)
	{
		Provisions out;
		for (const Provision& p : to)
		{
			if (p.Id == "supersedes") continue;   // (what the planner stops raising is no gain for the house it is added to)
			const Provision* was = Find(from, p.Id, p.What);
			if (!was) { out.push_back(p); continue; }
			if (Presence(p.Id)) continue;
			if (p.Id == "keep") { if (p.Value < was->Value - 1e-4f) out.push_back(p); continue; }   // (better only when the food keeps longer)
			if (p.Value > was->Value + 1e-4f) { Provision more = p; more.Value = p.Value - was->Value; out.push_back(more); }
		}
		return out;
	}

	bool SizedBuilding(const std::map<std::string, BuildingDef>& defs, const YardRules& rules, const std::string& host, const std::string& size, BuildingDef& out)
	{
		const auto line = rules.Sizes.find(host);
		const auto base = defs.find(host);
		if (line == rules.Sizes.end() || base == defs.end()) return false;
		for (size_t i = 0; i < line->second.size(); ++i)
		{
			const YardSize& z = line->second[i];
			if (z.Id != size) continue;
			if (!z.Building.empty())
			{
				const auto other = defs.find(z.Building);
				if (other == defs.end()) return false;
				out = other->second;
				return true;
			}
			out = base->second;
			if (i == 0) return true;   // (the first size is the building as its data has it)
			// the values a size puts in place of the host's (a negative one keeps the host's), as HouseModules derives it
			if (z.Shelter >= 0) out.Shelter = z.Shelter;
			if (z.Rest >= 0.0f) out.Rest = z.Rest;
			if (z.Warmth >= 0.0f) out.Warmth = z.Warmth;
			if (z.StoreCap >= 0) out.StoreCap = z.StoreCap;
			if (z.FoodCap >= 0) out.FoodCap = z.FoodCap;
			if (z.Footprint.x > 0.0f && z.Footprint.y > 0.0f) out.Footprint = z.Footprint;
			if (z.MaxModules > 0 && out.Yard.Any()) out.Yard.MaxModules = z.MaxModules;
			return true;
		}
		return false;
	}

	std::string ProvisionsText(const Provisions& list, bool added)
	{
		std::string s;
		for (const Provision& p : list)
		{
			std::string line = p.Id == "dining" ? std::string("eats at home") : p.Id;   // T372
			if (!p.What.empty()) line += " " + p.What;
			if (p.Id == "keep") line += " x" + Number(p.Value);
			else if (!Presence(p.Id)) line += std::string(" ") + (added ? "+" : "") + Number(p.Value);
			if (p.Reach > 0.0f) line += " within " + Number(static_cast<float>(static_cast<int>(p.Reach + 0.5f))) + " m";
			s += (s.empty() ? "" : ", ") + line;
		}
		return s.empty() ? std::string("nothing") : s;
	}
}
