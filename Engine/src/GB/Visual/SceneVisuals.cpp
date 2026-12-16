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
	// ------------------------------------------------------------------ the cache
	const Texture2D* VisualCache::TextureFor(const std::string& kind) const
	{
		if (kind.empty()) return nullptr;
		auto it = m_Textures.find(kind);
		if (it == m_Textures.end())
		{
			const Image img = ProcTexture::Generate(kind, ProcTexture::Size(m_LowRes), 0);
			it = m_Textures.emplace(kind, std::make_unique<Texture2D>(img, TextureEncoding::SRGB)).first;
		}
		return it->second->IsValid() ? it->second.get() : nullptr;
	}

	Material VisualCache::MaterialFor(const std::string& id) const
	{
		Material m;
		const auto it = m_Library.Materials.find(id);
		if (it == m_Library.Materials.end()) { m.Albedo = glm::vec3(0.5f); m.Roughness = 0.8f; return m; }
		const VisualMaterial& v = it->second;
		m.Albedo = v.Seasonal ? v.Color * Foliage : v.Color;
		m.Roughness = v.Roughness;
		m.Metallic = v.Metallic;
		m.Emissive = v.Emissive;
		m.AlbedoMap = TextureFor(v.Texture);
		m.UVScale = v.UVScale;
		m.Grain = v.Grain;
		m.WindSway = v.Wind;
		m.WindHeight = v.Wind > 0.0f ? v.WindHeight : 1.0f;
		m.WindFlutter = v.Wind * 0.5f;
		if (v.SeasonTint > 0.0f) m.Albedo *= SeasonTint(Foliage, v.SeasonTint);
		m.DoubleSided = v.DoubleSided;
		m.Pushable = v.Push;
		m.Alpha = v.Surface == "translucent" ? AlphaMode::Blend : v.Surface == "cutout" ? AlphaMode::Mask : AlphaMode::Opaque;
		ApplyMaterialLayers(v.Layers, m);
		return m;
	}

	void VisualCache::ApplyKitSurface(const VisualMaterial& v, const glm::vec3& foliage, float minY, float maxY, Material& m)
	{
		m.Roughness = v.Roughness;
		m.Metallic = v.Metallic;
		if (v.Seasonal) m.Albedo *= foliage;
		if (v.SeasonTint > 0.0f) m.Albedo *= SeasonTint(foliage, v.SeasonTint);
		if (v.Wind > 0.0f)
		{
			// the same sway and flutter as a procedural part (MaterialFor), over the primitive's own height instead of 3 m from the ground
			const float span = std::max(maxY - minY, 0.05f);
			const bool top = v.WindRoot == "top";
			m.WindSway = v.Wind;
			m.WindFlutter = v.Wind * 0.5f;
			m.WindBase = top ? maxY : minY;
			m.WindHeight = top ? -span : span;
			m.Pushable = v.Push;
		}
	}

	VisualCache::Entry& VisualCache::EntryFor(const std::string& key, const VisualModel& model, const std::vector<bool>& visible, int variant)
	{
		auto it = m_Meshes.find(key);
		if (it == m_Meshes.end())
		{
			Entry entry;
			glm::vec3 lo(1e9f), hi(-1e9f);
			for (VisualPiece& piece : BuildVisual(model, visible, variant))
			{
				glm::vec3 a, b;
				piece.Mesh.Bounds(a, b);
				lo = glm::min(lo, a);
				hi = glm::max(hi, b);
				entry.Pieces.emplace_back(std::make_unique<Mesh>(piece.Mesh.Vertices, piece.Mesh.Indices), piece.Material);
			}
			for (const auto& [part, at] : ModelPieces(model, visible, variant))   // the kit pieces (shape "model"), the variant's glTF
			{
				const std::string& path = KitModel(model.Parts[part], variant);
				if (const KitPiece* kit = Kit(path))
				{
					entry.Kit.push_back({ path, at, model.Parts[part].Material, kit, {} });
					for (int c = 0; c < 8; ++c)
					{
						const glm::vec3 corner((c & 1) ? kit->Max.x : kit->Min.x, (c & 2) ? kit->Max.y : kit->Min.y, (c & 4) ? kit->Max.z : kit->Min.z);
						const glm::vec3 p = glm::vec3(at * glm::vec4(corner, 1.0f));
						lo = glm::min(lo, p);
						hi = glm::max(hi, p);
					}
				}
			}
			if (!entry.Kit.empty() && entry.Pieces.empty()) { entry.Center = (lo + hi) * 0.5f; entry.Radius = glm::length(hi - lo) * 0.5f; }
			if (!entry.Pieces.empty()) { entry.Center = (lo + hi) * 0.5f; entry.Radius = glm::length(hi - lo) * 0.5f; }
			it = m_Meshes.emplace(key, std::move(entry)).first;
		}
		return it->second;
	}

	bool VisualCache::Add(const std::string& key, const VisualModel& model, const std::vector<bool>& visible, int variant, const glm::mat4& world, Scene& scene, float maxDistance,
		const std::string& stone)
	{
		if (stone.empty()) { Emit(EntryFor(key, model, visible, variant), world, scene, maxDistance); return true; }
		Entry& entry = EntryFor(key + "~" + stone, model, visible, variant);
		if (entry.Stone != stone) { entry.Stone = stone; entry.MaterialStamp = 0; }
		Emit(entry, world, scene, maxDistance);
		return true;
	}

	std::string VisualCache::StoneOf(const std::function<float(const std::string& item)>& count, float plain) const
	{
		std::string best;
		float most = plain;
		for (const auto& [id, m] : m_Library.Materials)
			if (m.Masonry == "kind")
				if (const float n = count(id); n > most) { most = n; best = id; }
		return best;
	}

	void VisualCache::Emit(Entry& entry, const glm::mat4& world, Scene& scene, float maxDistance)
	{
		if (Foliage != m_StampFoliage) { m_StampFoliage = Foliage; ++m_MaterialStamp; }   // (the seasonal materials take the leaves' colour)
		if (entry.MaterialStamp != m_MaterialStamp)
		{
			entry.PieceMaterials.clear();
			// a building of another stone (Entry::Stone): its plain stone is drawn as that stone
			const auto kind = entry.Stone.empty() ? m_Library.Materials.end() : m_Library.Materials.find(entry.Stone);
			const bool swap = kind != m_Library.Materials.end() && kind->second.Masonry == "kind";
			auto plain = [&](const std::string& id)
			{
				if (!swap || id.empty()) return m_Library.Materials.end();
				const auto it = m_Library.Materials.find(id);
				return it != m_Library.Materials.end() && it->second.Masonry == "base" ? it : m_Library.Materials.end();
			};
			// and the daub of its walls takes some of the stone's hue (Masonry "wash"): the kind's colour over the plain stone's grey
			glm::vec3 washTint(1.0f);
			if (swap)
			{
				const auto grey = m_Library.Materials.find("stone");
				const float ref = grey != m_Library.Materials.end() ? (grey->second.Color.r + grey->second.Color.g + grey->second.Color.b) / 3.0f : 0.77f;
				washTint = glm::clamp(glm::mix(glm::vec3(1.0f), kind->second.Color / std::max(ref, 0.05f), 0.55f), glm::vec3(0.45f), glm::vec3(1.6f));
			}
			auto washed = [&](const std::string& id)
			{
				if (!swap || id.empty()) return false;
				const auto it = m_Library.Materials.find(id);
				return it != m_Library.Materials.end() && it->second.Masonry == "wash";
			};
			// the stone's own walls and roofs (its Wall and Roof): the daub drawn as that wall, the thatch as those slabs; "" = keep it
			auto dressed = [&](const std::string& id) -> const std::string*
			{
				if (!swap || id.empty()) return nullptr;
				const auto it = m_Library.Materials.find(id);
				if (it == m_Library.Materials.end()) return nullptr;
				const std::string* to = it->second.Masonry == "wash" ? &kind->second.Wall : it->second.Masonry == "roof" ? &kind->second.Roof : nullptr;
				return to && !to->empty() && m_Library.Materials.count(*to) ? to : nullptr;
			};
			for (const auto& piece : entry.Pieces)
			{
				if (const std::string* to = dressed(piece.second)) { entry.PieceMaterials.push_back(MaterialFor(*to)); continue; }
				entry.PieceMaterials.push_back(MaterialFor(plain(piece.second) != m_Library.Materials.end() ? entry.Stone : piece.second));
				if (washed(piece.second)) entry.PieceMaterials.back().Albedo *= washTint;
			}
			// the kit pieces' materials: the glTF's, with what the visuals material of the same name lends (A11) and the part material's
			// layers (moss...) on every primitive; made here once, not for every building every frame
			for (KitDraw& k : entry.Kit)
			{
				k.Materials.clear();
				k.Meshes.assign(k.Piece->Objects.size(), nullptr);
				const std::string& partMaterial = plain(k.Material) != m_Library.Materials.end() ? entry.Stone : k.Material;
				const auto layered = partMaterial.empty() ? m_Library.Materials.end() : m_Library.Materials.find(partMaterial);
				const MaterialLayers* layers = layered != m_Library.Materials.end() && !layered->second.Layers.empty() ? &layered->second.Layers : nullptr;
				for (size_t i = 0; i < k.Piece->Objects.size(); ++i)
				{
					Material mat = k.Piece->Objects[i].Mat;
					const KitPiece::Surface& s = k.Piece->Surfaces[i];
					// (a floor, flat and low, keeps its earth: only what stands is walled in stone)
					if (const std::string* to = s.MaxY - s.MinY > 0.25f ? dressed(s.Material) : nullptr)
					{
						// (the glTF's daub or thatch drawn with the stone's wall or roof: its texture over the mesh's own UVs, no sway)
						const VisualMaterial& v = m_Library.Materials.at(*to);
						const Material made = MaterialFor(*to);
						mat.Albedo = made.Albedo;
						mat.AlbedoMap = made.AlbedoMap;
						mat.NormalMap = mat.HeightMap = mat.MetallicRoughnessMap = mat.OcclusionMap = nullptr;   // (the atlas's, for its own UVs)
						k.Meshes[i] = Projected(s);
						mat.UVScale = made.UVScale;
						mat.Grain = made.Grain;
						mat.WindSway = mat.WindFlutter = 0.0f;
						mat.Pushable = false;
						ApplyKitSurface(v, Foliage, s.MinY, s.MaxY, mat);
						ApplyMaterialLayers(v.Layers, mat);
					}
					else if (const auto base = plain(s.Material); base != m_Library.Materials.end())
					{
						// (the glTF's painted stone, tinted by the kind's colour over the plain stone's, with the kind's surface)
						mat.Albedo *= glm::clamp(kind->second.Color / glm::max(base->second.Color, glm::vec3(0.05f)), glm::vec3(0.1f), glm::vec3(3.0f));
						ApplyKitSurface(kind->second, Foliage, s.MinY, s.MaxY, mat);
					}
					else if (const auto named = s.Material.empty() ? m_Library.Materials.end() : m_Library.Materials.find(s.Material); named != m_Library.Materials.end())
					{
						ApplyKitSurface(named->second, Foliage, s.MinY, s.MaxY, mat);
						if (washed(s.Material)) mat.Albedo *= washTint;
					}
					if (layers) ApplyMaterialLayers(*layers, mat);
					k.Materials.push_back(mat);
				}
			}
			entry.MaterialStamp = m_MaterialStamp;
		}
		for (size_t i = 0; i < entry.Pieces.size(); ++i)
		{
			RenderObject obj;
			obj.MeshPtr = entry.Pieces[i].first.get();
			obj.Mat = entry.PieceMaterials[i];
			obj.Transform = world;
			obj.BoundingCenter = entry.Center;
			obj.BoundingRadius = std::max(entry.Radius, 0.05f);
			obj.MaxDistance = maxDistance;
			obj.Instanced = entry.Stone.empty();   // (a cached piece: the same mesh always has the same material, so every node or building of the kind is one draw; not one of another stone)
			scene.Objects.push_back(std::move(obj));
		}
		for (const KitDraw& k : entry.Kit)   // kit pieces: every wall of every house is one draw per mesh
			for (size_t i = 0; i < k.Piece->Objects.size(); ++i)
			{
				RenderObject obj = k.Piece->Objects[i];
				obj.Mat = k.Materials[i];
				if (i < k.Meshes.size() && k.Meshes[i]) obj.MeshPtr = k.Meshes[i];
				obj.Transform = world * k.At * obj.Transform;
				obj.MaxDistance = maxDistance;
				obj.Instanced = entry.Stone.empty();   // (the instances of a mesh share the first one's material: a building of another stone is drawn on its own)
				scene.Objects.push_back(std::move(obj));
			}
	}

	const Mesh* VisualCache::Projected(const KitPiece::Surface& s)
	{
		if (!s.Prim || s.Prim->HasSkin()) return nullptr;
		if (!s.Projected)
		{
			// courses: a face that looks up or down is laid from above (x, z); any other along its height (v = y) and across the horizontal
			// axis it faces least (u = z for a face toward x, x for one toward z), so the joints run level round a wall or a roof
			std::vector<Vertex> vertices = s.Prim->Geometry.Vertices;
			for (Vertex& v : vertices)
			{
				const glm::vec3 n = v.Normal, p = v.Position;
				if (std::fabs(n.y) > 0.85f) { v.UV = { p.x, p.z }; v.Tangent = { 1.0f, 0.0f, 0.0f, 1.0f }; }
				else if (std::fabs(n.x) > std::fabs(n.z)) { v.UV = { n.x > 0.0f ? -p.z : p.z, -p.y }; v.Tangent = { 0.0f, 0.0f, n.x > 0.0f ? -1.0f : 1.0f, 1.0f }; }
				else { v.UV = { n.z > 0.0f ? p.x : -p.x, -p.y }; v.Tangent = { n.z > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f, 1.0f }; }
			}
			s.Projected = std::make_shared<Mesh>(vertices, s.Prim->Geometry.Indices);
		}
		return s.Projected.get();
	}

	const VisualCache::KitPiece* VisualCache::Kit(const std::string& path)
	{
		auto it = m_Kits.find(path);
		if (it == m_Kits.end())
		{
			KitPiece piece;
			const std::string file = ResolveAssetPath(path, AssetDir);
			piece.Source = std::shared_ptr<Model>(Model::Load(file).release());
			if (!piece.Source)
			{
				GB_CORE_WARN("visuals: the kit piece '{}' could not be loaded", file);
				piece.Failed = true;
			}
			else
			{
				Scene rest;
				AddToScene(*piece.Source, rest);   // the rest pose, once
				piece.Min = piece.Source->GetBoundsMin();
				piece.Max = piece.Source->GetBoundsMax();
				for (RenderObject& o : rest.Objects)
				{
					o.JointMatrices = nullptr;
					o.BoundingCenter = piece.Source->GetBoundsCenter();
					o.BoundingRadius = std::max(piece.Source->GetBoundsRadius(), 0.05f);
					piece.Objects.push_back(o);
				}
				// A11: each object's glTF material name and its primitive's height range, in AddToScene's order (node order, then primitives)
				const Model& source = *piece.Source;
				for (int n : source.GetNodeOrder())
				{
					const int mesh = source.GetNodes()[static_cast<size_t>(n)].MeshIndex;
					if (mesh < 0) continue;
					for (const Model::Primitive& prim : source.GetPrimitives(mesh))
					{
						KitPiece::Surface s;
						const std::vector<ModelMaterial>& materials = source.GetMaterials();
						if (prim.MaterialIndex >= 0 && prim.MaterialIndex < static_cast<int>(materials.size()))
							s.Material = KitMaterialId(materials[static_cast<size_t>(prim.MaterialIndex)].Name);
						s.Prim = &prim;
						s.MinY = 1e9f;
						s.MaxY = -1e9f;
						for (const Vertex& v : prim.Geometry.Vertices) { s.MinY = std::min(s.MinY, v.Position.y); s.MaxY = std::max(s.MaxY, v.Position.y); }
						if (s.MinY > s.MaxY) s.MinY = s.MaxY = 0.0f;
						piece.Surfaces.push_back(std::move(s));
					}
				}
				if (piece.Surfaces.size() != piece.Objects.size()) piece.Surfaces.assign(piece.Objects.size(), {});   // (cannot happen: the same walk)
			}
			it = m_Kits.emplace(path, std::move(piece)).first;
		}
		return it->second.Failed ? nullptr : &it->second;
	}

	bool VisualCache::AddModel(const std::string& model, float fraction, int variant, const glm::mat4& world, Scene& scene, float maxDistance, const std::string& stone)
	{
		const auto it = m_Library.Models.find(model);
		if (it == m_Library.Models.end()) return false;
		const int v = std::clamp(variant, 0, std::max(0, it->second.Variants - 1));
		// the key "m:<model>#<variant>:<mask>", written into the same string every time (the mask's vector only for a new entry)
		m_Key.assign("m:");
		m_Key += model;
		m_Key += '#';
		m_Key += std::to_string(v);
		m_Key += ':';
		AppendMaskKey(it->second, fraction, m_Key);
		if (const auto found = m_Meshes.find(stone.empty() ? m_Key : m_Key + "~" + stone); found != m_Meshes.end())
		{
			Emit(found->second, world, scene, maxDistance);
			return true;
		}
		const std::vector<bool> mask = VisibleCopies(it->second, fraction);
		return Add(m_Key, it->second, mask, v, world, scene, maxDistance, stone);
	}

	bool VisualCache::AddBuilding(const std::string& building, int phase, float progress, const glm::mat4& world, Scene& scene, const std::string& stone)
	{
		const auto it = m_Library.Buildings.find(building);
		if (it == m_Library.Buildings.end()) return false;
		std::vector<bool> mask;
		const VisualModel model = BuildingModel(it->second, phase, progress, mask);
		if (model.Parts.empty()) return true;   // an empty site: nothing to draw yet
		return Add("b:" + building + "#" + std::to_string(phase) + ":" + MaskKey(mask), model, mask, 0, world, scene, 0.0f, stone);
	}

	// ------------------------------------------------------------------ the scene hook
	bool SceneVisuals::ReadAttribute(const Entity& e, const std::string& name, float& value) const
	{
		if (m_Read && m_Read(e.Name, name, value)) return true;
		if (e.Gameplay)
			for (const GameplayAttribute& a : e.Gameplay->Attributes)
				if (a.Name == name) { value = a.Value; return true; }
		return false;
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
		if (look.Kind == "building") return m_Cache.AddBuilding(look.Model, look.Phase, look.Progress, matrix, scene, look.Stone);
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
