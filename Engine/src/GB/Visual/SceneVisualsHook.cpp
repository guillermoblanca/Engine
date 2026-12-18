// SceneVisuals (the scene hook: how an entity of the world is drawn) apart from the VisualCache (SceneVisuals.cpp), so a program that
// only draws models of a visuals library (the incremental game) does not link the buildings' catalogue: DressOf reads BuiltPart
// (GB/Gameplay/Buildings.h), which brings the whole shipped content with it.
#include "GB/Visual/SceneVisuals.h"
#include "GB/Log.h"
#include "GB/Assets/AssetPath.h"
#include "GB/Assets/Model.h"
#include "GB/Visual/BuildingVisuals.h"
#include "GB/Visual/ProcTexture.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>

namespace GB
{
	// ------------------------------------------------------------------ the scene hook
	bool SceneVisuals::ReadAttribute(const Entity& e, const std::string& name, float& value) const
	{
		if (m_Read && m_Read(e.Name, name, value)) return true;
		if (e.Gameplay)
			for (const GameplayAttribute& a : e.Gameplay->Attributes)
				if (a.Name == name) { value = a.Value; return true; }
		return false;
	}

	void SceneVisuals::DressOf(const Entity& e, const std::string& building, Look& look) const
	{
		// what its walls and roof were made of ("Built.walls.<item>", "Built.roof.<item>") out of what their phases asked for
		float asked[2] = { 0.0f, 0.0f };
		if (m_Buildings)
			if (const auto def = m_Buildings->find(building); def != m_Buildings->end())
				for (const BuildingPhase& p : def->second.Phases)
				{
					const std::string part = BuiltPart(p);
					if (part.empty()) continue;
					for (const auto& [item, n] : p.Needs) asked[part == "roof" ? 1 : 0] += static_cast<float>(n);
				}
		for (int r = 0; r < 2; ++r)
		{
			const std::string prefix = r ? "Built.roof." : "Built.walls.";
			if (asked[r] <= 0.0f) continue;   // (a building without walls or a roof of its own)
			auto took = [&](const std::string& item) { float n = 0.0f; ReadAttribute(e, prefix + item, n); return n; };
			const auto [style, material] = StyleOf(Library, r == 1, took, asked[r]);
			(r ? look.Roof : look.Wall) = material;
			// (a roof that brings its walls: the metal roof's plaster with windows, under it when the walls have no style of their own)
			if (r == 1 && look.Wall.empty())
				if (const auto it = Library.Styles.Roofs.find(style); it != Library.Styles.Roofs.end()) look.Wall = it->second.Walls;
		}
	}

	bool SceneVisuals::Describe(const Entity& e, Look& look) const
	{
		auto tagged = [&](const std::string& prefix, std::string& rest)
		{
			auto scan = [&](const std::vector<std::string>& tags)
			{
				for (const std::string& t : tags)
					if (t.size() > prefix.size() && t.compare(0, prefix.size(), prefix) == 0) { rest = t.substr(prefix.size()); return true; }
				return false;
			};
			return scan(e.Tags) || (e.Gameplay && scan(e.Gameplay->Tags));
		};
		std::string id;
		if (e.Gameplay && m_Nodes && tagged("Resource.Node.", id))
		{
			const auto def = m_Nodes->find(id);
			if (def == m_Nodes->end()) return false;
			look.Kind = "node";
			look.Model = def->second.Model.empty() ? id : def->second.Model;
			const auto model = Library.Models.find(look.Model);
			if (model == Library.Models.end()) return false;
			float amount = static_cast<float>(def->second.Capacity);
			ReadAttribute(e, "Amount", amount);
			look.Fraction = std::clamp(amount / static_cast<float>(std::max(1, def->second.Capacity)), 0.0f, 1.0f);
			look.Variant = VisualVariant(model->second, e.Name);
			// a rock of a kind of stone (its spawn's stone): drawn with the material named as its item (granite, marble...)
			if (!def->second.Spawn.Stone.empty())
				if (const auto m = Library.Materials.find(def->second.Item); m != Library.Materials.end() && m->second.Masonry == "kind") look.Stone = def->second.Item;
			return true;
		}
		if (m_Buildings && tagged("Building.Kind.", id) && Library.Buildings.count(id))
		{
			// an H8 site: Phase (0..phases, = phases when done) and Work seconds into the current phase, as a share of the whole build
			const auto def = m_Buildings->find(id);
			if (def == m_Buildings->end() || def->second.Phases.empty()) return false;
			float phase = 0.0f, work = 0.0f;
			ReadAttribute(e, "Phase", phase);
			ReadAttribute(e, "Work", work);
			const int phases = static_cast<int>(def->second.Phases.size());
			const int p = std::clamp(static_cast<int>(std::floor(phase)), 0, phases);
			const float within = p >= phases ? 0.0f : std::clamp(work / std::max(def->second.Phases[static_cast<size_t>(p)].Work, 1e-3f), 0.0f, 1.0f);
			const float overall = p >= phases ? 1.0f : (static_cast<float>(p) + within) / static_cast<float>(phases);
			look.Kind = "building";
			look.Model = id;
			BuildingVisuals::FromOverall(Library, id, overall, look.Phase, look.Progress);
			// a site whose phase has not had any work yet still shows the stakes of its first pieces (the materials are there)
			if (overall <= 0.0f) { look.Phase = 0; look.Progress = 0.1f; }
			// its stone: what it was built with most ("Built.<item>", GB/Gameplay/Buildings.h), if more than plain stone
			look.Stone = m_Cache.StoneOf([&](const std::string& item) { float n = 0.0f; ReadAttribute(e, "Built." + item, n); return n; },
				[&] { float n = 0.0f; ReadAttribute(e, "Built.stone", n); return n; }());
			DressOf(e, id, look);
			return true;
		}
		if (tagged("Building.", id) && Library.Buildings.count(id))
		{
			look.Kind = "building";
			look.Model = id;
			float phase = 1e6f, progress = 1.0f;
			ReadAttribute(e, "Phase", phase);
			ReadAttribute(e, "Progress", progress);
			look.Phase = static_cast<int>(std::floor(phase));
			look.Progress = std::clamp(progress, 0.0f, 1.0f);
			look.Stone = m_Cache.StoneOf([&](const std::string& item) { float n = 0.0f; ReadAttribute(e, "Built." + item, n); return n; },
				[&] { float n = 0.0f; ReadAttribute(e, "Built.stone", n); return n; }());
			DressOf(e, id, look);
			return true;
		}
		if (e.Gameplay)
			for (const std::string& t : e.Gameplay->Tags)
				if (Library.Creatures.count(t))
				{
					look.Kind = "creature";
					look.Model = t;
					return true;
				}
		return false;
	}

