#pragma once
// T369 (HOGARES_Y_SABER.md B4; MODO_COLONIA.md §4.4): why a farm zone the player painted is stopped now. FarmZones::Stalls (FieldStall.cpp)
// fills these from the clan's state; the alerts (WorldAlerts.h, kind "field") and `game zone` / `game zones` show them. Only the player's zones
// have them: a clan of the AI (and GBSim) never has one. Plain data (no includes), so the alerts can carry it.
#include <string>

namespace GB
{
	struct FieldStall
	{
		std::string Zone;   // the field's name ("zone 1")
		std::string Code;   // what stops it (FieldStall.cpp lists them): "tech", "crop_tech", "nobody", "table", "hoe", "hoe_carried", "winter", "seed", "season", "late", "no_crop"
		std::string Arg;    // what the reason names: a crop, a technology or a job ("" = nothing)
		std::string Text;   // in English: "no barley seed in the store" (the commands' answers and the alerts' Text)
		bool operator==(const FieldStall&) const = default;
	};
}
