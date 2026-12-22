#include "GB/Visual/VisualDefs.h"
#include "GB/Visual/ProcTexture.h"
#include "GB/Log.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>
#include <sstream>

namespace GB
{
	namespace
	{
		using Json = nlohmann::json;
		constexpr float kPi = 3.14159265358979f;

		const char* const kShapes[] = { "box", "cylinder", "blob", "blade", "model" };
		const char* const kLayouts[] = { "ring", "row", "stack", "scatter" };
		const char* const kSockets[] = { "hand_l", "hand_r", "head", "back", "carry", "hip_l", "hip_r", "foot_l", "foot_r" };

		template <size_t N> bool OneOf(const std::string& s, const char* const (&list)[N])
		{
			for (const char* x : list) if (s == x) return true;
			return false;
		}

		Json Vec(const glm::vec3& v) { return Json::array({ v.x, v.y, v.z }); }
		Json Vec(const glm::vec2& v) { return Json::array({ v.x, v.y }); }

		// Reads [x, y, z] (or one number for all three); anything else is a mistake reported by the caller.
		bool ReadVec(const Json& j, const char* key, glm::vec3& out)
		{
			const auto it = j.find(key);
			if (it == j.end()) return true;
			if (it->is_number()) { out = glm::vec3(it->get<float>()); return true; }
			if (!it->is_array() || it->size() != 3) return false;
			for (size_t i = 0; i < 3; ++i) { if (!(*it)[i].is_number()) return false; out[static_cast<int>(i)] = (*it)[i].get<float>(); }
			return true;
		}

		bool ReadVec4(const Json& j, const char* key, glm::vec4& out)
		{
			const auto it = j.find(key);
			if (it == j.end()) return true;
			if (!it->is_array() || it->size() != 4) return false;
			for (size_t i = 0; i < 4; ++i) { if (!(*it)[i].is_number()) return false; out[static_cast<int>(i)] = (*it)[i].get<float>(); }
			return true;
		}

		bool ReadVec2(const Json& j, const char* key, glm::vec2& out)
		{
			const auto it = j.find(key);
			if (it == j.end()) return true;
			if (!it->is_array() || it->size() != 2 || !(*it)[0].is_number() || !(*it)[1].is_number()) return false;
			out = { (*it)[0].get<float>(), (*it)[1].get<float>() };
			return true;
		}

		Json PartToJson(const VisualPart& p)
		{
			const VisualPart d;
			Json j;
			j["name"] = p.Name;
			j["shape"] = p.Shape;
			if (p.Position != d.Position) j["pos"] = Vec(p.Position);
			j["size"] = Vec(p.Size);
			if (p.Rotation != d.Rotation) j["rot"] = Vec(p.Rotation);
			j["material"] = p.Material;
			if (!p.Model.empty()) j["model"] = p.Model;
			if (!p.Models.empty()) j["models"] = p.Models;
			if (p.Sides != d.Sides) j["sides"] = p.Sides;
			if (p.Bend != d.Bend) j["bend"] = p.Bend;
			if (p.Detail != d.Detail) j["detail"] = p.Detail;
			if (p.Rough != d.Rough) j["rough"] = p.Rough;
			if (p.Flat != d.Flat) j["flat"] = p.Flat;
			if (p.Count != d.Count) j["count"] = p.Count;
			if (p.Layout != d.Layout) j["layout"] = p.Layout;
			if (p.Radius != d.Radius) j["radius"] = p.Radius;
			if (p.Arc != d.Arc) j["arc"] = p.Arc;
			if (p.Spacing != d.Spacing) j["spacing"] = p.Spacing;
			if (p.Columns != d.Columns) j["columns"] = p.Columns;
			if (p.Jitter != d.Jitter) j["jitter"] = p.Jitter;
			if (p.Face != d.Face) j["face"] = p.Face;
			if (p.ShowFrom != d.ShowFrom || p.ShowTo != d.ShowTo) j["show"] = Json::array({ p.ShowFrom, p.ShowTo });
			if (p.Progressive) j["progressive"] = true;
			return j;
		}

		std::string PartFromJson(const Json& j, const std::map<std::string, VisualMaterial>& materials, VisualPart& p, const std::string& where)
		{
			if (!j.is_object()) return where + ": a part must be an object";
			p.Name = j.value("name", "");
			p.Shape = j.value("shape", "box");
			if (!OneOf(p.Shape, kShapes)) return where + " '" + p.Name + "': unknown shape '" + p.Shape + "' (box, cylinder, blob, blade, model)";
			if (!ReadVec(j, "pos", p.Position) || !ReadVec(j, "size", p.Size) || !ReadVec(j, "rot", p.Rotation)) return where + " '" + p.Name + "': pos, size and rot are [x, y, z]";
			p.Material = j.value("material", "");
			p.Model = j.value("model", "");
			if (const auto it = j.find("models"); it != j.end())
			{
				if (!it->is_array() || it->empty()) return where + " '" + p.Name + "': models is a list of glTF paths, one per variant";
				for (const Json& m : *it)
				{
					if (!m.is_string() || m.get<std::string>().empty()) return where + " '" + p.Name + "': models is a list of glTF paths, one per variant";
					p.Models.push_back(m.get<std::string>());
				}
			}
			if (p.Shape == "model" && p.Model.empty() && p.Models.empty()) return where + " '" + p.Name + "': a model part names its piece (\"model\": \"<path of a glTF>\" or \"models\": [one per variant])";
			if (p.Shape != "model" && !p.Models.empty()) return where + " '" + p.Name + "': only a model part has models";
			// a kit piece needs no material (the glTF brings its own); if it names one, it must exist: its layers go on the piece
			if ((p.Shape != "model" || !p.Material.empty()) && !materials.count(p.Material)) return where + " '" + p.Name + "': unknown material '" + p.Material + "'";
			p.Sides = j.value("sides", p.Sides);
			p.Bend = j.value("bend", p.Bend);
			p.Detail = j.value("detail", p.Detail);
			p.Rough = j.value("rough", p.Rough);
			p.Flat = j.value("flat", p.Flat);
			p.Count = j.value("count", p.Count);
			if (p.Count < 1 || p.Count > 256) return where + " '" + p.Name + "': count must be 1..256";
			p.Layout = j.value("layout", p.Layout);
			if (!OneOf(p.Layout, kLayouts)) return where + " '" + p.Name + "': unknown layout '" + p.Layout + "' (ring, row, stack, scatter)";
			p.Radius = j.value("radius", p.Radius);
			p.Arc = j.value("arc", p.Arc);
			p.Spacing = j.value("spacing", p.Spacing);
			p.Columns = std::max(1, j.value("columns", p.Columns));
			p.Jitter = std::clamp(j.value("jitter", p.Jitter), 0.0f, 1.0f);
			p.Face = j.value("face", p.Face);
			if (const auto it = j.find("show"); it != j.end())
			{
				if (!it->is_array() || it->size() != 2 || !(*it)[0].is_number() || !(*it)[1].is_number()) return where + " '" + p.Name + "': show is [from, to]";
				p.ShowFrom = (*it)[0].get<float>();
				p.ShowTo = (*it)[1].get<float>();
				if (p.ShowTo < p.ShowFrom) return where + " '" + p.Name + "': show [from, to] needs from <= to";
			}
			p.Progressive = j.value("progressive", false);
			return "";
		}

		// The numbers of one parameter value: one for a number, the list for [x, y, z]; anything else gives a size SetLayerParam reports.
		std::vector<float> Numbers(const Json& v)
		{
			std::vector<float> numbers;
			if (v.is_number()) numbers.push_back(v.get<float>());
			else if (v.is_array()) for (const Json& x : v) { if (!x.is_number()) { numbers.clear(); numbers.resize(4); break; } numbers.push_back(x.get<float>()); }
			else numbers.resize(4);   // (not a number nor a list of numbers: the size check reports the type)
			return numbers;
		}

