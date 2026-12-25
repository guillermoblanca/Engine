#include "LawnGpu.h"

namespace GB
{
	LawnGpu::LawnGpu(const LawnParams& params) : m_Field(params)
	{
		m_Ground = RHI::GetDevice().CreateBuffer(m_Field.Cells.size() * sizeof(LawnField::Cell), m_Field.Cells.data(), false);
	}

	LawnGpu::~LawnGpu()
	{
		RHI::GetDevice().DestroyBuffer(m_Ground);
	}
}
