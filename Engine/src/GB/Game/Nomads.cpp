#include "GB/Game/Nomads.h"
#include "GB/Core/Jobs.h"
#include "GB/Gameplay/Techs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <set>
#include <sstream>

namespace GB
{
	namespace
	{
		constexpr float kPlantDays = 30.0f, kGameDays = 150.0f, kFishDays = 120.0f;
		constexpr float kStep = 128.0f;            // metres of a step of a walk
		constexpr float kMeetDistance = 3000.0f;
		constexpr int kCandidates = 40;
		constexpr size_t kMaxTrail = 6000;

		uint64_t SplitMix(uint64_t x)
		{
			x += 0x9E3779B97F4A7C15ull;
			x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
			x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
			return x ^ (x >> 31);
		}

		// A uniform number in [0, 1) from the seed and three keys: no stream, so the order of the draws never matters.
		float Uniform(uint64_t seed, uint64_t a, uint64_t b, uint64_t c)
		{
			const uint64_t h = SplitMix(seed ^ SplitMix(a ^ SplitMix(b ^ SplitMix(c))));
			return static_cast<float>(h >> 40) / static_cast<float>(1ull << 24);
		}

		float Mean(const SeasonValues& v) { return 0.25f * (v[0] + v[1] + v[2] + v[3]); }
		float Smooth(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}
		const SeasonValues& YieldOf(const SummaryCell& c, WorldResource r) { return c.Yield[static_cast<size_t>(r)]; }

		uint64_t Mix(uint64_t h, const void* data, size_t bytes)
		{
			const auto* p = static_cast<const unsigned char*>(data);
			for (size_t k = 0; k < bytes; ++k) { h ^= p[k]; h *= 1099511628211ull; }
			return h;
		}

		// A name no other band has (the bands, and those about to join them): a draw from the seed and the id, drawn again if taken.
		std::string BandName(uint64_t seed, int id, const std::vector<Band>& bands, const std::vector<Band>& fresh = {})
		{
			static const char* const first[] = { "Ar", "Bel", "Cor", "Dun", "El", "Far", "Gal", "Hel", "Ir", "Kar", "Lor", "Mor", "Nar", "Or", "Tal", "Ur",
				"As", "Bor", "Del", "Ham", "Is", "Ken", "Ner", "Sar" };
			static const char* const last[] = { "an", "eth", "ira", "on", "uk", "ada", "en", "is", "oro", "um", "ar", "el", "ia", "ost", "ane", "ur" };
			auto taken = [&](const std::string& n)
			{
				for (const Band& b : bands) if (b.Name == n) return true;
				for (const Band& b : fresh) if (b.Name == n) return true;
				return false;
			};
			std::string name;
			for (uint64_t attempt = 0; attempt < 256; ++attempt)
			{
				const auto a = static_cast<size_t>(Uniform(seed, 71 + attempt * 2, static_cast<uint64_t>(id), 1) * 24.0f) % 24;
				const auto b = static_cast<size_t>(Uniform(seed, 71 + attempt * 2, static_cast<uint64_t>(id), 2) * 16.0f) % 16;
				name = std::string(first[a]) + last[b];
				if (!taken(name)) return name;
			}
			return name + " " + std::to_string(id);
		}

		BandSkill SkillOfMaterial(WorldMaterial m, bool& any)
		{
			any = true;
			switch (m)
			{
			case WorldMaterial::WildGrain: return BandSkill::Tillage;
			case WorldMaterial::Clay: return BandSkill::Pottery;
			case WorldMaterial::Flint: return BandSkill::FlintKnapping;
			case WorldMaterial::Reed: return BandSkill::Basketry;
			case WorldMaterial::Salt: return BandSkill::FoodStorage;
			case WorldMaterial::Copper: return BandSkill::Smelting;
			default: any = false; return BandSkill::Count;
			}
		}

		const char* SkillNameEs(int s)
		{
			static const char* const names[] = { "labranza", "alfarería", "talla de sílex", "cestería", "conservación", "pesca", "fundición" };
			return s >= 0 && s < kBandSkillCount ? names[s] : "";
		}

		const char* MaterialNameEs(int m)
		{
			static const char* const names[] = { "arcilla", "sílex", "piedra", "sal", "junco", "arena", "cobre", "estaño", "hierro", "carbón",
				"grano silvestre" };
			return m >= 0 && m < kWorldMaterialCount ? names[m] : "";
		}

		const char* WarningEs(int w)
		{
			static const char* const names[] = { "sin agua", "poca comida", "tierra pobre", "sin arcilla", "sin piedra", "sin leña", "frío duro",
				"vecinos cerca", "pendiente", "inundable" };
			return w >= 0 && w < kSiteWarningCount ? names[w] : "";
		}

		const char* StateEs(BandState s)
		{
			switch (s)
			{
			case BandState::Moving: return "en marcha";
			case BandState::Camped: return "acampada";
			case BandState::Settled: return "asentada";
			}
			return "";
		}

		std::string Fixed(float v, int decimals = 1)
		{
			char buf[64];
			std::snprintf(buf, sizeof buf, "%.*f", decimals, static_cast<double>(v));
			return buf;
		}
	}

	// ---- Orders, warnings, skills -------------------------------------------------------------------------------------------------------

	bool ParseBandOrder(const std::string& text, BandOrder& out, std::string* error)
	{
		std::istringstream in(text);
		std::string word;
		in >> word;
		BandOrder o;
		float x = 0.0f, z = 0.0f;
		auto point = [&](bool required) -> bool
		{
			if (in >> x >> z) { o.Target = { x, z }; o.HasTarget = true; return true; }
			return !required;
		};
		bool ok = true;
		if (word == "auto") o.Kind = BandOrderKind::Auto;
		else if (word == "goto") { o.Kind = BandOrderKind::GoTo; ok = point(true); }
		else if (word == "explore")
		{
			o.Kind = BandOrderKind::Explore;
			ok = point(true);
			float r = 0.0f;
			if (ok && in >> r) o.Radius = std::max(500.0f, r);
		}
		else if (word == "camp") { o.Kind = BandOrderKind::Camp; point(false); }
		else if (word == "forage") { o.Kind = BandOrderKind::Forage; point(false); }
		else if (word == "settle") { o.Kind = BandOrderKind::Settle; point(false); }
		else
		{
			if (error) *error = "unknown order '" + word + "' (auto, goto, explore, camp, forage, settle)";
			return false;
		}
		if (!ok)
		{
			if (error) *error = "'" + word + "' needs a point: " + word + " <x> <z>";
			return false;
		}
		out = o;
		return true;
	}

	std::string DescribeBandOrder(const BandOrder& o)
	{
		static const char* const names[] = { "auto", "goto", "explore", "camp", "forage", "settle" };
		std::string s = names[static_cast<int>(o.Kind)];
		if (o.HasTarget) s += " " + Fixed(o.Target.x, 0) + " " + Fixed(o.Target.y, 0);
		if (o.Kind == BandOrderKind::Explore) s += " " + Fixed(o.Radius, 0);
		return s;
	}

	const char* BandStateName(BandState state)
	{
		switch (state)
		{
		case BandState::Moving: return "moving";
		case BandState::Camped: return "camped";
		case BandState::Settled: return "settled";
		}
		return "";
	}

	const char* SiteWarningId(int index)
	{
		static const char* const ids[] = { "no_water", "little_food", "infertile", "no_clay", "no_stone", "no_wood", "harsh_cold", "crowded",
			"steep", "flooding" };
		return index >= 0 && index < kSiteWarningCount ? ids[index] : "";
	}

	const char* SiteWarningText(int index)
	{
		static const char* const texts[] = { "no water", "little food", "infertile", "no clay", "no stone", "no wood", "harsh cold", "crowded",
			"steep", "flooding" };
		return index >= 0 && index < kSiteWarningCount ? texts[index] : "";
	}

	std::string SiteScore::WarningsText() const
	{
		std::string s;
		for (int w = 0; w < kSiteWarningCount; ++w)
			if (Warnings & (1u << w)) s += (s.empty() ? "" : ", ") + std::string(SiteWarningText(w));
		return s.empty() ? "none" : s;
	}

	const char* BandSkillTech(BandSkill skill)
	{
		static const char* const ids[] = { "tillage", "pottery", "flint_knapping", "basketry", "food_storage", "fishing", "smelting" };
		const int k = static_cast<int>(skill);
		return k >= 0 && k < kBandSkillCount ? ids[k] : "";
	}

	// ---- The ages of the material ---------------------------------------------------------------------------------------------------------

	std::vector<NomadAge> NomadAgesFrom(const TechTree& tree, std::string* left)
	{
		std::vector<NomadAge> out;
		std::set<std::string> modelled;   // the techniques this phase knows of: the skills and the ages already in the ladder
		for (int k = 0; k < kBandSkillCount; ++k) modelled.insert(BandSkillTech(static_cast<BandSkill>(k)));
		auto skip = [&](const MaterialAge& age, const std::string& why) { if (left) *left += age.Id + ": " + why + "\n"; };
		for (const MaterialAge& age : tree.Rules.Ages)
		{
			const TechDef* def = nullptr;
			for (const std::string& t : age.Techs)
				if ((def = tree.Find(t)) != nullptr) break;
			if (!def) { skip(age, "no technology of it in the tree"); continue; }
			if (def->Tier < 0) { skip(age, def->Id + " has no step of the tree yet"); continue; }
			NomadAge a;
			a.Id = age.Id;
			a.Tech = def->Id;
			a.Requires = def->Requires;
			a.Tier = def->Tier;
			std::string missing;
			for (const std::string& m : age.Materials)
			{
				bool found = false;
				for (int k = 0; k < kWorldMaterialCount && !found; ++k)
					if (m == WorldMaterialItem(static_cast<WorldMaterial>(k))) { a.Materials |= MaterialBit(static_cast<WorldMaterial>(k)); found = true; }
				if (!found) missing += (missing.empty() ? "" : ", ") + m;
			}
			if (!missing.empty() || a.Materials == 0) { skip(age, "material " + (missing.empty() ? std::string("-") : missing) + " is not on the plan"); continue; }
			a.Complexity = Complexity(tree, def->Id);   // (the tree's default when it gives none)
			for (int k = 0; k < kBandSkillCount; ++k)
				if (a.Tech == BandSkillTech(static_cast<BandSkill>(k))) a.Skill = k;
			// smelting is one of the seven skills, but no longer learnt by camping by copper: it is worked out in a village with ore at hand
			a.Studied = a.Skill < 0 || a.Skill == static_cast<int>(BandSkill::Smelting);
			// (a skill of the land is learnt from the land as before: what the tree says it requires is not asked on the large map)
			std::string unknown;
			if (a.Studied)
				for (const std::string& r : a.Requires)
					if (!modelled.count(r)) unknown += (unknown.empty() ? "" : ", ") + r;
			if (!unknown.empty()) { skip(age, def->Id + " requires " + unknown + ", not modelled on the large map"); continue; }
			modelled.insert(a.Tech);
			out.push_back(std::move(a));
		}
		return out;
	}

	const char* NomadGoodName(int good)
	{
		if (good == kGoodFood) return "food";
		if (good == kGoodKnowledge) return "knowledge";
		const int m = good - kGoodMaterial;
		return m >= 0 && m < kWorldMaterialCount ? WorldMaterialName(static_cast<WorldMaterial>(m)) : "";
	}

	const char* OreRouteName(OreRoute r)
	{
		switch (r)
		{
		case OreRoute::Land: return "own land";
		case OreRoute::Expedition: return "expedition";
		case OreRoute::Trade: return "trade";
		default: return "";
		}
	}

	// ---- The world -----------------------------------------------------------------------------------------------------------------------

	NomadWorld::NomadWorld(const WorldSummary& world, const NomadParams& params) : m_World(world), m_Params(params)
	{
		m_N = world.N();
		m_Cell = world.Cell();
		const size_t count = static_cast<size_t>(m_N) * m_N;
		m_Stocks.resize(count);
		Jobs::ForEach(m_N, [&](size_t j)
		{
			for (uint32_t i = 0; i < m_N; ++i) m_Stocks[Index(i, static_cast<uint32_t>(j))] = Full(m_World.At(i, static_cast<uint32_t>(j)), 0);
		}, 8);
		const float reach = std::max({ m_Params.ForageRadius, m_Params.SettledRadius, m_Params.SightRadius * 1.5f, 1500.0f });
		const int r = static_cast<int>(std::ceil(reach / m_Cell));
		for (int dj = -r; dj <= r; ++dj)
			for (int di = -r; di <= r; ++di)
			{
				const float d = std::sqrt(static_cast<float>(di * di + dj * dj)) * m_Cell;
				if (d <= reach) m_Offsets.push_back({ di, dj, d });
			}
		std::stable_sort(m_Offsets.begin(), m_Offsets.end(), [](const Offset& a, const Offset& b) { return a.Distance < b.Distance; });
		BuildDeposits();
		Place();
	}

	// The nearest deposit of each material from every cell: two sweeps of a chamfer over the grid, each cell taking its neighbours' nearest
	// deposit when it is nearer (close to exact on a grid; the reports and the scores of sites need no better).
	void NomadWorld::BuildDeposits()
	{
		constexpr uint32_t none = 0xffffffffu;
		const size_t count = static_cast<size_t>(m_N) * m_N;
		m_Deposit.assign(kWorldMaterialCount, {});
		Jobs::ForEach(static_cast<size_t>(kWorldMaterialCount), [&](size_t mk)
		{
			const MaterialMask bit = MaterialBit(static_cast<WorldMaterial>(mk));
			std::vector<uint32_t> near(count, none);
			bool any = false;
			for (uint32_t j = 0; j < m_N; ++j)
				for (uint32_t i = 0; i < m_N; ++i)
					if (m_World.At(i, j).Materials & bit) { near[Index(i, j)] = static_cast<uint32_t>(Index(i, j)); any = true; }
			if (!any) return;
			auto d2 = [&](uint32_t i, uint32_t j, uint32_t c)
			{
				const int di = static_cast<int>(i) - static_cast<int>(c % m_N), dj = static_cast<int>(j) - static_cast<int>(c / m_N);
				return di * di + dj * dj;
			};
			auto relax = [&](uint32_t i, uint32_t j, int ni, int nj)
			{
				if (ni < 0 || nj < 0 || ni >= static_cast<int>(m_N) || nj >= static_cast<int>(m_N)) return;
				const uint32_t c = near[Index(static_cast<uint32_t>(ni), static_cast<uint32_t>(nj))];
				if (c == none) return;
				uint32_t& here = near[Index(i, j)];
				if (here == none || d2(i, j, c) < d2(i, j, here)) here = c;
			};
			for (int pass = 0; pass < 2; ++pass)
			{
				for (uint32_t j = 0; j < m_N; ++j)
					for (uint32_t i = 0; i < m_N; ++i)
					{
						const int ii = static_cast<int>(i), jj = static_cast<int>(j);
						relax(i, j, ii - 1, jj); relax(i, j, ii, jj - 1); relax(i, j, ii - 1, jj - 1); relax(i, j, ii + 1, jj - 1);
					}
				for (uint32_t j = m_N; j-- > 0;)
					for (uint32_t i = m_N; i-- > 0;)
					{
						const int ii = static_cast<int>(i), jj = static_cast<int>(j);
						relax(i, j, ii + 1, jj); relax(i, j, ii, jj + 1); relax(i, j, ii + 1, jj + 1); relax(i, j, ii - 1, jj + 1);
					}
			}
			m_Deposit[mk] = std::move(near);
		}, 1);
	}

