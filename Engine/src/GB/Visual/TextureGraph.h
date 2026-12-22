#pragma once
#include "GB/Scene/Image.h"
#include "GB/Scene/TextureScatter.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GB
{
	// Procedural textures as data (docs/TEXTURAS.md): a recipe is a graph of nodes ("textures" of the visuals section, assets/data/textures.json)
	// that is evaluated over the whole image and gives a full PBR set: albedo, normal, occlusion, roughness and metalness. ProcTexture is the
	// patterns written in C++; a recipe with the name of one of them takes its place, and a node ("pattern") can read one of them.
	//
	// CPU only and deterministic: the same recipe, size and seed give the same pixels with one thread or many. Every node tiles: the noises
	// are periodic (whole cells over the tile) and the filters wrap. Sizes that are a part of the tile (a blur, a warp) are fractions of it, and
	// an octave finer than the image can hold is left out, so a recipe is the same picture at every size, only sharper.

	// The maps of a texture at one size.
	struct TextureMaps
	{
		Image Albedo;                // sRGB (upload it SRGB), alpha 255 (or a card's coverage)
		Image Normal;                // tangent space, +X along u, +Y along v (upload it Linear); empty: the texture has no relief
		Image Surface;               // R occlusion, G roughness factor, B metalness factor (glTF's packing; Linear); empty: none
		std::vector<Image> SurfaceMips;   // Surface's smaller levels, rougher by the relief that is lost there (TextureRelief.h); empty: a plain mean
		std::vector<float> Height;   // 0..1, row by row (tools and tests; the renderer does not use it); empty with Normal
	};

	class TextureGraph
	{
	public:
		static constexpr uint32_t kMinSize = 16, kMaxSize = 4096;
		static constexpr float kCavityRadius = 0.05f;   // how far a relief's own occlusion reaches, unless the recipe says otherwise

		// Reads a recipe (a JSON object, already merged with what it "extends"). Null and `error` set if anything is wrong: an unknown node,
		// operation or key, a value out of range, a loop.
		static std::shared_ptr<const TextureGraph> Parse(const std::string& json, std::string& error);

		// The maps at `size` (clamped to kMinSize..kMaxSize). `parallel`: on the threads of GB::Jobs; false: on the calling thread alone (a
		// background thread, which must not take the pool from the simulation).
		TextureMaps Bake(uint32_t size, uint32_t seed = 0, bool parallel = true) const;

		// The recipe's own size over the one asked for all of them ("detail", 0.25..4: 2 for a texture seen close or that covers a lot).
		float Detail() const { return m_Detail; }
		// How a surface may break its repetition when it is drawn ("scatter"; Material::Scatter): pieces of the tile moved, or moved and turned.
		TextureScatter Scatter() const { return m_Scatter; }
		size_t NodeCount() const { return m_Nodes.size(); }   // (the ones its outputs need)
		// The operations a recipe can use, in alphabetical order.
		static std::vector<std::string> Operations();

		enum class Op { Noise, Flow, Cells, Bricks, Wave, Spots, Pattern, Gradient, Warp, Blur, Highpass, Levels, Ramp, Mix, Add, Subtract, Multiply, Min, Max };
		// What a node reads: another node, or a constant.
		struct Arg
		{
			int Node = -1;
			int Channels = 1;                  // 1 a value, 3 a colour
			glm::vec3 Value{ 0.0f };
		};
		struct Node
		{
			std::string Id;
			Op Kind = Op::Noise;
			int Channels = 1;
			std::vector<Arg> In;
			// the parameters; each operation reads its own (docs/TEXTURAS.md)
			std::string Mode;                  // noise's kind, wave's shape, the "out" of cells, bricks, spots and pattern
			std::string Text;                  // pattern: the ProcTexture kind
			glm::ivec2 Count{ 4 };             // cells over the tile (u, v); bricks: columns, rows
			int Octaves = 1;
			uint32_t Seed = 0;
			float Gain = 0.5f, Amount = 0.0f, Jitter = 1.0f, Offset = 0.5f, Round = 0.0f, Gap = 0.0f, Chance = 1.0f;
			float Waves = 0.0f, Angle = 0.0f, Sizes = 0.0f;   // flow: waves over the tile, their direction; cells: how much they differ in size
			glm::vec2 From{ 0.0f, 1.0f }, To{ 0.0f, 1.0f }, Radius{ 0.0f };
			bool Smooth = false;
			std::vector<std::pair<float, glm::vec3>> Stops;
		};

	private:
		std::vector<Node> m_Nodes;             // in an order where every node comes after what it reads
		Arg m_Albedo, m_Height, m_Roughness, m_Metallic, m_Occlusion;
		bool m_HasHeight = false, m_HasOcclusion = false, m_HasMean = false;
		uint32_t m_Seed = 0;
		float m_Detail = 1.0f;
		TextureScatter m_Scatter = TextureScatter::None;
		float m_Relief = 0.01f;                // the height's range over the tile's side
		float m_CavityStrength = 1.0f, m_CavityRadius = kCavityRadius;   // (strength: how many times deeper the relief is for its occlusion)
		glm::vec3 m_Mean{ 0.5f };              // the mean albedo it is scaled to (sRGB)
	};

	// A recipe of a VisualLibrary: its text (what is saved and compared) and the graph read from it.
	struct TextureRecipe
	{
		std::string Source;                    // the JSON object as written ("extends" included), keys sorted
		std::shared_ptr<const TextureGraph> Graph;
		bool operator==(const TextureRecipe& o) const { return Source == o.Source; }
	};
	using TextureRecipes = std::map<std::string, TextureRecipe>;

	// Reads { "<id>": {recipe}, ... } into `recipes`, replacing those of the same id. "extends": "<id>" starts from another recipe (of this text
	// or already in `recipes`) and changes only what it says (a JSON merge: a node or a key set to null is taken out). All or nothing.
	std::string LoadTextureRecipes(const std::string& json, TextureRecipes& recipes);

	// Whether `kind` is a recipe or a pattern of ProcTexture, and its maps: the recipe's, or the pattern's with the relief and roughness it has.
	bool TextureKnown(const TextureRecipes& recipes, const std::string& kind);
	TextureMaps BakeTexture(const TextureGraph* graph, const std::string& kind, uint32_t size, uint32_t seed = 0, bool parallel = true);
	TextureMaps BakeTexture(const TextureRecipes& recipes, const std::string& kind, uint32_t size, uint32_t seed = 0, bool parallel = true);
}