		// "layers": { "<layer>": { "<param>": number or [x, y, z] } }, checked against the registry (GB/Renderer/MaterialLayers.h). A parameter
		// that is an object, "<group>": { "<key>": value }, is the registry's "<group>.<key>" (T101: the transmission's "interior"); its "map"
		// is a texture name, not a number, and goes to `interiorMap`.
		std::string LayersFromJson(const Json& material, MaterialLayers& out, std::string& interiorMap)
		{
			const auto it = material.find("layers");
			if (it == material.end()) return "";
			if (!it->is_object()) return "layers must be an object ({ \"moss\": { \"amount\": 0.4 } })";
			for (const auto& [name, params] : it->items())
			{
				const MaterialLayerDef* def = FindMaterialLayer(name);
				if (!def)
				{
					std::string known;
					for (const MaterialLayerDef& l : MaterialLayerRegistry()) known += (known.empty() ? "" : ", ") + std::string(l.Name);
					return "unknown layer '" + name + "' (" + known + ")";
				}
				if (!params.is_object()) return "layer '" + name + "' must be an object of parameters";
				MaterialLayerValues values;
				for (const auto& [param, v] : params.items())
				{
					if (v.is_object())
					{
						for (const auto& [key, w] : v.items())
						{
							if (name == "transmission" && param == "interior" && key == "map")
							{
								if (!w.is_string() || w.get<std::string>().empty()) return "layer 'transmission', 'interior.map': the name of an interior texture";
								interiorMap = w.get<std::string>();
								continue;
							}
							if (std::string why = SetLayerParam(*def, values, param + "." + key, Numbers(w)); !why.empty()) return why;
						}
						continue;
					}
					if (std::string why = SetLayerParam(*def, values, param, Numbers(v)); !why.empty()) return why;
				}
				out[name] = std::move(values);
			}
			return "";
		}

		Json LayersToJson(const MaterialLayers& layers)
		{
			Json out = Json::object();
			for (const auto& [name, values] : layers)
			{
				Json j = Json::object();
				for (const auto& [param, v] : values)
				{
					const MaterialLayerDef* def = FindMaterialLayer(name);
					const MaterialLayerParam* p = def ? FindLayerParam(*def, param) : nullptr;
					const Json value = p && p->Type == LayerParamType::Float ? Json(v.x) : Vec(v);
					if (const size_t dot = param.find('.'); dot != std::string::npos)   // "interior.depth" -> "interior": { "depth" }
						j[param.substr(0, dot)][param.substr(dot + 1)] = value;
					else
						j[param] = value;
				}
				out[name] = j;
			}
			return out;
		}

		Json PartsToJson(const std::vector<VisualPart>& parts)
		{
			Json list = Json::array();
			for (const VisualPart& p : parts) list.push_back(PartToJson(p));
			return list;
		}

		std::string PartsFromJson(const Json& j, const std::map<std::string, VisualMaterial>& materials, std::vector<VisualPart>& out, const std::string& where)
		{
			if (!j.is_array()) return where + ": parts must be a list";
			for (const Json& e : j)
			{
				VisualPart p;
				if (std::string why = PartFromJson(e, materials, p, where); !why.empty()) return why;
				out.push_back(std::move(p));
			}
			return "";
		}

		glm::mat4 Rotation(const glm::vec3& degrees)
		{
			glm::mat4 m(1.0f);
			m = glm::rotate(m, glm::radians(degrees.y), glm::vec3(0, 1, 0));
			m = glm::rotate(m, glm::radians(degrees.x), glm::vec3(1, 0, 0));
			m = glm::rotate(m, glm::radians(degrees.z), glm::vec3(0, 0, 1));
			return m;
		}

		// The shape of a part, at its own origin, for one copy (the seed varies a blob's lumps).
		MeshData Shape(const VisualPart& p, uint32_t seed)
		{
			if (p.Shape == "cylinder") return ProcMesh::Cylinder(p.Size.x * 0.5f, p.Size.z * 0.5f, p.Size.y, p.Sides, true, p.Bend);
			if (p.Shape == "blob") return ProcMesh::Blob(p.Size, p.Detail, p.Rough, seed, p.Flat);
			if (p.Shape == "blade") return ProcMesh::Blade(p.Size.x, p.Size.y, p.Size.z);
			return ProcMesh::Box(p.Size);
		}

