#include "Engine/Core/JobSystem.h"
#include "Engine/Core/Log.h"

#include <algorithm>
#include <utility>

namespace ByteForge
{
    std::atomic<JobSystem*> JobSystem::s_Current = nullptr;

    JobSystem::JobSystem(const u32 threadCount)
    {
        JobSystem* expected = nullptr;
        if (!s_Current.compare_exchange_strong(expected, this))
            throw LogicError("JobSystem: another job system is already running");

        const u32 count = threadCount != 0 ? threadCount : std::max(2u, std::thread::hardware_concurrency()) - 1;

        try
        {
            m_Workers.reserve(count);
            for (u32 i = 0; i < count; ++i)
                m_Workers.emplace_back([this] { WorkerLoop(); });
        } catch (...)
        {
            Stop();
            throw;
        }

        CORE_DEBUG("JobSystem started with {} worker threads", count);
    }

    JobSystem::~JobSystem()
    {
        const usize discarded = Stop();
        CORE_DEBUG("JobSystem shut down ({} queued job(s) discarded)", discarded);
    }

    JobSystem& JobSystem::Current()
    {
        JobSystem* current = s_Current.load(std::memory_order_acquire);
        if (current == nullptr)
            throw LogicError("JobSystem: cannot submit, no job system is running");

        return *current;
    }

    void JobSystem::Enqueue(std::function<void()> task)
    {
        {
            std::scoped_lock lock(m_Mutex);
            if (m_Stop)
                throw LogicError("JobSystem: cannot submit, the pool is shutting down");

            m_Tasks.push(std::move(task));
        }

        m_Condition.notify_one();
    }

    void JobSystem::WorkerLoop()
    {
        while (true)
        {
            std::function<void()> task;
            {
                std::unique_lock lock(m_Mutex);
                m_Condition.wait(lock, [this] { return m_Stop || !m_Tasks.empty(); });

                if (m_Stop) return;

                task = std::move(m_Tasks.front());
                m_Tasks.pop();
            }

            task();
        }
    }

    usize JobSystem::Stop()
    {
        std::queue<std::function<void()>> discarded;
        {
            std::scoped_lock lock(m_Mutex);
            m_Stop = true;
            std::swap(discarded, m_Tasks);
        }

        m_Condition.notify_all();
        m_Workers.clear();

        s_Current.store(nullptr, std::memory_order_release);

        return discarded.size();
    }
}
