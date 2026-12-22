// The editor's side of the visual layer (docs/VISUALES.md): the looks of resource nodes, buildings and creatures drawn by the EntityRenderer's hook
// from the "visuals" section of the packs, the tribe director for every clan (props in the hands, on the hips and the back, loads in the arms with
// the carrying sets, the activity montages, the hands on what they work, the fields and the store's piles), and the `visuals` and `building`
// commands (the second is how H8's construction sites are shown until they arrive: BuildingVisuals::Build).
#include "EditorApp.h"
#include "UserSettings.h"
#include "GB/Log.h"
#include "GB/Renderer/Framebuffer.h"
#include "GB/Visual/BuildingVisuals.h"
#include "GB/Visual/TextureGraph.h"
#include "GB/World/Trees.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace GB::Editor
{
	void EditorApp::BindVisuals()
	{
		m_Visuals.SetAssetDir(m_AssetRoot);
		// with a window the textures are made on their own threads; a capture or a fixed step makes them whole at once (the same picture every run)
		m_Visuals.Cache().SetAsyncTextures(!Options().Hidden && Options().RecordDir.empty() && Options().StepFps <= 0.0f);
		m_Visuals.SetNodes(&m_NodeDefs);
		m_Visuals.SetBuildings(&m_Buildings.Defs);   // H8: the sites and buildings are drawn by phase and work
		// the live amount of a node (and phase of a building) is the gameplay world's; the entity's own component is only what was loaded
		m_Visuals.SetAttributes([this](const std::string& entity, const std::string& attribute, float& value)
		{
			const AbilitySystemComponent* a = m_Gameplay.Find(entity);
			if (!a || !a->Attributes().Has(attribute)) return false;
			value = a->Attributes().Current(attribute);
			return true;
		});
		m_EntityRenderer->SetEntityVisual([this](const EntityWorld& w, EntityId id, const glm::mat4& m, Scene& s) { return m_Visuals.Draw(w, id, m, s); });
		m_ActorRenderer.SetPropDrawer(TribeVisuals::PropDrawer(&m_Visuals));   // the looks the tribe director attaches to the actors' hands and backs
		m_Visuals.CreatureDrawn = [this](const std::string& name, const glm::vec3& at) { m_WorkFx.Touch(name, at); };   // A45: animals push the crops too
	}

	void EditorApp::UpdateVisuals(float dt)
	{
		m_Visuals.Update(dt);
		TribeVisuals::Context ctx;
		ctx.Actors = &m_Actors;
		ctx.Gameplay = &m_Gameplay;
		ctx.Items = &m_Items;
		ctx.Entities = &m_SceneEditor.World();
		ctx.Visuals = &m_Visuals;
		ctx.Viewer = &m_Camera.Position;   // U5: the outfits near the camera only
		// A45: the work's particles are told by the tribes' members (TribeVisuals::Update); every character near the camera pushes the crops
		m_WorkFx.Configure(m_Visuals.Library.WorkFx);
		m_WorkFx.SetViewer(m_Camera.Position);
		{
			// the light falling on the ground dims the unlit particles toward night: the directional light's strength and height against the
			// day's sun (at night the directional light is the moon, weak, so its height alone would not do); a little stays for the sky
			const glm::vec3 sun = glm::length(m_Scene.Sun.Direction) > 1e-4f ? glm::normalize(m_Scene.Sun.Direction) : glm::vec3(0.0f, -1.0f, 0.0f);
			const glm::vec3& c = m_Scene.Sun.Color;
			const float lit = m_Scene.Sun.Intensity * std::max(-sun.y, 0.0f) * (0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b);
			const float day = 0.4f * std::max(m_Tod.Enabled ? m_TodBaseSun.Intensity : m_Scene.Sun.Intensity, 0.1f);   // (full from ~25 degrees up)
			m_WorkFx.SetLight(std::clamp(0.15f + 0.85f * lit / day, 0.15f, 1.0f));
		}
		ctx.Work = m_Visuals.Enabled ? &m_WorkFx : nullptr;
		for (const auto& clan : m_Clans.All())   // every clan (H13), not only the first tribe
			if (clan->Folk)
			{
				ctx.ClanColor = m_Clans.Count() > 0 ? m_Clans.ColorOf(clan->Id) : glm::vec3(-1.0f);   // U4
				m_TribeVisuals.Update(*clan->Folk, ctx, dt);
			}
		for (const auto& [name, actor] : m_Actors.All())
			if (!actor->Paused()) m_WorkFx.Touch(name, actor->GetPosition());
		m_WorkFx.Update(dt);
	}

	void EditorApp::AddVisualsToScene()
	{
		m_Visuals.Cache().UpdateTextures();   // (one a frame: its upload is the only cost of a new texture)
		TribeVisuals::Context ctx;
		ctx.Actors = &m_Actors;
		ctx.Items = &m_Items;
		ctx.Visuals = &m_Visuals;
		if (m_World.IsBuilt()) ctx.Ground = [this](float x, float z) { return m_World.GetTerrain().GetHeight(x, z); };
		ctx.Season = SeasonClock::Name(SeasonClock().At(static_cast<double>(m_SimTick) / 60.0));
		ctx.Work = m_Visuals.Enabled ? &m_WorkFx : nullptr;   // A45: the fields tell where the pushable crops are
		for (const auto& clan : m_Clans.All())
			if (clan->Folk) m_TribeVisuals.AddToScene(*clan->Folk, ctx, m_Scene);
		if (m_World.IsBuilt() && !m_WorkFxGround) { m_WorkFx.SetGround([this](float x, float z) { return m_World.IsBuilt() ? m_World.GetTerrain().GetHeight(x, z) : 0.0f; }); m_WorkFxGround = true; }
		m_WorkFx.AddToScene(m_Scene);   // A45 (after every clan: the particles once, the pushers replaced)
	}

	uint32_t EditorApp::PresetTextureSize() const
	{
		return m_MinimumQuality ? 64u : m_QualityLevel == "low" ? 256u : m_QualityLevel == "ultra" ? 1024u : 512u;
	}

	void EditorApp::ApplyTextureSize() { m_Visuals.Cache().SetTextureSize(m_TextureSize > 0 ? m_TextureSize : PresetTextureSize()); }

	void EditorApp::RegisterVisualCommands()
	{
		CommandRunner& c = m_Commands;
		c.Register("textures", "textures [status|list|reload [file]|size <px>|auto [once]|relief <0..2>|export <id> <dir> [px]]: the procedural textures (assets/data/textures.json, docs/TEXTURAS.md); `size` (a power of two, 16..4096) wins over the quality's and is kept in the player's settings (not with `once`, nor without a window), `auto` gives it back; `reload` reads the recipes again and makes what is on the screen anew; `export` writes the maps of one as PNG files",
			[this](const std::vector<std::string>& a) -> CommandResult
		{
			VisualCache& cache = m_Visuals.Cache();
			const TextureRecipes& recipes = m_Visuals.Library.Textures;
			const std::string sub = a.empty() ? "status" : a[0];
			if (sub == "status")
			{
				std::ostringstream out;
				out << "textures: " << recipes.size() << " recipes, " << cache.CachedTextures() << " made at " << cache.TextureSize() << " px (" << (m_TextureSize > 0 ? "chosen" : "by quality") << ", " << cache.TextureBytes() / (1024 * 1024) << " MB), " << cache.PendingTextures() << " on their way ("
					<< (cache.AsyncTextures() ? "in the background" : "at once") << "); relief " << cache.Relief();
				return { true, out.str() };
			}
			if (sub == "list")
			{
				std::string out;
				for (const auto& [id, r] : recipes)
				{
					int users = 0;
					for (const auto& [material, m] : m_Visuals.Library.Materials) users += m.Texture == id;
					out += (out.empty() ? "" : "\n") + id + ": " + std::to_string(r.Graph->NodeCount()) + " nodes, " + std::to_string(users) + " materials, " + std::to_string(cache.TextureSizeOf(id)) + " px" + (r.Graph->Scatter() == TextureScatter::Turn ? ", scattered and turned" : r.Graph->Scatter() == TextureScatter::Shift ? ", scattered" : "");
				}
				return { true, out.empty() ? "no recipes" : out };
			}
			if (sub == "reload")
			{
				const std::string path = a.size() > 1 ? a[1] : m_AssetRoot + "/data/textures.json";
				// (what the file no longer has goes too; a file with a mistake changes nothing)
				TextureRecipes before;
				before.swap(m_Visuals.Library.Textures);
				if (const std::string error = LoadVisualsFile(path, m_Visuals.Library); !error.empty()) { m_Visuals.Library.Textures = std::move(before); return { false, error }; }
				cache.Clear();
				return { true, std::to_string(recipes.size()) + " recipes, read from " + path };
			}
			if (sub == "size" && a.size() > 1)
			{
				const int px = a[1] == "auto" ? 0 : std::atoi(a[1].c_str());
				if (a[1] != "auto" && (px < 16 || px > static_cast<int>(TextureGraph::kMaxSize) || (px & (px - 1)) != 0)) return { false, "the size is a power of two, 16..4096, or auto" };
				m_TextureSize = static_cast<uint32_t>(px);
				ApplyTextureSize();
				const std::string said = "textures of " + std::to_string(cache.TextureSize()) + " px" + (px == 0 ? ", by quality" : "");
				if ((a.size() > 2 && a[2] == "once") || !cache.AsyncTextures()) return { true, said };
				if (const std::string error = SaveUserTextureSize(m_SettingsPath, m_TextureSize); !error.empty()) return { false, said + ", applied but not saved: " + error };
				return { true, said + ", saved in " + m_SettingsPath };
			}
			if (sub == "relief" && a.size() > 1)
			{
				const float r = static_cast<float>(std::atof(a[1].c_str()));
				if (!(r >= 0.0f && r <= 2.0f)) return { false, "the relief is 0..2" };
				cache.SetRelief(r);
				return { true, "relief " + a[1] };
			}
			if (sub == "export" && a.size() > 2)
			{
				if (!TextureKnown(recipes, a[1])) return { false, "no texture '" + a[1] + "' (textures list, or a kind of ProcTexture)" };
				const int px = a.size() > 3 ? std::atoi(a[3].c_str()) : 1024;
				if (px < 16 || px > static_cast<int>(TextureGraph::kMaxSize)) return { false, "the size is 16..4096" };
				std::error_code made;
				std::filesystem::create_directories(a[2], made);
				const TextureMaps maps = BakeTexture(recipes, a[1], static_cast<uint32_t>(px));
				int written = 0;
				for (const auto& [name, image] : { std::pair<const char*, const Image*>{ "albedo", &maps.Albedo }, { "normal", &maps.Normal }, { "orm", &maps.Surface } })
				{
					if (!image->IsValid()) continue;
					const std::string path = a[2] + "/" + a[1] + "_" + name + ".png";
					if (!SavePNG(path.c_str(), image->Width, image->Height, image->Pixels.data())) return { false, "cannot write " + path };
					++written;
				}
				return { true, a[1] + ": " + std::to_string(written) + " maps of " + std::to_string(px) + " px in " + a[2] };
			}
			return { false, "textures [status|list|reload [file]|size <px>|auto [once]|relief <0..2>|export <id> <dir> [px]]" };
		});
		c.Register("visuals", "visuals [on|off|status|props on|off|activities on|off|reach on|off|nodes [x z [id...]]|creatures [x z]|workfx [<activity> <x> <z> [yaw] [seconds]]]: the procedural looks of nodes, buildings, creatures and the tribe's props (assets/data/visuals.json); `nodes` lays out every node model full, half and empty; `creatures` every creature with a procedural body in a row along X; `workfx` (A45) shows the work particles and the plant pushers, or plays an activity's particles at a place as if someone worked there",
			[this](const std::vector<std::string>& a) -> CommandResult
		{
			auto flag = [](const std::string& v) { return v == "on" || v == "1" || v == "true"; };
			if (a.empty() || a[0] == "status")
			{
				std::ostringstream out;
				out << "visuals " << (m_Visuals.Enabled ? "on" : "off") << ": " << m_Visuals.Library.Models.size() << " models, " << m_Visuals.Library.Buildings.size() << " buildings, "
					<< m_Visuals.Library.Materials.size() << " materials; cache " << m_Visuals.Cache().CachedMeshes() << " meshes, " << m_Visuals.Cache().CachedTextures() << " textures"
					<< " of " << m_Visuals.Cache().TextureSize() << " px; tribe props " << (m_TribeVisuals.Props ? "on" : "off") << ", activities " << (m_TribeVisuals.Activities ? "on" : "off")
					<< ", reach " << (m_TribeVisuals.Reach ? "on" : "off");
				{
					const TribeVisuals::FieldStats f = m_TribeVisuals.Fields();   // T332
					out << "; fields " << f.Fields << " (" << f.Triangles << " ground triangles, " << f.Plants << " plant copies; " << f.MeshBuilds << " ground builds "
						<< f.MeshMs << " ms, last " << f.LastMeshMs << " ms; " << f.TintBuilds << " tint maps " << f.TintMs << " ms)";
				}
				for (const auto& clan : m_Clans.All())
					if (clan->Folk)
						for (const TribeMember& m : clan->Folk->Members())
							if (const TribeVisuals::MemberState* st = m_TribeVisuals.State(m.Name))
							{
								out << "\n  " << m.Name << " [" << st->Activity << (st->Ability.empty() ? "" : " / " + st->Ability) << "]";
								for (const PropPlacement& p : st->Applied.Props) out << " " << p.Look << "@" << p.Socket;
								if (!st->Set.empty()) out << " set " << st->Set;
								if (!st->Montage.empty()) out << " montage " << st->Montage;
								if (st->ReachWeight > 0.0f) out << " reach " << st->ReachWeight;
							}
				return { true, out.str() };
			}
			if (a[0] == "workfx")   // A45
			{
				if (a.size() >= 4)
				{
					const float x = static_cast<float>(std::atof(a[2].c_str())), z = static_cast<float>(std::atof(a[3].c_str()));
					const float yaw = a.size() > 4 ? glm::radians(static_cast<float>(std::atof(a[4].c_str()))) : 0.0f;
					const float seconds = a.size() > 5 ? static_cast<float>(std::atof(a[5].c_str())) : 3.0f;
					if (!m_Visuals.Library.WorkFx.Work.count(a[1])) return { false, "no work effect '" + a[1] + "' (visuals.json workFx.work)" };
					const float y = m_World.IsBuilt() ? m_World.GetTerrain().GetHeight(x, z) : 0.0f;
					m_WorkFx.Configure(m_Visuals.Library.WorkFx);
					m_WorkFx.Pretend(a[1], { x, y, z }, { std::sin(yaw), 0.0f, std::cos(yaw) }, seconds);
					return { true, a[1] + " particles at (" + a[2] + ", " + a[3] + ") for " + std::to_string(seconds) + " s" };
				}
				std::ostringstream out;
				out << "workfx: " << m_WorkFx.Systems() << " particle systems (" << m_Visuals.Library.WorkFx.Work.size() << " activities), " << m_WorkFx.LiveParticles()
					<< " particles alive, " << m_WorkFx.PusherCount() << " pushers sent";
				return { true, out.str() };
			}
			if (a[0] == "on" || a[0] == "off") { m_Visuals.Enabled = m_TribeVisuals.Enabled = a[0] == "on"; return { true, "visuals " + a[0] }; }
			if (a.size() >= 2 && a[0] == "props") { m_TribeVisuals.Props = flag(a[1]); return { true, "props " + a[1] }; }
			if (a.size() >= 2 && a[0] == "activities") { m_TribeVisuals.Activities = flag(a[1]); return { true, "activities " + a[1] }; }
			if (a.size() >= 2 && a[0] == "reach") { m_TribeVisuals.Reach = flag(a[1]); return { true, "reach " + a[1] }; }
			if (a[0] == "nodes")
			{
				// a showcase: every node kind (or only the ids given after x z) in a row, full, half and empty (entities with the node's tags and an
				// Amount; not in the gameplay world)
				const std::set<std::string> only(a.size() > 3 ? a.begin() + 3 : a.end(), a.end());
				const float x0 = a.size() >= 3 ? static_cast<float>(std::atof(a[1].c_str())) : 0.0f, z0 = a.size() >= 3 ? static_cast<float>(std::atof(a[2].c_str())) : 0.0f;
				EntityWorld& w = m_SceneEditor.World();
				if (const EntityId old = w.FindByName("Visual nodes"); old != NullEntity) w.Destroy(old);
				const EntityId root = w.Create("Visual nodes");
				int col = 0;
				for (const auto& [id, def] : m_NodeDefs)
				{
					const std::string model = def.Model.empty() ? id : def.Model;
					if (!m_Visuals.Library.Models.count(model) || (!only.empty() && !only.count(id))) continue;
					const float amounts[] = { 1.0f, 0.5f, 0.0f };
					for (int row = 0; row < 3; ++row)
					{
						const float x = x0 + static_cast<float>(col) * 5.0f, z = z0 + static_cast<float>(row) * 5.0f;
						const EntityId e = w.Create("visual " + id + " " + std::to_string(row), root);
						Entity& ent = *w.Find(e);
						ent.Transform.Position = { x, m_World.IsBuilt() ? m_World.GetTerrain().GetHeight(x, z) : 0.0f, z };
						ent.Tags = { "visual-demo" };
						ent.Gameplay.emplace();
						ent.Gameplay->Tags = { "Resource.Node." + id };   // (the kind only: the hook reads it; `ability sync` would make them real nodes)
						ent.Gameplay->Attributes = { { "Amount", std::round(amounts[row] * static_cast<float>(def.Capacity)), 0.0f, static_cast<float>(def.Capacity) } };
					}
					++col;
				}
				return { true, std::to_string(col) + " node kinds laid out at " + std::to_string(static_cast<int>(x0)) + ", " + std::to_string(static_cast<int>(z0)) + " (rows: full, half, empty)" };
			}
			if (a[0] == "creatures")
			{
				// a showcase: every creature with a procedural body in a row along X, side on to a camera on +Z (entities with the creature's tag
				// only: not animals of the ecology, they do not move)
				const float x0 = a.size() >= 3 ? static_cast<float>(std::atof(a[1].c_str())) : 0.0f, z0 = a.size() >= 3 ? static_cast<float>(std::atof(a[2].c_str())) : 0.0f;
				EntityWorld& w = m_SceneEditor.World();
				if (const EntityId old = w.FindByName("Visual creatures"); old != NullEntity) w.Destroy(old);
				const EntityId root = w.Create("Visual creatures");
				float x = x0;
				int n = 0;
				for (const auto& [tag, c] : m_Visuals.Library.Creatures)
				{
					if (c.Procedural.empty() || !m_Visuals.Library.Models.count(c.Procedural)) continue;
					x += 0.5f * c.Length + 0.4f;
					const EntityId e = w.Create("visual " + c.Procedural, root);
					Entity& ent = *w.Find(e);
					ent.Transform.Position = { x, m_World.IsBuilt() ? m_World.GetTerrain().GetHeight(x, z0) : 0.0f, z0 };
					ent.Transform.Rotation = { 0.0f, 90.0f, 0.0f };   // its front (+Z) along +X
					ent.Tags = { "visual-demo" };
					ent.Gameplay.emplace();
					ent.Gameplay->Tags = { tag };
					x += 0.5f * c.Length + 0.4f;
					++n;
				}
				return { true, std::to_string(n) + " creatures laid out from " + std::to_string(static_cast<int>(x0)) + ", " + std::to_string(static_cast<int>(z0)) + " to x " + std::to_string(static_cast<int>(x)) };
			}
			if (a.size() >= 4 && a[0] == "undergrowth" && a[1] == "near")
			{
				// the nearest fallen trunk and the nearest shrub of the undergrowth still standing as scenery (a clan makes nodes of them: Felling.h)
				if (!m_World.IsBuilt()) return { false, "no world" };
				const glm::vec2 p(std::strtof(a[2].c_str(), nullptr), std::strtof(a[3].c_str(), nullptr));
				const GeneratedWorld& world = m_World.World();
				std::string out;
				for (const TreePart part : { TreePart::FallenTrunk, TreePart::Standing })
				{
					float best = 1e30f;
					size_t at = world.Undergrowth.size();
					for (size_t i = 0; i < world.Undergrowth.size(); ++i)
					{
						const TreePlacement& pl = world.Undergrowth[i];
						if (pl.Variant < 0 || static_cast<size_t>(pl.Variant) >= world.UndergrowthRecipes.size() || world.UndergrowthRecipes[static_cast<size_t>(pl.Variant)].Part != part || m_World.UndergrowthGone(i)) continue;
						const float d = glm::distance(glm::vec2(pl.Position.x, pl.Position.z), p);
						if (d < best) { best = d; at = i; }
					}
					out += out.empty() ? "" : "; ";
					out += part == TreePart::FallenTrunk ? "fallen trunk" : "shrub";
					if (at == world.Undergrowth.size()) { out += " none"; continue; }
					char buf[96];
					std::snprintf(buf, sizeof buf, " %zu at %.1f %.1f (%.0f m)", at + 1, world.Undergrowth[at].Position.x, world.Undergrowth[at].Position.z, best);
					out += buf;
				}
				return { true, out };
			}
			if (a.size() >= 2 && a[0] == "undergrowth") { m_Undergrowth = flag(a[1]); return { true, "undergrowth " + a[1] }; }
			if (a[0] == "trees")
			{
				// the trees of this world, one recipe at a time, for reference pictures (tools/tree_refs.py): `visuals trees list <file>` writes
				// "variant<TAB>species<TAB>height<TAB>x<TAB>z" for each of the world's recipes (x z: where the world grows one of it, nearest the
				// middle; "-" when none); `visuals trees <x> <z> <variant>` stands that recipe alone at x z (a showcase entity with its prop, not a
				// node) and hides the world's trees, rocks and resource nodes within 40 m so it stands in a clearing
				if (!m_World.IsBuilt()) return { false, "no world: generate one first" };
				const GeneratedWorld& gw = m_World.World();
				if (a.size() >= 3 && a[1] == "list")
				{
					std::ofstream out(a[2]);
					if (!out) return { false, "cannot write " + a[2] };
					for (size_t i = 0; i < gw.TreeRecipes.size(); ++i)
					{
						const TreePlacement* at = nullptr;
						for (const TreePlacement& p : gw.Trees)
							if (p.Variant == static_cast<int>(i) && (!at || glm::length(glm::vec2(p.Position.x, p.Position.z)) < glm::length(glm::vec2(at->Position.x, at->Position.z)))) at = &p;
						out << i << "\t" << (i < gw.TreeSpeciesIds.size() ? gw.TreeSpeciesIds[i] : std::string("?")) << "\t" << gw.TreeRecipes[i].Height;
						if (at) out << "\t" << at->Position.x << "\t" << at->Position.z << "\n";
						else out << "\t-\t-\n";
					}
					return { true, std::to_string(gw.TreeRecipes.size()) + " tree recipes written to " + a[2] };
				}
				if (a.size() < 4) return { false, "usage: visuals trees list <file> | visuals trees <x> <z> <variant>" };
				const float x = static_cast<float>(std::atof(a[1].c_str())), z = static_cast<float>(std::atof(a[2].c_str()));
				const int variant = std::atoi(a[3].c_str());
				if (variant < 0 || static_cast<size_t>(variant) >= gw.TreeRecipes.size()) return { false, "no tree recipe " + a[3] + " in this world (" + std::to_string(gw.TreeRecipes.size()) + ")" };
				EntityWorld& w = m_SceneEditor.World();
				if (const EntityId old = w.FindByName("Visual tree"); old != NullEntity) w.Destroy(old);
				int hidden = 0;
				for (auto& [id, e] : w.All())
				{
					const bool node = e.Gameplay && std::find(e.Gameplay->Tags.begin(), e.Gameplay->Tags.end(), "Resource.Node") != e.Gameplay->Tags.end();
					if (!(e.Prop && !e.Gameplay) && !node) continue;
					const glm::vec3 at(w.WorldMatrix(id)[3]);
					if (glm::distance(glm::vec2(at.x, at.z), glm::vec2(x, z)) < 40.0f && e.Active) { w.Find(id)->Active = false; ++hidden; }
				}
				const EntityId root = w.Create("Visual tree");
				Entity& ent = *w.Find(root);
				ent.Transform.Position = { x, m_World.GetTerrain().GetHeight(x, z), z };
				ent.Tags = { "visual-demo" };
				ent.Prop = PropComponent{ PropKind::Tree, variant };
				const std::string species = static_cast<size_t>(variant) < gw.TreeSpeciesIds.size() ? gw.TreeSpeciesIds[static_cast<size_t>(variant)] : std::string("?");
				return { true, "tree recipe " + a[3] + " (" + species + ", " + std::to_string(gw.TreeRecipes[static_cast<size_t>(variant)].Height) + " m) at " + a[1] + " " + a[2] + "; "
					+ std::to_string(hidden) + " props hidden round it" };
			}
			return { false, "usage: visuals [on|off|status|props on|off|activities on|off|reach on|off|nodes [x z]|creatures [x z]|trees list <file> | trees <x z variant>]" };
		});

		c.Register("building", "building <id> [phase] [progress] [x z] [name] [walls[/roof]] | building <id> phases [x z]: a building site as H8 will make it (BuildingVisuals::Build); `phases` lays out every phase of it; `walls/roof`: the items its walls and its roof were made of (visuals.json styles: log, mud_brick, granite, lime, fired_brick, plank / plank, reed_mat, slate, fired_brick, iron_ingot...); one item for both; a kind of stone (granite, marble...) also makes its plain stone of it (Built.<item>, GB/Game/Masonry.h)",
			[this](const std::vector<std::string>& a) -> CommandResult
		{
			if (a.empty())
			{
				std::string ids;
				for (const auto& [id, b] : m_Visuals.Library.Buildings) ids += (ids.empty() ? "" : ", ") + id + " (" + std::to_string(b.Phases.size()) + ")";
				return { true, "buildings: " + ids };
			}
			const std::string& id = a[0];
			const int phases = BuildingVisuals::PhaseCount(m_Visuals.Library, id);
			if (phases == 0) return { false, "no building '" + id + "' in the visuals" };
			EntityWorld& w = m_SceneEditor.World();
			auto ground = [this](float x, float z) { return m_World.IsBuilt() ? m_World.GetTerrain().GetHeight(x, z) : 0.0f; };
			if (a.size() >= 2 && a[1] == "phases")
			{
				const float x0 = a.size() >= 4 ? static_cast<float>(std::atof(a[2].c_str())) : 0.0f, z0 = a.size() >= 4 ? static_cast<float>(std::atof(a[3].c_str())) : 0.0f;
				const float step = std::max(m_Visuals.Library.Buildings.at(id).Footprint.x, 2.0f) + 1.5f;
				int n = 0;
				for (int phase = 0; phase <= phases; ++phase)
					for (const float progress : { 0.5f, 1.0f })
					{
						if (phase == phases && progress < 1.0f) continue;
						const float x = x0 + static_cast<float>(n++) * step;
						BuildingVisuals::Build(w, id, phase, progress, id + " phase " + std::to_string(phase) + (progress < 1.0f ? " half" : ""), NullEntity, { x, ground(x, z0), z0 });
					}
				return { true, std::to_string(n) + " sites of " + id + " from the first stakes to the finished building" };
			}
			const int phase = a.size() >= 2 ? std::atoi(a[1].c_str()) : phases;
			const float progress = a.size() >= 3 ? static_cast<float>(std::atof(a[2].c_str())) : 1.0f;
			const float x = a.size() >= 5 ? static_cast<float>(std::atof(a[3].c_str())) : 0.0f, z = a.size() >= 5 ? static_cast<float>(std::atof(a[4].c_str())) : 0.0f;
			const std::string name = a.size() >= 6 ? a[5] : "";
			const std::string made = a.size() >= 7 ? a[6] : "";
			const size_t slash = made.find('/');
			const std::string wallItem = made.substr(0, slash), roofItem = slash == std::string::npos ? wallItem : made.substr(slash + 1);
			auto styled = [&](const std::map<std::string, VisualStyle>& list, const std::string& item)
			{
				for (const auto& [sid, st] : list) if (std::find(st.Items.begin(), st.Items.end(), item) != st.Items.end()) return true;
				return false;
			};
			auto kindOf = [&](const std::string& item)
			{
				const auto m = m_Visuals.Library.Materials.find(item);
				return m != m_Visuals.Library.Materials.end() && m->second.Masonry == "kind";
			};
			if (!wallItem.empty() && !styled(m_Visuals.Library.Styles.Walls, wallItem) && !kindOf(wallItem))
				return { false, "'" + wallItem + "' makes no style of walls (visuals.json styles.walls) and is no kind of stone" };
			if (!roofItem.empty() && !styled(m_Visuals.Library.Styles.Roofs, roofItem) && !kindOf(roofItem) && slash != std::string::npos)
				return { false, "'" + roofItem + "' makes no style of roofs (visuals.json styles.roofs)" };
			const std::string stone = kindOf(wallItem) ? wallItem : "";
			const EntityId e = BuildingVisuals::Build(w, id, phase, progress, name, NullEntity, { x, ground(x, z), z });
			Entity& built = *w.Find(e);
			if (built.Gameplay)   // (a site rebuilt under the same name forgets what it was made of: it is of this, or of its own)
				for (GameplayAttribute& at : built.Gameplay->Attributes)
					if (at.Name.rfind("Built.", 0) == 0) at.Value = 0.0f;
			auto set = [&](const std::string& name, float value)
			{
				if (!built.Gameplay) built.Gameplay.emplace();
				for (GameplayAttribute& at : built.Gameplay->Attributes) if (at.Name == name) { at.Value = value; return; }
				built.Gameplay->Attributes.push_back({ name, value, 0.0f, 1e6f });
			};
			if (!stone.empty()) set("Built." + stone, 10.0f);
			// all its walls and its roof of those items (what their phases asked for, all of it)
			if (!made.empty())
				if (const auto def = m_Buildings.Defs.find(id); def != m_Buildings.Defs.end())
				{
					float asked[2] = { 0.0f, 0.0f };
					for (const BuildingPhase& p : def->second.Phases)
						if (const std::string part = BuiltPart(p); !part.empty())
							for (const auto& [item, n] : p.Needs) asked[part == "roof" ? 1 : 0] += static_cast<float>(n);
					if (!wallItem.empty() && asked[0] > 0.0f) set("Built.walls." + wallItem, asked[0]);
					if (!roofItem.empty() && asked[1] > 0.0f) set("Built.roof." + roofItem, asked[1]);
				}
			return { true, built.Name + ": " + (phase >= phases ? std::string("finished") : BuildingVisuals::PhaseName(m_Visuals.Library, id, phase) + " " + std::to_string(static_cast<int>(progress * 100.0f)) + "%")
				+ (made.empty() ? std::string() : " of " + made) };
		});

		c.Register("thumbs", "thumbs build [building...] | status: the pictures of the buildings for the god's hand grid (T254): every building of the content, finished, from three quarters above, to assets/ui/thumbs/<id>.png (128 px, transparent); run it with --quality=high",
			[this](const std::vector<std::string>& a) { return ThumbsCommand(a); });
	}

	// ------------------------------------------------------------------ T254: the buildings' thumbnails
	// Each building is raised finished in a world of its own (BuildSite, every phase shown) and drawn by an EntityRenderer of its own through the same
	// visual hook as the game (its model of visuals.json, or the primitive parts of its phases when it has none), so the picture is what stands in the
	// world. A renderer of its own (256 px, made for the command and dropped after) keeps the viewport's untouched. Two passes per building: the colour
	// under a neutral sky and sun, and a mask (every surface glowing white over a black sky) whose resolved MSAA gives the alpha with soft edges; the
	// first mask frames it (the bounds of what shows, not the bounding spheres, which are loose), and the colour is unblended from the sky behind.
	namespace
	{
		constexpr uint32_t kThumbRender = 256, kThumbSize = 128;

		std::vector<uint8_t> RenderPass(Renderer& renderer, const Framebuffer& fb, const Scene& scene, const Camera& camera)
		{
			renderer.Render(scene, camera, &fb);
			return fb.ReadPixels();
		}
	}

	CommandResult EditorApp::ThumbsCommand(const std::vector<std::string>& a)
	{
		namespace fs = std::filesystem;
		const std::string dir = m_AssetRoot + "/ui/thumbs";
		const std::map<std::string, BuildingDef>& defs = m_Buildings.Defs;
		if (a.empty() || a[0] == "status")
		{
			std::string missing;
			int have = 0;
			for (const auto& [id, def] : defs)
				if (fs::exists(dir + "/" + id + ".png")) ++have;
				else missing += " " + id;
			return { true, "thumbs: " + std::to_string(have) + " of " + std::to_string(defs.size()) + " buildings in " + dir + (missing.empty() ? std::string() : "; missing:" + missing) };
		}
		if (a[0] != "build") return { false, "usage: thumbs build [building...] | status" };
		std::vector<std::string> ids(a.begin() + 1, a.end());
		if (ids.empty()) for (const auto& [id, def] : defs) ids.push_back(id);
		std::error_code ec;
		fs::create_directories(dir, ec);
		Renderer renderer(kThumbRender, kThumbRender, 4, 1024);
		if (!renderer.IsValid()) return { false, "thumbs: the renderer could not be made" };
		const Framebuffer fb(kThumbRender, kThumbRender);
		EntityRenderer entities(m_AssetRoot);
		entities.SetEntityVisual([this](const EntityWorld& w, EntityId id, const glm::mat4& m, Scene& s) { return m_Visuals.Draw(w, id, m, s); });
		const size_t pixels = static_cast<size_t>(kThumbRender) * kThumbRender;
		int made = 0;
		std::string failed;
		for (const std::string& id : ids)
		{
			const auto def = defs.find(id);
			if (def == defs.end()) { failed += " " + id + " (no such building)"; continue; }
			// the building, finished, at the origin of a world of its own (a name no gameplay entity has: the visual hook reads its own attributes)
			EntityWorld world;
			const std::string name = "thumb:" + id;
			const EntityId root = BuildSite(world, def->second, name, glm::vec3(0.0f));
			const int phases = static_cast<int>(def->second.Phases.size());
			if (Entity* e = world.Find(root); e && e->Gameplay)
				for (GameplayAttribute& at : e->Gameplay->Attributes)
					if (at.Name == "Phase") at.Value = static_cast<float>(phases);
			SiteState done;
			done.Building = id;
			done.Phases = phases;
			done.Phase = std::max(phases - 1, 0);
			done.Done = true;
			SyncSiteVisuals(world, name, def->second, done);
			Scene colour;
			entities.Build(world, colour);
			if (colour.Objects.empty()) { failed += " " + id + " (nothing to draw)"; continue; }
			// a first frame from the bounding spheres (loose: everything is inside)
			glm::vec3 lo(1e9f), hi(-1e9f);
			for (const RenderObject& o : colour.Objects)
			{
				const glm::vec3 c = glm::vec3(o.Transform * glm::vec4(o.BoundingCenter, 1.0f));
				const float s = std::max({ glm::length(glm::vec3(o.Transform[0])), glm::length(glm::vec3(o.Transform[1])), glm::length(glm::vec3(o.Transform[2])) });
				const float r = std::max(o.BoundingRadius * s, 0.1f);
				lo = glm::min(lo, c - r);
				hi = glm::max(hi, c + r);
			}
			const glm::vec2 half = def->second.Footprint * 0.5f;   // (and never less than the footprint: a kit's pieces may carry no radius)
			lo = glm::min(lo, glm::vec3(-half.x, 0.0f, -half.y));
			hi = glm::max(hi, glm::vec3(half.x, 2.0f, half.y));
			const glm::vec3 centre = (lo + hi) * 0.5f;
			const float radius = std::max(glm::length(hi - lo) * 0.5f, 1.0f);
			// three quarters from above, from the front's side (+z is where the door faces) and the right
			const float az = glm::radians(40.0f), el = glm::radians(32.0f);
			const glm::vec3 toEye(std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el));
			Camera camera;
			camera.Orthographic = true;
			camera.OrthoHalfHeight = radius * 1.05f;
			camera.Target = centre;
			camera.Position = centre + toEye * (radius * 4.0f);
			camera.NearPlane = 0.1f;
			camera.FarPlane = radius * 10.0f;
			const glm::vec3 right = glm::normalize(glm::cross(-toEye, glm::vec3(0.0f, 1.0f, 0.0f))), up = glm::normalize(glm::cross(right, -toEye));
			// the light: a sky the colour of old paper, the sun from the upper left of the view
			colour.Env = Environment{};
			colour.Env.SkyTop = glm::vec3(0.62f, 0.60f, 0.55f);
			colour.Env.SkyHorizon = glm::vec3(0.58f, 0.55f, 0.48f);
			colour.Env.SkyGround = glm::vec3(0.30f, 0.27f, 0.22f);
			colour.Env.BloomIntensity = 0.0f;
			colour.Env.Vignette = 0.0f;
			colour.Env.ShadowCenter = centre;
			colour.Env.ShadowRadius = radius * 1.5f;
			colour.Sun.Direction = -glm::normalize(-right * 0.8f + glm::vec3(0.0f, 1.6f, 0.0f) + toEye * 0.6f);
			colour.Sun.Color = glm::vec3(1.0f, 0.95f, 0.86f);
			colour.Sun.Intensity = 3.2f;
			colour.ScreenSpaceReflections = false;
			Scene mask = colour;
			for (RenderObject& o : mask.Objects)
			{
				o.Mat.Albedo = glm::vec3(0.0f);
				o.Mat.Metallic = 0.0f;
				o.Mat.Emissive = glm::vec3(1.0f);
				o.Mat.EmissiveMap = nullptr;
				o.Mat.Translucency = 0.0f;
			}
			mask.Env.SkyTop = mask.Env.SkyHorizon = mask.Env.SkyGround = glm::vec3(0.0f);
			mask.Sun.Intensity = 0.0f;
			mask.Sun.CastShadows = false;
			// the mask frames it: the box of what shows, filled to ~88 % (a box at the edge of the first frame: a wider one, again)
			std::vector<uint8_t> m;
			float peak = 0.0f;
			for (int tries = 0; tries < 4; ++tries)
			{
				m = RenderPass(renderer, fb, mask, camera);
				peak = 0.0f;
				int x0 = kThumbRender, y0 = kThumbRender, x1 = -1, y1 = -1;
				for (size_t i = 0; i < pixels; ++i) peak = std::max(peak, static_cast<float>(m[i * 4 + 1]));
				for (uint32_t y = 0; y < kThumbRender; ++y)
					for (uint32_t x = 0; x < kThumbRender; ++x)
						if (static_cast<float>(m[(static_cast<size_t>(y) * kThumbRender + x) * 4 + 1]) > peak * 0.05f)
						{
							x0 = std::min(x0, static_cast<int>(x)); x1 = std::max(x1, static_cast<int>(x));
							y0 = std::min(y0, static_cast<int>(y)); y1 = std::max(y1, static_cast<int>(y));
						}
				if (x1 < 0 || peak < 8.0f) break;
				const int edge = static_cast<int>(kThumbRender) - 1;
				const float px = 2.0f * camera.OrthoHalfHeight / static_cast<float>(kThumbRender);   // metres a pixel
				const float cx = (static_cast<float>(x0 + x1 + 1) * 0.5f - kThumbRender * 0.5f) * px, cy = (kThumbRender * 0.5f - static_cast<float>(y0 + y1 + 1) * 0.5f) * px;
				const bool clipped = x0 <= 0 || y0 <= 0 || x1 >= edge || y1 >= edge;
				camera.Position += right * cx + up * cy;
				camera.Target += right * cx + up * cy;
				const float size = static_cast<float>(std::max(x1 - x0 + 1, y1 - y0 + 1)) * px;
				camera.OrthoHalfHeight = clipped ? camera.OrthoHalfHeight * 1.6f : size * 0.5f / 0.88f;
				if (!clipped && tries > 0) { m = RenderPass(renderer, fb, mask, camera); break; }
			}
			peak = 0.0f;
			for (size_t i = 0; i < pixels; ++i) peak = std::max(peak, static_cast<float>(m[i * 4 + 1]));
			if (peak < 8.0f) { failed += " " + id + " (the mask is empty)"; continue; }
			const std::vector<uint8_t> c = RenderPass(renderer, fb, colour, camera);
			// the sky behind: the mean of the pixels the mask leaves empty
			glm::vec3 sky(0.0f);
			float skyN = 0.0f;
			for (size_t i = 0; i < pixels; ++i)
				if (m[i * 4 + 1] == 0) { sky += glm::vec3(c[i * 4], c[i * 4 + 1], c[i * 4 + 2]); skyN += 1.0f; }
			sky = skyN > 0.0f ? sky / skyN : glm::vec3(0.0f);
			// premultiplied colour at 256 px (unblended from the sky), then a 2 x 2 box down to 128
			std::vector<glm::vec4> pre(pixels);
			for (size_t i = 0; i < pixels; ++i)
			{
				const float al = std::clamp(static_cast<float>(m[i * 4 + 1]) / peak, 0.0f, 1.0f);
				const glm::vec3 seen(c[i * 4], c[i * 4 + 1], c[i * 4 + 2]);
				pre[i] = glm::vec4(glm::clamp(seen - sky * (1.0f - al), glm::vec3(0.0f), glm::vec3(255.0f)), al);
			}
			std::vector<uint8_t> out(static_cast<size_t>(kThumbSize) * kThumbSize * 4);
			const uint32_t f = kThumbRender / kThumbSize;
			for (uint32_t y = 0; y < kThumbSize; ++y)
				for (uint32_t x = 0; x < kThumbSize; ++x)
				{
					glm::vec4 sum(0.0f);
					for (uint32_t dy = 0; dy < f; ++dy)
						for (uint32_t dx = 0; dx < f; ++dx) sum += pre[static_cast<size_t>(y * f + dy) * kThumbRender + x * f + dx];
					sum /= static_cast<float>(f * f);
					const glm::vec3 rgb = sum.a > 1e-3f ? glm::clamp(glm::vec3(sum) / sum.a, glm::vec3(0.0f), glm::vec3(255.0f)) : glm::vec3(0.0f);
					uint8_t* p = &out[(static_cast<size_t>(y) * kThumbSize + x) * 4];
					p[0] = static_cast<uint8_t>(rgb.r + 0.5f);
					p[1] = static_cast<uint8_t>(rgb.g + 0.5f);
					p[2] = static_cast<uint8_t>(rgb.b + 0.5f);
					p[3] = static_cast<uint8_t>(std::clamp(sum.a, 0.0f, 1.0f) * 255.0f + 0.5f);
				}
			const std::string path = dir + "/" + id + ".png";
			if (!SavePNG(path.c_str(), kThumbSize, kThumbSize, out.data())) { failed += " " + id + " (could not write)"; continue; }
			m_BuildingThumbs.erase(id);   // (the grid loads it again)
			++made;
		}
		const bool ok = failed.empty();
		const std::string text = "thumbs: " + std::to_string(made) + " written to " + dir + (ok ? std::string() : "; failed:" + failed);
		GB_CLIENT_INFO("{}", text);
		return { ok, text };
	}

	const EditorApp::BuildingThumb* EditorApp::BuildingThumbOf(const std::string& id)
	{
		const auto known = m_BuildingThumbs.find(id);
		if (known != m_BuildingThumbs.end()) return known->second.Colour ? &known->second : nullptr;
		BuildingThumb& t = m_BuildingThumbs[id];
		Image image = Image::Load(m_AssetRoot + "/ui/thumbs/" + id + ".png", false);
		if (!image.IsValid()) return nullptr;
		t.Colour = std::make_unique<Texture2D>(image, TextureEncoding::Linear);
		for (size_t i = 0; i + 3 < image.Pixels.size(); i += 4)   // the grey copy: its luminance, a little darker
		{
			const float l = 0.80f * (0.299f * image.Pixels[i] + 0.587f * image.Pixels[i + 1] + 0.114f * image.Pixels[i + 2]);
			image.Pixels[i] = image.Pixels[i + 1] = image.Pixels[i + 2] = static_cast<uint8_t>(std::clamp(l, 0.0f, 255.0f));
		}
		t.Grey = std::make_unique<Texture2D>(image, TextureEncoding::Linear);
		return &t;
	}
}
