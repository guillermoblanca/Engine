#pragma once
// The matrices of a pass's instanced draws, sent to the GPU in one upload and bound a range per draw (before, each batch was an upload of its own: 150 a
// pass in a scene of thousands of plants).
#include "RenderList.h"
#include "GB/Renderer/RHI/RHI.h"
#include "Scene.h"
#include <cstdint>
#include <vector>

namespace GB
{
	class InstanceBatches
	{
	public:
		struct Batch
		{
			uint32_t First = 0, Count = 0;   // of the sorted entries
			size_t Offset = 0;               // bytes into the buffer (Count > 1)
			float Away = 0.0f;               // metres from the camera to the nearest of them
		};

		InstanceBatches() : m_Buffer(RHI::GetDevice().CreateStreamBuffer()) {}
		~InstanceBatches() { RHI::GetDevice().DestroyBuffer(m_Buffer); }
		InstanceBatches(const InstanceBatches&) = delete;
		InstanceBatches& operator=(const InstanceBatches&) = delete;

		// Cuts sorted entries (SortBatches) into draws, one per mesh and version, and uploads the matrices of those with more than one copy.
		// `nearToFar`: the copies of a draw from the nearest on, and the draws of one program too.
		void Upload(const Scene& scene, std::vector<BatchEntry>& entries, bool nearToFar = false)
		{
			m_Batches.clear();
			m_Matrices.clear();
			const size_t align = std::max<size_t>(RHI::GetDevice().Limits().StorageBufferAlignment, 1);
			for (size_t first = 0; first < entries.size();)
			{
				size_t last = first + 1;
				while (last < entries.size() && entries[last].MeshPtr == entries[first].MeshPtr && entries[last].Lod == entries[first].Lod && entries[last].Program == entries[first].Program) ++last;
				Batch batch{ static_cast<uint32_t>(first), static_cast<uint32_t>(last - first), 0, entries[first].Away };
				if (nearToFar)
				{
					std::sort(entries.begin() + static_cast<std::ptrdiff_t>(first), entries.begin() + static_cast<std::ptrdiff_t>(last),
						[](const BatchEntry& a, const BatchEntry& b) { return a.Away != b.Away ? a.Away < b.Away : a.Object < b.Object; });
					batch.Away = entries[first].Away;
				}
				if (batch.Count > 1)
				{
					while (m_Matrices.size() * sizeof(glm::mat4) % align != 0) m_Matrices.emplace_back(1.0f);
					batch.Offset = m_Matrices.size() * sizeof(glm::mat4);
					for (size_t e = first; e < last; ++e) m_Matrices.push_back(scene.Objects[entries[e].Object].Transform);
				}
				m_Batches.push_back(batch);
				first = last;
			}
			if (nearToFar)
				std::sort(m_Batches.begin(), m_Batches.end(), [&](const Batch& a, const Batch& b)
				{
					const uint32_t pa = entries[a.First].Program, pb = entries[b.First].Program;
					return pa != pb ? pa < pb : a.Away != b.Away ? a.Away < b.Away : a.First < b.First;
				});
			if (!m_Matrices.empty()) RHI::GetDevice().Commands().UploadStream(m_Buffer, m_Matrices.size() * sizeof(glm::mat4), m_Matrices.data());
		}

		const std::vector<Batch>& Batches() const { return m_Batches; }
		void Bind(const Batch& batch) const { RHI::GetDevice().Commands().BindStorageBufferRange(2, m_Buffer, batch.Offset, batch.Count * sizeof(glm::mat4)); }

	private:
		RHI::BufferHandle m_Buffer;
		std::vector<Batch> m_Batches;
		std::vector<glm::mat4> m_Matrices;
	};
}
