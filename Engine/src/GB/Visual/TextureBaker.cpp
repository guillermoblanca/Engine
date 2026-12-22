#include "GB/Visual/TextureBaker.h"
#include <algorithm>
#include <utility>

namespace GB
{
	TextureBaker::TextureBaker(uint32_t threads)
	{
		for (uint32_t i = 0; i < std::clamp(threads, 1u, 8u); ++i) m_Threads.emplace_back([this] { Work(); });
	}

	TextureBaker::~TextureBaker()
	{
		{
			std::lock_guard<std::mutex> lock(m_Mutex);
			m_Stop = true;
			m_Jobs.clear();
		}
		m_Wake.notify_all();
		for (std::thread& t : m_Threads) t.join();
	}

	uint64_t TextureBaker::Request(std::shared_ptr<const TextureGraph> graph, const std::string& kind, uint32_t size, uint32_t seed)
	{
		uint64_t ticket = 0;
		{
			std::lock_guard<std::mutex> lock(m_Mutex);
			ticket = m_Next++;
			m_Jobs.push_back({ std::move(graph), kind, size, seed, ticket, m_Era });
		}
		m_Wake.notify_one();
		return ticket;
	}

	bool TextureBaker::Take(Result& out)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		if (m_Done.empty()) return false;
		out = std::move(m_Done.front());
		m_Done.pop_front();
		return true;
	}

	void TextureBaker::Cancel()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_Jobs.clear();
		m_Done.clear();
		m_BusyNow = 0;
		++m_Era;
	}

	size_t TextureBaker::Pending() const
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		return m_Jobs.size() + m_BusyNow + m_Done.size();
	}

	void TextureBaker::Finish()
	{
		std::unique_lock<std::mutex> lock(m_Mutex);
		m_Idle.wait(lock, [this] { return m_Jobs.empty() && m_Busy == 0; });
	}

	void TextureBaker::Work()
	{
		std::unique_lock<std::mutex> lock(m_Mutex);
		for (;;)
		{
			m_Wake.wait(lock, [this] { return m_Stop || !m_Jobs.empty(); });
			if (m_Stop) return;
			Job job = std::move(m_Jobs.front());
			m_Jobs.pop_front();
			++m_Busy;
			++m_BusyNow;
			lock.unlock();
			Result r{ job.Kind, job.Size, job.Ticket, BakeTexture(job.Graph.get(), job.Kind, job.Size, job.Seed, false) };
			lock.lock();
			--m_Busy;
			if (job.Era == m_Era)
			{
				--m_BusyNow;
				m_Done.push_back(std::move(r));
			}
			if (m_Jobs.empty() && m_Busy == 0) m_Idle.notify_all();
		}
	}
}
