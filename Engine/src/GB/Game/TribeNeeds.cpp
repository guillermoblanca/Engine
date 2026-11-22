#include "GB/Game/Tribe.h"
#include "GB/Game/NeedPacks.h"

// V5: the needs a content pack adds in data, now in NeedPacks (GB/Game/NeedPacks.h, T10 K4): these keep the tribe's calls as they were.
namespace GB
{
	bool Tribe::DataNeedActive(const NeedDef& n) const { return NeedPacks::Active(Context(), n); }
	float Tribe::DataNeedLevel(const TribeMember& m, const NeedDef& n) const { return NeedPacks::Level(Context(), m, n); }
	void Tribe::StepDataNeeds(TribeMember& m, AbilitySystemComponent& asc, float dt) { TribeContext ctx = Context(); NeedPacks::Step(ctx, m, asc, dt); }
	void Tribe::DataNeedOptions(TribeMember& m, std::vector<UtilityOption>& opts) { TribeContext ctx = Context(); NeedPacks::Options(ctx, m, opts); }
	bool Tribe::ExecuteDataNeed(TribeMember& m, const UtilityOption& o) { TribeContext ctx = Context(); return NeedPacks::Execute(ctx, m, o); }
	bool Tribe::FinishDataNeed(TribeMember& m, const std::string& job) { TribeContext ctx = Context(); return NeedPacks::Finish(ctx, m, job); }
}
