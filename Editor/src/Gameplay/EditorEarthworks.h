#pragma once
// The command of the works on the ground of the player's clan (GB/Game/Earthworks.h):
//   game works                                              every work of the clan and how far it is
//   game works level poly <x0> <z0> <x1> <z1> <x2> <z2> ... [height <m>|mean] [edge <m>] [grass]
//                                                           levels the ground inside to that height (mean: the mean of the ground under it),
//                                                           blending its edge over `edge` m (2); `grass`: the grass grows back when it is done
//   game works clear poly ...                               clears what stands inside and cuts the grass
//   game works forest poly ... [spacing <m>]                plants saplings inside, `spacing` m apart (5)
//   game works check <kind> poly ...                        what it would be (area, ground, to dig and fill, to clear), changing nothing
//   game works <id>                                         a work's report
//   game works <id> height <m>                              a level's height
//   game works <id> remove                                  the work goes (the ground stays as it is)
// The colony's Works tab (ColonyZones.cpp) only queues these.
#include "../Commands.h"
#include <string>
#include <vector>

namespace GB { class Tribe; }

namespace GB::Editor
{
	// `a`: the words after "works"; `t` the player's clan's tribe (nullptr: none).
	CommandResult EarthworksCommand(Tribe* t, const std::vector<std::string>& a);
}
