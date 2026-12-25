#pragma once
#include "GB/Renderer/RHI/RHI.h"
#include "GB/World/Lawn.h"

namespace GB
{
	// A lawn on the GPU: its ground. Needs a graphics context; it must outlive the scene that points at it.
	class LawnGpu
	{
	public:
		explicit LawnGpu(const LawnParams& params);
		~LawnGpu();
		LawnGpu(const LawnGpu&) = delete;
		LawnGpu& operator=(const LawnGpu&) = delete;

		const LawnField& Field() const { return m_Field; }
		RHI::BufferHandle Ground() const { return m_Ground; }

	private:
		LawnField m_Field;
		RHI::BufferHandle m_Ground;
	};
}
