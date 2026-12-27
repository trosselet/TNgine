#include "WorkerPool.h"

#include <algorithm>
#include <chrono>

#if defined(_WIN32)
	#ifndef NOMINMAX
		#define NOMINMAX
	#endif
	#include <windows.h>
#endif

namespace Strates
{
	namespace
	{
		void YieldToTheFrame()
		{
#if defined(_WIN32)
			SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
		}
	}

	WorkerPool::WorkerPool(int threads)
	{
		for (int i = 0; i < std::max(threads, 1); ++i) m_Threads.emplace_back([this] { Work(); });
	}

	WorkerPool::~WorkerPool()
	{
		{
			std::lock_guard lock(m_Mutex);
			m_Stop = true;
			m_Queue.clear();
		}
		m_Wake.notify_all();
		for (std::thread& thread : m_Threads) thread.join();
	}

	void WorkerPool::Push(std::unique_ptr<Job> job)
	{
		{
			std::lock_guard lock(m_Mutex);
			m_Queue.push_back(std::move(job));
		}
		m_Wake.notify_one();
	}

	void WorkerPool::Work()
	{
		YieldToTheFrame();
		std::unique_lock lock(m_Mutex);
		for (;;)
		{
			m_Wake.wait(lock, [this] { return m_Stop || !m_Queue.empty(); });
			if (m_Stop) return;

			auto best = std::min_element(m_Queue.begin(), m_Queue.end(), [](const auto& a, const auto& b) { return a->Priority < b->Priority; });
			std::unique_ptr<Job> job = std::move(*best);
			*best = std::move(m_Queue.back());
			m_Queue.pop_back();
			++m_Running;
			lock.unlock();
			job->Run();
			lock.lock();
			--m_Running;
			m_Done.push_back(std::move(job));
			m_Idle.notify_all();
		}
	}

	void WorkerPool::CommitFinished(float milliseconds)
	{
		const auto start = std::chrono::steady_clock::now();
		for (;;)
		{
			std::unique_ptr<Job> job;
			{
				std::lock_guard lock(m_Mutex);
				if (m_Done.empty()) return;
				job = std::move(m_Done.front());
				m_Done.erase(m_Done.begin());
			}
			job->Commit();
			if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() >= milliseconds) return;
		}
	}

	void WorkerPool::Drain()
	{
		{
			std::unique_lock lock(m_Mutex);
			m_Idle.wait(lock, [this] { return m_Queue.empty() && m_Running == 0; });
		}
		CommitFinished(1e9f);
	}

	std::size_t WorkerPool::Waiting() const
	{
		std::lock_guard lock(m_Mutex);
		return m_Queue.size() + std::size_t(m_Running) + m_Done.size();
	}
}
