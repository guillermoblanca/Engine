#pragma once
// V5: the needs a content pack adds in data (DataNeeds.h): their fall, the verb that answers them and what doing it gives. The six needs the
// engine knows stay in Tribe.cpp (StepNeeds, Decide); these only add a level, an option and its end.
//
// T10 K4: out of Tribe (it was TribeNeeds.cpp), the first component on the TribeContext (TribeContext.h). Stateless: what the clan knows,
// holds and has built decides; nothing is saved. The tribe's DataNeed* methods call these in one line, at the same places as before.
#include "GB/Game/TribeContext.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace GB
{
	class AbilitySystemComponent;
	struct NeedDef;
	struct UtilityOption;

	class NeedPacks
	{
	public:
		// T181: the clan knows the need's technology and has its members (no eras).
		static bool Active(const TribeContext& ctx, const NeedDef& n);
		// The member's level of it (100 when it has none yet).
		static float Level(const TribeContext& ctx, const TribeMember& m, const NeedDef& n);
		// The fall of every active need of the packs over `dt` (StepNeeds).
		static void Step(TribeContext& ctx, TribeMember& m, AbilitySystemComponent& asc, float dt);
		// The nearest finished building that provides `provision`, kept in `keep` (nullptr: none).
		static const TribePlaced* ProvidingBuilding(const TribeContext& ctx, const glm::vec2& from, const std::string& provision, std::vector<TribePlaced>& keep);
		// The verbs of the needs below their threshold, where they can be done (Decide).
		static void Options(TribeContext& ctx, TribeMember& m, std::vector<UtilityOption>& opts);
		static bool Execute(TribeContext& ctx, TribeMember& m, const UtilityOption& o);   // false: not a need's verb
		static bool Finish(TribeContext& ctx, TribeMember& m, const std::string& job);    // false: not a need's verb
	};
}