	float NomadWorld::DepositDistance(glm::vec2 p, WorldMaterial m) const
	{
		const auto mk = static_cast<size_t>(m);
		uint32_t i = 0, j = 0;
		if (mk >= m_Deposit.size() || m_Deposit[mk].empty() || !CellAt(p, i, j)) return 1e9f;
		const uint32_t c = m_Deposit[mk][Index(i, j)];
		if (c == 0xffffffffu) return 1e9f;
		return glm::length(m_World.CellCentre(c % m_N, c / m_N) - p);
	}

	int NomadWorld::AgeOf(const Band& b) const
	{
		for (int i = static_cast<int>(m_Params.Ages.size()) - 1; i >= 0; --i)
			if (b.KnowsAge(i)) return i;
		return -1;
	}

	std::string NomadWorld::AgeName(const Band& b) const
	{
		const int a = AgeOf(b);
		return a >= 0 ? m_Params.Ages[static_cast<size_t>(a)].Id : std::string("-");
	}

	bool NomadWorld::KnowsTech(const Band& b, const std::string& tech) const
	{
		for (int k = 0; k < kBandSkillCount; ++k)
			if (tech == BandSkillTech(static_cast<BandSkill>(k)) && b.Knows(static_cast<BandSkill>(k))) return true;
		for (size_t i = 0; i < m_Params.Ages.size(); ++i)
			if (m_Params.Ages[i].Tech == tech && b.KnowsAge(static_cast<int>(i))) return true;
		return false;
	}

	bool NomadWorld::StudiedSkill(BandSkill s) const
	{
		for (const NomadAge& a : m_Params.Ages)
			if (a.Skill == static_cast<int>(s) && a.Studied) return true;
		return false;
	}

	void NomadWorld::UpdateLand(Band& b)
	{
		b.Land = 0;
		uint32_t ci = 0, cj = 0;
		if (!CellAt(b.Position, ci, cj)) return;
		const float radius = VillageRadius(b);
		for (const Offset& o : m_Offsets)
		{
			if (o.Distance > radius) break;
			const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			const SummaryCell& c = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
			if (c.Land()) b.Land |= c.Materials;
		}
	}

	bool NomadWorld::CanStudy(const Band& b, int age) const
	{
		if (age < 0 || age >= static_cast<int>(m_Params.Ages.size()) || b.KnowsAge(age) || b.State != BandState::Settled || b.Bandit) return false;
		const NomadAge& a = m_Params.Ages[static_cast<size_t>(age)];
		if (!a.Studied) return false;
		for (const std::string& r : a.Requires)
			if (!KnowsTech(b, r)) return false;
		return true;
	}

	MaterialMask NomadWorld::Wanted(const Band& b) const
	{
		MaterialMask want = 0;
		bool next = false;
		for (size_t i = 0; i < m_Params.Ages.size(); ++i)
		{
			const NomadAge& a = m_Params.Ages[i];
			if (!a.Studied) continue;
			if (b.KnowsAge(static_cast<int>(i))) want |= a.Materials;   // the upkeep of its tools
			else if (!next && CanStudy(b, static_cast<int>(i))) { want |= a.Materials; next = true; }   // its next age
		}
		return want;
	}

	float NomadWorld::StudyDays(const NomadAge& a) const { return m_Params.AgeStudyDays * std::max(0.1f, a.Complexity); }

	int NomadWorld::StudiedAgesKnown(const Band& b) const
	{
		int n = 0;
		for (size_t i = 0; i < m_Params.Ages.size(); ++i) n += m_Params.Ages[i].Studied && b.KnowsAge(static_cast<int>(i)) ? 1 : 0;
		return n;
	}

	void NomadWorld::AgeLearned(Band& b, int age, const std::string& route)
	{
		const NomadAge& a = m_Params.Ages[static_cast<size_t>(age)];
		b.AgeTechs |= 1u << static_cast<unsigned>(age);
		if (a.Skill >= 0) b.Skills |= 1u << static_cast<unsigned>(a.Skill);
		b.Steps.push_back({ age, m_Day, route });
		if (a.Studied) Log(b.Id, b.Name + " reaches the " + a.Id + " age: it works out " + a.Tech + " (" + route + ")");
	}

	void NomadWorld::SkillAges(Band& b, const std::string& route)
	{
		for (size_t i = 0; i < m_Params.Ages.size(); ++i)
		{
			const NomadAge& a = m_Params.Ages[i];
			if (!a.Studied && a.Skill >= 0 && !b.KnowsAge(static_cast<int>(i)) && b.Knows(static_cast<BandSkill>(a.Skill))) AgeLearned(b, static_cast<int>(i), route);
		}
	}

	// A day of a village of the ladder: it digs what it (or a partner along a road) wants from its own land, its tools wear, and it studies its
	// next age while it has the ore, the craftsmen and what the technology requires.
	void NomadWorld::StudyAges(Band& b)
	{
		if (m_Params.Ages.empty() || b.State != BandState::Settled || b.Bandit) return;
		b.AgeStudy.resize(m_Params.Ages.size(), 0.0f);
		b.AgeTaught.resize(m_Params.Ages.size(), 0.0f);
		const MaterialMask want = Wanted(b);
		MaterialMask demand = 0;   // what its partners along the roads want (and it might dig for them)
		for (const NomadRoute& r : m_Routes)
		{
			const int other = r.A == b.Id ? r.B : (r.B == b.Id ? r.A : -1);
			if (other < 0 || !m_Bands[static_cast<size_t>(other)].Alive() || Relation(b.Id, other) < 0.0f) continue;
			demand |= Wanted(m_Bands[static_cast<size_t>(other)]);
		}
		if (Season() < 3)
			for (int m = 0; m < kWorldMaterialCount; ++m)
			{
				const MaterialMask bit = MaterialBit(static_cast<WorldMaterial>(m));
				if (!(b.Land & bit) || !((want | demand) & bit)) continue;
				const float cap = m_Params.OreWant * ((demand & bit) ? 3.0f : 1.0f);
				float& have = b.Goods[static_cast<size_t>(m)];
				if (have >= cap) continue;
				const float dug = std::min(cap - have, m_Params.DigPerDay * std::min(1.0f, b.Population / 30.0f));
				have += dug;
				b.OreBy[static_cast<size_t>(m)][static_cast<size_t>(OreRoute::Land)] += dug;
			}
		for (size_t i = 0; i < m_Params.Ages.size(); ++i)
			if (m_Params.Ages[i].Studied && b.KnowsAge(static_cast<int>(i)))
				for (int m = 0; m < kWorldMaterialCount; ++m)
					if (m_Params.Ages[i].Materials & MaterialBit(static_cast<WorldMaterial>(m)))
						b.Goods[static_cast<size_t>(m)] = std::max(0.0f, b.Goods[static_cast<size_t>(m)] - m_Params.OreUpkeep * b.Population);
		for (size_t i = 0; i < m_Params.Ages.size(); ++i)
		{
			if (!CanStudy(b, static_cast<int>(i))) continue;
			const NomadAge& a = m_Params.Ages[i];
			// craftsmen to spare (more for each age of the ladder) and the ore of the age at hand; the lowest age it can study, only
			if (b.Specialists * b.Population < m_Params.SpecialistsPerAge * static_cast<float>(i)) break;
			bool ore = true;
			for (int m = 0; m < kWorldMaterialCount; ++m)
				if ((a.Materials & MaterialBit(static_cast<WorldMaterial>(m))) && b.Goods[static_cast<size_t>(m)] < m_Params.StudyOre) ore = false;
			if (!ore) break;
			for (int m = 0; m < kWorldMaterialCount; ++m)
				if (a.Materials & MaterialBit(static_cast<WorldMaterial>(m))) b.Goods[static_cast<size_t>(m)] -= m_Params.StudyOre;
			b.AgeStudy[i] += 1.0f + m_Params.SpecialistYield * b.Specialists;
			if (b.AgeStudy[i] < StudyDays(a)) break;
			// how the ore came: by trade if any of its materials came mostly by trade, else by expedition, else from its own land
			bool trade = false, expedition = false;
			for (int m = 0; m < kWorldMaterialCount; ++m)
			{
				if (!(a.Materials & MaterialBit(static_cast<WorldMaterial>(m)))) continue;
				const auto& by = b.OreBy[static_cast<size_t>(m)];
				const auto most = static_cast<OreRoute>(std::max_element(by.begin(), by.end()) - by.begin());
				trade = trade || most == OreRoute::Trade;
				expedition = expedition || most == OreRoute::Expedition;
			}
			const std::string source = trade ? "trade" : (expedition ? "expedition" : "own land");
			AgeLearned(b, static_cast<int>(i), b.AgeTaught[i] >= 0.25f * StudyDays(a) ? "teaching, ore by " + source : source);
			break;
		}
	}

