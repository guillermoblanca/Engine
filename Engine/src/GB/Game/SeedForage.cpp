// D114: looking for wild seed on the ground (see SeedForage.h).
#include "GB/Game/SeedForage.h"
#include "GB/Game/Earthworks.h"
#include "GB/Game/Tribe.h"
#include "GB/Game/TribeContext.h"
#include "GB/Game/WorkReach.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace GB
{
	namespace
	{
		constexpr int kMostFails = 3;   // searches in a row whose spot it could not reach: what it found goes home, or the order is cut

		std::string Fixed1(float v)
		{
			char b[32];
			std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v));
			return b;
		}
		uint32_t Mix(uint32_t h)
		{
			h ^= h >> 16; h *= 0x7FEB352Du;
			h ^= h >> 15; h *= 0x846CA68Bu;
			h ^= h >> 16;
			return h;
		}
		float Unit(uint32_t h) { return static_cast<float>(h >> 8) / 16777216.0f; }

		// where the k-th search of `searches` is: the place first, then out on a golden-angle spiral to `radius`
		glm::vec2 SearchSpot(const glm::vec2& centre, int k, int searches, float radius)
		{
			if (k <= 0 || radius <= 0.0f) return centre;
			const float r = radius * std::sqrt(static_cast<float>(k) / static_cast<float>(std::max(1, searches - 1)));
			const float a = 2.3999632f * static_cast<float>(k);
			return centre + std::min(r, radius) * glm::vec2(std::cos(a), std::sin(a));
		}
	}

	uint32_t SeedForage::SearchHash(const std::string& member, double since, int search)
	{
		uint32_t h = 2166136261u;
		for (const char c : member) { h ^= static_cast<uint8_t>(c); h *= 16777619u; }
		const uint64_t t = static_cast<uint64_t>(std::llround(std::max(0.0, since) * 60.0));   // (the tick it began on)
		h = Mix(h ^ static_cast<uint32_t>(t) ^ Mix(static_cast<uint32_t>(t >> 32) + 0x9E3779B9u));
		return Mix(h ^ (static_cast<uint32_t>(search) * 0x85EBCA6Bu + 0x27D4EB2Fu));
	}

	std::string SeedForage::Roll(const ForageRules& rules, const std::string& biome, uint32_t h)
	{
		auto table = rules.Biomes.find(biome);
		if (table == rules.Biomes.end()) table = rules.Biomes.find("default");
		if (table == rules.Biomes.end()) return {};
		const float u = Unit(h);
		float sum = 0.0f;
		for (const auto& [seed, chance] : table->second)
		{
			sum += chance;
			if (u < sum) return seed;
		}
		return {};
	}

	std::string SeedForage::Describe(const ColonyMandate& d) { return "look for seeds at " + Fixed1(d.At.x) + ", " + Fixed1(d.At.y); }

	std::string SeedForage::Prepare(TribeContext& ctx, TribeMember& m, const std::vector<std::string>& args, ColonyMandate& d)
	{
		if (!ctx.Config.Econ.Farming.Forage.On()) return "nobody knows where wild seed grows (no forage in the data: economy.farming.forage)";
		char* end = nullptr;
		if (args.size() < 2) return "usage: forage <x> <z>";
		const float x = std::strtof(args[0].c_str(), &end);
		const bool okx = end && *end == '\0';
		const float z = std::strtof(args[1].c_str(), &end);
		if (!okx || !end || *end != '\0') return "usage: forage <x> <z>";
		d.At = { x, z };
		d.Waits = 0;
		if (ctx.Reach)   // O5: the work is within the reach
			if (const std::string why = WorkReach::Why(ctx.Reach->Now(ctx), d.At); !why.empty()) return m.Name + " cannot look for seeds there: " + why;
		if (!m.Body->CanReach(d.At)) return m.Name + " cannot get to " + Fixed1(x) + ", " + Fixed1(z);
		return {};
	}

	SeedForage::Outcome SeedForage::Step(TribeContext& ctx, TribeMember& m, ColonyMandate& d, const std::string& ended, bool failed, std::string& why)
	{
		const ForageRules& rules = ctx.Config.Econ.Farming.Forage;
		Inventory& bag = m.Body->Bag();
		if (ended == kJob)   // a search ended: what it found there, or a spot it never reached
		{
			if (failed) ++d.Fails;
			else
			{
				d.Fails = 0;
				const glm::vec2 here = ctx.Do.Where(m);
				const std::string biome = ctx.Colony.Ground.Biome ? ctx.Colony.Ground.Biome(here.x, here.y) : std::string();
				const std::string seed = Roll(rules, biome, SearchHash(m.Name, d.Since, d.Steps));
				if (!seed.empty() && ctx.World.Items && bag.Add(*ctx.World.Items, seed, 1) == 1)
				{
					++d.Waits;
					ctx.Do.Say(m, "finds a " + seed + " on the ground");
				}
			}
		}
		if (d.Spent) return Outcome::Done;   // (the trip to the store is over)
		const bool searched = d.Steps >= rules.Searches || d.Fails >= kMostFails;
		if (!searched)
		{
			const glm::vec2 spot = SearchSpot(d.At, d.Steps, rules.Searches, rules.Radius);
			char text[96];
			std::snprintf(text, sizeof text, "goto %.2f %.2f | wait %.2f", static_cast<double>(spot.x), static_cast<double>(spot.y), static_cast<double>(rules.Seconds));
			++d.Steps;
			if (!ctx.Do.Order(m, text)) { ++d.Fails; return Outcome::Going; }   // (the next turn tries the next spot)
			m.Job = kJob;
			m.Detail = Fixed1(spot.x) + " " + Fixed1(spot.y);
			if (d.Steps == 1) ctx.Do.Say(m, "looks for seeds on the ground at " + Fixed1(d.At.x) + ", " + Fixed1(d.At.y));
			return Outcome::Going;
		}
		if (d.Waits <= 0)
		{
			if (d.Fails >= kMostFails) { why = "cannot get there"; return Outcome::Failed; }
			ctx.Do.Say(m, "finds no seed on the ground here");
			return Outcome::Done;
		}
		// what it found goes to the store
		UtilityOption o;
		o.Kind = "deposit";
		o.Where = ctx.Do.CampSpot(m);   // (the main store is at the camp; DepositPlace moves it to a store building)
		o.Target = ctx.ColonyDo->DepositPlace(m, o.Where);
		if (!ctx.ColonyDo->Execute(m, o)) { why = "cannot carry the seeds to the store"; return Outcome::Failed; }
		d.Spent = true;
		return Outcome::Going;
	}
}
