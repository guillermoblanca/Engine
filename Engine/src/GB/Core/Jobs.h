#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

namespace GB::Jobs
{
	// A small pool of worker threads that lives for the whole program, for the loops of the simulation that run every step (the nomad bands,
	// the world's regrowth, the scoring of sites). ParallelFor splits [0, count) into chunks of `grain` indices and runs them on the workers
	// and on the calling thread, and returns when every chunk is done.
	//
	// Deterministic by contract, like ParallelRows (GB/World/ParallelRows.h): the body for an index reads only what nothing writes during the
	// call and writes only that index's own outputs. Then the result is the same bit for bit with 1 thread or 16; what the indices share is
	// reconciled afterwards, in a fixed order, by the caller (the two phases of a simulation step).
	//
	// A ParallelFor called from inside another one (or while another thread holds the pool) runs on the calling thread alone.

	// Threads to use, the calling one included; 0 = one per hardware thread (at most 16). Takes effect on the next ParallelFor.
	void SetThreads(uint32_t threads);
	uint32_t Threads();

	void ParallelFor(size_t count, const std::function<void(size_t begin, size_t end)>& body, size_t grain = 1);

	// One call per index: body(i).
	template <class Body>
	void ForEach(size_t count, Body&& body, size_t grain = 1)
	{
		ParallelFor(count, [&](size_t begin, size_t end) { for (size_t i = begin; i < end; ++i) body(i); }, grain);
	}
}