	// Once a year, at the end of spring: a party to the nearest deposit the village has seen of a material it wants and its land lacks.
	void NomadWorld::Expedition(Band& b)
	{
		if (m_Params.Ages.empty() || b.State != BandState::Settled || b.Bandit || b.Population < 15.0f || b.YearSatisfaction < 0.75f) return;
		const MaterialMask want = static_cast<MaterialMask>(Wanted(b) & ~b.Land);
		if (!want) return;
		uint32_t ci = 0, cj = 0;
		if (!CellAt(b.Position, ci, cj)) return;
		const float reach = m_Params.ExpeditionDays * m_Params.WalkPerDay;
		const int r = static_cast<int>(std::ceil(reach / m_Cell));
		const std::vector<uint8_t>& seen = m_Explored[static_cast<size_t>(b.Id)];
		for (int m = 0; m < kWorldMaterialCount; ++m)
		{
			const MaterialMask bit = MaterialBit(static_cast<WorldMaterial>(m));
			if (!(want & bit) || b.Goods[static_cast<size_t>(m)] >= m_Params.OreWant) continue;
			int best = -1;
			float bestD = reach;
			for (int dj = -r; dj <= r; ++dj)
				for (int di = -r; di <= r; ++di)
				{
					const int ii = static_cast<int>(ci) + di, jj = static_cast<int>(cj) + dj;
					if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
					const size_t k = Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
					if (!seen[k] || !(m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj)).Materials & bit)) continue;
					const float d = std::sqrt(static_cast<float>(di * di + dj * dj)) * m_Cell;
					if (d < bestD) { bestD = d; best = static_cast<int>(k); }
				}
			if (best < 0) continue;
			const glm::vec2 site = m_World.CellCentre(static_cast<uint32_t>(best) % m_N, static_cast<uint32_t>(best) / m_N);
			// the walk there, around the water and at the cost of the ground
			std::vector<glm::vec2> path;
			if (!FindPath(b.Position, site, path) || path.empty() || glm::length(path.back() - site) > 2.0f * m_Cell) continue;
			float cost = 0.0f;
			glm::vec2 last = b.Position;
			for (const glm::vec2& p : path)
			{
				uint32_t i = 0, j = 0;
				const float travel = CellAt(p, i, j) && m_World.At(i, j).Land() ? TravelAt(m_World.At(i, j), Index(i, j)) : 1.0f;
				cost += glm::length(p - last) * travel;
				last = p;
			}
			const float days = cost / m_Params.WalkPerDay;
			if (days > m_Params.ExpeditionDays) continue;
			const float party = std::clamp(std::round(0.1f * b.Population), 4.0f, 10.0f);
			const float away = 2.0f * std::ceil(days) + m_Params.ExpeditionDig;
			if (b.Stores < party * away) continue;
			b.Stores -= party * away;
			const float risk = 1.0f - std::pow(1.0f - m_Params.ExpeditionRisk, party * away);
			const bool lost = Uniform(m_Params.Seed, 131u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(b.Id), static_cast<uint64_t>(m)) < risk;
			if (lost) { b.Population = std::max(0.0f, b.Population - 1.0f); ++b.ExpeditionDead; }
			b.Goods[static_cast<size_t>(m)] += party;
			b.OreBy[static_cast<size_t>(m)][static_cast<size_t>(OreRoute::Expedition)] += party;
			++b.Expeditions;
			b.LastExpedition = site;
			b.LastExpeditionDay = m_Day;
			Log(b.Id, b.Name + " sends " + Fixed(party, 0) + " to dig " + WorldMaterialName(static_cast<WorldMaterial>(m)) + " " + Fixed(bestD * 0.001f, 1) + " km away (" +
				Fixed(away, 0) + " days" + (lost ? ", one does not come back" : "") + ")");
			return;   // one a year
		}
	}

	// The ages' technologies pass between peoples too, but only to one that has the ore at hand (by any way): knowing without the material is not
	// enough. A lesson brings the study a quarter of the way; the last day is the village's own (StudyAges: its craftsmen and its ore).
	void NomadWorld::Teach(const Band& from, Band& to)
	{
		if (m_Params.Ages.empty()) return;
		to.AgeStudy.resize(m_Params.Ages.size(), 0.0f);
		to.AgeTaught.resize(m_Params.Ages.size(), 0.0f);
		to.LastLesson.resize(m_Params.Ages.size(), -100000);
		for (size_t i = 0; i < m_Params.Ages.size(); ++i)
		{
			const NomadAge& a = m_Params.Ages[i];
			if (!a.Studied || !from.KnowsAge(static_cast<int>(i)) || !CanStudy(to, static_cast<int>(i))) continue;
			if (m_Day - to.LastLesson[i] < m_Params.LessonEvery) continue;   // (a lesson takes a while to sink in)
			bool ore = true;
			for (int m = 0; m < kWorldMaterialCount; ++m)
				if ((a.Materials & MaterialBit(static_cast<WorldMaterial>(m))) && to.Goods[static_cast<size_t>(m)] < m_Params.StudyOre) ore = false;
			if (!ore) continue;
			const float lesson = std::min(m_Params.Lesson * StudyDays(a), std::max(0.0f, StudyDays(a) - 1.0f - to.AgeStudy[i]));
			if (lesson <= 0.0f) continue;
			to.LastLesson[i] = m_Day;
			to.AgeStudy[i] += lesson;
			to.AgeTaught[i] += lesson;
			to.Got[kGoodKnowledge] += 1.0f;
			m_Bands[static_cast<size_t>(from.Id)].Given[kGoodKnowledge] += 1.0f;
		}
	}

	// The materials: what one has beyond its own wants goes to the other that wants it (and pays with food, if it has it).
	void NomadWorld::TradeGoods(Band& x, Band& y, std::array<float, kNomadGoodCount>* moved)
	{
		if (m_Params.Ages.empty()) return;
		const MaterialMask wx = Wanted(x), wy = Wanted(y);
		for (int m = 0; m < kWorldMaterialCount; ++m)
		{
			const MaterialMask bit = MaterialBit(static_cast<WorldMaterial>(m));
			for (int dir = 0; dir < 2; ++dir)
			{
				Band& giver = dir == 0 ? x : y;
				Band& taker = dir == 0 ? y : x;
				const MaterialMask wg = dir == 0 ? wx : wy, wt = dir == 0 ? wy : wx;
				if (!(wt & bit)) continue;
				const float surplus = giver.Goods[static_cast<size_t>(m)] - ((wg & bit) ? m_Params.OreWant : 0.0f);
				const float deficit = m_Params.OreWant - taker.Goods[static_cast<size_t>(m)];
				const float amount = std::min({ surplus, deficit, m_Params.TradeOre });
				if (amount < 0.25f) continue;
				giver.Goods[static_cast<size_t>(m)] -= amount;
				taker.Goods[static_cast<size_t>(m)] += amount;
				taker.OreBy[static_cast<size_t>(m)][static_cast<size_t>(OreRoute::Trade)] += amount;
				const float pay = std::min(0.2f * taker.Stores, amount * m_Params.OrePrice);
				taker.Stores -= pay;
				giver.Stores += pay;
				giver.Given[static_cast<size_t>(kGoodMaterial + m)] += amount;
				taker.Got[static_cast<size_t>(kGoodMaterial + m)] += amount;
				taker.Given[kGoodFood] += pay;
				giver.Got[kGoodFood] += pay;
				if (moved) { (*moved)[static_cast<size_t>(kGoodMaterial + m)] += amount; (*moved)[kGoodFood] += pay; }
				if (giver.Given[static_cast<size_t>(kGoodMaterial + m)] <= amount + 1e-3f)
					Log(giver.Id, giver.Name + " trades " + WorldMaterialName(static_cast<WorldMaterial>(m)) + " to " + taker.Name);
			}
		}
	}

	NomadWorld::Stock NomadWorld::Full(const SummaryCell& c, int season) const
	{
		Stock s;
		s.Plants = YieldOf(c, WorldResource::Plants)[static_cast<size_t>(season)] * kPlantDays;
		s.Game = Mean(YieldOf(c, WorldResource::Game)) * kGameDays;
		s.Fish = Mean(YieldOf(c, WorldResource::Fish)) * kFishDays;
		return s;
	}

	int NomadWorld::Season() const { return std::min(3, static_cast<int>(static_cast<float>(m_Day % 365) / 91.25f)); }

	bool NomadWorld::CellAt(glm::vec2 p, uint32_t& i, uint32_t& j) const
	{
		const glm::vec2 c = (p - m_World.Min()) / m_Cell;
		if (c.x < 0.0f || c.y < 0.0f || c.x >= static_cast<float>(m_N) || c.y >= static_cast<float>(m_N)) return false;
		i = static_cast<uint32_t>(c.x);
		j = static_cast<uint32_t>(c.y);
		return true;
	}

	const SummaryCell* NomadWorld::CellPtr(glm::vec2 p) const
	{
		uint32_t i = 0, j = 0;
		return CellAt(p, i, j) ? &m_World.At(i, j) : nullptr;
	}

	const Band* NomadWorld::Find(int id) const
	{
		for (const Band& b : m_Bands)
			if (b.Id == id) return &b;
		return nullptr;
	}

	bool NomadWorld::Explored(int band, uint32_t i, uint32_t j) const
	{
		if (band < 0 || band >= static_cast<int>(m_Explored.size()) || i >= m_N || j >= m_N) return false;
		return m_Explored[static_cast<size_t>(band)][Index(i, j)] != 0;
	}

	void NomadWorld::Log(int band, const std::string& text) { m_Events.push_back({ m_Day, band, text }); }

	// The first camps: land with food enough, a climate a band can live in, far from each other (the spacing loosens if the land is short).
	void NomadWorld::Place()
	{
		double sum = 0.0;
		size_t land = 0;
		for (uint32_t j = 0; j < m_N; ++j)
			for (uint32_t i = 0; i < m_N; ++i)
				if (m_World.At(i, j).Land()) { sum += m_World.At(i, j).MeanFood(); ++land; }
		const float meanFood = land ? static_cast<float>(sum / static_cast<double>(land)) : 0.0f;
		const size_t count = static_cast<size_t>(std::max(0, m_Params.Bands));
		m_Explored.assign(count, std::vector<uint8_t>(static_cast<size_t>(m_N) * m_N, 0));
		m_Road.assign(static_cast<size_t>(m_N) * m_N, 0.0f);
		float spacing = m_Params.StartSpacing;
		for (size_t b = 0; b < count; ++b)
		{
			bool placed = false;
			for (int round = 0; round < 8 && !placed; ++round, spacing *= 0.8f)
				for (int attempt = 0; attempt < 600 && !placed; ++attempt)
				{
					const uint32_t i = std::min(m_N - 1, static_cast<uint32_t>(Uniform(m_Params.Seed, 11, b * 100003ull + static_cast<uint64_t>(round), static_cast<uint64_t>(attempt) * 2) * static_cast<float>(m_N)));
					const uint32_t j = std::min(m_N - 1, static_cast<uint32_t>(Uniform(m_Params.Seed, 11, b * 100003ull + static_cast<uint64_t>(round), static_cast<uint64_t>(attempt) * 2 + 1) * static_cast<float>(m_N)));
					const SummaryCell& c = m_World.At(i, j);
					if (!c.Land() || c.MeanFood() < 0.7f * meanFood || c.Temperature < -3.0f || c.Temperature > 27.0f) continue;
					const glm::vec2 p = m_World.CellCentre(i, j);
					bool far = true;
					for (const Band& o : m_Bands) far = far && glm::length(o.Position - p) >= spacing;
					if (!far) continue;
					Band band;
					band.Id = static_cast<int>(b);
					band.Name = BandName(m_Params.Seed, band.Id, m_Bands);
					band.Player = band.Id == m_Params.PlayerBand;
					band.Position = band.Destination = p;
					band.Population = m_Params.StartPopulation;
					band.Stores = m_Params.StartPopulation * 10.0f;
					band.State = BandState::Camped;
					band.Camps = 1;
					band.CampSites.push_back(p);
					band.Trail.push_back(p);
					band.TrailDay.push_back(0);
					m_Bands.push_back(band);
					placed = true;
				}
		}
		m_Pick.assign(m_Bands.size(), -1);
		m_Planning.assign(m_Bands.size(), 0);
		for (Band& b : m_Bands)
		{
			Reveal(b, b.Position);
			const SiteScore s = EvaluateSite(b.Position, b.Id);
			b.BestSite = b.Position;
			b.BestScore = s.Total;
			Log(b.Id, b.Name + " camps at " + Fixed(b.Position.x, 0) + " " + Fixed(b.Position.y, 0));
		}
	}

	bool NomadWorld::Order(int band, const BandOrder& order)
	{
		if (band < 0 || band >= static_cast<int>(m_Bands.size())) return false;
		Band& b = m_Bands[static_cast<size_t>(band)];
		if (!b.Alive() || b.State == BandState::Settled) return false;
		b.Order = order;
		b.Settling = false;
		b.Wintering = false;
		if (order.HasTarget && (order.Kind == BandOrderKind::GoTo || order.Kind == BandOrderKind::Camp || order.Kind == BandOrderKind::Forage ||
			order.Kind == BandOrderKind::Settle))
		{
			b.Settling = order.Kind == BandOrderKind::Settle;
			if (!SetOff(b, order.Target))
			{
				if (b.Settling) SettleHere(b);
				else MakeCamp(b);
			}
		}
		else if (order.Kind == BandOrderKind::Settle)
			SettleHere(b);
		else if ((order.Kind == BandOrderKind::Camp || order.Kind == BandOrderKind::Forage) && b.State == BandState::Moving)
			MakeCamp(b);
		Log(b.Id, b.Name + " ordered: " + DescribeBandOrder(order));
		return true;
	}

	bool NomadWorld::SetDetailed(int band, bool detailed)
	{
		if (band < 0 || band >= static_cast<int>(m_Bands.size()) || !m_Bands[static_cast<size_t>(band)].Alive()) return false;
		Band& b = m_Bands[static_cast<size_t>(band)];
		if (b.Detailed == detailed) return true;
		b.Detailed = detailed;
		Log(b.Id, b.Name + (detailed ? " is simulated in full" : " is simulated abstractly again"));
		return true;
	}

	bool NomadWorld::SyncDetailed(int band, float population, float storeDays, float fields)
	{
		if (band < 0 || band >= static_cast<int>(m_Bands.size())) return false;
		Band& b = m_Bands[static_cast<size_t>(band)];
		if (!b.Detailed) return false;
		b.Population = std::max(0.0f, population);
		b.Stores = std::max(0.0f, storeDays) * b.Population;
		b.Fields = std::max(0.0f, fields);
		if (b.Population < 1.0f && b.Alive())
		{
			b.Died = m_Day;
			Log(b.Id, b.Name + " is no more");
		}
		return true;
	}

	bool NomadWorld::Know(int band, const std::string& tech, const std::string& how)
	{
		if (band < 0 || band >= static_cast<int>(m_Bands.size()) || !m_Bands[static_cast<size_t>(band)].Alive()) return false;
		Band& b = m_Bands[static_cast<size_t>(band)];
		if (KnowsTech(b, tech)) return false;
		for (size_t i = 0; i < m_Params.Ages.size(); ++i)
			if (m_Params.Ages[i].Tech == tech) { AgeLearned(b, static_cast<int>(i), how); return true; }
		for (int k = 0; k < kBandSkillCount; ++k)
			if (tech == BandSkillTech(static_cast<BandSkill>(k)))
			{
				b.Skills |= 1u << static_cast<unsigned>(k);
				Log(b.Id, b.Name + " learns " + tech + " (" + how + ")");
				SkillAges(b, how);
				return true;
			}
		return false;
	}

	// ---- Scores --------------------------------------------------------------------------------------------------------------------------

	SiteScore NomadWorld::EvaluateSite(glm::vec2 position, int self, int knower) const
	{
		if (knower == -2) knower = self;
		SiteScore s;
		uint32_t ci = 0, cj = 0;
		if (!CellAt(position, ci, cj)) return s;
		const SummaryCell& centre = m_World.At(ci, cj);
		if (!centre.Land()) return s;
		const float radius = m_Params.SettledRadius;
		double food = 0.0, winter = 0.0, fert = 0.0, wood = 0.0, heights = 0.0, nearHeights = 0.0;
		int land = 0, near = 0, nearWater = 0, nearCells = 0, fertile = 0;
		for (const Offset& o : m_Offsets)
		{
			if (o.Distance > radius) break;
			const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			const SummaryCell& c = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
			if (o.Distance <= 1500.0f)
			{
				++nearCells;
				if (!c.Land()) ++nearWater;
				else { nearHeights += c.Height; ++near; }
			}
			if (!c.Land()) continue;
			++land;
			food += c.MeanFood();
			winter += c.Food(3);
			fert += c.Fertility;
			fertile += c.Fertility >= 0.45f ? 1 : 0;
			wood += Mean(YieldOf(c, WorldResource::Wood));
			heights += c.Height;
			s.Found |= c.Materials;
		}
		if (land == 0) return s;
		// A village of sixty people lives off what its land gives (before its fields).
		const float target = 60.0f;
		s.Food = std::clamp(static_cast<float>(0.6 * food + 0.4 * winter) / target, 0.0f, 1.0f);
		s.Water = 1.0f - Smooth(400.0f, 2500.0f, centre.FreshWater);
		const float meanFert = static_cast<float>(fert / land);
		s.Fertility = std::clamp(0.7f * meanFert / 0.6f + 0.3f * static_cast<float>(fertile) / static_cast<float>(land) / 0.4f, 0.0f, 1.0f);
		auto has = [&](WorldMaterial m) { return (s.Found & MaterialBit(m)) != 0; };
		float mat = 0.0f;
		mat += has(WorldMaterial::Clay) ? 0.24f : 0.0f;
		mat += has(WorldMaterial::Stone) ? 0.16f : 0.0f;
		mat += has(WorldMaterial::Flint) ? 0.16f : 0.0f;
		mat += has(WorldMaterial::WildGrain) ? 0.2f : 0.0f;
		mat += has(WorldMaterial::Reed) ? 0.08f : 0.0f;
		mat += has(WorldMaterial::Salt) ? 0.08f : 0.0f;
		mat += (has(WorldMaterial::Copper) || has(WorldMaterial::Tin) || has(WorldMaterial::Iron)) ? 0.08f : 0.0f;
		s.Materials = std::clamp(mat, 0.0f, 1.0f);
		s.Wood = std::clamp(static_cast<float>(wood / land) / 0.02f, 0.0f, 1.0f);
		const float winterT = centre.SeasonTemperature(3), summerT = centre.SeasonTemperature(1);
		s.Climate = Smooth(-16.0f, 3.0f, winterT) * Smooth(8.0f, 16.0f, summerT) * (1.0f - Smooth(30.0f, 38.0f, summerT));
		const float rise = near ? (centre.Height - static_cast<float>(nearHeights / near)) / 40.0f : 0.0f;
		s.Defense = std::clamp(0.5f * std::max(0.0f, rise) + 2.0f * static_cast<float>(nearWater) / static_cast<float>(std::max(1, nearCells)), 0.0f, 1.0f);
		float crowd = 0.0f;
		for (const Band& o : m_Bands)
		{
			if (o.Id == self || !o.Alive()) continue;
			const float d = glm::length(o.Position - position);
			if (d < 2.5f * radius) crowd += (o.State == BandState::Settled ? 0.6f : 0.3f) * (1.0f - d / (2.5f * radius));
		}
		s.Room = std::clamp(1.0f - crowd, 0.0f, 1.0f);
		s.Total = 0.22f * s.Food + 0.17f * s.Water + 0.2f * s.Fertility + 0.15f * s.Materials + 0.08f * s.Wood + 0.08f * s.Climate +
			0.05f * s.Defense + 0.05f * s.Room;
		s.CanFarm = meanFert >= 0.4f && has(WorldMaterial::WildGrain) && (has(WorldMaterial::Clay) || has(WorldMaterial::Flint) || has(WorldMaterial::Stone));
		auto warn = [&](SiteWarning w, bool on) { if (on) s.Warnings |= static_cast<uint16_t>(w); };
		warn(SiteWarning::NoWater, s.Water < 0.3f);
		warn(SiteWarning::LittleFood, s.Food < 0.4f);
		warn(SiteWarning::Infertile, s.Fertility < 0.35f);
		warn(SiteWarning::NoClay, !has(WorldMaterial::Clay));
		warn(SiteWarning::NoStone, !has(WorldMaterial::Stone) && !has(WorldMaterial::Flint));
		warn(SiteWarning::NoWood, s.Wood < 0.3f);
		warn(SiteWarning::HarshCold, winterT < -8.0f);
		warn(SiteWarning::Crowded, s.Room < 0.5f);
		warn(SiteWarning::Steep, centre.Travel > 2.2f);
		warn(SiteWarning::Flooding, centre.Water == WorldWater::River);
		// The metal of the ages, for a band that knows pottery: a deposit within the land, or (memory) one it has seen within an expedition's reach.
		// Only on a site it could live on (it can farm, with water and food enough): the metal breaks a tie, it never makes up for the land.
		if (!m_Params.Ages.empty() && s.CanFarm && !s.Has(SiteWarning::NoWater) && !s.Has(SiteWarning::LittleFood) && knower >= 0 && knower < static_cast<int>(m_Bands.size()) && m_Bands[static_cast<size_t>(knower)].Knows(BandSkill::Pottery))
		{
			MaterialMask metal = 0;
			for (const NomadAge& a : m_Params.Ages) if (a.Studied) metal |= a.Materials;
			if (s.Found & metal) s.Metal = 1.0f;
			else
			{
				const float reach = m_Params.ExpeditionDays * m_Params.WalkPerDay;
				const std::vector<uint8_t>& seen = m_Explored[static_cast<size_t>(knower)];
				for (int m = 0; m < kWorldMaterialCount; ++m)
				{
					if (!(metal & MaterialBit(static_cast<WorldMaterial>(m))) || m_Deposit[static_cast<size_t>(m)].empty()) continue;
					const uint32_t c = m_Deposit[static_cast<size_t>(m)][Index(ci, cj)];
					if (c == 0xffffffffu || !seen[c]) continue;
					const float d = glm::length(m_World.CellCentre(c % m_N, c / m_N) - position);
					if (d < reach) s.Metal = std::max(s.Metal, 0.5f * (1.0f - d / reach));
				}
			}
			s.Total += m_Params.MetalSite * s.Metal;
		}
		return s;
	}

	float NomadWorld::Unexplored(const Band& b, glm::vec2 p, float radius) const
	{
		uint32_t ci = 0, cj = 0;
		if (!CellAt(p, ci, cj)) return 0.0f;
		const std::vector<uint8_t>& seen = m_Explored[static_cast<size_t>(b.Id)];
		int total = 0, unseen = 0;
		for (size_t k = 0; k < m_Offsets.size(); k += 3)
		{
			const Offset& o = m_Offsets[k];
			if (o.Distance > radius) break;
			const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			++total;
			unseen += seen[Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj))] ? 0 : 1;
		}
		return total ? static_cast<float>(unseen) / static_cast<float>(total) : 0.0f;
	}

	float NomadWorld::FoodNow(glm::vec2 p, float radius) const
	{
		uint32_t ci = 0, cj = 0;
		if (!CellAt(p, ci, cj)) return 0.0f;
		double sum = 0.0;
		for (const Offset& o : m_Offsets)
		{
			if (o.Distance > radius) break;
			const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			const size_t k = Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
			const SummaryCell& c = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
			if (!c.Land()) continue;
			const Stock& st = m_Stocks[k];
			sum += 0.5f * st.Plants + std::max(0.0f, st.Game - m_Params.PreyFloor * Mean(YieldOf(c, WorldResource::Game)) * kGameDays) +
				std::max(0.0f, st.Fish - m_Params.PreyFloor * Mean(YieldOf(c, WorldResource::Fish)) * kFishDays);
		}
		return static_cast<float>(sum);
	}

	// Where to camp next: food standing around it, land the band has not seen, fresh water near; before the winter, firewood and a milder
	// spot; the farther, the worse.
	float NomadWorld::CampScore(const Band& b, glm::vec2 p, bool wintering) const
	{
		const SummaryCell* c = CellPtr(p);
		if (!c || !c->Land()) return -1.0f;
		const float food = std::clamp(FoodNow(p, m_Params.ForageRadius) / std::max(1.0f, b.Population * m_Params.CampDays * 2.0f), 0.0f, 1.0f);
		const float water = 1.0f - Smooth(300.0f, 2000.0f, c->FreshWater);
		const float distance = glm::length(p - b.Position) / m_Params.MoveRange;
		float score = 0.45f * food + 0.15f * water - 0.15f * distance;
		if (wintering)
		{
			const float wood = std::clamp(Mean(YieldOf(*c, WorldResource::Wood)) / 0.02f, 0.0f, 1.0f);
			score += 0.2f * wood + 0.2f * Smooth(-15.0f, 5.0f, c->SeasonTemperature(3));
		}
		else
			score += 0.3f * Unexplored(b, p, m_Params.SightRadius * 1.5f);
		return score;
	}

	// ---- A day ---------------------------------------------------------------------------------------------------------------------------

	void NomadWorld::RunDays(int days)
	{
		for (int d = 0; d < days; ++d) Step();
	}

	void NomadWorld::Step()
	{
		Think();
		const size_t n = m_Bands.size();
		for (size_t k = 0; k < n; ++k)
		{
			Band& b = m_Bands[(k + static_cast<size_t>(m_Day)) % n];
			if (b.Alive() && !b.Detailed) Act(b);
		}
		Meet();
		Banditry();
		if (m_Day % 365 == 240) { Grow(); Fission(); }
		if (m_Day > 0 && m_Params.TradeEvery > 0 && m_Day % m_Params.TradeEvery == 0) Peoples();
		Regrow();
		++m_Day;
	}

	void NomadWorld::Regrow()
	{
		const int s = Season();
		Jobs::ForEach(m_N, [&](size_t row)
		{
			const uint32_t j = static_cast<uint32_t>(row);
			for (uint32_t i = 0; i < m_N; ++i)
			{
				const SummaryCell& c = m_World.At(i, j);
				if (!c.Land()) continue;
				Stock& st = m_Stocks[Index(i, j)];
				const float p = YieldOf(c, WorldResource::Plants)[static_cast<size_t>(s)];
				st.Plants = std::min(p * kPlantDays, st.Plants + p);
				auto animals = [&](float& stock, const SeasonValues& y, float days)
				{
					const float mean = Mean(y);
					if (mean <= 0.0f) return;
					const float cap = mean * days, r = 4.0f / days, season = y[static_cast<size_t>(s)] / mean;
					stock = std::min(cap, stock + r * stock * (1.0f - stock / cap) * season + 0.001f * cap);
				};
				animals(st.Game, YieldOf(c, WorldResource::Game), kGameDays);
				animals(st.Fish, YieldOf(c, WorldResource::Fish), kFishDays);
			}
		}, 8);
	}

	// Phase 1. Which bands look for a new place today (serially: cheap), their candidates (serially: the draws), then every candidate's
	// scores in parallel (the costly part: each reads the land and the stocks of yesterday and writes only its own record), then each band's
	// choice (serially, by band).
	void NomadWorld::Think()
	{
		m_Candidates.clear();
		const int season = Season();
		const int doy = m_Day % 365;
		for (size_t k = 0; k < m_Bands.size(); ++k)
		{
			Band& b = m_Bands[k];
			m_Pick[k] = -1;
			m_Planning[k] = 0;
			if (!b.Alive() || b.Detailed || b.State == BandState::Settled || b.State == BandState::Moving) continue;
			const BandOrderKind order = b.Order.Kind;
			if (order == BandOrderKind::Camp || order == BandOrderKind::Forage || order == BandOrderKind::Settle || order == BandOrderKind::GoTo)
				continue;
			bool plan = false;
			if (order == BandOrderKind::Explore) plan = true;
			else
			{
				// Auto: the AI's own settling first (the player's band's only while the player leaves it to itself: PlayerSettlesAuto).
				// A band of the AI settles in spring (so there is time to clear the first fields), on the best site it knows, once it
				// knows how to till and the site can be farmed; after three years of wandering, on a good site anyway.
				if (b.Bandit)
				{
					// Bandits go for the nearest village (or band) with food that is not their own and they did not rob lately.
					int target = -1;
					float bestD = 20000.0f;
					for (const Band& o : m_Bands)
					{
						if (!o.Alive() || o.Bandit || o.Id == b.Origin || o.Stores < 2.0f * o.Population) continue;
						if (o.Id == b.LastTarget && m_Day - b.LastRaidDay < 90) continue;
						const float d = glm::length(o.Position - b.Position);
						if (d < bestD) { bestD = d; target = o.Id; }
					}
					if (target >= 0 && bestD > 0.5f * kMeetDistance && SetOff(b, m_Bands[static_cast<size_t>(target)].Position)) continue;
				}
				// (the player's band too, with no order of the player's: NomadParams::PlayerSettlesAuto)
				bool settle = (!b.Player || m_Params.PlayerSettlesAuto) && !b.Bandit && b.BestScore >= m_Params.SettleScore && season == 0 &&
					((m_Day >= static_cast<int>(m_Params.SettleAfterDays) && b.Knows(BandSkill::Tillage)) ||
					 (m_Day >= 120 && b.Knows(BandSkill::Tillage) && b.BestScore >= m_Params.SettleScore + 0.1f) || m_Day >= 3 * 365);
				if (settle)
				{
					// Look again: another band may have settled by it since (the AI does not settle where it would be crowded or go hungry).
					const SiteScore now = EvaluateSite(b.BestSite, b.Id);
					b.BestScore = now.Total;
					settle = now.Total >= m_Params.SettleScore && !now.Has(SiteWarning::Crowded) && !now.Has(SiteWarning::LittleFood) &&
						(now.CanFarm || m_Day >= 3 * 365);
					if (!settle) b.BestScore *= 0.6f;   // look for a better one
				}
				if (settle)
				{
					b.Settling = true;
					if (!SetOff(b, b.BestSite)) { SettleHere(b); continue; }
					Log(b.Id, b.Name + " goes to settle at " + Fixed(b.BestSite.x, 0) + " " + Fixed(b.BestSite.y, 0) + " (score " + Fixed(b.BestScore, 2) + ")");
					continue;
				}
				const bool starving = b.Satisfaction < 0.6f;
				if (b.Wintering && !starving && !(season == 0 && doy > 20)) continue;
				b.Wintering = false;
				plan = starving || b.Satisfaction < 0.8f || b.CampDays >= static_cast<int>(m_Params.CampDays);
				// In late autumn a band moves once more to where it will spend the winter, and stays.
				if (season == 2 && doy > 230 && b.CampDays >= 4) plan = true;
			}
			if (!plan) continue;
			m_Planning[k] = 1;
			const bool explore = order == BandOrderKind::Explore;
			const glm::vec2 centre = explore ? b.Order.Target : b.Position;
			const float range = explore ? b.Order.Radius : m_Params.MoveRange;
			for (int c = 0; c < kCandidates; ++c)
			{
				const float a = 6.2831853f * Uniform(m_Params.Seed, 31u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(b.Id), static_cast<uint64_t>(c) * 2);
				const float r = range * std::sqrt(std::max(0.02f, Uniform(m_Params.Seed, 31u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(b.Id), static_cast<uint64_t>(c) * 2 + 1)));
				Candidate cand;
				cand.Band = static_cast<int>(k);
				cand.Position = centre + glm::vec2(std::cos(a), std::sin(a)) * r;
				m_Candidates.push_back(cand);
			}
		}
		if (m_Candidates.empty()) return;
		const bool winterPlan = season == 2 && doy > 230;
		Jobs::ForEach(m_Candidates.size(), [&](size_t k)
		{
			Candidate& c = m_Candidates[k];
			const Band& b = m_Bands[static_cast<size_t>(c.Band)];
			if (b.Order.Kind == BandOrderKind::Explore)
			{
				const SummaryCell* cell = CellPtr(c.Position);
				c.Score = (cell && cell->Land()) ? Unexplored(b, c.Position, m_Params.SightRadius) - 0.1f * glm::length(c.Position - b.Position) / b.Order.Radius : -1.0f;
			}
			else
				c.Score = CampScore(b, c.Position, winterPlan);
			// What it knows of a place it has seen counts towards where it might settle one day.
			uint32_t i = 0, j = 0;
			if (CellAt(c.Position, i, j) && m_Explored[static_cast<size_t>(c.Band)][Index(i, j)]) c.Site = EvaluateSite(c.Position, b.Id);
		}, 4);
		for (size_t k = 0; k < m_Candidates.size(); ++k)
		{
			const Candidate& c = m_Candidates[k];
			Band& b = m_Bands[static_cast<size_t>(c.Band)];
			if (c.Site.Total > b.BestScore) { b.BestScore = c.Site.Total; b.BestSite = c.Position; }
			const int pick = m_Pick[static_cast<size_t>(c.Band)];
			if (c.Score > -0.5f && (pick < 0 || c.Score > m_Candidates[static_cast<size_t>(pick)].Score)) m_Pick[static_cast<size_t>(c.Band)] = static_cast<int>(k);
		}
		for (size_t k = 0; k < m_Bands.size(); ++k)
		{
			if (!m_Planning[k]) continue;
			Band& b = m_Bands[k];
			const int pick = m_Pick[k];
			if (b.Order.Kind == BandOrderKind::Explore && (pick < 0 || m_Candidates[static_cast<size_t>(pick)].Score < 0.05f))
			{
				Log(b.Id, b.Name + " has explored the area around " + Fixed(b.Order.Target.x, 0) + " " + Fixed(b.Order.Target.y, 0));
				b.Order = BandOrder{ BandOrderKind::Camp };
				continue;
			}
			if (pick < 0) continue;
			if (!SetOff(b, m_Candidates[static_cast<size_t>(pick)].Position)) { b.CampDays = 0; continue; }
			b.Wintering = winterPlan && b.Order.Kind == BandOrderKind::Auto;
		}
	}

	void NomadWorld::Act(Band& b)
	{
		if (b.State == BandState::Moving) Walk(b);
		const bool moving = b.State == BandState::Moving;
		float radius = m_Params.ForageRadius;
		if (moving) radius *= 0.35f;
		else if (b.State == BandState::Settled) radius = VillageRadius(b);   // (the land it works: it widens as it grows, Grow)
		Gather(b, radius);
		if (b.State != BandState::Moving) ++b.CampDays;
		Learn(b);
		if (b.State == BandState::Settled)
		{
			Farm(b);
			StudyAges(b);
			if (m_Day % 365 == 150) Expedition(b);
		}
		Live(b);
	}

	bool NomadWorld::FindPath(glm::vec2 from, glm::vec2 to, std::vector<glm::vec2>& out) const
	{
		out.clear();
		uint32_t si = 0, sj = 0, ti = 0, tj = 0;
		if (!CellAt(from, si, sj)) return false;
		if (!CellAt(to, ti, tj))
		{
			const glm::vec2 lo = m_World.Min() + 1.0f, hi = m_World.Min() + static_cast<float>(m_N) * m_Cell - 1.0f;
			to = glm::clamp(to, lo, hi);
			CellAt(to, ti, tj);
		}
		if (si == ti && sj == tj) { out.push_back(to); return true; }
		const size_t goal = Index(ti, tj);
		const int N = static_cast<int>(m_N);
		// A window around the two ends bounds the search (the bands look for places within a day or two).
		const int margin = static_cast<int>(12000.0f / m_Cell);
		const int i0 = std::max(0, static_cast<int>(std::min(si, ti)) - margin), i1 = std::min(N - 1, static_cast<int>(std::max(si, ti)) + margin);
		const int j0 = std::max(0, static_cast<int>(std::min(sj, tj)) - margin), j1 = std::min(N - 1, static_cast<int>(std::max(sj, tj)) + margin);
		const int w = i1 - i0 + 1, h = j1 - j0 + 1;
		auto local = [&](int i, int j) { return static_cast<size_t>(j - j0) * static_cast<size_t>(w) + static_cast<size_t>(i - i0); };
		std::vector<float> g(static_cast<size_t>(w) * static_cast<size_t>(h), 1e30f);
		std::vector<int32_t> parent(g.size(), -1);
		std::vector<uint8_t> closed(g.size(), 0);
		auto heuristic = [&](int i, int j)
		{
			const float dx = static_cast<float>(std::abs(i - static_cast<int>(ti))), dy = static_cast<float>(std::abs(j - static_cast<int>(tj)));
			return (std::max(dx, dy) + 0.41421356f * std::min(dx, dy));
		};
		struct Node { float F; int32_t K; };
		auto worse = [](const Node& a, const Node& b) { return a.F > b.F || (a.F == b.F && a.K > b.K); };
		std::vector<Node> open;
		const size_t ls = local(static_cast<int>(si), static_cast<int>(sj));
		g[ls] = 0.0f;
		open.push_back({ heuristic(static_cast<int>(si), static_cast<int>(sj)), static_cast<int32_t>(ls) });
		size_t best = ls;
		float bestH = heuristic(static_cast<int>(si), static_cast<int>(sj));
		bool found = false;
		auto land = [&](int i, int j) { return m_World.At(static_cast<uint32_t>(i), static_cast<uint32_t>(j)).Land(); };
		while (!open.empty())
		{
			std::pop_heap(open.begin(), open.end(), worse);
			const Node n = open.back();
			open.pop_back();
			const size_t k = static_cast<size_t>(n.K);
			if (closed[k]) continue;
			closed[k] = 1;
			const int i = i0 + static_cast<int>(k % static_cast<size_t>(w)), j = j0 + static_cast<int>(k / static_cast<size_t>(w));
			const float hh = heuristic(i, j);
			if (hh < bestH) { bestH = hh; best = k; }
			if (Index(static_cast<uint32_t>(i), static_cast<uint32_t>(j)) == goal) { found = true; best = k; break; }
			for (int dj = -1; dj <= 1; ++dj)
				for (int di = -1; di <= 1; ++di)
				{
					if (!di && !dj) continue;
					const int ii = i + di, jj = j + dj;
					if (ii < i0 || jj < j0 || ii > i1 || jj > j1 || !land(ii, jj)) continue;
					if (di && dj && (!land(i + di, j) || !land(i, j + dj))) continue;   // no cutting a corner of the water
					const size_t nk = local(ii, jj);
					if (closed[nk]) continue;
					const SummaryCell& c = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
					const float step = (di && dj ? 1.41421356f : 1.0f) * TravelAt(c, Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj)));
					if (g[k] + step < g[nk])
					{
						g[nk] = g[k] + step;
						parent[nk] = static_cast<int32_t>(k);
						open.push_back({ g[nk] + heuristic(ii, jj), static_cast<int32_t>(nk) });
						std::push_heap(open.begin(), open.end(), worse);
					}
				}
		}
		if (best == ls) return false;
		std::vector<glm::vec2> rev;
		for (int32_t k = static_cast<int32_t>(best); k >= 0 && static_cast<size_t>(k) != ls; k = parent[static_cast<size_t>(k)])
		{
			const int i = i0 + k % w, j = j0 + k / w;
			rev.push_back(m_World.CellCentre(static_cast<uint32_t>(i), static_cast<uint32_t>(j)));
		}
		out.assign(rev.rbegin(), rev.rend());
		if (found) out.back() = to;
		return true;
	}

	bool NomadWorld::SetOff(Band& b, glm::vec2 to)
	{
		std::vector<glm::vec2> path;
		if (!FindPath(b.Position, to, path) || path.empty() || glm::length(path.back() - b.Position) < kStep) return false;
		b.Path = std::move(path);
		b.Destination = b.Path.back();
		b.State = BandState::Moving;
		return true;
	}

	void NomadWorld::Walk(Band& b)
	{
		const int season = Season();
		const SummaryCell* here = CellPtr(b.Position);
		float budget = m_Params.WalkPerDay * ((season == 3 && here && here->SeasonTemperature(3) < -5.0f) ? 0.6f : 1.0f);
		float sinceReveal = 0.0f, walked = 0.0f;
		size_t next = 0;
		while (budget > 0.0f && next < b.Path.size())
		{
			const glm::vec2 to = b.Path[next] - b.Position;
			const float left = glm::length(to);
			if (left < 1.0f) { ++next; continue; }
			uint32_t wi = 0, wj = 0;
			const bool inside = CellAt(b.Position + to * std::min(1.0f, kStep / left), wi, wj);
			const SummaryCell* c = inside ? &m_World.At(wi, wj) : nullptr;
			const float travel = (c && c->Land()) ? TravelAt(*c, Index(wi, wj)) : 1.0f;
			const float step = std::min(left, std::min(kStep, budget / travel));
			if (step <= 0.5f) break;
			b.Position += to / left * step;
			budget -= step * travel;
			walked += step;
			sinceReveal += step;
			if (sinceReveal >= 2000.0f) { Reveal(b, b.Position); sinceReveal = 0.0f; }
		}
		b.Path.erase(b.Path.begin(), b.Path.begin() + static_cast<std::ptrdiff_t>(next));
		b.Walked += walked * 0.001f;
		Reveal(b, b.Position);
		if (walked > 0.0f)
		{
			if (b.Trail.size() >= kMaxTrail)
			{
				// the oldest go (the map shows the last years of it: the old ones fade anyway)
				b.Trail.erase(b.Trail.begin(), b.Trail.begin() + static_cast<std::ptrdiff_t>(kMaxTrail / 6));
				b.TrailDay.erase(b.TrailDay.begin(), b.TrailDay.begin() + static_cast<std::ptrdiff_t>(std::min(b.TrailDay.size(), kMaxTrail / 6)));
			}
			b.Trail.push_back(b.Position);
			b.TrailDay.push_back(m_Day);
		}
		if (b.Path.empty())
		{
			b.Destination = b.Position;
			if (b.Settling && (!b.Player || m_Params.PlayerSettlesAuto) && b.Order.Kind == BandOrderKind::Auto && EvaluateSite(b.Position, b.Id).Has(SiteWarning::Crowded))
			{
				// Another band settled here first: the AI camps and looks for another site.
				b.Settling = false;
				b.BestScore *= 0.5f;
				Log(b.Id, b.Name + " finds its site taken and moves on");
			}
			if (b.Settling) { SettleHere(b); return; }
			MakeCamp(b);
			if (b.Order.Kind == BandOrderKind::GoTo) b.Order = BandOrder{ BandOrderKind::Camp };
		}
	}

	void NomadWorld::MakeCamp(Band& b)
	{
		b.State = BandState::Camped;
		b.Path.clear();
		b.Destination = b.Position;
		b.CampDays = 0;
		++b.Camps;
		b.CampSites.push_back(b.Position);
		const SiteScore s = EvaluateSite(b.Position, b.Id);
		if (s.Total > b.BestScore) { b.BestScore = s.Total; b.BestSite = b.Position; }
	}

	void NomadWorld::SettleHere(Band& b)
	{
		b.State = BandState::Settled;
		b.Settling = false;
		b.Wintering = false;
		b.Order = BandOrder{};
		b.SettledDay = m_Day;
		b.CampDays = 0;
		b.Destination = b.Position;
		b.Path.clear();
		b.Site = EvaluateSite(b.Position, b.Id);
		b.CampSites.push_back(b.Position);
		UpdateLand(b);
		Log(b.Id, b.Name + " settles at " + Fixed(b.Position.x, 0) + " " + Fixed(b.Position.y, 0) + ": score " + Fixed(b.Site.Total, 2) +
			", warnings: " + b.Site.WarningsText() + (b.Site.CanFarm ? ", can farm" : ", cannot farm yet"));
	}

	void NomadWorld::Gather(Band& b, float radius)
	{
		uint32_t ci = 0, cj = 0;
		if (!CellAt(b.Position, ci, cj)) return;
		const int season = Season();
		const SummaryCell& here = m_World.At(ci, cj);
		const bool moving = b.State == BandState::Moving;
		const float winterT = here.SeasonTemperature(3);
		const float coldness = std::clamp((5.0f - here.SeasonTemperature(season)) / 20.0f, 0.0f, 1.5f);
		float need = b.Population * (1.0f + (moving ? 0.25f * coldness : 0.0f));
		float storeDays = moving ? m_Params.CarryDays : (b.State == BandState::Settled ? m_Params.VillageStoreDays : m_Params.CampStoreDays + 3.0f * std::max(0.0f, -winterT));
		if (b.Knows(BandSkill::FoodStorage) || b.Knows(BandSkill::Pottery)) storeDays *= 1.25f;
		const float cap = b.Population * storeDays;
		const float room = std::max(0.0f, cap - b.Stores);
		const float extra = b.Order.Kind == BandOrderKind::Camp ? 0.3f : (season == 2 || b.Order.Kind == BandOrderKind::Forage ? 1.2f : 0.7f);
		const float want = need + std::min(room, need * extra);
		const float fishSkill = b.Knows(BandSkill::Fishing) ? 1.4f : 1.0f;
		float got = 0.0f, wood = 0.0f;
		for (const Offset& o : m_Offsets)
		{
			if (o.Distance > radius) break;
			const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			const SummaryCell& c = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
			if (!c.Land()) continue;
			if (o.Distance <= 1500.0f) wood += Mean(YieldOf(c, WorldResource::Wood));
			if (got >= want) continue;
			Stock& st = m_Stocks[Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj))];
			const float e = std::clamp((1.0f - 0.5f * o.Distance / std::max(radius, 1.0f)) / std::sqrt(c.Travel), 0.25f, 1.0f);
			const float plants = 0.5f * st.Plants;
			const float game = std::max(0.0f, st.Game - m_Params.PreyFloor * Mean(YieldOf(c, WorldResource::Game)) * kGameDays);
			const float fish = std::max(0.0f, st.Fish - m_Params.PreyFloor * Mean(YieldOf(c, WorldResource::Fish)) * kFishDays);
			const float avail = plants + game + fish * fishSkill;
			if (avail <= 0.0f) continue;
			const float take = std::min(avail, (want - got) / e);
			const float f = take / avail;
			st.Plants -= plants * f;
			st.Game -= game * f;
			st.Fish -= fish * f;
			got += take * e;
		}
		const float food = got + b.Stores;
		const float eaten = std::min(need, food);
		const float decay = b.State == BandState::Settled ? m_Params.GranaryDecay : m_Params.StoreDecay;
		b.Stores = std::min(cap, food - eaten) * (1.0f - decay * (here.SeasonTemperature(season) < 0.0f ? 0.5f : 1.0f));
		const float sat = need > 0.0f ? eaten / need : 1.0f;
		b.Satisfaction += (sat - b.Satisfaction) / 7.0f;
		b.YearSatisfaction += (sat - b.YearSatisfaction) / 120.0f;
		// The cold: a fire needs wood near the camp; on the move or without it, the cold kills (Live).
		const float warm = std::clamp(wood / std::max(0.001f, 0.0008f * b.Population), 0.0f, 1.0f);
		const float harm = coldness * (1.0f - warm) * (moving ? 1.5f : (b.State == BandState::Settled ? 0.5f : 1.0f));
		b.Cold += (harm - b.Cold) / 30.0f;
		b.Stores = std::max(0.0f, b.Stores);
		// Births and deaths (a day's share of the yearly rates): births follow how well it has eaten over the year (more in a village),
		// deaths add hunger and cold.
		const float hunger = std::max(0.0f, 0.8f - b.Satisfaction) / 0.8f;
		const float days = 1.0f / 365.0f;
		const float growth = m_Params.BirthRate * b.YearSatisfaction * b.YearSatisfaction * (b.State == BandState::Settled ? 1.35f : 1.0f);
		const float death = m_Params.DeathRate + m_Params.Starvation * hunger * hunger + m_Params.Cold * harm;
		b.Population = std::max(0.0f, b.Population * (1.0f + (growth - death) * days));
	}

	void NomadWorld::Live(Band& b)
	{
		if (b.Population < 3.0f)
		{
			b.Died = m_Day;
			Log(b.Id, b.Name + " is no more");
		}
	}

	void NomadWorld::Learn(Band& b)
	{
		if (b.State == BandState::Moving) return;
		uint32_t ci = 0, cj = 0;
		if (!CellAt(b.Position, ci, cj)) return;
		// How much of the land within a kilometre holds each material (the more of it, the more the band handles it and learns).
		std::array<int, kWorldMaterialCount> share{};
		int cells = 0, fishCells = 0;
		for (const Offset& o : m_Offsets)
		{
			if (o.Distance > 1000.0f) break;
			const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			const SummaryCell& c = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
			++cells;
			for (int m = 0; m < kWorldMaterialCount; ++m) share[static_cast<size_t>(m)] += (c.Materials & MaterialBit(static_cast<WorldMaterial>(m))) ? 1 : 0;
			fishCells += Mean(YieldOf(c, WorldResource::Fish)) > 0.0f ? 1 : 0;
		}
		if (cells == 0) return;
		const int season = Season();
		auto study = [&](BandSkill s, float amount)
		{
			if (b.Knows(s) || amount <= 0.0f) return;
			float& d = b.Study[static_cast<size_t>(s)];
			d += amount * (1.0f + m_Params.SpecialistYield * b.Specialists);   // (a village's specialists learn faster: Grow)
			if (d >= m_Params.LearnDays)
			{
				b.Skills |= 1u << static_cast<unsigned>(s);
				Log(b.Id, b.Name + " learns " + BandSkillTech(s));
				SkillAges(b, "the land");
			}
		};
		for (int m = 0; m < kWorldMaterialCount; ++m)
		{
			if (share[static_cast<size_t>(m)] == 0) continue;
			bool any = false;
			const BandSkill s = SkillOfMaterial(static_cast<WorldMaterial>(m), any);
			if (!any) continue;
			if (s == BandSkill::Smelting && (b.State != BandState::Settled || !b.Knows(BandSkill::Pottery))) continue;   // a kiln first
			if (StudiedSkill(s)) continue;   // (with the ladder of ages: worked out in a village with ore at hand, StudyAges)
			if (s == BandSkill::Tillage && season != 1 && season != 2) continue;   // the wild grain is watched as it ripens and seeds
			if (s == BandSkill::Pottery && !b.Knows(BandSkill::Basketry) && b.State != BandState::Settled) continue;   // a lined basket first
			const float part = static_cast<float>(share[static_cast<size_t>(m)]) / static_cast<float>(cells);
			study(s, std::min(1.0f, 0.25f + part));
		}
		study(BandSkill::Fishing, fishCells > 0 ? std::min(1.0f, 0.25f + static_cast<float>(fishCells) / static_cast<float>(cells)) : 0.0f);
	}

	void NomadWorld::Farm(Band& b)
	{
		if (!b.Knows(BandSkill::Tillage)) return;
		if (!b.Site.CanFarm)
		{
			b.Site = EvaluateSite(b.Position, b.Id);   // the land does not change, but a learned skill may now let it farm
			if (!b.Site.CanFarm) return;
		}
		const int doy = m_Day % 365;
		if (Season() <= 1 && doy < 150)
		{
			// The fertile land within reach bounds the fields.
			uint32_t ci = 0, cj = 0;
			CellAt(b.Position, ci, cj);
			float fertileHa = 0.0f;
			for (const Offset& o : m_Offsets)
			{
				if (o.Distance > VillageRadius(b)) break;
				const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
				if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
				const SummaryCell& c = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj));
				if (c.Land() && c.Fertility >= 0.35f) fertileHa += m_World.CellArea() * 100.0f * 0.5f;
			}
			const float most = std::min(b.Population * m_Params.FieldsPerPerson, fertileHa);
			const float tools = 1.0f + m_Params.AgeYield * static_cast<float>(StudiedAgesKnown(b));   // (metal axes clear faster)
			b.Fields = std::min(most, b.Fields + m_Params.ClearPerDay * b.Population * 0.5f * tools);
		}
		if (doy == 210 && b.Fields > 0.0f)
		{
			const SummaryCell* c = CellPtr(b.Position);
			const float fert = c ? std::max(0.2f, c->Fertility) : 0.2f;
			// the local wild grain the fields were sown from (H4: a richer landrace gives more)
			const float grain = c ? c->GrainQuality : 1.0f;
			const float harvest = b.Fields * m_Params.FieldYield * fert * grain * (1.0f + m_Params.SpecialistYield * b.Specialists)   // (its specialists: Grow)
				* (1.0f + m_Params.AgeYield * static_cast<float>(StudiedAgesKnown(b)));   // (and the sickles of its ages)
			b.Harvests += harvest;
			const float cap = b.Population * m_Params.VillageStoreDays * 1.25f;
			b.Stores = std::min(cap, b.Stores + harvest);
			Log(b.Id, b.Name + " harvests " + Fixed(b.Fields, 1) + " ha: " + Fixed(harvest, 0) + " person-days");
		}
	}

	void NomadWorld::Reveal(Band& b, glm::vec2 at)
	{
		uint32_t ci = 0, cj = 0;
		if (!CellAt(at, ci, cj)) return;
		std::vector<uint8_t>& seen = m_Explored[static_cast<size_t>(b.Id)];
		const float area = m_World.CellArea();
		for (const Offset& o : m_Offsets)
		{
			if (o.Distance > m_Params.SightRadius) break;
			const int ii = static_cast<int>(ci) + o.Di, jj = static_cast<int>(cj) + o.Dj;
			if (ii < 0 || jj < 0 || ii >= static_cast<int>(m_N) || jj >= static_cast<int>(m_N)) continue;
			uint8_t& s = seen[Index(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj))];
			if (s) continue;
			s = 1;
			b.ExploredKm2 += area;
			const MaterialMask m = m_World.At(static_cast<uint32_t>(ii), static_cast<uint32_t>(jj)).Materials;
			const MaterialMask fresh = static_cast<MaterialMask>(m & ~b.Seen);
			if (fresh)
			{
				b.Seen |= m;
				std::string names;
				for (int k = 0; k < kWorldMaterialCount; ++k)
					if (fresh & MaterialBit(static_cast<WorldMaterial>(k))) names += (names.empty() ? "" : ", ") + std::string(WorldMaterialName(static_cast<WorldMaterial>(k)));
				if (m_Day > 0) Log(b.Id, b.Name + " finds " + names);
			}
		}
	}

	float NomadWorld::TravelAt(const SummaryCell& c, size_t index) const
	{
		const float road = index < m_Road.size() ? m_Road[index] : 0.0f;
		return road > 0.0f ? std::max(0.5f, c.Travel * (1.0f - (1.0f - m_Params.RoadSpeed) * road)) : c.Travel;
	}

	namespace
	{
		uint64_t PairKey(int a, int b)
		{
			const auto lo = static_cast<uint64_t>(std::min(a, b)), hi = static_cast<uint64_t>(std::max(a, b));
			return lo << 32 | hi;
		}
	}

	float NomadWorld::Relation(int a, int b) const
	{
		const auto it = m_Relations.find(PairKey(a, b));
		return it == m_Relations.end() ? 0.0f : it->second;
	}

	void NomadWorld::Relate(int a, int b, float change)
	{
		float& r = m_Relations[PairKey(a, b)];
		const float before = r;
		r = std::clamp(r + change, -1.0f, 1.0f);
		const std::string& x = m_Bands[static_cast<size_t>(a)].Name;
		const std::string& y = m_Bands[static_cast<size_t>(b)].Name;
		if (before < m_Params.AllianceAt && r >= m_Params.AllianceAt) Log(a, x + " and " + y + " become allies");
		else if (before >= m_Params.AllianceAt && r < m_Params.AllianceAt) Log(a, x + " and " + y + " are allies no more");
		if (before > m_Params.WarAt && r <= m_Params.WarAt) Log(a, x + " and " + y + " go to war");
		else if (before <= m_Params.WarAt && r > m_Params.WarAt) Log(a, x + " and " + y + " make peace");
	}

	std::string NomadWorld::Propose(int from, int to, const std::string& what)
	{
		if (from == to || from < 0 || to < 0 || from >= static_cast<int>(m_Bands.size()) || to >= static_cast<int>(m_Bands.size())) return {};
		const Band& a = m_Bands[static_cast<size_t>(from)];
		const Band& b = m_Bands[static_cast<size_t>(to)];
		if (!a.Alive() || !b.Alive()) return {};
		const float r = Relation(from, to);
		if (what == "war")
		{
			if (AtWar(from, to)) return a.Name + " is at war with " + b.Name + " already";
			Relate(from, to, (m_Params.WarAt - 0.05f) - r);
			return a.Name + " declares war on " + b.Name;
		}
		if (what == "peace")
		{
			if (!AtWar(from, to)) return a.Name + " is not at war with " + b.Name;
			if (b.Population > 1.5f * a.Population)
			{
				Log(from, b.Name + " will not make peace with " + a.Name);
				return b.Name + " refuses: it is much the stronger";
			}
			Relate(from, to, (m_Params.WarAt + 0.15f) - r);
			return a.Name + " and " + b.Name + " make peace";
		}
		if (what == "ally")
		{
			if (Allied(from, to)) return a.Name + " and " + b.Name + " are allies already";
			if (AtWar(from, to)) return b.Name + " refuses: they are at war (ask for peace first)";
			if (r >= 0.2f)
			{
				Relate(from, to, m_Params.AllianceAt - r);
				return a.Name + " and " + b.Name + " are allies now";
			}
			Relate(from, to, 0.1f);
			return b.Name + " is not ready for it, but takes the offer kindly";
		}
		return {};
	}

	// Two bands share what they know (each skill the other lacks comes a good way nearer) and the better fed gives some of its surplus.
	void NomadWorld::Exchange(Band& x, Band& y, float warmth, std::array<float, kNomadGoodCount>* moved)
	{
		auto teach = [&](const Band& from, Band& to)
		{
			for (int k = 0; k < kBandSkillCount; ++k)
			{
				const auto s = static_cast<BandSkill>(k);
				if (!from.Knows(s) || to.Knows(s)) continue;
				if (s == BandSkill::Smelting && to.State != BandState::Settled) continue;   // a furnace needs a village
				if (StudiedSkill(s)) continue;   // (the ladder's: Teach, only with ore at hand)
				float& d = to.Study[static_cast<size_t>(k)];
				d += 0.25f * m_Params.LearnDays;
				if (moved) (*moved)[kGoodKnowledge] += 1.0f;
				to.Got[kGoodKnowledge] += 1.0f;
				m_Bands[static_cast<size_t>(from.Id)].Given[kGoodKnowledge] += 1.0f;
				if (d >= m_Params.LearnDays)
				{
					to.Skills |= 1u << static_cast<unsigned>(k);
					Log(to.Id, to.Name + " learns " + BandSkillTech(s) + " from " + from.Name);
					SkillAges(to, "teaching");
				}
			}
		};
		teach(x, y);
		teach(y, x);
		const float lessons = x.Got[kGoodKnowledge] + y.Got[kGoodKnowledge];
		Teach(x, y);
		Teach(y, x);
		if (moved) (*moved)[kGoodKnowledge] += x.Got[kGoodKnowledge] + y.Got[kGoodKnowledge] - lessons;
		TradeGoods(x, y, moved);
		const float dx = x.Population > 0.0f ? x.Stores / x.Population : 0.0f, dy = y.Population > 0.0f ? y.Stores / y.Population : 0.0f;
		Band& rich = dx >= dy ? x : y;
		Band& poor = dx >= dy ? y : x;
		if (std::max(dx, dy) > 1.5f * std::min(dx, dy) + 5.0f)
		{
			const float give = 0.1f * rich.Stores;
			rich.Stores -= give;
			poor.Stores += give;
			rich.Given[kGoodFood] += give;
			poor.Got[kGoodFood] += give;
			if (moved) (*moved)[kGoodFood] += give;
		}
		if (x.Trades == 0 || y.Trades == 0 || Relation(x.Id, y.Id) <= 0.0f) Log(x.Id, x.Name + " trades with " + y.Name);
		++x.Trades;
		++y.Trades;
		Relate(x.Id, y.Id, warmth);
	}

	// A raid: the stronger side (by people, fed or not; a village defends itself better) wins, takes stores and kills a few.
	bool NomadWorld::Fight(Band& attacker, Band& defender, const char* what)
	{
		const float a = attacker.Population * (0.5f + 0.5f * std::min(1.0f, attacker.Satisfaction)) * (attacker.Bandit ? 1.3f : 1.0f)
			* (1.0f + 0.1f * static_cast<float>(StudiedAgesKnown(attacker)));   // (metal blades)
		const float d = defender.Population * (0.5f + 0.5f * std::min(1.0f, defender.Satisfaction)) * (defender.State == BandState::Settled ? 1.4f : 1.0f)
			* (1.0f + 0.1f * static_cast<float>(StudiedAgesKnown(defender)));
		const float roll = Uniform(m_Params.Seed, 97u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(attacker.Id), static_cast<uint64_t>(defender.Id));
		const bool won = roll < a / std::max(1.0f, a + d);
		Band& winner = won ? attacker : defender;
		Band& loser = won ? defender : attacker;
		if (won)
		{
			const float loot = 0.3f * defender.Stores;
			defender.Stores -= loot;
			attacker.Stores += loot;
		}
		loser.Population *= 0.97f;
		winner.Population *= 0.995f;
		++attacker.Fights;
		++defender.Fights;
		if (won) ++attacker.Raids;
		attacker.LastTarget = defender.Id;
		attacker.LastRaidDay = m_Day;
		Log(attacker.Id, attacker.Name + " " + what + " " + defender.Name + (won ? " and wins" : " and is driven off"));
		if (!attacker.Bandit && !defender.Bandit) Relate(attacker.Id, defender.Id, -0.3f);
		for (Band* b : { &attacker, &defender })
			if (b->Alive() && b->Population < 3.0f) Live(*b);
		return won;
	}

	void NomadWorld::Encounter(Band& x, Band& y)
	{
		const uint64_t key = PairKey(x.Id, y.Id);
		if (!m_Relations.count(key))
		{
			m_Relations[key] = 0.0f;
			Log(x.Id, x.Name + " meets " + y.Name);
		}
		const float roll = Uniform(m_Params.Seed, 91u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(x.Id), static_cast<uint64_t>(y.Id));
		if (x.Bandit || y.Bandit)
		{
			if (x.Bandit && y.Bandit) return;
			Band& bandit = x.Bandit ? x : y;
			Band& victim = x.Bandit ? y : x;
			if (victim.Id == bandit.Origin) return;
			if (roll < m_Params.RaidChance) Fight(bandit, victim, "raids");
			return;
		}
		const float rel = Relation(x.Id, y.Id);
		const bool hungryX = x.Satisfaction < 0.6f, hungryY = y.Satisfaction < 0.6f;
		if ((hungryX || hungryY) && rel < 0.5f * m_Params.AllianceAt && roll < m_Params.FightChance * (rel <= m_Params.WarAt ? 2.0f : 1.0f))
		{
			const bool xAttacks = hungryX && (!hungryY || x.Population >= y.Population);
			Fight(xAttacks ? x : y, xAttacks ? y : x, "attacks");
			return;
		}
		if (!hungryX && !hungryY && rel > m_Params.WarAt && roll < m_Params.TradeChance) Exchange(x, y, 0.08f);
	}

	void NomadWorld::Meet()
	{
		const size_t n = m_Bands.size();
		for (size_t a = 0; a < n; ++a)
			for (size_t c = a + 1; c < n; ++c)
			{
				Band& x = m_Bands[a];
				Band& y = m_Bands[c];
				if (!x.Alive() || !y.Alive() || x.Detailed || y.Detailed) continue;
				if (glm::length(x.Position - y.Position) > kMeetDistance) continue;
				Encounter(x, y);
			}
	}

	// Every TradeEvery days: villages at peace and near open roads, trade along them (and wear them), enemies raid, and what two peoples
	// feel for each other fades a little when nothing feeds it.
	void NomadWorld::Peoples()
	{
		auto village = [](const Band& b) { return b.Alive() && !b.Bandit && b.State == BandState::Settled; };
		const size_t n = m_Bands.size();
		for (size_t a = 0; a < n; ++a)
			for (size_t c = a + 1; c < n; ++c)
			{
				Band& x = m_Bands[a];
				Band& y = m_Bands[c];
				if (!village(x) || !village(y)) continue;
				const float d = glm::length(x.Position - y.Position);
				if (d > m_Params.RouteRange) continue;
				// Rivalry over land (the nearer, the more their fields and hunting grounds overlap) and the quarrels of neighbours.
				const float overlap = std::clamp(1.0f - d / (3.0f * m_Params.SettledRadius), 0.0f, 1.0f);
				const float quarrel = Uniform(m_Params.Seed, 95u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(x.Id), static_cast<uint64_t>(y.Id));
				const bool hungry = x.Satisfaction < 0.7f || y.Satisfaction < 0.7f;
				float strain = m_Params.Rivalry * overlap * (hungry ? 2.0f : 1.0f);
				if (quarrel < m_Params.QuarrelChance * (hungry ? 2.0f : 1.0f) && !Allied(x.Id, y.Id)) strain += 0.1f + 0.2f * quarrel / m_Params.QuarrelChance;
				if (strain > 0.0f && m_Relations.count(PairKey(x.Id, y.Id))) Relate(x.Id, y.Id, -strain);
				const float rel = Relation(x.Id, y.Id);
				if (rel <= m_Params.WarAt)
				{
					// War: the stronger raids the other now and then.
					// ... until they tire of it (about a year and a half, on average).
					if (Uniform(m_Params.Seed, 94u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(x.Id), static_cast<uint64_t>(y.Id)) < 0.08f)
					{
						Relate(x.Id, y.Id, 0.6f);
						continue;
					}
					const bool xStronger = x.Population >= y.Population;
					if (Uniform(m_Params.Seed, 93u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(x.Id), static_cast<uint64_t>(y.Id)) < 0.2f) Fight(xStronger ? x : y, xStronger ? y : x, "raids the village of");
					continue;
				}
				NomadRoute* route = nullptr;
				for (NomadRoute& r : m_Routes)
					if ((r.A == x.Id && r.B == y.Id) || (r.A == y.Id && r.B == x.Id)) route = &r;
				if (!route && rel >= 0.0f)
				{
					std::vector<glm::vec2> path;
					if (!FindPath(x.Position, y.Position, path) || path.empty() || glm::length(path.back() - y.Position) > m_Cell * 2.0f) continue;
					NomadRoute r;
					r.A = x.Id;
					r.B = y.Id;
					r.Opened = m_Day;
					glm::vec2 last = x.Position;
					for (const glm::vec2& p : path)
					{
						uint32_t i = 0, j = 0;
						if (!CellAt(p, i, j)) continue;
						const auto k = static_cast<uint32_t>(Index(i, j));
						if (r.Cells.empty() || r.Cells.back() != k) r.Cells.push_back(k);
						r.Length += glm::length(p - last) * 0.001f;
						last = p;
					}
					for (const uint32_t k : r.Cells) m_Road[k] = std::max(m_Road[k], 0.3f);
					Log(x.Id, x.Name + " and " + y.Name + " open a road of " + Fixed(r.Length, 1) + " km");
					m_Relations.emplace(PairKey(x.Id, y.Id), 0.0f);
					m_Routes.push_back(std::move(r));
					route = &m_Routes.back();
				}
				if (!route || rel < 0.0f || hungry) continue;   // no trade with a hostile neighbour, nor surplus when hungry
				Exchange(x, y, 0.05f + 0.05f * (1.0f - overlap), &route->Goods);
				++route->Trades;
				for (const uint32_t k : route->Cells) m_Road[k] = std::min(1.0f, m_Road[k] + 0.05f);
			}
		// a people that is gone has no more friends nor enemies
		for (auto it = m_Relations.begin(); it != m_Relations.end();)
		{
			const bool gone = !m_Bands[static_cast<size_t>(it->first >> 32)].Alive() || !m_Bands[static_cast<size_t>(it->first & 0xffffffffull)].Alive();
			it = gone ? m_Relations.erase(it) : std::next(it);
		}
		std::vector<std::pair<uint64_t, float>> fade;
		for (const auto& [key, r] : m_Relations) fade.push_back({ key, r });
		for (const auto& [key, r] : fade) Relate(static_cast<int>(key >> 32), static_cast<int>(key & 0xffffffffull), -0.03f * r);
	}

	// A village that goes hungry for long loses some of its people to banditry; bandits disperse (home, if it still stands) after a while.
	void NomadWorld::Banditry()
	{
		std::vector<Band> fresh;
		for (Band& b : m_Bands)
		{
			if (!b.Alive() || b.Detailed) continue;
			if (b.Bandit)
			{
				if (m_Day - b.Since < m_Params.BanditYears * 365 && b.Population >= 3.0f) continue;
				b.Died = m_Day;
				Band& home = m_Bands[static_cast<size_t>(b.Origin)];
				if (home.Alive()) home.Population += b.Population;
				Log(b.Id, "the outlaws " + b.Name + " disperse" + (home.Alive() ? " and go back to " + home.Name : ""));
				continue;
			}
			if (b.State != BandState::Settled) continue;
			b.HungryDays = b.Satisfaction < 0.6f ? b.HungryDays + 1 : 0;
			if (b.HungryDays < m_Params.BanditAfterDays || b.Population < 20.0f) continue;
			b.HungryDays = 0;
			Band o;
			o.Id = static_cast<int>(m_Bands.size() + fresh.size());
			o.Name = BandName(m_Params.Seed, o.Id, m_Bands, fresh);
			o.Bandit = true;
			o.Origin = b.Id;
			o.Since = m_Day;
			o.Position = o.Destination = b.Position;
			o.Population = std::max(5.0f, b.Population * m_Params.BanditShare);
			b.Population -= o.Population;
			o.Stores = std::min(b.Stores, o.Population * 5.0f);
			b.Stores -= o.Stores;
			o.State = BandState::Camped;
			o.Skills = b.Skills;
			o.Seen = b.Seen;
			o.Satisfaction = o.YearSatisfaction = 0.6f;
			o.BestScore = -1.0f;
			o.CampSites.push_back(o.Position);
			o.Trail.push_back(o.Position);
			o.TrailDay.push_back(m_Day);
			Log(b.Id, Fixed(o.Population, 0) + " of " + b.Name + ", hungry, take to banditry as the outlaws " + o.Name);
			fresh.push_back(std::move(o));
		}
		for (Band& o : fresh)
		{
			m_Explored.push_back(m_Explored[static_cast<size_t>(o.Origin)]);
			m_Pick.push_back(-1);
			m_Planning.push_back(0);
			m_Bands.push_back(std::move(o));
		}
	}

	// After the harvest, a village past FissionAt sends some of its people to found a daughter village on the best free site it can farm
	// within FissionRange (kin: friends from the start).
	const char* VillageGrowthName(VillageGrowth g)
	{
		switch (g)
		{
		case VillageGrowth::Grow: return "grow";
		case VillageGrowth::Split: return "split";
		case VillageGrowth::Hold: return "hold";
		default: return "auto";
		}
	}

	bool ParseVillageGrowth(const std::string& name, VillageGrowth& out)
	{
		for (const VillageGrowth g : { VillageGrowth::Auto, VillageGrowth::Grow, VillageGrowth::Split, VillageGrowth::Hold })
			if (name == VillageGrowthName(g)) { out = g; return true; }
		return false;
	}

	bool NomadWorld::SetGrowth(int band, VillageGrowth growth)
	{
		if (band < 0 || band >= static_cast<int>(m_Bands.size()) || !m_Bands[static_cast<size_t>(band)].Alive()) return false;
		Band& b = m_Bands[static_cast<size_t>(band)];
		if (b.Growth != growth) Log(band, b.Name + " will " + (growth == VillageGrowth::Grow ? std::string("grow in place") : growth == VillageGrowth::Split ? std::string("send its young to found villages")
			: growth == VillageGrowth::Hold ? std::string("stay as it is") : std::string("decide by itself how to grow")));
		b.Growth = growth;
		return true;
	}

	void NomadWorld::Grow()
	{
		for (Band& b : m_Bands)
		{
			if (!b.Alive() || b.Bandit || b.Detailed || b.State != BandState::Settled) continue;
			// how good life is: fed through the year, warm, at peace, and what it knows
			bool war = false;
			for (const Band& o : m_Bands) war = war || (o.Id != b.Id && o.Alive() && AtWar(b.Id, o.Id));
			int skills = 0, all = kBandSkillCount;
			for (int k = 0; k < kBandSkillCount; ++k) skills += b.Knows(static_cast<BandSkill>(k)) ? 1 : 0;
			for (size_t i = 0; i < m_Params.Ages.size(); ++i)   // (the ladder's ages that are no skill: bronze)
				if (m_Params.Ages[i].Skill < 0) { ++all; skills += b.KnowsAge(static_cast<int>(i)) ? 1 : 0; }
			b.Quality = std::clamp(0.5f * std::min(b.YearSatisfaction, 1.0f) + 0.2f * (1.0f - std::min(b.Cold, 1.0f)) + 0.15f * static_cast<float>(skills) / static_cast<float>(all)
				+ (war ? 0.0f : 0.15f), 0.0f, 1.0f);
			b.Specialists = m_Params.SpecialistsMost * b.Quality * std::clamp((b.Population - 15.0f) / std::max(1.0f, m_Params.SpecialistsFull - 15.0f), 0.0f, 1.0f);
			// the land: widened while it needs more (its fields fill what it has, or it went hungry) and its rule and its life let it
			if (b.Growth == VillageGrowth::Split || b.Growth == VillageGrowth::Hold) continue;
			const float most = m_Params.GrowMost * m_Params.SettledRadius, radius = VillageRadius(b);
			const float quality = b.Growth == VillageGrowth::Grow ? m_Params.GrowQuality - 0.1f : m_Params.GrowQuality;
			const bool needs = b.YearSatisfaction < 0.9f || b.Fields >= 0.9f * b.Population * m_Params.FieldsPerPerson;
			if (radius >= most || b.Quality < quality || !needs) continue;
			const float wider = std::min(most, radius + m_Params.GrowPerYear * m_Params.SettledRadius);
			bool room = true;   // (not into another village's land)
			for (const Band& o : m_Bands)
				if (o.Id != b.Id && o.Alive() && o.State == BandState::Settled && glm::length(o.Position - b.Position) < 0.85f * (wider + VillageRadius(o))) { room = false; break; }
			if (!room) continue;
			b.Radius = wider;
			UpdateLand(b);
			Log(b.Id, b.Name + " widens the land it works to " + Fixed(wider * 0.001f, 1) + " km (quality of life " + Fixed(b.Quality, 2) + ", " + Fixed(100.0f * b.Specialists, 0) + "% specialists)");
		}
	}

	void NomadWorld::Fission()
	{
		std::vector<Band> fresh;
		for (Band& b : m_Bands)
		{
			if (!b.Alive() || b.Bandit || b.Detailed || b.State != BandState::Settled) continue;
			// good life keeps the people (a village of quality q splits later); a village that splits by its rule, at the old size
			float splitAt = b.Growth == VillageGrowth::Split ? m_Params.FissionAt : m_Params.FissionAt * (1.0f + m_Params.StayBonus * b.Quality);
			if (b.Growth == VillageGrowth::Hold) splitAt *= 1.5f;   // (it holds on to its people till it can bear it no longer)
			if (b.Population < splitAt) continue;
			glm::vec2 best{ 0.0f };
			float bestScore = -1.0f;
			for (int c = 0; c < 48; ++c)
			{
				const float a = 6.2831853f * Uniform(m_Params.Seed, 61u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(b.Id), static_cast<uint64_t>(c) * 2);
				const float r = m_Params.FissionRange * (0.35f + 0.65f * Uniform(m_Params.Seed, 61u + static_cast<uint64_t>(m_Day), static_cast<uint64_t>(b.Id), static_cast<uint64_t>(c) * 2 + 1));
				const glm::vec2 p = b.Position + glm::vec2(std::cos(a), std::sin(a)) * r;
				const SummaryCell* cell = CellPtr(p);
				if (!cell || !cell->Land()) continue;
				SiteScore s = EvaluateSite(p, -1, b.Id);
				for (const Band& f : fresh) s.Total -= glm::length(f.Position - p) < 2.0f * m_Params.SettledRadius ? 1.0f : 0.0f;
				if (s.Has(SiteWarning::Crowded) || !s.CanFarm) continue;
				if (s.Total > bestScore) { bestScore = s.Total; best = p; }
			}
			if (bestScore < 0.5f) continue;
			Band d;
			d.Id = static_cast<int>(m_Bands.size() + fresh.size());
			d.Name = BandName(m_Params.Seed, d.Id, m_Bands, fresh);
			d.Origin = b.Id;
			d.Since = m_Day;
			d.Position = d.Destination = best;
			d.Population = b.Population * m_Params.FissionShare;
			b.Population -= d.Population;
			d.Stores = b.Stores * m_Params.FissionShare;
			b.Stores -= d.Stores;
			d.Skills = b.Skills;
			d.AgeTechs = b.AgeTechs;
			d.AgeStudy = b.AgeStudy;
			d.AgeTaught = b.AgeTaught;
			d.LastLesson = b.LastLesson;
			d.Steps = b.Steps;
			for (int m = 0; m < kWorldMaterialCount; ++m)
			{
				d.Goods[static_cast<size_t>(m)] = b.Goods[static_cast<size_t>(m)] * m_Params.FissionShare;
				b.Goods[static_cast<size_t>(m)] -= d.Goods[static_cast<size_t>(m)];
			}
			d.Seen = b.Seen;
			d.Study = b.Study;
			d.Satisfaction = b.Satisfaction;
			d.YearSatisfaction = b.YearSatisfaction;
			d.State = BandState::Settled;
			d.SettledDay = m_Day;
			d.Fields = std::min(b.Fields * m_Params.FissionShare, d.Population * m_Params.FieldsPerPerson * 0.5f);
			b.Fields -= d.Fields * 0.5f;   // the daughter clears new land; the mother's fields shrink with its people
			d.CampSites.push_back(best);
			d.Trail = { b.Position, best };
			d.TrailDay = { m_Day, m_Day };
			d.Walked = glm::length(best - b.Position) * 0.001f;
			d.BestSite = best;
			d.BestScore = bestScore;
			Log(b.Id, Fixed(d.Population, 0) + " of " + b.Name + " leave to found " + d.Name + " at " + Fixed(best.x, 0) + " " + Fixed(best.y, 0));
			fresh.push_back(std::move(d));
		}
		for (Band& d : fresh)
		{
			const int parent = d.Origin;
			m_Explored.push_back(m_Explored[static_cast<size_t>(parent)]);
			m_Pick.push_back(-1);
			m_Planning.push_back(0);
			m_Bands.push_back(std::move(d));
			Band& n = m_Bands.back();
			n.Site = EvaluateSite(n.Position, n.Id);
			Reveal(n, n.Position);
			UpdateLand(n);
			m_Relations[PairKey(parent, n.Id)] = 0.7f;
		}
	}

	// ---- Reports -------------------------------------------------------------------------------------------------------------------------

	std::string NomadWorld::StatusText() const
	{
		std::string s;
		for (const Band& b : m_Bands)
		{
			s += "band " + std::to_string(b.Id) + " " + b.Name + (b.Player ? " (player)" : "") + ": " + (b.Alive() ? BandStateName(b.State) : "gone") +
				" at " + Fixed(b.Position.x, 0) + " " + Fixed(b.Position.y, 0) + ", people " + Fixed(b.Population, 1) + ", stores " +
				Fixed(b.Population > 0.0f ? b.Stores / b.Population : 0.0f, 1) + " days, fed " + Fixed(b.Satisfaction, 2) + ", cold " + Fixed(b.Cold, 2) + ", walked " +
				Fixed(b.Walked, 0) + " km, explored " + Fixed(b.ExploredKm2, 0) + " km2, order " + DescribeBandOrder(b.Order);
			if (!m_Params.Ages.empty()) s += ", age " + AgeName(b);
			if (b.State == BandState::Settled)
				s += ", fields " + Fixed(b.Fields, 1) + " ha, land " + Fixed(VillageRadius(b) * 0.001f, 1) + " km, life " + Fixed(b.Quality, 2) + ", specialists " + Fixed(100.0f * b.Specialists, 0) + "%, grows " + VillageGrowthName(b.Growth);
			s += "\n";
		}
		return s;
	}

	std::string NomadWorld::ReportMarkdown() const
	{
		std::string s = "# Fase nómada: " + std::to_string(m_Bands.size()) + " bandas, " + Fixed(Years(), 1) + " años\n\n";
		s += "Mundo de " + Fixed(static_cast<float>(m_N) * m_Cell * 0.001f, 0) + " km (celdas de " + Fixed(m_Cell, 0) + " m).\n\n";
		s += "| Banda | Estado | Personas | Reservas (días) | km andados | Campamentos | km² explorados | Materiales vistos | Técnicas | Asentada | Sitio | Avisos | Campos (ha) | Cosechado |\n";
		s += "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";
		for (const Band& b : m_Bands)
		{
			std::string mats, skills, warnings;
			for (int m = 0; m < kWorldMaterialCount; ++m)
				if (b.Seen & MaterialBit(static_cast<WorldMaterial>(m))) mats += (mats.empty() ? "" : ", ") + std::string(MaterialNameEs(m));
			for (int k = 0; k < kBandSkillCount; ++k)
				if (b.Skills & (1u << k)) skills += (skills.empty() ? "" : ", ") + std::string(SkillNameEs(k));
			for (int w = 0; w < kSiteWarningCount; ++w)
				if (b.Site.Warnings & (1u << w)) warnings += (warnings.empty() ? "" : ", ") + std::string(WarningEs(w));
			const bool settled = b.State == BandState::Settled;
			s += "| " + b.Name + (b.Player ? " (jugador)" : "") + (b.Bandit ? " (bandoleros)" : "") + " | " + (b.Alive() ? StateEs(b.State) : "desaparecida") + " | " + Fixed(b.Population, 0) +
				" | " + Fixed(b.Population > 0.0f ? b.Stores / b.Population : 0.0f, 0) + " | " + Fixed(b.Walked, 0) + " | " + std::to_string(b.Camps) +
				" | " + Fixed(b.ExploredKm2, 0) + " | " + (mats.empty() ? "-" : mats) + " | " + (skills.empty() ? "-" : skills) + " | " +
				(settled ? "día " + std::to_string(b.SettledDay) : "-") + " | " + (settled ? Fixed(b.Site.Total, 2) : "mejor visto " + Fixed(b.BestScore, 2)) +
				" | " + (settled ? (warnings.empty() ? "ninguno" : warnings) : "-") + " | " + (settled ? Fixed(b.Fields, 1) : "-") + " | " +
				(settled ? Fixed(b.Harvests, 0) : "-") + " |\n";
		}
		s += "\n## Pueblos: relaciones, caminos y bandoleros\n\n";
		if (m_Relations.empty()) s += "Ninguna banda se ha encontrado con otra.\n";
		else
		{
			s += "| Pueblos | Relación | Estado |\n|---|---|---|\n";
			for (const auto& [key, r] : m_Relations)
			{
				const auto a = static_cast<size_t>(key >> 32), b = static_cast<size_t>(key & 0xffffffffull);
				const char* state = r >= m_Params.AllianceAt ? "aliados" : (r <= m_Params.WarAt ? "en guerra" : (r > 0.15f ? "amigos" : (r < -0.15f ? "enemistados" : "neutrales")));
				s += "| " + m_Bands[a].Name + " y " + m_Bands[b].Name + " | " + Fixed(r, 2) + " | " + state + " |\n";
			}
		}
		s += "\n";
		for (const NomadRoute& r : m_Routes)
			s += "- Camino de " + m_Bands[static_cast<size_t>(r.A)].Name + " a " + m_Bands[static_cast<size_t>(r.B)].Name + ": " + Fixed(r.Length, 1) +
				" km, abierto el día " + std::to_string(r.Opened) + ", " + std::to_string(r.Trades) + " tratos\n";
		for (const Band& b : m_Bands)
		{
			if (b.Bandit)
				s += "- Bandoleros " + b.Name + " (salidos de " + m_Bands[static_cast<size_t>(b.Origin)].Name + " el día " + std::to_string(b.Since) + "): " +
					std::to_string(b.Raids) + " asaltos con éxito de " + std::to_string(b.Fights) + (b.Alive() ? "" : ", ya dispersos") + "\n";
			else if (b.Trades || b.Fights)
				s += "- " + b.Name + ": " + std::to_string(b.Trades) + " tratos, " + std::to_string(b.Fights) + " peleas\n";
		}
		if (!m_Params.Ages.empty())
		{
			s += "\n## Edades del material\n\nEscalera (de rules/knowledge.json, técnicas del árbol de la colonia):";
			for (size_t i = 0; i < m_Params.Ages.size(); ++i)
				s += std::string(i ? "," : "") + " " + m_Params.Ages[i].Id + " (" + m_Params.Ages[i].Tech + (m_Params.Ages[i].Studied ? ", se estudia en el pueblo" : ", de la tierra") + ")";
			s += ".\n\n| Banda | Edad | Pasos (día: edad, cómo) | Cobre más cercano (km) | Estaño más cercano (km) | Mineral a mano | Expediciones (muertos) | Mineral comprado | Mineral vendido | Lecciones dadas / recibidas |\n";
			s += "|---|---|---|---|---|---|---|---|---|---|\n";
			for (const Band& b : m_Bands)
			{
				if (b.Bandit) continue;
				std::string steps, goods, bought, sold;
				for (const NomadAgeStep& st : b.Steps)
					if (m_Params.Ages[static_cast<size_t>(st.Age)].Studied) steps += (steps.empty() ? "" : "; ") + std::to_string(st.Day) + ": " + m_Params.Ages[static_cast<size_t>(st.Age)].Id + ", " + st.Route;
				for (int m = 0; m < kWorldMaterialCount; ++m)
				{
					const auto k = static_cast<size_t>(m);
					if (b.Goods[k] >= 0.5f) goods += (goods.empty() ? "" : ", ") + std::string(MaterialNameEs(m)) + " " + Fixed(b.Goods[k], 0);
					if (b.Got[kGoodMaterial + k] >= 0.5f) bought += (bought.empty() ? "" : ", ") + std::string(MaterialNameEs(m)) + " " + Fixed(b.Got[kGoodMaterial + k], 0);
					if (b.Given[kGoodMaterial + k] >= 0.5f) sold += (sold.empty() ? "" : ", ") + std::string(MaterialNameEs(m)) + " " + Fixed(b.Given[kGoodMaterial + k], 0);
				}
				const float cu = DepositDistance(b.Position, WorldMaterial::Copper), sn = DepositDistance(b.Position, WorldMaterial::Tin);
				const std::string mother = b.Origin >= 0 ? " (hija de " + m_Bands[static_cast<size_t>(b.Origin)].Name + ": hereda sus pasos)" : std::string();
				s += "| " + b.Name + mother + (b.Alive() ? "" : " (desaparecida)") + " | " + AgeName(b) + " | " + (steps.empty() ? "-" : steps) + " | " + (cu < 1e8f ? Fixed(cu * 0.001f, 1) : "-") +
					" | " + (sn < 1e8f ? Fixed(sn * 0.001f, 1) : "-") + " | " + (goods.empty() ? "-" : goods) + " | " + std::to_string(b.Expeditions) + " (" + std::to_string(b.ExpeditionDead) + ") | " +
					(bought.empty() ? "-" : bought) + " | " + (sold.empty() ? "-" : sold) + " | " + Fixed(b.Given[kGoodKnowledge], 0) + " / " + Fixed(b.Got[kGoodKnowledge], 0) + " |\n";
			}
			s += "\nLo que ha movido cada camino (comida en personas-día, lecciones, mineral en cargas):\n\n";
			for (const NomadRoute& r : m_Routes)
			{
				std::string what;
				for (int g = 0; g < kNomadGoodCount; ++g)
					if (r.Goods[static_cast<size_t>(g)] >= 0.5f)
						what += (what.empty() ? "" : ", ") + std::string(g == kGoodFood ? "comida" : g == kGoodKnowledge ? "lecciones" : MaterialNameEs(g - kGoodMaterial)) + " " + Fixed(r.Goods[static_cast<size_t>(g)], 0);
				s += "- " + m_Bands[static_cast<size_t>(r.A)].Name + " - " + m_Bands[static_cast<size_t>(r.B)].Name + ": " + (what.empty() ? "nada" : what) + "\n";
			}
		}
		s += "\n## Sucesos\n\n";
		size_t shown = 0;
		for (const NomadEvent& e : m_Events)
		{
			if (e.Text.find(" finds ") != std::string::npos) continue;
			if (++shown > 200) { s += "- ...\n"; break; }
			s += "- día " + std::to_string(e.Day) + ": " + e.Text + "\n";
		}
		return s;
	}

	uint64_t NomadWorld::Hash() const
	{
		uint64_t h = 14695981039346656037ull;
		h = Mix(h, &m_Day, sizeof m_Day);
		for (const Band& b : m_Bands)
		{
			const float f[] = { b.Position.x, b.Position.y, b.Population, b.Stores, b.Satisfaction, b.Walked, b.Fields, b.ExploredKm2, b.BestScore };
			h = Mix(h, f, sizeof f);
			const int i[] = { static_cast<int>(b.State), b.Camps, b.SettledDay, b.Died, static_cast<int>(b.Skills), static_cast<int>(b.Seen) };
			h = Mix(h, i, sizeof i);
		}
		for (const Band& b : m_Bands)
		{
			const int i[] = { b.Bandit ? 1 : 0, b.Origin, b.Trades, b.Fights, b.Raids };
			h = Mix(h, i, sizeof i);
			const int ages[] = { static_cast<int>(b.AgeTechs), b.Expeditions, b.ExpeditionDead, static_cast<int>(b.Steps.size()) };
			h = Mix(h, ages, sizeof ages);
			h = Mix(h, b.Goods.data(), sizeof(float) * b.Goods.size());
		}
		for (const auto& [key, r] : m_Relations)
		{
			h = Mix(h, &key, sizeof key);
			h = Mix(h, &r, sizeof r);
		}
		for (const NomadRoute& r : m_Routes)
		{
			const int i[] = { r.A, r.B, r.Opened, r.Trades };
			h = Mix(h, i, sizeof i);
		}
		for (const Stock& s : m_Stocks)
		{
			const float f[] = { s.Plants, s.Game, s.Fish };
			h = Mix(h, f, sizeof f);
		}
		return h;
	}
}
