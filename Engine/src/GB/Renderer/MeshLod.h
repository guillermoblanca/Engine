#pragma once
// A mesh made cheaper to draw without looking any different (CPU only): the same triangles with their equal vertices joined and in the order a GPU reads
// fastest, and lighter versions of it, each with how far (in metres) it is from the full one. The renderer draws the lightest one whose distance is under
// a fraction of a pixel where the object stands (ScenePerformance), or of a texel in the shadow map.
#include "GB/Scene/Vertex.h"
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace GB
{
	// One version: a range of the mesh's index buffer.
	struct MeshLod
	{
		uint32_t First = 0, Count = 0;
		float Error = 0.0f;   // metres, in the mesh's own space
	};

	struct MeshLods
	{
		std::vector<MeshLod> View;     // the full one first, each lighter than the one before
		glm::vec3 Low{ 0.0f }, High{ 0.0f };   // the box of the mesh (of the tile): tighter than the sphere of a wide or long one
		std::vector<MeshLod> Shadow;   // the same by the shape alone, for a depth map (its normals and texture coordinates are not kept)

		// The lightest of `levels` whose error is at most `most` metres (0: the full one).
		static uint32_t Pick(const std::vector<MeshLod>& levels, float most)
		{
			uint32_t at = 0;
			while (at + 1 < levels.size() && levels[at + 1].Error <= most) ++at;
			return at;
		}
	};

	struct RefinedMesh
	{
		std::vector<Vertex> Vertices;
		std::vector<uint32_t> Indices;   // every version, one after another
		uint32_t FullCount = 0;          // the indices of the full one, which comes first
		MeshLods Lods;
	};

	RefinedMesh RefineMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);

	// The mesh with lighter versions for the shadow maps only, its vertices as they were: they can still be overwritten (Mesh::UpdateVertices), and what
	// is seen is always the full one.
	RefinedMesh ShadowLods(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);

	// Lighter versions of one tile of a mesh, whose edge stays as it is (its neighbours meet it whatever version they are drawn in): their indices are
	// added to `added`, which goes after the first `base` indices of the buffer. The vertices are not touched.
	MeshLods TileLods(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, uint32_t first, uint32_t count, uint32_t base, std::vector<uint32_t>& added);
}
