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
	namespace { constexpr float kTwoPi = 6.28318530718f; }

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
		const std::string& stone, const std::string& wall, const std::string& roof)
	{
		if (stone.empty() && wall.empty() && roof.empty()) { Emit(EntryFor(key, model, visible, variant), world, scene, maxDistance); return true; }
		Entry& entry = EntryFor(key + "~" + stone + (wall.empty() && roof.empty() ? std::string() : "|" + wall + "|" + roof), model, visible, variant);
		if (entry.Stone != stone || entry.Wall != wall || entry.Roof != roof) { entry.Stone = stone; entry.Wall = wall; entry.Roof = roof; entry.MaterialStamp = 0; }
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
			// its walls and roof by what they were made of (Entry::Wall, Roof): the daub drawn as that wall, the thatch as that roof; "" = keep it
			auto dressed = [&](const std::string& id) -> const std::string*
			{
				if (id.empty() || (entry.Wall.empty() && entry.Roof.empty())) return nullptr;
				const auto it = m_Library.Materials.find(id);
				if (it == m_Library.Materials.end()) return nullptr;
				const std::string* to = it->second.Masonry == "wash" ? &entry.Wall : it->second.Masonry == "roof" ? &entry.Roof : nullptr;
				return to && !to->empty() && m_Library.Materials.count(*to) ? to : nullptr;
			};
			auto roofed = [&](const std::string& id)
			{
				const auto it = id.empty() ? m_Library.Materials.end() : m_Library.Materials.find(id);
				return it != m_Library.Materials.end() && it->second.Masonry == "roof";
			};
			for (const auto& piece : entry.Pieces)
			{
				if (const std::string* to = dressed(piece.second)) { entry.PieceMaterials.push_back(MaterialFor(*to)); continue; }
				entry.PieceMaterials.push_back(MaterialFor(plain(piece.second) != m_Library.Materials.end() ? entry.Stone : piece.second));
			}
			// the kit pieces' materials: the glTF's, with what the visuals material of the same name lends (A11) and the part material's
			// layers (moss...) on every primitive; made here once, not for every building every frame
			for (KitDraw& k : entry.Kit)
			{
				k.Materials.clear();
				k.Extras.clear();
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
						k.Meshes[i] = roofed(s.Material) ? Smoothed(s) : Projected(s);
						mat.DoubleSided = true;   // (a roof's shell is one sheet: seen from under the eave too)
						mat.UVScale = made.UVScale;
						mat.Grain = made.Grain;
						mat.WindSway = mat.WindFlutter = 0.0f;
						mat.Pushable = false;
						ApplyKitSurface(v, Foliage, s.MinY, s.MaxY, mat);
						ApplyMaterialLayers(v.Layers, mat);
						if (v.Windows.Count > 0 && !roofed(s.Material))   // (the windows this wall has: frames and panes where the wall is)
						{
							const auto& [frames, panes] = Windows(s, *to, v.Windows);
							if (frames && !v.Windows.Frame.empty()) k.Extras.push_back({ i, frames.get(), MaterialFor(v.Windows.Frame) });
							if (panes) k.Extras.push_back({ i, panes.get(), MaterialFor(v.Windows.Glass) });
						}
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
			obj.Instanced = entry.Stone.empty() && entry.Wall.empty() && entry.Roof.empty();   // (a cached piece: the same mesh always has the same material, so every node or building of the kind is one draw; not one of another stone)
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
				obj.Instanced = entry.Stone.empty() && entry.Wall.empty() && entry.Roof.empty();   // (the instances of a mesh share the first one's material: a building of another stone is drawn on its own)
				scene.Objects.push_back(std::move(obj));
			}
		for (const KitDraw& k : entry.Kit)
			for (const KitDraw::Extra& x : k.Extras)
			{
				RenderObject obj = k.Piece->Objects[x.Object];
				obj.MeshPtr = x.MeshPtr;
				obj.Mat = x.Mat;
				obj.Transform = world * k.At * obj.Transform;
				obj.MaxDistance = maxDistance;
				obj.Instanced = false;
				scene.Objects.push_back(std::move(obj));
			}
	}

	namespace
	{
		// An oriented box into a mesh: centred at `c`, half sizes `h` along `u` (across), `v` (up) and `n` (out), faces mapped in metres.
		void AddBox(std::vector<Vertex>& out, std::vector<uint32_t>& idx, glm::vec3 c, glm::vec3 u, glm::vec3 v, glm::vec3 n, glm::vec3 h)
		{
			const glm::vec3 axes[3] = { u, v, n };
			for (int a = 0; a < 3; ++a)
				for (float side : { -1.0f, 1.0f })
				{
					const glm::vec3 normal = axes[a] * side;
					const glm::vec3 s = axes[(a + 1) % 3], t = axes[(a + 2) % 3];
					const float hs = h[(a + 1) % 3], ht = h[(a + 2) % 3];
					const glm::vec3 centre = c + normal * h[a];
					const uint32_t base = static_cast<uint32_t>(out.size());
					for (int k = 0; k < 4; ++k)
					{
						const float x = (k == 1 || k == 2) ? 1.0f : -1.0f, y = k >= 2 ? 1.0f : -1.0f;
						out.push_back({ centre + s * (x * hs) + t * (y * ht), normal, { x * hs, y * ht }, glm::vec4(s, 1.0f) });
					}
					// (wound so the face looks along its normal)
					if (glm::dot(glm::cross(s, t), normal) > 0.0f) idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
					else idx.insert(idx.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
				}
		}

		// The farthest point of the mesh along a level ray from `o` toward `d` (the wall's outer face) and the face's normal, made level.
		bool OuterWall(const std::vector<Vertex>& vs, const std::vector<uint32_t>& is, glm::vec3 o, glm::vec3 d, float& t, glm::vec3& normal)
		{
			t = -1.0f;
			for (size_t i = 0; i + 2 < is.size(); i += 3)
			{
				const glm::vec3 a = vs[is[i]].Position, b = vs[is[i + 1]].Position, c = vs[is[i + 2]].Position;
				const glm::vec3 e1 = b - a, e2 = c - a, p = glm::cross(d, e2);
				const float det = glm::dot(e1, p);
				if (std::fabs(det) < 1e-8f) continue;
				const glm::vec3 q = o - a;
				const float u = glm::dot(q, p) / det;
				if (u < 0.0f || u > 1.0f) continue;
				const glm::vec3 r = glm::cross(q, e1);
				const float v = glm::dot(d, r) / det;
				if (v < 0.0f || u + v > 1.0f) continue;
				const float hit = glm::dot(e2, r) / det;
				if (hit > t)
				{
					t = hit;
					glm::vec3 n = glm::cross(e1, e2);
					n.y = 0.0f;
					normal = glm::length(n) > 1e-6f ? glm::normalize(n) : d;
					if (glm::dot(normal, d) < 0.0f) normal = -normal;
				}
			}
			return t > 0.0f;
		}
	}

	const std::pair<std::shared_ptr<Mesh>, std::shared_ptr<Mesh>>& VisualCache::Windows(const KitPiece::Surface& s, const std::string& material, const VisualWindows& w)
	{
		if (const auto it = s.Windows.find(material); it != s.Windows.end()) return it->second;
		auto& made = s.Windows[material];
		if (!s.Prim || s.Prim->HasSkin()) return made;
		const std::vector<Vertex>& vs = s.Prim->Geometry.Vertices;
		const std::vector<uint32_t>& is = s.Prim->Geometry.Indices;
		glm::vec2 lo(1e9f), hi(-1e9f);
		for (const Vertex& v : vs) { lo = glm::min(lo, glm::vec2(v.Position.x, v.Position.z)); hi = glm::max(hi, glm::vec2(v.Position.x, v.Position.z)); }
		const glm::vec2 mid = (lo + hi) * 0.5f;
		const float y = s.MinY + w.At * (s.MaxY - s.MinY);
		const float half = std::min(w.Height * 0.5f, (s.MaxY - s.MinY) * 0.4f);   // (a low wall: a smaller window)
		std::vector<Vertex> frame, glass;
		std::vector<uint32_t> frameIdx, glassIdx;
		const float bar = 0.05f, depth = 0.05f;
		for (int i = 0; i < w.Count; ++i)
		{
			const float a = glm::radians(w.Turn) + kTwoPi * static_cast<float>(i) / static_cast<float>(w.Count);
			const glm::vec3 d(std::cos(a), 0.0f, std::sin(a));
			const glm::vec3 o(mid.x, y, mid.y);
			float t = 0.0f;
			glm::vec3 n;
			// (the wall must be there all round the window: none in a doorway or past a corner)
			if (!OuterWall(vs, is, o, d, t, n)) continue;
			const glm::vec3 u = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), n));
			const glm::vec3 up(0.0f, 1.0f, 0.0f);
			const glm::vec3 at = o + d * t;
			bool whole = true;
			for (const glm::vec2 corner : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1) })
			{
				const glm::vec3 p = at + u * (corner.x * w.Width * 0.5f) + up * (corner.y * half);
				float tc = 0.0f;
				glm::vec3 nc;
				const glm::vec3 oc(mid.x, p.y, mid.y);
				const glm::vec3 dc = glm::normalize(glm::vec3(p.x - mid.x, 0.0f, p.z - mid.y));
				if (!OuterWall(vs, is, oc, dc, tc, nc) || std::fabs(glm::dot(nc, n)) < 0.7f) { whole = false; break; }
			}
			if (!whole) continue;
			const float out = 0.03f;   // (proud of the wall, past the sag of a round one)
			const glm::vec3 c = at + n * out;
			const float hw = w.Width * 0.5f;
			AddBox(frame, frameIdx, c + up * (half + bar * 0.5f), u, up, n, { hw + bar, bar * 0.5f, depth });                  // lintel
			AddBox(frame, frameIdx, c - up * (half + bar * 0.5f), u, up, n, { hw + bar * 1.6f, bar * 0.6f, depth * 1.6f });     // sill
			AddBox(frame, frameIdx, c + u * (hw + bar * 0.5f), u, up, n, { bar * 0.5f, half, depth });                         // jambs
			AddBox(frame, frameIdx, c - u * (hw + bar * 0.5f), u, up, n, { bar * 0.5f, half, depth });
			AddBox(frame, frameIdx, c, u, up, n, { bar * 0.3f, half, depth * 0.6f });                                          // the cross
			AddBox(frame, frameIdx, c, u, up, n, { hw, bar * 0.3f, depth * 0.6f });
			const uint32_t base = static_cast<uint32_t>(glass.size());
			for (int k = 0; k < 4; ++k)
			{
				const float x = (k == 1 || k == 2) ? 1.0f : -1.0f, yy = k >= 2 ? 1.0f : -1.0f;
				glass.push_back({ c - n * 0.005f + u * (x * hw) + up * (yy * half), n, { (x + 1.0f) * 0.5f, (1.0f - yy) * 0.5f }, glm::vec4(u, 1.0f) });
			}
			if (glm::dot(glm::cross(u, up), n) > 0.0f) glassIdx.insert(glassIdx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
			else glassIdx.insert(glassIdx.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
		}
		if (!frame.empty()) made.first = std::make_shared<Mesh>(frame, frameIdx);
		if (!glass.empty()) made.second = std::make_shared<Mesh>(glass, glassIdx);
		return made;
	}

	const Mesh* VisualCache::Projected(const KitPiece::Surface& s)
	{
		if (!s.Prim || s.Prim->HasSkin()) return nullptr;
		if (!s.Projected)
		{
			// courses: a face that looks up or down is laid from above (x, z); any other along its height (v = y) and across the horizontal
			// axis it faces least (u = z for a face toward x, x for one toward z), so the joints run level round a wall or a roof
			std::vector<Vertex> vertices = s.Prim->Geometry.Vertices;
			// a round wall (a hut's): laid round it, u in metres along its curve (a whole number of them, so it closes at the back)
			glm::vec2 lo(1e9f), hi(-1e9f);
			for (const Vertex& v : vertices) { lo = glm::min(lo, glm::vec2(v.Position.x, v.Position.z)); hi = glm::max(hi, glm::vec2(v.Position.x, v.Position.z)); }
			const glm::vec2 mid = (lo + hi) * 0.5f;
			double sum = 0.0, sum2 = 0.0;
			for (const Vertex& v : vertices) { const double r = glm::length(glm::vec2(v.Position.x, v.Position.z) - mid); sum += r; sum2 += r * r; }
			const double count = static_cast<double>(std::max<size_t>(vertices.size(), 1));
			const double mean = sum / count, spread = std::sqrt(std::max(0.0, sum2 / count - mean * mean));
			if (mean > 0.5 && spread < 0.12 * mean)
			{
				const float round = std::max(1.0f, std::round(kTwoPi * static_cast<float>(mean)));
				for (Vertex& v : vertices)
				{
					const glm::vec2 d = glm::vec2(v.Position.x, v.Position.z) - mid;
					const float t = std::atan2(d.y, d.x);   // (-pi, pi]: the seam behind, toward -x
					v.UV = { round * (t / kTwoPi + 0.5f), -v.Position.y };
					v.Tangent = { -std::sin(t), 0.0f, std::cos(t), 1.0f };
				}
				s.Projected = std::make_shared<Mesh>(vertices, s.Prim->Geometry.Indices);
				return s.Projected.get();
			}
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

	namespace
	{
		// The top of a sheet of triangles seen from above: the highest y over a point (x, z), binned on a grid so a query reads a few.
		struct TopOf
		{
			const std::vector<Vertex>* V = nullptr;
			const std::vector<uint32_t>* I = nullptr;
			glm::vec2 Lo{ 0.0f }, Step{ 1.0f };
			int N = 24;
			std::vector<std::vector<uint32_t>> Bins;   // triangle starts (index of its first index)

			TopOf(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, glm::vec2 lo, glm::vec2 hi) : V(&v), I(&i), Lo(lo)
			{
				Step = glm::max((hi - lo) / static_cast<float>(N), glm::vec2(1e-3f));
				Bins.resize(static_cast<size_t>(N * N));
				for (uint32_t t = 0; t + 2 < i.size(); t += 3)
				{
					glm::vec2 a(1e9f), b(-1e9f);
					for (int k = 0; k < 3; ++k) { const glm::vec3& p = v[i[t + static_cast<uint32_t>(k)]].Position; a = glm::min(a, glm::vec2(p.x, p.z)); b = glm::max(b, glm::vec2(p.x, p.z)); }
					const glm::ivec2 c0 = Cell(a), c1 = Cell(b);
					for (int y = c0.y; y <= c1.y; ++y)
						for (int x = c0.x; x <= c1.x; ++x) Bins[static_cast<size_t>(y * N + x)].push_back(t);
				}
			}
			glm::ivec2 Cell(glm::vec2 p) const { return glm::clamp(glm::ivec2(glm::floor((p - Lo) / Step)), glm::ivec2(0), glm::ivec2(N - 1)); }
			bool At(glm::vec2 p, float& y) const
			{
				bool hit = false;
				const glm::ivec2 c = Cell(p);
				for (uint32_t t : Bins[static_cast<size_t>(c.y * N + c.x)])
				{
					const glm::vec3& a = (*V)[(*I)[t]].Position;
					const glm::vec3& b = (*V)[(*I)[t + 1]].Position;
					const glm::vec3& d = (*V)[(*I)[t + 2]].Position;
					const float den = (b.z - d.z) * (a.x - d.x) + (d.x - b.x) * (a.z - d.z);
					if (std::fabs(den) < 1e-9f) continue;
					const float w0 = ((b.z - d.z) * (p.x - d.x) + (d.x - b.x) * (p.y - d.z)) / den;
					const float w1 = ((d.z - a.z) * (p.x - d.x) + (a.x - d.x) * (p.y - d.z)) / den;
					const float w2 = 1.0f - w0 - w1;
					if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
					const float h = w0 * a.y + w1 * b.y + w2 * d.y;
					if (!hit || h > y) { y = h; hit = true; }
				}
				return hit;
			}
		};

		void Blur(std::vector<float>& v, int radius, bool wrap)
		{
			const int n = static_cast<int>(v.size());
			if (n < 3) return;
			std::vector<float> out(v.size());
			for (int i = 0; i < n; ++i)
			{
				float sum = 0.0f;
				int count = 0;
				for (int k = -radius; k <= radius; ++k)
				{
					int j = i + k;
					if (wrap) j = ((j % n) + n) % n;
					else if (j < 0 || j >= n) continue;
					sum += v[static_cast<size_t>(j)];
					++count;
				}
				out[static_cast<size_t>(i)] = sum / static_cast<float>(std::max(count, 1));
			}
			v = std::move(out);
		}
	}

	namespace
	{
		// A long roof (a longhouse's): two straight slopes from a ridge along its long side down to straight eaves, its courses along the
		// ridge (u: metres along it, v: metres down the slope); the ends where the thatch stops.
		MeshData RidgeShell(const TopOf& top, glm::vec2 lo, glm::vec2 hi, float maxY)
		{
			const bool alongX = hi.x - lo.x >= hi.y - lo.y;
			auto at = [&](float l, float w) { return alongX ? glm::vec2(l, w) : glm::vec2(w, l); };
			const float l0 = alongX ? lo.x : lo.y, l1 = alongX ? hi.x : hi.y, w0 = alongX ? lo.y : lo.x, w1 = alongX ? hi.y : hi.x;
			constexpr int NL = 40, NW = 30;
			// how far it reaches across (the eaves) and along (the ends), the medians of the rays from its middle line
			std::vector<float> lefts, rights, starts, ends;
			const float wm = (w0 + w1) * 0.5f, lm = (l0 + l1) * 0.5f;
			for (int k = 1; k < NL; ++k)
			{
				const float l = l0 + (l1 - l0) * static_cast<float>(k) / static_cast<float>(NL);
				float y, a = wm, b = wm;
				for (float w = wm; w >= w0; w -= 0.03f) if (top.At(at(l, w), y)) a = w;
				for (float w = wm; w <= w1; w += 0.03f) if (top.At(at(l, w), y)) b = w;
				lefts.push_back(a); rights.push_back(b);
			}
			for (int k = 1; k < NW; ++k)
			{
				const float w = w0 + (w1 - w0) * static_cast<float>(k) / static_cast<float>(NW);
				float y, a = lm, b = lm;
				for (float l = lm; l >= l0; l -= 0.03f) if (top.At(at(l, w), y)) a = l;
				for (float l = lm; l <= l1; l += 0.03f) if (top.At(at(l, w), y)) b = l;
				starts.push_back(a); ends.push_back(b);
			}
			auto median = [](std::vector<float> v) { std::sort(v.begin(), v.end()); return v.empty() ? 0.0f : v[v.size() / 2]; };
			const float ea = median(lefts) * 0.98f + wm * 0.02f, eb = median(rights) * 0.98f + wm * 0.02f;
			const float la = median(starts), lb = median(ends);
			// each slope a straight line from the ridge, fitted to the thatch's top across the middle of its width, then the same along
			float ridge = 0.0f, eaveA = 0.0f, eaveB = 0.0f;
			int lines = 0;
			for (int k = 2; k < NL - 1; ++k)
			{
				const float l = la + (lb - la) * static_cast<float>(k) / static_cast<float>(NL);
				for (int side = 0; side < 2; ++side)
				{
					const float edge = side ? eb : ea;
					double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0, n = 0.0;
					for (int i = 2; i <= 16; ++i)
					{
						const float t = static_cast<float>(i) / 20.0f;
						float y;
						if (!top.At(at(l, wm + (edge - wm) * t), y)) continue;
						sx += t; sy += y; sxx += t * t; sxy += static_cast<double>(t) * y; n += 1.0;
					}
					const double den = n * sxx - sx * sx;
					if (n < 4.0 || std::fabs(den) < 1e-9) continue;
					const double slope = (n * sxy - sx * sy) / den, at0 = (sy - slope * sx) / n;
					ridge += static_cast<float>(at0) * 0.5f;
					(side ? eaveB : eaveA) += static_cast<float>(at0 + slope);
				}
				++lines;
			}
			if (lines == 0) { ridge = maxY; eaveA = eaveB = maxY - 1.0f; }
			else { ridge /= static_cast<float>(lines); eaveA /= static_cast<float>(lines); eaveB /= static_cast<float>(lines); }
			MeshData out;
			const int cols = NW + 1;
			for (int k = 0; k <= NL; ++k)
			{
				const float l = la + (lb - la) * static_cast<float>(k) / static_cast<float>(NL);
				for (int i = 0; i <= NW; ++i)
				{
					const float t = static_cast<float>(i) / static_cast<float>(NW) * 2.0f - 1.0f;   // -1 eave A, 0 ridge, 1 eave B
					const float w = t < 0.0f ? wm + (ea - wm) * -t : wm + (eb - wm) * t;
					const float y = t < 0.0f ? ridge + (eaveA - ridge) * -t : ridge + (eaveB - ridge) * t;
					const float run = std::fabs(t) * (t < 0.0f ? std::fabs(ea - wm) : std::fabs(eb - wm)), drop = ridge - y;
					Vertex v{};
					const glm::vec2 p = at(l, w);
					v.Position = { p.x, y, p.y };
					v.UV = { l - la, std::sqrt(run * run + drop * drop) };
					v.Normal = glm::vec3(0.0f);
					v.Tangent = alongX ? glm::vec4(1.0f, 0.0f, 0.0f, 1.0f) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
					out.Vertices.push_back(v);
				}
			}
			for (int k = 0; k < NL; ++k)
				for (int i = 0; i < NW; ++i)
				{
					const uint32_t p0 = static_cast<uint32_t>(k * cols + i), p1 = p0 + 1, q0 = static_cast<uint32_t>((k + 1) * cols + i), q1 = q0 + 1;
					out.Indices.insert(out.Indices.end(), { p0, q0, p1, p1, q0, q1 });
				}
			for (size_t t = 0; t + 2 < out.Indices.size(); t += 3)
			{
				Vertex& a = out.Vertices[out.Indices[t]];
				Vertex& b = out.Vertices[out.Indices[t + 1]];
				Vertex& c = out.Vertices[out.Indices[t + 2]];
				glm::vec3 n = glm::cross(b.Position - a.Position, c.Position - a.Position);
				if (n.y < 0.0f) { n = -n; std::swap(out.Indices[t + 1], out.Indices[t + 2]); }   // (wound to face up: a double-sided material lights a back face as seen from under it)
				a.Normal += n; b.Normal += n; c.Normal += n;
			}
			// a sharp ridge: the two slopes keep their own normals (the ridge column takes the mean, which reads as a soft roll)
			for (Vertex& v : out.Vertices) v.Normal = glm::length(v.Normal) > 1e-8f ? glm::normalize(v.Normal) : glm::vec3(0.0f, 1.0f, 0.0f);
			return out;
		}
	}

	const Mesh* VisualCache::Smoothed(const KitPiece::Surface& s)
	{
		if (!s.Prim || s.Prim->HasSkin() || s.Prim->Geometry.Vertices.empty()) return nullptr;
		if (!s.Smoothed)
		{
			// A roof drawn of tiles, slabs or sheet is a smooth shell, not the tiers and ragged eave of the thatch it replaces: from the
			// middle of the thatch, rays out along A bearings find how far the roof reaches (its eave, smoothed round), and the top of the
			// thatch along each of them (smoothed down the slope); the shell is that polar grid. The texture runs in courses along the eave
			// (v: metres down the slope from the ridge, u: round it, a whole number of metres so it closes).
			const std::vector<Vertex>& vs = s.Prim->Geometry.Vertices;
			const std::vector<uint32_t>& is = s.Prim->Geometry.Indices;
			glm::vec2 lo(1e9f), hi(-1e9f);
			for (const Vertex& v : vs) { lo = glm::min(lo, glm::vec2(v.Position.x, v.Position.z)); hi = glm::max(hi, glm::vec2(v.Position.x, v.Position.z)); }
			const TopOf top(vs, is, lo, hi);
			const glm::vec2 mid = (lo + hi) * 0.5f;
			const glm::vec2 size = hi - lo;
			if (std::max(size.x, size.y) > 1.3f * std::min(size.x, size.y))
			{
				{ const MeshData shell = RidgeShell(top, lo, hi, s.MaxY); s.Smoothed = std::make_shared<Mesh>(shell.Vertices, shell.Indices); }
				return s.Smoothed.get();
			}
			const float far = glm::length(hi - lo) * 0.5f + 0.1f;
			constexpr int A = 96, R = 28;
			std::vector<float> reach(A, 0.0f);
			for (int a = 0; a < A; ++a)
			{
				const float t = kTwoPi * static_cast<float>(a) / static_cast<float>(A);
				const glm::vec2 dir(std::cos(t), std::sin(t));
				for (float r = 0.0f; r <= far; r += 0.03f) { float y; if (top.At(mid + dir * r, y)) reach[static_cast<size_t>(a)] = r; }
			}
			// the eave: no tongue nor notch of the thatch's hem, a little inside its ragged ends
			std::vector<float> sorted = reach;
			for (int a = 0; a < A; ++a)
			{
				std::vector<float> w;
				for (int k = -4; k <= 4; ++k) w.push_back(reach[static_cast<size_t>(((a + k) % A + A) % A)]);
				std::sort(w.begin(), w.end());
				sorted[static_cast<size_t>(a)] = w[w.size() / 2] * 0.97f;
			}
			reach = sorted;
			Blur(reach, 5, true);
			// the heights along each bearing, the misses filled from inside, smoothed down the slope
			std::vector<std::vector<float>> h(A, std::vector<float>(R + 1, 0.0f));
			float apex = -1e9f;
			{ float y; if (top.At(mid, y)) apex = y; }
			for (int a = 0; a < A; ++a)
			{
				const float t = kTwoPi * static_cast<float>(a) / static_cast<float>(A);
				const glm::vec2 dir(std::cos(t), std::sin(t));
				float last = apex > -1e8f ? apex : s.MaxY;
				for (int i = 0; i <= R; ++i)
				{
					float y;
					if (top.At(mid + dir * (reach[static_cast<size_t>(a)] * static_cast<float>(i) / static_cast<float>(R)), y)) last = y;
					h[static_cast<size_t>(a)][static_cast<size_t>(i)] = last;
				}
				std::vector<float>& line = h[static_cast<size_t>(a)];
				// a straight slope from the ridge: the line through the thatch's top between a tenth and four fifths of the way out (the
				// hem hangs lower than the slope, and would flare the eave like a skirt), mixed a little with the thatch's own swell
				double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0, n = 0.0;
				for (int i = R / 10; i <= (R * 4) / 5; ++i)
				{
					const double x = static_cast<double>(i), y = static_cast<double>(line[static_cast<size_t>(i)]);
					sx += x; sy += y; sxx += x * x; sxy += x * y; n += 1.0;
				}
				const double den = n * sxx - sx * sx;
				const double slope = std::fabs(den) > 1e-9 ? (n * sxy - sx * sy) / den : 0.0, at0 = n > 0.0 ? (sy - slope * sx) / n : line[0];
				for (int pass = 0; pass < 3; ++pass) Blur(line, 2, false);
				for (int i = 0; i <= R; ++i)
				{
					const float straight = static_cast<float>(at0 + slope * static_cast<double>(i));
					line[static_cast<size_t>(i)] = straight * 0.85f + line[static_cast<size_t>(i)] * 0.15f;
				}
			}
			for (int i = 0; i <= R; ++i)   // and across the bearings, so the courses run level
			{
				std::vector<float> ring(A);
				for (int a = 0; a < A; ++a) ring[static_cast<size_t>(a)] = h[static_cast<size_t>(a)][static_cast<size_t>(i)];
				Blur(ring, 4, true);
				for (int a = 0; a < A; ++a) h[static_cast<size_t>(a)][static_cast<size_t>(i)] = ring[static_cast<size_t>(a)];
			}
			float meanReach = 0.0f;
			for (float r : reach) meanReach += r;
			meanReach /= static_cast<float>(A);
			const float round = std::max(1.0f, std::round(kTwoPi * meanReach));
			std::vector<Vertex> out;
			std::vector<uint32_t> idx;
			out.reserve(static_cast<size_t>((A + 1) * (R + 2)));
			for (int a = 0; a <= A; ++a)
			{
				const int aa = a % A;
				const float t = kTwoPi * static_cast<float>(a) / static_cast<float>(A);
				const glm::vec2 dir(std::cos(t), std::sin(t));
				float down = 0.0f;
				glm::vec3 prev(0.0f);
				for (int i = 0; i <= R + 1; ++i)
				{
					// the last ring is the edge of the eave: a hand's breadth below the shell, a little out (the thickness of the slabs)
					const int ii = std::min(i, R);
					const float r = reach[static_cast<size_t>(aa)] * static_cast<float>(ii) / static_cast<float>(R) + (i > R ? 0.02f : 0.0f);
					glm::vec3 p(mid.x + dir.x * r, h[static_cast<size_t>(aa)][static_cast<size_t>(ii)] - (i > R ? 0.07f : 0.0f), mid.y + dir.y * r);
					if (i > 0) down += glm::length(p - prev);
					prev = p;
					Vertex v{};
					v.Position = p;
					v.UV = { round * static_cast<float>(a) / static_cast<float>(A), down };
					v.Normal = glm::vec3(0.0f);
					v.Tangent = { -dir.y, 0.0f, dir.x, 1.0f };
					out.push_back(v);
				}
			}
			const int cols = R + 2;
			for (int a = 0; a < A; ++a)
				for (int i = 0; i + 1 < cols; ++i)
				{
					const uint32_t p0 = static_cast<uint32_t>(a * cols + i), p1 = p0 + 1, q0 = static_cast<uint32_t>((a + 1) * cols + i), q1 = q0 + 1;
					idx.insert(idx.end(), { p0, q0, p1, p1, q0, q1 });
				}
			for (size_t t = 0; t + 2 < idx.size(); t += 3)
			{
				Vertex& a = out[idx[t]];
				Vertex& b = out[idx[t + 1]];
				Vertex& c = out[idx[t + 2]];
				glm::vec3 n = glm::cross(b.Position - a.Position, c.Position - a.Position);
				if (n.y < 0.0f) { n = -n; std::swap(idx[t + 1], idx[t + 2]); }   // (up and out: the shell's outside, and wound to face it)
				a.Normal += n; b.Normal += n; c.Normal += n;
			}
			for (Vertex& v : out) v.Normal = glm::length(v.Normal) > 1e-8f ? glm::normalize(v.Normal) : glm::vec3(0.0f, 1.0f, 0.0f);
			s.Smoothed = std::make_shared<Mesh>(out, idx);
		}
		return s.Smoothed.get();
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

	bool VisualCache::AddBuilding(const std::string& building, int phase, float progress, const glm::mat4& world, Scene& scene, const std::string& stone,
		const std::string& wall, const std::string& roof)
	{
		const auto it = m_Library.Buildings.find(building);
		if (it == m_Library.Buildings.end()) return false;
		std::vector<bool> mask;
		const VisualModel model = BuildingModel(it->second, phase, progress, mask);
		if (model.Parts.empty()) return true;   // an empty site: nothing to draw yet
		return Add("b:" + building + "#" + std::to_string(phase) + ":" + MaskKey(mask), model, mask, 0, world, scene, 0.0f, stone, wall, roof);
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
