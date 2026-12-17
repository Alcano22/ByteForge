#pragma once

#include "Engine/Core/Core.h"
#include "Engine/Core/Error.h"
#include "Engine/Core/NonCopyable.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <type_traits>
#include <vector>

namespace ByteForge
{
    class BYTEFORGE_API JobSystem
    {
    public:
        explicit JobSystem(u32 threadCount = 0);
        ~JobSystem();

        template<typename F>
        static std::future<std::invoke_result_t<F>> Submit(F&& job)
        {
            using ReturnType = std::invoke_result_t<F>;

            auto task = std::make_shared<std::packaged_task<ReturnType()>>(std::forward<F>(job));
            std::future<ReturnType> result = task->get_future();

            Current().Enqueue([task] { (*task)(); });
            return result;
        }

    private:
        [[nodiscard]] static JobSystem& Current();

        void Enqueue(std::function<void()> task);
        void WorkerLoop();
        usize Stop();

    private:
        std::queue<std::function<void()>> m_Tasks;
        std::mutex m_Mutex;
        std::condition_variable m_Condition;
        bool m_Stop = false;
        std::vector<std::jthread> m_Workers;

        static std::atomic<JobSystem*> s_Current;
    };
}
