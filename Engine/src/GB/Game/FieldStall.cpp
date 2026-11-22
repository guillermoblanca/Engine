// T369: why a farm zone the player painted is stopped now (FarmZones::StallOf, FieldStall.h). Only reads the tribe: nothing here changes the
// simulation, so a run is the same with it or without it.
#include "GB/Game/FarmZones.h"
#include "GB/Game/TechVerbs.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/WorkPriorities.h"

namespace GB
{
	// The reasons, in the order of the work: who may farm at all, then the tilling, the sowing, the watering and the harvest. The first that
	// holds is the zone's (one at a time: the player fixes it and the next one, if any, shows).
	//   tech         the clan does not know how to till (the field's verb of the tree; FarmZones::Paint refuses a new zone then)
	//   nobody       no living member knows the field's technology (Tribe::CanFarm: each one learns it on its own)
	//   table        every one who can farm has the job (till, sow, tend, harvest) or the category "field" at "-" in the work table (T306)
	//   winter       plots to till in the winter (nothing is tilled until the spring)
	//   hoe          plots to till and no hoe (FarmRules::ToolTag) in the store nor in any bag
	//   hoe_carried  the only hoes are in the bags of people who do not till
	//   crop_tech    the zone's crop has a technology of its own the clan does not know (T344)
	//   seed         no seed of the zone's crop in the store
	//   no_crop      a zone in auto (or "any") and no crop the clan knows has seed in the store
	//   season       every plot is tilled and it is not the season to sow its crop (or, in auto, any crop with seed)
	//   late         T398: it is the season, but sown now its crop (in auto: any crop with seed) would not ripen before the winter
	std::optional<FieldStall> FarmZones::StallOf(const Tribe& tribe, const Field& field) const
	{
		const Zone* z = Of(field.Name);
		if (!z) return std::nullopt;   // (a field of the clan's own: the AI's, never stopped by a reason of the player's)
		const FarmRules& f = tribe.Config.Econ.Farming;
		const EconomyRules& econ = tribe.Config.Econ;
		const Season season = tribe.CurrentSeason();
		const std::set<size_t>* wait = Blocked(field.Name);   // (plots waiting to be cleared: their own text, Clearing)
		int grass = 0, dug = 0;
		for (size_t i = 0; i < field.Plots.size(); ++i)
		{
			if (field.Plots[i].State == "grass" && !(wait && wait->count(i))) ++grass;
			if (field.Plots[i].State == "dug") ++dug;
		}
		const bool till = Works(field, "till") && grass > 0;
		const bool sow = Works(field, "sow") && dug > 0;
		const bool sowing = Works(field, "sow") && z->Plan == "sow" && grass + dug > 0;   // something is still to be sown here
		const bool tend = Works(field, "tend") && !field.Dry(1).empty();
		const bool harvest = Works(field, "harvest") && field.Count("grown") > 0;
		if (!till && !sowing && !tend && !harvest) return std::nullopt;   // (nothing to do now: growing, or resting)
		auto stall = [&](const char* code, const std::string& arg, const std::string& text) { return FieldStall{ field.Name, code, arg, text }; };

		// who: the clan knows how, someone knows the field's technology
		if (const std::string why = TechVerbs::WhyNot(tribe, "farm", "till"); !why.empty() && (till || sowing)) return stall("tech", f.Tech, "the clan " + why);
		std::vector<const TribeMember*> farmers;
		for (const TribeMember& m : tribe.Members())
			if (!m.Dead && m.Body && !m.Player && tribe.CanFarm(m)) farmers.push_back(&m);
		if (farmers.empty()) return stall("nobody", f.Tech, "nobody in the clan knows " + (f.Tech.empty() ? std::string("how to farm") : f.Tech));
		// the work table: someone who can farm takes the job (a person with no table decides as the clans of the AI: it takes any)
		const WorkPriorities& table = tribe.WorkTable();
		auto takes = [&](const TribeMember& m, const std::string& job) { return !table.Rules(m) || table.Number(tribe, m.Name, job) != WorkPriorities::kOff; };
		auto nobodyTakes = [&](const std::string& job)
		{
			for (const TribeMember* m : farmers) if (takes(*m, job)) return false;
			return true;
		};
		auto offInTable = [&](const std::string& job) { return stall("table", job, "nobody who can farm has field (" + job + ") in their work table"); };

		if (till)
		{
			if (season == Season::Winter) return stall("winter", "", "it is winter: no plot is tilled until the spring");
			if (nobodyTakes("till")) return offInTable("till");
			if (!f.ToolTag.empty() && tribe.Items())
			{
				const ItemLibrary& items = *tribe.Items();
				bool anyHoe = tribe.Store().CountTagged(items, f.ToolTag) > 0, tillerHoe = anyHoe;
				for (const TribeMember& m : tribe.Members())
				{
					if (m.Dead || !m.Body || m.Body->Bag().CountTagged(items, f.ToolTag) <= 0) continue;
					anyHoe = true;
					if (!m.Player && tribe.CanFarm(m) && takes(m, "till")) tillerHoe = true;
				}
				if (!anyHoe) return stall("hoe", f.ToolTag, "no hoe in the store to till (" + f.ToolTag + ")");
				if (!tillerHoe) return stall("hoe_carried", f.ToolTag, "the only hoes are carried by people who do not till");
			}
		}
		if (sowing && CropFor(tribe, field).empty())
		{
			const bool waiting = dug > 0 && !till;   // (every plot left is tilled: the season is what stops it now)
			if (!z->Auto && !z->Crop.empty())
			{
				const auto c = econ.Crops.find(z->Crop);
				if (c == econ.Crops.end() || !Knows(tribe, z->Crop)) return stall("crop_tech", z->Crop, "the clan does not know how to grow " + z->Crop);
				if (tribe.Store().Count(c->second.Seed) <= 0) return stall("seed", z->Crop, "no " + z->Crop + " seed in the store (" + c->second.Seed + ")");
				if (waiting && !c->second.SowsIn(season)) return stall("season", z->Crop, "it is not the season to sow " + z->Crop);
				if (waiting && !RipensInTime(tribe, c->second)) return stall("late", z->Crop, "too late to sow " + z->Crop + ": it would not ripen before the winter");   // T398
			}
			else
			{
				bool seed = false, inSeason = false;
				for (const auto& [id, crop] : econ.Crops)
					if (Knows(tribe, id) && tribe.Store().Count(crop.Seed) > 0)
					{
						seed = true;
						inSeason = inSeason || crop.SowsIn(season);
					}
				if (!seed) return stall("no_crop", "", "no seed in the store of any crop the clan can grow");
				if (waiting && inSeason) return stall("late", "", "too late to sow any crop the clan has seed of: none would ripen before the winter");   // T398
				if (waiting) return stall("season", "", "it is not the season to sow any crop the clan has seed of");
			}
		}
		if (sow && nobodyTakes("sow")) return offInTable("sow");
		if (tend && nobodyTakes("tend")) return offInTable("tend");
		if (harvest && nobodyTakes("harvest")) return offInTable("harvest");
		return std::nullopt;
	}

	std::vector<FieldStall> FarmZones::Stalls(const Tribe& tribe) const
	{
		std::vector<FieldStall> out;
		if (m_Zones.empty()) return out;   // (the clans of the AI and GBSim: nothing to look at)
		for (const Field& field : tribe.Economy().Fields)
			if (std::optional<FieldStall> s = StallOf(tribe, field)) out.push_back(std::move(*s));
		return out;
	}
}
