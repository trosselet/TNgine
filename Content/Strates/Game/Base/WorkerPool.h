#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace Strates
{
	// Work done away from the main thread. Run() may only touch what the job owns (snapshots);
	// Commit() then runs on the main thread, where the result joins the world.
	class Job
	{
	public:
		virtual ~Job() = default;
		virtual void Run() = 0;
		virtual void Commit() = 0;

		float Priority = 0.0f;   // smallest first
	};

	// A few low priority threads, so the frame always wins over the loading.
	class WorkerPool
	{
	public:
		explicit WorkerPool(int threads);
		~WorkerPool();   // finishes the running jobs, drops the waiting ones
		WorkerPool(const WorkerPool&) = delete;
		WorkerPool& operator=(const WorkerPool&) = delete;

		void Push(std::unique_ptr<Job> job);
		// Commits finished jobs until `milliseconds` have gone by (at least one when there is any).
		void CommitFinished(float milliseconds);
		// Waits for everything pushed so far and commits it (saves, tests).
		void Drain();
		std::size_t Waiting() const;

	private:
		void Work();

		mutable std::mutex m_Mutex;
		std::condition_variable m_Wake, m_Idle;
		std::vector<std::unique_ptr<Job>> m_Queue;
		std::vector<std::unique_ptr<Job>> m_Done;
		std::vector<std::thread> m_Threads;
		int m_Running = 0;
		bool m_Stop = false;
	};
}
