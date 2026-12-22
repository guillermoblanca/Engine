#pragma once
#include "GB/Visual/TextureGraph.h"
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace GB
{
	// Bakes textures on threads of its own, so a texture asked for in the middle of a frame costs that frame nothing: ask with Request, take
	// what is finished with Take (from the thread that owns the GPU: the baker never touches it). CPU only. Each texture is baked by one
	// thread (the threads of GB::Jobs stay with the simulation), in the order asked. A request holds its graph: the library can be reloaded.
	class TextureBaker
	{
	public:
		struct Result
		{
			std::string Kind;
			uint32_t Size = 0;
			uint64_t Ticket = 0;
			TextureMaps Maps;
		};

		explicit TextureBaker(uint32_t threads = 2);
		~TextureBaker();   // what is waiting is dropped; what is being baked is finished first (a fraction of a second)
		TextureBaker(const TextureBaker&) = delete;
		TextureBaker& operator=(const TextureBaker&) = delete;

		// Returns the ticket its result will carry. `graph` null: a pattern of ProcTexture.
		uint64_t Request(std::shared_ptr<const TextureGraph> graph, const std::string& kind, uint32_t size, uint32_t seed = 0);
		// The oldest finished texture; false: none is ready.
		bool Take(Result& out);
		// Forgets everything asked so far: what waits is not baked, and what is being baked is thrown away.
		void Cancel();
		// How many are asked for and not taken yet.
		size_t Pending() const;
		// Waits until nothing waits or is being baked (what is finished still has to be taken).
		void Finish();

	private:
		struct Job
		{
			std::shared_ptr<const TextureGraph> Graph;
			std::string Kind;
			uint32_t Size = 0, Seed = 0;
			uint64_t Ticket = 0, Era = 0;
		};
		void Work();

		mutable std::mutex m_Mutex;
		std::condition_variable m_Wake, m_Idle;
		std::deque<Job> m_Jobs;
		std::deque<Result> m_Done;
		std::vector<std::thread> m_Threads;
		uint64_t m_Next = 1, m_Era = 0;   // (Cancel starts a new era: a job of an older one is thrown away)
		size_t m_Busy = 0, m_BusyNow = 0; // being baked; those of this era
		bool m_Stop = false;
	};
}
