#include "GB/Core/Jobs.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace GB::Jobs
{
	namespace
	{
		thread_local bool t_InJob = false;

		class Pool
		{
		public:
			~Pool() { Stop(); }

			uint32_t Wanted() const
			{
				const uint32_t want = m_Wanted.load();
				if (want > 0) return std::min(want, 64u);
				return std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
			}

			void SetWanted(uint32_t n) { m_Wanted.store(n); }

			void Run(size_t count, const std::function<void(size_t, size_t)>& body, size_t grain)
			{
				grain = std::max<size_t>(1, grain);
				const size_t chunks = (count + grain - 1) / grain;
				const uint32_t threads = Wanted();
				std::unique_lock<std::mutex> busy(m_Busy, std::try_to_lock);
				if (t_InJob || threads <= 1 || chunks <= 1 || !busy.owns_lock())
				{
					const bool was = t_InJob;
					t_InJob = true;
					body(0, count);
					t_InJob = was;
					return;
				}
				Resize(threads - 1);
				{
					std::lock_guard<std::mutex> lock(m_Mutex);
					m_Body = &body;
					m_Count = count;
					m_Grain = grain;
					m_Chunks = chunks;
					m_Next.store(0);
					m_Done.store(0);
					++m_Generation;
				}
				m_Wake.notify_all();
				Work();
				std::unique_lock<std::mutex> lock(m_Mutex);
				m_Finished.wait(lock, [&] { return m_Done.load() == m_Chunks && m_Active == 0; });
				m_Body = nullptr;
			}

		private:
			void Work()
			{
				t_InJob = true;
				for (;;)
				{
					const size_t c = m_Next.fetch_add(1);
					if (c >= m_Chunks) break;
					const size_t begin = c * m_Grain, end = std::min(m_Count, begin + m_Grain);
					(*m_Body)(begin, end);
					m_Done.fetch_add(1);
				}
				t_InJob = false;
			}

			void Worker()
			{
				uint64_t seen = 0;
				for (;;)
				{
					{
						std::unique_lock<std::mutex> lock(m_Mutex);
						m_Wake.wait(lock, [&] { return m_Quit || (m_Generation != seen && m_Body); });
						if (m_Quit) return;
						seen = m_Generation;
						++m_Active;
					}
					Work();
					{
						std::lock_guard<std::mutex> lock(m_Mutex);
						--m_Active;
					}
					m_Finished.notify_all();
				}
			}

			void Resize(uint32_t workers)
			{
				if (m_Threads.size() >= workers) return;
				while (m_Threads.size() < workers) m_Threads.emplace_back([this] { Worker(); });
			}

			void Stop()
			{
				{
					std::lock_guard<std::mutex> lock(m_Mutex);
					m_Quit = true;
				}
				m_Wake.notify_all();
				for (std::thread& t : m_Threads) t.join();
				m_Threads.clear();
			}

			std::atomic<uint32_t> m_Wanted{ 0 };
			std::mutex m_Busy;                       // one ParallelFor at a time
			std::mutex m_Mutex;
			std::condition_variable m_Wake, m_Finished;
			std::vector<std::thread> m_Threads;
			const std::function<void(size_t, size_t)>* m_Body = nullptr;
			size_t m_Count = 0, m_Grain = 1, m_Chunks = 0;
			std::atomic<size_t> m_Next{ 0 }, m_Done{ 0 };
			uint64_t m_Generation = 0;
			int m_Active = 0;
			bool m_Quit = false;
		};

		Pool& ThePool()
		{
			static Pool pool;
			return pool;
		}
	}

	void SetThreads(uint32_t threads) { ThePool().SetWanted(threads); }
	uint32_t Threads() { return ThePool().Wanted(); }

	void ParallelFor(size_t count, const std::function<void(size_t, size_t)>& body, size_t grain)
	{
		if (count == 0) return;
		ThePool().Run(count, body, grain);
	}
}
