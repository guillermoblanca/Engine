// T335: a clan moves a berry bush by its camp when it has none near (see BushKeeper.h).
#include "GB/Game/BushKeeper.h"
#include "GB/Game/TechVerbs.h"
#include "GB/Game/Transplant.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/FarmZones.h"
#include "GB/Gameplay/Techs.h"
#include <cmath>
#include <cstdio>
#include <set>

namespace GB
{
	std::string BushKeeper::Pick(const TribeContext& ctx, glm::vec2& to)
	{
		const float near = ctx.Config.Econ.Farming.TransplantNear;
		if (near <= 0.0f || !ctx.World.Gameplay || !ctx.World.Entities || ctx.Colony.Zones.Player()) return {};
		for (const auto& [who, d] : ctx.Colony.Orders.All()) if (d.Verb == "transplant") return {};   // (one at a time)
		const TechTree* tree = ctx.Knowledge.Techs();
		if (!tree) return {};
		// the kinds it may move: food, with a transplant whose verb the tree names and the clan knows
		std::set<std::string> kinds;
		for (const auto& [id, def] : ctx.Defs)
			if (!def.Transplant.Item.empty() && ctx.Do.IsFood(def.Item) && !tree->ForVerb(def.Transplant.Verb).empty() && ctx.ColonyDo->TechKnows(def.Transplant.Verb)) kinds.insert(id);
		if (kinds.empty()) return {};
		// none near the camp on the clan's map, and the nearest farther one on its home ground
		const glm::vec2 camp = ctx.Config.Economy.Camp;
		const float home = ctx.Config.Exploration.HomeRadius + ctx.Config.Exploration.HomeFalloff;
		std::string node;
		float best = 0.0f;
		for (const auto& [name, e] : ctx.ClanMemory.All())
		{
			if (!kinds.count(e.Kind) || !ctx.World.Gameplay->Find(name)) continue;   // (T333: a node gone from the world is no bush by the camp)
			const float d = glm::distance(e.Pos, camp);
			if (d <= near) return {};
			if (d > home || ctx.Claims.All().count(name)) continue;
			if (!ctx.ColonyDo->TransplantHeld(name, e.Pos).empty()) continue;   // T333: another clan moves it, or it grows on another clan's land
			if (node.empty() || d < best) { node = name; best = d; }   // (name order breaks a tie)
		}
		if (node.empty()) return {};
		// a member that may go, to try the spots with (Transplant::Assign then picks the nearest free one)
		const TribeMember* who = nullptr;
		for (const TribeMember& m : ctx.Members) if (!m.Dead && m.Body && !m.Player) { who = &m; break; }
		if (!who) return {};
		for (int ring = 0; ring < kRings; ++ring)
		{
			const float r = near * (0.4f + 0.2f * static_cast<float>(ring));
			for (int k = 0; k < kBearings; ++k)
			{
				const float a = 0.5f + 6.2831853f * static_cast<float>(k) / static_cast<float>(kBearings);
				const glm::vec2 spot = camp + glm::vec2(std::cos(a), std::sin(a)) * r;
				// T366: nor to a spot on the land another clan holds (a camp by the border: its bush there would be picked as theft)
				if (ctx.ColonyDo->TransplantWhyNot(*who, node, spot).empty() && ctx.ColonyDo->TransplantHeld(std::string(), spot).empty()) { to = spot; return node; }
			}
		}
		return {};
	}

	void BushKeeper::Post(Tribe& tribe)
	{
		TribeContext ctx = tribe.Context();
		glm::vec2 to(0.0f);
		const std::string node = Pick(ctx, to);
		if (node.empty()) return;
		char where[64];
		std::snprintf(where, sizeof where, " to %.1f %.1f", static_cast<double>(to.x), static_cast<double>(to.y));
		const ColonyOrders::Reply r = Transplant::Assign(tribe, node + where);
		if (r.Ok) ctx.Do.TellClan("moves " + node + where + ": it has no berries by the camp");
	}
}