	bool SceneVisuals::Draw(const EntityWorld& world, EntityId id, const glm::mat4& matrix, Scene& scene)
	{
		(void)world;
		if (!Enabled) return false;
		const Entity* e = world.Find(id);
		if (!e) return false;
		Look look;
		if (!Describe(*e, look)) return false;
		if (look.Kind == "node") return m_Cache.AddModel(look.Model, look.Fraction, look.Variant, matrix, scene, NodeDrawDistance, look.Stone);   // (H16: culled by distance)
		if (look.Kind == "building") return m_Cache.AddBuilding(look.Model, look.Phase, look.Progress, matrix, scene, look.Stone, look.Wall, look.Roof);
		return DrawCreature(*e, id, Library.Creatures.at(look.Model), matrix, scene);
	}

	bool SceneVisuals::DrawCreature(const Entity& e, EntityId id, const CreatureVisual& c, const glm::mat4& matrix, Scene& scene)
	{
		Creature& cr = m_Creatures[id];
		const glm::vec3 at(matrix[3]);
		if (CreatureDrawn) CreatureDrawn(e.Name, at);   // A45
		if (!cr.Seen) { cr.Last = at; cr.Seen = true; }
		if (m_Dt > 0.0f)
		{
			const float moved = glm::length(glm::vec2(at.x - cr.Last.x, at.z - cr.Last.z)) / m_Dt;
			cr.Speed += (moved - cr.Speed) * std::min(1.0f, m_Dt * 6.0f);   // smoothed: the ecology moves them in steps
		}
		cr.Last = at;
		const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), glm::radians(c.Yaw), glm::vec3(0, 1, 0));
		if (!c.Procedural.empty())
		{
			const auto model = Library.Models.find(c.Procedural);
			if (model == Library.Models.end()) return false;
			return m_Cache.AddModel(c.Procedural, 1.0f, VisualVariant(model->second, e.Name), matrix * turn, scene, 120.0f);
		}
		auto it = m_Models.find(c.Model);
		if (it == m_Models.end())
		{
			const std::string full = m_AssetDir.empty() || std::filesystem::path(c.Model).is_absolute() ? c.Model : m_AssetDir + "/" + c.Model;
			auto loaded = Model::Load(full);
			if (!loaded) GB_CORE_WARN("Creature model '{}' could not be loaded: the creature keeps its primitives", full);
			it = m_Models.emplace(c.Model, std::move(loaded)).first;
		}
		if (!it->second) return false;
		if (!cr.Instance) cr.Instance = std::make_unique<ModelInstance>(*it->second);
		const std::string clip = cr.Speed > c.RunSpeed ? c.Run : cr.Speed > 0.15f ? c.Walk : c.Idle;
		if (clip != cr.Clip && !clip.empty()) { cr.Instance->Play(clip, true, 0.25f); cr.Clip = clip; }
		const float scale = c.Length / std::max(2.0f * it->second->GetBoundsRadius(), 1e-4f);
		AddToScene(*cr.Instance, scene, matrix * turn * glm::scale(glm::mat4(1.0f), glm::vec3(scale)));
		return true;
	}

	void SceneVisuals::Update(float dt)
	{
		m_Dt = dt;
		for (auto& [id, c] : m_Creatures)
			if (c.Instance) c.Instance->Update(dt);
	}
}