		// Where copy `i` of a part goes (before the part's own position and rotation), with the jitter of the variant.
		glm::mat4 CopyTransform(const VisualPart& p, int i, uint32_t seed)
		{
			const float fi = static_cast<float>(i);
			glm::vec3 at(0.0f);
			float yaw = 0.0f;
			if (p.Layout == "ring" && (p.Radius > 0.0f || p.Count > 1))
			{
				const bool full = std::fabs(p.Arc - 360.0f) < 1e-3f;
				const float step = glm::radians(p.Arc) / static_cast<float>(full ? p.Count : std::max(1, p.Count - 1));
				const float a = step * fi;
				at = { std::cos(a) * p.Radius, 0.0f, std::sin(a) * p.Radius };
				if (p.Face) yaw = -a;
			}
			else if (p.Layout == "row")
				at = { (fi - static_cast<float>(p.Count - 1) * 0.5f) * p.Spacing, 0.0f, 0.0f };
			else if (p.Layout == "stack")
			{
				// rows of Columns along X, layers going up; a layer sits in the hollows of the one below (half a spacing in) and has one less
				int layer = 0, inLayer = i, width = p.Columns;
				while (inLayer >= width && width > 1) { inLayer -= width; ++layer; --width; }
				if (width <= 1 && inLayer >= 1) { layer += inLayer; inLayer = 0; }
				const float x = (static_cast<float>(inLayer) - static_cast<float>(width - 1) * 0.5f) * p.Spacing;
				at = { x, static_cast<float>(layer) * p.Spacing * 0.85f, 0.0f };
			}
			else if (p.Layout == "scatter")
			{
				const float a = 2.3999632f * fi, r = p.Radius * std::sqrt((fi + 0.5f) / static_cast<float>(p.Count));
				at = { std::cos(a) * r, 0.0f, std::sin(a) * r };
				if (p.Face) yaw = -a;
			}
			float scale = 1.0f;
			if (p.Jitter > 0.0f)
			{
				const uint32_t h = VisualHash(seed, static_cast<uint32_t>(i) * 7919u + 13u);
				scale = 1.0f + p.Jitter * (HashUnit(h) - 0.5f) * 0.6f;
				yaw += p.Jitter * (HashUnit(VisualHash(h, 3u)) - 0.5f) * 1.2f;
				const float spread = std::max(p.Radius, p.Spacing) * 0.25f * p.Jitter;
				at.x += (HashUnit(VisualHash(h, 5u)) - 0.5f) * spread;
				at.z += (HashUnit(VisualHash(h, 9u)) - 0.5f) * spread;
			}
			return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), at), yaw, glm::vec3(0, 1, 0)), glm::vec3(scale));
		}

		bool CopyVisible(const VisualPart& p, int i, float f)
		{
			if (!p.Progressive) return f > p.ShowFrom && f <= p.ShowTo + 1e-6f;
			if (f > p.ShowTo + 1e-6f) return false;
			const float threshold = p.ShowFrom + (p.ShowTo - p.ShowFrom) * static_cast<float>(i) / static_cast<float>(std::max(1, p.Count));
			return f > threshold;
		}
	}

	std::string LoadVisuals(const std::string& json, VisualLibrary& library)
	{
		const Json doc = Json::parse(json, nullptr, false);
		if (doc.is_discarded() || !doc.is_object()) return "the visuals are not valid JSON";
		// only the "visuals" object: the other files of a pack have keys of their own with the same names ("buildings" of H8 in the era1 pack)
		if (!doc.contains("visuals")) return "";
		const Json& root = doc["visuals"];
		if (!root.is_object()) return "\"visuals\" must be an object";
		VisualLibrary next = library;   // all or nothing: a mistake leaves the library as it was
		try
		{
			if (const auto it = root.find("textures"); it != root.end())
				if (std::string why = LoadTextureRecipes(it->dump(), next.Textures); !why.empty()) return why;
			if (const auto it = root.find("materials"); it != root.end())
			{
				if (!it->is_object()) return "materials must be an object";
				for (const auto& [id, j] : it->items())
				{
					VisualMaterial m;
					if (!ReadVec(j, "color", m.Color) || !ReadVec(j, "emissive", m.Emissive)) return "material '" + id + "': color and emissive are [r, g, b]";
					m.Texture = j.value("texture", "");
					// a texture this build does not know (newer data, older binary) leaves the material flat instead of refusing the whole file
					if (!m.Texture.empty() && !TextureKnown(next.Textures, m.Texture))
					{
						GB_CORE_WARN("visuals: material '{}' uses the unknown procedural texture '{}': it is drawn with its flat colour", id, m.Texture);
						m.Texture.clear();
					}
					m.UVScale = j.value("uvScale", 1.0f);
					m.Roughness = j.value("roughness", 0.8f);
					m.Metallic = j.value("metallic", 0.0f);
					m.Grain = j.value("grain", 0.0f);
					m.Wind = j.value("wind", 0.0f);
					m.WindRoot = j.value("windRoot", m.WindRoot);
					m.WindHeight = j.value("windHeight", m.WindHeight);
					if (!(m.WindHeight >= 0.1f && m.WindHeight <= 50.0f)) return "material '" + id + "': windHeight is 0.1..50";
					if (m.WindRoot != "bottom" && m.WindRoot != "top")
					{
						GB_CORE_WARN("visuals: material '{}' has the unknown windRoot '{}' (bottom, top): it sways from the bottom", id, m.WindRoot);
						m.WindRoot = "bottom";
					}
					m.Seasonal = j.value("seasonal", false);
					m.Masonry = j.value("masonry", "");
					if (!m.Masonry.empty() && m.Masonry != "base" && m.Masonry != "kind" && m.Masonry != "wash" && m.Masonry != "roof") return "material '" + id + "': masonry is base, kind, wash or roof";
					m.Wall = j.value("wall", "");
					m.Roof = j.value("roof", "");
					if ((!m.Wall.empty() || !m.Roof.empty()) && m.Masonry != "kind") return "material '" + id + "': only a kind of stone (masonry kind) names a wall or a roof";
					if (const auto w = j.find("windows"); w != j.end())
					{
						const std::string where = "material '" + id + "': windows";
						if (!w->is_object()) return where + " is an object";
						for (const auto& [key, value] : w->items())
							if (key != "glass" && key != "frame" && key != "count" && key != "size" && key != "at" && key != "turn") return where + ": unknown key '" + key + "'";
						VisualWindows& v = m.Windows;
						v.Glass = w->value("glass", "");
						v.Frame = w->value("frame", "");
						v.Count = w->value("count", 1);
						glm::vec2 size(v.Width, v.Height);
						if (const auto z = w->find("size"); z != w->end())
						{
							if (!z->is_array() || z->size() != 2) return where + ": size is [width, height]";
							size = { (*z)[0].get<float>(), (*z)[1].get<float>() };
						}
						v.Width = size.x; v.Height = size.y;
						v.At = w->value("at", v.At);
						v.Turn = w->value("turn", v.Turn);
						if (v.Glass.empty()) return where + ": glass is needed (a material)";
						if (v.Count < 1 || v.Count > 16) return where + ": count is 1..16";
						if (!(v.Width >= 0.1f && v.Width <= 4.0f && v.Height >= 0.1f && v.Height <= 4.0f)) return where + ": size is 0.1..4 m";
						if (!(v.At > 0.0f && v.At < 1.0f)) return where + ": at is (0, 1) of the wall's height";
					}
					m.SeasonTint = j.value("seasonTint", 0.0f);
					if (!(m.SeasonTint >= 0.0f && m.SeasonTint <= 1.0f)) return "material '" + id + "': seasonTint is 0..1";
					m.DoubleSided = j.value("doubleSided", false);
					m.Push = j.value("push", false);
					if (m.Push && m.Wind <= 0.0f) return "material '" + id + "': push needs wind (the lean is part of the sway)";
					m.Surface = j.value("surface", m.Surface);
					if (m.Surface != "opaque" && m.Surface != "cutout" && m.Surface != "translucent") return "material '" + id + "': unknown surface '" + m.Surface + "' (opaque, cutout, translucent)";
					if (std::string why = LayersFromJson(j, m.Layers, m.InteriorMap); !why.empty()) return "material '" + id + "': " + why;
					// T34: only a translucent surface transmits (the renderer ignores the layer on any other): say so instead of drawing it opaque
					if (m.Layers.count("transmission") && m.Surface != "translucent")
						return "material '" + id + "': layer 'transmission' needs \"surface\": \"translucent\"";
					next.Materials[id] = m;
				}
				for (const auto& [id, m] : next.Materials)   // (a kind of stone's walls and roofs: materials of this file)
					for (const std::string* named : { &m.Wall, &m.Roof })
						if (!named->empty() && !next.Materials.count(*named)) return "material '" + id + "': its wall or roof '" + *named + "' is not a material";
				for (const auto& [id, m] : next.Materials)   // (the glass and frame of its windows: materials of this file)
					for (const std::string* named : { &m.Windows.Glass, &m.Windows.Frame })
						if (!named->empty() && !next.Materials.count(*named)) return "material '" + id + "': the glass or frame '" + *named + "' of its windows is not a material";
			}
			if (const auto it = root.find("models"); it != root.end())
			{
				if (!it->is_object()) return "models must be an object";
				for (const auto& [id, j] : it->items())
				{
					VisualModel m;
					m.Variants = std::clamp(j.value("variants", 3), 1, 8);
					m.Note = j.value("note", "");
					if (!j.contains("parts")) return "model '" + id + "' has no parts";
					if (std::string why = PartsFromJson(j["parts"], next.Materials, m.Parts, "model '" + id + "'"); !why.empty()) return why;
					if (m.Parts.empty()) return "model '" + id + "' has no parts";
					next.Models[id] = std::move(m);
				}
			}
			if (const auto it = root.find("buildings"); it != root.end())
			{
				if (!it->is_object()) return "buildings must be an object";
				for (const auto& [id, j] : it->items())
				{
					BuildingVisual b;
					if (!ReadVec2(j, "footprint", b.Footprint)) return "building '" + id + "': footprint is [x, z]";
					b.Note = j.value("note", "");
					if (const auto slots = j.find("storeSlots"); slots != j.end())
					{
						if (!slots->is_array()) return "building '" + id + "': storeSlots is a list of { pos, scale, yaw }";
						for (const Json& s : *slots)
						{
							StoreSlot slot;
							if (!s.is_object() || !ReadVec(s, "pos", slot.Pos)) return "building '" + id + "': a store slot is { \"pos\": [x, y, z], \"scale\": s, \"yaw\": degrees }";
							slot.Scale = std::clamp(s.value("scale", 0.5f), 0.05f, 4.0f);
							slot.Yaw = s.value("yaw", 0.0f);
							b.StoreSlots.push_back(slot);
						}
					}
					if (!j.contains("phases") || !j["phases"].is_array() || j["phases"].empty()) return "building '" + id + "' has no phases";
					for (const Json& ph : j["phases"])
					{
						BuildingVisualPhase phase;
						phase.Name = ph.value("name", "");
						if (!ph.contains("parts")) return "building '" + id + "', phase '" + phase.Name + "' has no parts";
						if (std::string why = PartsFromJson(ph["parts"], next.Materials, phase.Parts, "building '" + id + "', phase '" + phase.Name + "'"); !why.empty()) return why;
						if (phase.Parts.empty()) return "building '" + id + "', phase '" + phase.Name + "' has no parts";
						b.Phases.push_back(std::move(phase));
					}
					next.Buildings[id] = std::move(b);
				}
			}
			if (const auto it = root.find("creatures"); it != root.end())
				for (const auto& [tag, j] : it->items())
				{
					CreatureVisual c;
					c.Model = j.value("model", "");
					c.Procedural = j.value("procedural", "");
					c.Length = j.value("length", 0.6f);
					c.Yaw = j.value("yaw", 0.0f);
					c.Idle = j.value("idle", "");
					c.Walk = j.value("walk", "");
					c.Run = j.value("run", "");
					c.RunSpeed = j.value("runSpeed", 1.6f);
					if (c.Model.empty() == c.Procedural.empty()) return "creature '" + tag + "' needs a model or a procedural model (one of them)";
					next.Creatures[tag] = c;
				}
			if (const auto it = root.find("piles"); it != root.end())
				for (const auto& [tag, j] : it->items())
					next.Piles[tag] = { j.value("model", ""), std::max(1, j.value("full", 20)) };
			if (const auto it = root.find("reach"); it != root.end())
				for (const auto& [name, j] : it->items())
				{
					ReachRule r;
					r.Hand = j.value("hand", r.Hand);
					if (r.Hand != "right" && r.Hand != "left" && r.Hand != "both") return "reach '" + name + "': hand is right, left or both";
					r.Height = j.value("height", r.Height);
					r.Toward = j.value("toward", r.Toward);
					r.From = j.value("from", r.From);
					r.To = j.value("to", r.To);
					r.Weight = std::clamp(j.value("weight", r.Weight), 0.0f, 1.0f);
					next.Reach[name] = r;
				}
			if (const auto it = root.find("props"); it != root.end())
			{
				const Json& p = *it;
				PropRules& r = next.Props;
				if (const auto l = p.find("looks"); l != p.end())
					for (const auto& [id, j] : l->items())
					{
						PropLook look;
						look.Model = j.value("model", "");
						if (!ReadVec(j, "offset", look.Offset) || !ReadVec(j, "rot", look.Rotation)) return "prop look '" + id + "': offset and rot are [x, y, z]";
						r.Looks[id] = look;
					}
				auto strings = [&](const char* key, std::map<std::string, std::string>& out)
				{
					if (const auto m = p.find(key); m != p.end() && m->is_object())
						for (const auto& [k, v] : m->items()) if (v.is_string()) out[k] = v.get<std::string>();
				};
				strings("items", r.Items);
				strings("rest", r.RestSockets);
				strings("work", r.WorkTools);
				strings("hand", r.HandLooks);
				if (const auto c = p.find("carry"); c != p.end())
				{
					if (!c->is_array()) return "props.carry must be a list";
					r.Carry.clear();
					for (const Json& j : *c)
					{
						CarryRule rule;
						if (const auto t = j.find("tags"); t != j.end()) for (const Json& s : *t) rule.Tags.push_back(s.get<std::string>());
						rule.Look = j.value("look", "");
						rule.Set = j.value("set", "");
						rule.MinUnits = std::max(1, j.value("minUnits", 3));
						r.Carry.push_back(rule);
					}
				}
				if (const auto c = p.find("carryJobs"); c != p.end() && c->is_array())
				{
					r.CarryJobs.clear();
					for (const Json& s : *c) r.CarryJobs.push_back(s.get<std::string>());
				}
				r.MaxShown = std::clamp(p.value("maxShown", r.MaxShown), 0, 8);
				if (const auto o = p.find("outfits"); o != p.end() && o->is_object())
					for (const auto& [role, j] : o->items())
					{
						PropRules::Outfit outfit;
						if (j.contains("color") && !ReadVec(j, "color", outfit.Color)) return "outfit '" + role + "': color is [r, g, b]";
						if (const auto ps = j.find("props"); ps != j.end() && ps->is_array())
							for (const Json& q : *ps)
							{
								PropRules::OutfitPiece pl;
								pl.Name = "outfit:" + q.value("name", std::string("piece"));
								pl.Socket = q.value("socket", std::string("back"));
								pl.Look = q.value("look", std::string());
								outfit.Props.push_back(pl);
							}
						r.Outfits[role] = outfit;
					}
			}
			if (const auto it = root.find("fields"); it != root.end())   // T332: the tilled ground of the fields and the grass they clear
			{
				if (!it->is_object()) return "fields must be an object";
				const Json& f = *it;
				TilledLook& l = next.Fields;
				static const char* const kKeys[] = { "material", "frostMaterial", "groundParts", "lift", "sink", "edgeNoise", "furrowSpacing", "furrowDepth",
					"furrowSamples", "step", "texels", "tintNoise", "tints", "wetTint", "rimWidth", "rimMaterial", "rimTint", "stoneModel", "stoneSpacing", "stoneChance", "stoneScale",
					"furrowShade", "plantShade", "plantShadeRadius", "shadeStates", "jitter", "scale", "tilt", "spread", "plantDistance", "clearField", "clearBuilding",
					"clearFeather", "note" };
				for (const auto& [key, value] : f.items())
					if (!OneOf(key, kKeys)) return "fields: unknown key '" + key + "'";
				l.Material = f.value("material", l.Material);
				l.FrostMaterial = f.value("frostMaterial", l.FrostMaterial);
				if (!next.Materials.count(l.Material)) return "fields: unknown material '" + l.Material + "'";
				if (!next.Materials.count(l.FrostMaterial)) return "fields: unknown frost material '" + l.FrostMaterial + "'";
				if (const auto g = f.find("groundParts"); g != f.end())
				{
					if (!g->is_array()) return "fields: groundParts is a list of material ids";
					l.GroundParts.clear();
					for (const Json& s : *g) l.GroundParts.push_back(s.get<std::string>());
				}
				auto num = [&](const char* key, float& v, float lo, float hi) -> bool
				{
					v = f.value(key, v);
					return v >= lo && v <= hi;
				};
				if (!num("lift", l.Lift, 0.0f, 0.5f) || !num("sink", l.Sink, 0.0f, 0.5f) || !num("edgeNoise", l.EdgeNoise, 0.0f, 0.45f)
					|| !num("furrowSpacing", l.FurrowSpacing, 0.1f, 2.0f) || !num("furrowDepth", l.FurrowDepth, 0.0f, 0.4f) || !num("step", l.Step, 0.1f, 2.0f)
					|| !num("tintNoise", l.TintNoise, 0.0f, 1.0f) || !num("jitter", l.Jitter, 0.0f, 0.5f) || !num("spread", l.Spread, 0.5f, 2.0f)
					|| !num("plantDistance", l.PlantDistance, 0.0f, 2000.0f) || !num("clearField", l.ClearField, 0.0f, 4.0f) || !num("clearBuilding", l.ClearBuilding, 0.0f, 8.0f)
					|| !num("clearFeather", l.ClearFeather, 0.0f, 8.0f) || !num("rimWidth", l.RimWidth, 0.0f, 2.0f) || !num("stoneSpacing", l.StoneSpacing, 0.1f, 20.0f)
					|| !num("stoneChance", l.StoneChance, 0.0f, 1.0f) || !num("furrowShade", l.FurrowShade, 0.0f, 1.0f) || !num("plantShade", l.PlantShade, 0.0f, 1.0f)
					|| !num("plantShadeRadius", l.PlantShadeRadius, 0.0f, 2.0f) || !num("tilt", l.Tilt, 0.0f, 45.0f))
					return "fields: a number is out of range (lift, sink 0..0.5; edgeNoise 0..0.45; furrowSpacing 0.1..2; furrowDepth 0..0.4; step 0.1..2; "
						"tintNoise 0..1; jitter 0..0.5; spread 0.5..2; plantDistance 0..2000; clearField 0..4; clearBuilding, clearFeather 0..8; rimWidth 0..2; stoneSpacing 0.1..20; stoneChance, furrowShade, plantShade 0..1; "
						"plantShadeRadius 0..2; tilt 0..45)";
				l.FurrowSamples = f.value("furrowSamples", l.FurrowSamples);
				l.Texels = f.value("texels", l.Texels);
				if (l.FurrowSamples < 2 || l.FurrowSamples > 16) return "fields: furrowSamples is 2..16";
				if (l.Texels < 1 || l.Texels > 16) return "fields: texels is 1..16";
				if (!ReadVec2(f, "scale", l.Scale) || !(l.Scale.x > 0.0f && l.Scale.y >= l.Scale.x)) return "fields: scale is [min, max], 0 < min <= max";
				if (!ReadVec2(f, "stoneScale", l.StoneScale) || !(l.StoneScale.x > 0.0f && l.StoneScale.y >= l.StoneScale.x)) return "fields: stoneScale is [min, max], 0 < min <= max";
				if (!ReadVec(f, "wetTint", l.WetTint) || !ReadVec(f, "rimTint", l.RimTint)) return "fields: wetTint and rimTint are [r, g, b]";
				l.StoneModel = f.value("stoneModel", l.StoneModel);
				l.RimMaterial = f.value("rimMaterial", l.RimMaterial);
				if (!next.Materials.count(l.RimMaterial)) return "fields: unknown rim material '" + l.RimMaterial + "'";
				if (!l.StoneModel.empty() && !next.Models.count(l.StoneModel)) return "fields: unknown stone model '" + l.StoneModel + "'";
				if (const auto g = f.find("shadeStates"); g != f.end())
				{
					if (!g->is_array()) return "fields: shadeStates is a list of states";
					l.ShadeStates.clear();
					for (const Json& st : *g) l.ShadeStates.push_back(st.get<std::string>());
				}
				if (const auto t = f.find("tints"); t != f.end())
				{
					if (!t->is_object()) return "fields: tints is { state: [r, g, b] }";
					for (const auto& [state, c] : t->items())
					{
						glm::vec3 v(1.0f);
						if (!c.is_array() || !ReadVec(*t, state.c_str(), v)) return "fields: tint '" + state + "' is [r, g, b]";
						if (glm::any(glm::lessThan(v, glm::vec3(0.0f))) || glm::any(glm::greaterThan(v, glm::vec3(2.0f)))) return "fields: tint '" + state + "' is 0..2";
						l.Tints[state] = v;
					}
				}
			}
			if (const auto it = root.find("styles"); it != root.end())   // the look of walls and roofs by what they were made of
			{
				if (!it->is_object()) return "styles must be an object";
				for (const auto& [key, value] : it->items())
					if (key != "note" && key != "share" && key != "walls" && key != "roofs") return "styles: unknown key '" + key + "' (share, walls, roofs)";
				VisualStyles& st = next.Styles;
				st.Share = it->value("share", st.Share);
				if (!(st.Share > 0.0f && st.Share <= 1.0f)) return "styles: share is (0, 1]";
				for (const char* part : { "walls", "roofs" })
					if (const auto list = it->find(part); list != it->end())
					{
						if (!list->is_object()) return std::string("styles.") + part + " is { id: {...} }";
						for (const auto& [id, j] : list->items())
						{
							const std::string where = std::string("styles.") + part + "." + id;
							if (!j.is_object()) return where + " is an object";
							for (const auto& [key, value] : j.items())
								if (key != "note" && key != "items" && key != "material" && key != "ofKind" && key != "walls" && key != "share") return where + ": unknown key '" + key + "'";
							VisualStyle v;
							if (const auto items = j.find("items"); items != j.end() && items->is_array())
								for (const Json& x : *items) v.Items.push_back(x.get<std::string>());
							if (v.Items.empty()) return where + ": items is a list of the items that make it";
							v.Material = j.value("material", "");
							v.OfKind = j.value("ofKind", false);
							v.Walls = j.value("walls", "");
							v.Share = j.value("share", 0.0f);
							if (!(v.Share >= 0.0f && v.Share <= 1.0f)) return where + ": share is 0..1 (0: the styles' share)";
							if (v.Material.empty()) return where + ": material is needed";
							if (!v.Walls.empty() && std::string(part) != "roofs") return where + ": only a roof names the walls under it";
							(std::string(part) == "walls" ? st.Walls : st.Roofs)[id] = v;
						}
					}
			}
			if (const auto it = root.find("workFx"); it != root.end())   // A45: the particles of the field work and the plants pushed by bodies
			{
				if (!it->is_object()) return "workFx must be an object";
				const Json& f = *it;
				static const char* const kKeys[] = { "note", "distance", "maxParticles", "push", "work" };
				for (const auto& [key, value] : f.items())
					if (!OneOf(key, kKeys)) return "workFx: unknown key '" + key + "'";
				WorkFxLook& w = next.WorkFx;
				w.Distance = f.value("distance", w.Distance);
				w.MaxParticles = f.value("maxParticles", w.MaxParticles);
				if (!(w.Distance >= 1.0f && w.Distance <= 1000.0f)) return "workFx: distance is 1..1000";
				if (w.MaxParticles < 1 || w.MaxParticles > 20000) return "workFx: maxParticles is 1..20000";
				if (const auto p = f.find("push"); p != f.end())
				{
					if (!p->is_object()) return "workFx: push is an object";
					static const char* const kPush[] = { "radius", "bend", "down", "lag" };
					for (const auto& [key, value] : p->items())
						if (!OneOf(key, kPush)) return "workFx.push: unknown key '" + key + "'";
					PushLook& u = w.Push;
					u.Radius = p->value("radius", u.Radius);
					u.Bend = p->value("bend", u.Bend);
					u.Down = p->value("down", u.Down);
					u.Lag = p->value("lag", u.Lag);
					if (!(u.Radius >= 0.05f && u.Radius <= 5.0f) || !(u.Bend >= 0.0f && u.Bend <= 2.0f) || !(u.Down >= 0.0f && u.Down <= 1.0f) || !(u.Lag >= 0.0f && u.Lag <= 5.0f))
						return "workFx.push: radius 0.05..5, bend 0..2, down 0..1, lag 0..5";
				}
				if (const auto wk = f.find("work"); wk != f.end())
				{
					if (!wk->is_object()) return "workFx: work is { activity: {...} }";
					for (const auto& [activity, a] : wk->items())
					{
						const std::string where = "workFx.work." + activity;
						if (!a.is_object()) return where + " is an object";
						static const char* const kWork[] = { "cycle", "layers", "note" };
						for (const auto& [key, value] : a.items())
							if (!OneOf(key, kWork)) return where + ": unknown key '" + key + "'";
						WorkFx fx;
						fx.Cycle = a.value("cycle", fx.Cycle);
						if (!(fx.Cycle >= 0.05f && fx.Cycle <= 30.0f)) return where + ": cycle is 0.05..30";
						const auto ls = a.find("layers");
						if (ls == a.end() || !ls->is_array()) return where + ": layers is a list";
						for (const Json& j : *ls)
						{
							if (!j.is_object()) return where + ": a layer is an object";
							static const char* const kLayer[] = { "note", "sprite", "color", "endColor", "size", "endSize", "life", "speed", "cone", "lean", "gravity",
								"drag", "bounce", "spin", "rate", "window", "reach", "radius", "height" };
							for (const auto& [key, value] : j.items())
								if (!OneOf(key, kLayer)) return where + ": unknown layer key '" + key + "'";
							WorkParticleLayer l;
							l.Sprite = j.value("sprite", l.Sprite);
							if (l.Sprite != "soft" && l.Sprite != "smoke" && l.Sprite != "chunk") return where + ": sprite is soft, smoke or chunk";
							if (!ReadVec4(j, "color", l.Color) || !ReadVec4(j, "endColor", l.EndColor)) return where + ": color and endColor are [r, g, b, a]";
							if (!ReadVec2(j, "size", l.Size) || !ReadVec2(j, "life", l.Life) || !ReadVec2(j, "speed", l.Speed) || !ReadVec2(j, "window", l.Window))
								return where + ": size, life, speed and window are [min, max]";
							auto num = [&](const char* key, float& v, float lo, float hi) { v = j.value(key, v); return v >= lo && v <= hi; };
							if (!num("endSize", l.EndSize, 0.0f, 20.0f) || !num("cone", l.Cone, 0.0f, 180.0f) || !num("lean", l.Lean, 0.0f, 10.0f)
								|| !num("gravity", l.Gravity, -2.0f, 4.0f) || !num("drag", l.Drag, 0.0f, 20.0f) || !num("bounce", l.Bounce, 0.0f, 1.0f)
								|| !num("spin", l.Spin, 0.0f, 2000.0f) || !num("rate", l.Rate, 0.0f, 2000.0f) || !num("reach", l.Reach, -3.0f, 3.0f)
								|| !num("radius", l.Radius, 0.0f, 3.0f) || !num("height", l.Height, -1.0f, 3.0f))
								return where + ": a number is out of range (endSize 0..20, cone 0..180, lean 0..10, gravity -2..4, drag 0..20, bounce 0..1, spin 0..2000, "
									"rate 0..2000, reach -3..3, radius 0..3, height -1..3)";
							if (!(l.Size.x > 0.0f && l.Size.y >= l.Size.x) || !(l.Life.x > 0.0f && l.Life.y >= l.Life.x) || !(l.Speed.x >= 0.0f && l.Speed.y >= l.Speed.x))
								return where + ": size, life and speed are [min, max] with 0 < min <= max";
							if (l.Window.x < 0.0f || l.Window.x > 1.0f || l.Window.y < 0.0f || l.Window.y > 1.0f) return where + ": window is within 0..1";
							fx.Layers.push_back(l);
						}
						w.Work[activity] = fx;
					}
				}
			}
		}
		catch (const Json::exception& e)
		{
			return std::string("visuals: ") + e.what();
		}
		// cross checks: what the props, piles and creatures name must exist
		for (const auto& [id, look] : next.Props.Looks)
			if (!next.Models.count(look.Model)) return "prop look '" + id + "' uses the unknown model '" + look.Model + "'";
		for (const auto& [item, look] : next.Props.Items)
			if (!next.Props.Looks.count(look)) return "the item '" + item + "' is shown with the unknown look '" + look + "'";
		for (const auto& [job, look] : next.Props.HandLooks)
			if (!next.Props.Looks.count(look)) return "the activity '" + job + "' holds the unknown look '" + look + "'";
		for (const CarryRule& c : next.Props.Carry)
			if (!next.Props.Looks.count(c.Look)) return "a carry rule uses the unknown look '" + c.Look + "'";
		for (const auto& [family, socket] : next.Props.RestSockets)
			if (!OneOf(socket, kSockets)) return "'" + family + "' rests at the unknown socket '" + socket + "'";
		for (const auto& [role, outfit] : next.Props.Outfits)
			for (const PropRules::OutfitPiece& pl : outfit.Props)
			{
				if (!next.Props.Looks.count(pl.Look)) return "the outfit of '" + role + "' wears the unknown look '" + pl.Look + "'";
				if (!OneOf(pl.Socket, kSockets)) return "the outfit of '" + role + "' hangs at the unknown socket '" + pl.Socket + "'";
			}
		for (const auto& [tag, pile] : next.Piles)
			if (!next.Models.count(pile.Model)) return "the pile of '" + tag + "' uses the unknown model '" + pile.Model + "'";
		for (const auto& [tag, c] : next.Creatures)
			if (!c.Procedural.empty() && !next.Models.count(c.Procedural)) return "creature '" + tag + "' uses the unknown model '" + c.Procedural + "'";
		for (const auto* list : { &next.Styles.Walls, &next.Styles.Roofs })
			for (const auto& [id, v] : *list)
			{
				if (!next.Materials.count(v.Material)) return "style '" + id + "' is drawn with the unknown material '" + v.Material + "'";
				if (!v.Walls.empty() && !next.Materials.count(v.Walls)) return "style '" + id + "' puts the unknown material '" + v.Walls + "' on its walls";
			}
		library = std::move(next);
		return "";
	}

	std::string LoadVisualsFile(const std::string& path, VisualLibrary& library)
	{
		std::ifstream in(path);
		if (!in) return "cannot open " + path;
		std::stringstream s;
		s << in.rdbuf();
		return LoadVisuals(s.str(), library);
	}

	std::string VisualsToJson(const VisualLibrary& lib)
	{
		Json root;
		if (!lib.Textures.empty())
		{
			Json textures = Json::object();
			for (const auto& [id, r] : lib.Textures) textures[id] = Json::parse(r.Source);
			root["textures"] = textures;
		}
		Json materials = Json::object();
		for (const auto& [id, m] : lib.Materials)
		{
			Json j;
			j["color"] = Vec(m.Color);
			if (!m.Texture.empty()) j["texture"] = m.Texture;
			if (m.UVScale != 1.0f) j["uvScale"] = m.UVScale;
			j["roughness"] = m.Roughness;
			if (m.Metallic != 0.0f) j["metallic"] = m.Metallic;
			if (m.Emissive != glm::vec3(0.0f)) j["emissive"] = Vec(m.Emissive);
			if (m.Grain != 0.0f) j["grain"] = m.Grain;
			if (m.Wind != 0.0f) j["wind"] = m.Wind;
			if (m.WindRoot != "bottom") j["windRoot"] = m.WindRoot;
			if (m.WindHeight != 3.0f) j["windHeight"] = m.WindHeight;
			if (m.Seasonal) j["seasonal"] = true;
			if (!m.Masonry.empty()) j["masonry"] = m.Masonry;
			if (!m.Wall.empty()) j["wall"] = m.Wall;
			if (!m.Roof.empty()) j["roof"] = m.Roof;
			if (m.Windows.Count > 0)
			{
				Json w{ { "glass", m.Windows.Glass }, { "count", m.Windows.Count }, { "size", Json::array({ m.Windows.Width, m.Windows.Height }) },
					{ "at", m.Windows.At }, { "turn", m.Windows.Turn } };
				if (!m.Windows.Frame.empty()) w["frame"] = m.Windows.Frame;
				j["windows"] = w;
			}
			if (m.SeasonTint != 0.0f) j["seasonTint"] = m.SeasonTint;
			if (m.DoubleSided) j["doubleSided"] = true;
			if (m.Push) j["push"] = true;
			if (m.Surface != "opaque") j["surface"] = m.Surface;
			if (!m.Layers.empty()) j["layers"] = LayersToJson(m.Layers);
			if (!m.InteriorMap.empty()) j["layers"]["transmission"]["interior"]["map"] = m.InteriorMap;
			materials[id] = j;
		}
		root["materials"] = materials;
		Json models = Json::object();
		for (const auto& [id, m] : lib.Models)
		{
			Json j;
			j["variants"] = m.Variants;
			if (!m.Note.empty()) j["note"] = m.Note;
			j["parts"] = PartsToJson(m.Parts);
			models[id] = j;
		}
		root["models"] = models;
		Json buildings = Json::object();
		for (const auto& [id, b] : lib.Buildings)
		{
			Json j;
			j["footprint"] = Vec(b.Footprint);
			if (!b.Note.empty()) j["note"] = b.Note;
			if (!b.StoreSlots.empty())
			{
				Json slots = Json::array();
				for (const StoreSlot& s : b.StoreSlots) slots.push_back({ { "pos", Vec(s.Pos) }, { "scale", s.Scale }, { "yaw", s.Yaw } });
				j["storeSlots"] = slots;
			}
			Json phases = Json::array();
			for (const BuildingVisualPhase& ph : b.Phases) phases.push_back({ { "name", ph.Name }, { "parts", PartsToJson(ph.Parts) } });
			j["phases"] = phases;
			buildings[id] = j;
		}
		root["buildings"] = buildings;
		Json creatures = Json::object();
		for (const auto& [tag, c] : lib.Creatures)
		{
			Json j;
			if (!c.Model.empty()) j["model"] = c.Model;
			if (!c.Procedural.empty()) j["procedural"] = c.Procedural;
			j["length"] = c.Length;
			if (c.Yaw != 0.0f) j["yaw"] = c.Yaw;
			if (!c.Idle.empty()) j["idle"] = c.Idle;
			if (!c.Walk.empty()) j["walk"] = c.Walk;
			if (!c.Run.empty()) j["run"] = c.Run;
			j["runSpeed"] = c.RunSpeed;
			creatures[tag] = j;
		}
		root["creatures"] = creatures;
		Json piles = Json::object();
		for (const auto& [tag, p] : lib.Piles) piles[tag] = { { "model", p.Model }, { "full", p.Full } };
		root["piles"] = piles;
		Json reach = Json::object();
		for (const auto& [name, r] : lib.Reach)
			reach[name] = { { "hand", r.Hand }, { "height", r.Height }, { "toward", r.Toward }, { "from", r.From }, { "to", r.To }, { "weight", r.Weight } };
		root["reach"] = reach;
		Json props;
		Json looks = Json::object();
		for (const auto& [id, l] : lib.Props.Looks)
		{
			Json j;
			j["model"] = l.Model;
			if (l.Offset != glm::vec3(0.0f)) j["offset"] = Vec(l.Offset);
			if (l.Rotation != glm::vec3(0.0f)) j["rot"] = Vec(l.Rotation);
			looks[id] = j;
		}
		props["looks"] = looks;
		props["items"] = lib.Props.Items;
		props["rest"] = lib.Props.RestSockets;
		props["work"] = lib.Props.WorkTools;
		props["hand"] = lib.Props.HandLooks;
		Json carry = Json::array();
		for (const CarryRule& c : lib.Props.Carry) carry.push_back({ { "tags", c.Tags }, { "look", c.Look }, { "set", c.Set }, { "minUnits", c.MinUnits } });
		props["carry"] = carry;
		props["carryJobs"] = lib.Props.CarryJobs;
		props["maxShown"] = lib.Props.MaxShown;
		if (!lib.Props.Outfits.empty())
		{
			Json outfits = Json::object();
			for (const auto& [role, o] : lib.Props.Outfits)
			{
				Json j = Json::object(), ps = Json::array();
				if (o.Color.r >= 0.0f) j["color"] = Vec(o.Color);
				for (const PropRules::OutfitPiece& pl : o.Props) ps.push_back({ { "name", pl.Name.substr(pl.Name.rfind(':') + 1) }, { "socket", pl.Socket }, { "look", pl.Look } });
				j["props"] = ps;
				outfits[role] = j;
			}
			props["outfits"] = outfits;
		}
		root["props"] = props;
		if (lib.Fields != TilledLook{})   // (the defaults are not written: a library without the soil material reads back)
		{
			const TilledLook& l = lib.Fields;
			Json f;
			f["material"] = l.Material;
			f["frostMaterial"] = l.FrostMaterial;
			f["groundParts"] = l.GroundParts;
			f["lift"] = l.Lift; f["sink"] = l.Sink; f["edgeNoise"] = l.EdgeNoise;
			f["furrowSpacing"] = l.FurrowSpacing; f["furrowDepth"] = l.FurrowDepth; f["furrowSamples"] = l.FurrowSamples; f["step"] = l.Step;
			f["texels"] = l.Texels; f["tintNoise"] = l.TintNoise;
			Json tints = Json::object();
			for (const auto& [state, c] : l.Tints) tints[state] = Vec(c);
			f["tints"] = tints;
			f["wetTint"] = Vec(l.WetTint); f["rimWidth"] = l.RimWidth; f["rimMaterial"] = l.RimMaterial; f["rimTint"] = Vec(l.RimTint); f["stoneModel"] = l.StoneModel;
			f["stoneSpacing"] = l.StoneSpacing; f["stoneChance"] = l.StoneChance; f["stoneScale"] = Vec(l.StoneScale);
			f["furrowShade"] = l.FurrowShade; f["plantShade"] = l.PlantShade; f["plantShadeRadius"] = l.PlantShadeRadius; f["shadeStates"] = l.ShadeStates;
			f["tilt"] = l.Tilt;
			f["jitter"] = l.Jitter; f["scale"] = Vec(l.Scale); f["spread"] = l.Spread; f["plantDistance"] = l.PlantDistance;
			f["clearField"] = l.ClearField; f["clearBuilding"] = l.ClearBuilding; f["clearFeather"] = l.ClearFeather;
			root["fields"] = f;
		}
		if (lib.WorkFx != WorkFxLook{})   // A45
		{
			const WorkFxLook& w = lib.WorkFx;
			Json f;
			f["distance"] = w.Distance;
			f["maxParticles"] = w.MaxParticles;
			f["push"] = Json{ { "radius", w.Push.Radius }, { "bend", w.Push.Bend }, { "down", w.Push.Down }, { "lag", w.Push.Lag } };
			Json work = Json::object();
			for (const auto& [activity, fx] : w.Work)
			{
				Json layers = Json::array();
				for (const WorkParticleLayer& l : fx.Layers)
					layers.push_back(Json{ { "sprite", l.Sprite }, { "color", Json::array({ l.Color.r, l.Color.g, l.Color.b, l.Color.a }) },
						{ "endColor", Json::array({ l.EndColor.r, l.EndColor.g, l.EndColor.b, l.EndColor.a }) }, { "size", Vec(l.Size) }, { "endSize", l.EndSize },
						{ "life", Vec(l.Life) }, { "speed", Vec(l.Speed) }, { "cone", l.Cone }, { "lean", l.Lean }, { "gravity", l.Gravity }, { "drag", l.Drag },
						{ "bounce", l.Bounce }, { "spin", l.Spin }, { "rate", l.Rate }, { "window", Vec(l.Window) }, { "reach", l.Reach }, { "radius", l.Radius },
						{ "height", l.Height } });
				work[activity] = Json{ { "cycle", fx.Cycle }, { "layers", layers } };
			}
			f["work"] = work;
			root["workFx"] = f;
		}
		if (!lib.Styles.Walls.empty() || !lib.Styles.Roofs.empty())
		{
			Json st;
			st["share"] = lib.Styles.Share;
			for (const auto& [part, list] : { std::pair<const char*, const std::map<std::string, VisualStyle>*>{ "walls", &lib.Styles.Walls }, { "roofs", &lib.Styles.Roofs } })
			{
				Json o = Json::object();
				for (const auto& [id, v] : *list)
				{
					Json j{ { "items", v.Items }, { "material", v.Material } };
					if (v.OfKind) j["ofKind"] = true;
					if (!v.Walls.empty()) j["walls"] = v.Walls;
					if (v.Share > 0.0f) j["share"] = v.Share;
					o[id] = j;
				}
				st[part] = o;
			}
			root["styles"] = st;
		}
		Json doc;
		doc["visuals"] = root;
		return doc.dump(2) + "\n";
	}

	std::pair<std::string, std::string> StyleOf(const VisualLibrary& library, bool roof, const std::function<float(const std::string&)>& took, float asked)
	{
		const auto& list = roof ? library.Styles.Roofs : library.Styles.Walls;
		// of the styles past their share of what the part asked for (their own, or the styles'), the one furthest past it: a little glass
		// glazes plastered walls, most of them brick makes brick
		std::string best;
		float most = 1.0f;
		for (const auto& [id, v] : list)
		{
			float n = 0.0f;
			for (const std::string& item : v.Items) n += took(item);
			const float past = n / ((v.Share > 0.0f ? v.Share : library.Styles.Share) * std::max(asked, 1e-3f));
			if (past > most) { most = past; best = id; }
		}
		if (best.empty()) return {};
		const VisualStyle& v = list.at(best);
		std::string material = v.Material;
		if (v.OfKind)
		{
			// the kind of stone it took most of, drawn with that stone's wall or roof
			std::string kind;
			float units = 0.0f;
			for (const std::string& item : v.Items)
				if (const float n = took(item); n > units) { units = n; kind = item; }
			if (const auto m = library.Materials.find(kind); m != library.Materials.end() && m->second.Masonry == "kind")
			{
				const std::string& own = roof ? m->second.Roof : m->second.Wall;
				if (!own.empty() && library.Materials.count(own)) material = own;
			}
		}
		return { best, material };
	}

	std::vector<bool> VisibleCopies(const VisualModel& model, float fraction)
	{
		std::vector<bool> mask;
		for (const VisualPart& p : model.Parts)
			for (int i = 0; i < p.Count; ++i) mask.push_back(CopyVisible(p, i, fraction));
		return mask;
	}

	void AppendMaskKey(const VisualModel& model, float fraction, std::string& key)
	{
		for (const VisualPart& p : model.Parts)
			for (int i = 0; i < p.Count; ++i) key.push_back(CopyVisible(p, i, fraction) ? '1' : '0');
	}

	std::string MaskKey(const std::vector<bool>& mask)
	{
		std::string key;
		key.reserve(mask.size());
		for (bool b : mask) key.push_back(b ? '1' : '0');
		return key;
	}

	std::vector<VisualPiece> BuildVisual(const VisualModel& model, const std::vector<bool>& visible, int variant,
		const std::function<bool(const std::string& material)>& ownPlace)
	{
		std::vector<VisualPiece> pieces;
		const uint32_t seed = VisualHash(static_cast<uint32_t>(variant) + 1u, 0x2F6B7A3Du);
		size_t copy = 0;
		for (size_t pi = 0; pi < model.Parts.size(); ++pi)
		{
			const VisualPart& p = model.Parts[pi];
			const glm::mat4 own = glm::translate(glm::mat4(1.0f), p.Position) * Rotation(p.Rotation);
			const uint32_t partSeed = VisualHash(seed, static_cast<uint32_t>(pi) * 104729u);
			MeshData shape;   // one shape per part (blobs vary per copy below)
			for (int i = 0; i < p.Count; ++i, ++copy)
			{
				if (copy < visible.size() && !visible[copy]) continue;
				if (copy >= visible.size()) continue;
				if (p.Shape == "model") continue;   // (a kit piece: ModelPieces)
				VisualPiece* target = nullptr;
				for (VisualPiece& pc : pieces) if (pc.Material == p.Material) target = &pc;
				if (!target) { pieces.push_back({ MeshData(), p.Material }); target = &pieces.back(); }
				const size_t before = target->Mesh.Vertices.size();
				if (p.Shape == "blob") target->Mesh.Append(Shape(p, VisualHash(partSeed, static_cast<uint32_t>(i))), CopyTransform(p, i, partSeed) * own);
				else
				{
					if (shape.Empty()) shape = Shape(p, partSeed);
					// (ring and scatter copies sit at their spot and then take the part's own offset and turn)
					target->Mesh.Append(shape, CopyTransform(p, i, partSeed) * own);
				}
				if (ownPlace && ownPlace(p.Material))
				{
					const uint32_t h = VisualHash(partSeed ^ 0x6C8E9CF5u, static_cast<uint32_t>(i));
					const glm::vec2 at(static_cast<float>(h & 0xFFFu) / 128.0f, static_cast<float>((h >> 12) & 0xFFFu) / 128.0f);   // (0..32 m)
					for (size_t v = before; v < target->Mesh.Vertices.size(); ++v) target->Mesh.Vertices[v].UV += at;
				}
			}
		}
		pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const VisualPiece& p) { return p.Mesh.Empty(); }), pieces.end());
		return pieces;
	}

	std::vector<std::pair<size_t, glm::mat4>> ModelPieces(const VisualModel& model, const std::vector<bool>& visible, int variant)
	{
		std::vector<std::pair<size_t, glm::mat4>> out;
		const uint32_t seed = VisualHash(static_cast<uint32_t>(variant) + 1u, 0x2F6B7A3Du);
		size_t copy = 0;
		for (size_t pi = 0; pi < model.Parts.size(); ++pi)
		{
			const VisualPart& p = model.Parts[pi];
			const glm::mat4 own = glm::translate(glm::mat4(1.0f), p.Position) * Rotation(p.Rotation) * glm::scale(glm::mat4(1.0f), p.Size);
			const uint32_t partSeed = VisualHash(seed, static_cast<uint32_t>(pi) * 104729u);
			for (int i = 0; i < p.Count; ++i, ++copy)
				if (p.Shape == "model" && copy < visible.size() && visible[copy]) out.push_back({ pi, CopyTransform(p, i, partSeed) * own });
		}
		return out;
	}

	const std::string& KitModel(const VisualPart& part, int variant)
	{
		if (part.Models.empty()) return part.Model;
		const size_t n = part.Models.size();
		return part.Models[static_cast<size_t>(std::max(0, variant)) % n];
	}

	int VisualVariant(const VisualModel& model, const std::string& instance)
	{
		return static_cast<int>(VisualHash(instance.c_str(), 0x5EEDu) % static_cast<uint32_t>(std::max(1, model.Variants)));
	}

	VisualModel BuildingModel(const BuildingVisual& building, int phase, float progress, std::vector<bool>& visible)
	{
		VisualModel model;
		model.Variants = 1;
		visible.clear();
		if (phase < 0) return model;
		const int phases = static_cast<int>(building.Phases.size());
		const int last = std::min(phase, phases - 1);
		for (int ph = 0; ph <= last; ++ph)
		{
			const bool current = ph == phase;   // (phase >= phases: every phase is complete)
			int total = 0;
			for (const VisualPart& p : building.Phases[static_cast<size_t>(ph)].Parts) total += p.Count;
			const int up = current ? std::clamp(static_cast<int>(std::floor(std::clamp(progress, 0.0f, 1.0f) * static_cast<float>(total) + 1e-4f)), 0, total) : total;
			int k = 0;
			for (const VisualPart& p : building.Phases[static_cast<size_t>(ph)].Parts)
			{
				VisualPart copy = p;
				copy.ShowFrom = -1.0f;
				copy.ShowTo = 1.0f;
				copy.Progressive = false;
				model.Parts.push_back(copy);
				for (int i = 0; i < p.Count; ++i, ++k) visible.push_back(k < up);
			}
		}
		return model;
	}

	int BuildingCopies(const BuildingVisual& building, int phase, float progress, int* total)
	{
		std::vector<bool> mask;
		BuildingModel(building, phase, progress, mask);
		if (total) *total = static_cast<int>(mask.size());
		return static_cast<int>(std::count(mask.begin(), mask.end(), true));
	}

	size_t VisualTriangles(const std::vector<VisualPiece>& pieces)
	{
		size_t n = 0;
		for (const VisualPiece& p : pieces) n += p.Mesh.Triangles();
		return n;
	}

	glm::vec3 SeasonTint(const glm::vec3& foliage, float amount)
	{
		const float k = std::clamp(amount, 0.0f, 1.0f);
		const float luminance = glm::dot(foliage, glm::vec3(0.2126f, 0.7152f, 0.0722f));   // (Rec. 709, linear)
		if (k <= 0.0f || luminance <= 1e-4f) return glm::vec3(1.0f);
		return glm::mix(glm::vec3(1.0f), foliage / luminance, k);
	}

	std::string KitMaterialId(const std::string& gltfName)
	{
		// Blender names a copy "thatch.001": the digits after the last dot go
		const size_t dot = gltfName.rfind('.');
		if (dot == std::string::npos || dot == 0 || dot + 1 == gltfName.size()) return gltfName;
		for (size_t i = dot + 1; i < gltfName.size(); ++i)
			if (gltfName[i] < '0' || gltfName[i] > '9') return gltfName;
		return gltfName.substr(0, dot);
	}
}
