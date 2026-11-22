// T10 K4 (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md §3.3): the contract of the tribe's components works without a Tribe. A
// TribeContext over test state and a fake ITribeServices are enough to ask NeedPacks (the needs of the content packs) what it answers.
#include "GB/Game/ClanJournal.h"
#include "GB/Game/NeedPacks.h"
#include "GB/Gameplay/Techs.h"
#include <cstdio>
#include <memory>
#include <string>

using namespace GB;

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
	}

	// Nothing of this is asked by Active and Level: it only has to be there.
	class FakeServices final : public ITribeServices
	{
	public:
		glm::vec2 Where(const TribeMember&) const override { return glm::vec2(0.0f); }
		size_t IndexOf(const TribeMember&) const override { return 0; }
		glm::vec2 CampSpot(const TribeMember&) const override { return glm::vec2(0.0f); }
		bool Order(TribeMember&, const std::string&) override { return false; }
		bool HasFailed(const TribeMember&) const override { return false; }
		TribePlacedList Placements() const override { return { std::make_shared<const std::vector<TribePlaced>>() }; }
		void Say(const TribeMember&, const std::string&) override {}
		int InFlight(const std::string&, const std::string&) const override { return 0; }
		void UpdateGoals() override {}
		glm::vec2 SleepSpot(const TribeMember&) const override { return glm::vec2(0.0f); }
	};
}

int GBTest_need_packs(int, char**)
{
	TribeConfig config;
	double time = 0.0;
	std::vector<TribeMember> members(1);
	members[0].Name = "Ana";
	Inventory store(8);
	NodeClaims claims;
	SpatialMemory memory;
	JobBoard board;
	ClanKnowledge knowledge;
	const TechTree tree{};        // no technologies: the clan knows none, and a need's technology gates it
	knowledge.SetTechs(&tree);
	Society people;
	ClanJournal journal;
	FakeServices services;
	const TribeContext ctx{ config, {}, time, members, store, claims, memory, board, knowledge, people, journal, services };

	NeedDef faith;
	faith.Id = "faith";
	faith.Tech = "rites";
	Check(!NeedPacks::Active(ctx, faith), "a need whose technology the clan does not know is not active");
	NeedDef rest;
	rest.Id = "leisure";
	Check(NeedPacks::Active(ctx, rest), "a need with no technology and no size is active");
	rest.Members = 2;
	Check(!NeedPacks::Active(ctx, rest), "a need that asks for more living members than the clan has is not active");
	Check(NeedPacks::Level(ctx, members[0], rest) == 100.0f, "a member with no attribute of the need is at 100");

	if (failures == 0) std::printf("need_packs: ok\n");
	return failures == 0 ? 0 : 1;
}
