#pragma once
#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace sysguard {

// Fixed-size thread pool. Tasks still queued when the pool is destroyed are
// run before the worker threads exit.
class ThreadPool {
   public:
    explicit ThreadPool(std::size_t threads) {
        threads = std::max<std::size_t>(threads, 1);
        workers_.reserve(threads);
        for (std::size_t i = 0; i < threads; ++i) {
            workers_.emplace_back([this](const std::stop_token& stop) { run(stop); });
        }
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;
    ~ThreadPool() = default;  // jthread requests stop and joins.

    [[nodiscard]] std::size_t size() const { return workers_.size(); }

    template <class F>
    auto submit(F&& task) -> std::future<std::invoke_result_t<std::decay_t<F>>> {
        using Result = std::invoke_result_t<std::decay_t<F>>;
        auto packaged = std::make_shared<std::packaged_task<Result()>>(std::forward<F>(task));
        auto future = packaged->get_future();
        {
            const std::scoped_lock lock(mutex_);
            queue_.emplace_back([packaged] { (*packaged)(); });
        }
        cv_.notify_one();
        return future;
    }

   private:
    void run(const std::stop_token& stop) {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock lock(mutex_);
                // Returns false only when stop was requested and the queue is empty.
                if (!cv_.wait(lock, stop, [this] { return !queue_.empty(); })) {
                    return;
                }
                task = std::move(queue_.front());
                queue_.pop_front();
            }
            task();
        }
    }

    std::mutex mutex_;
    std::condition_variable_any cv_;
    std::deque<std::function<void()>> queue_;
    // Declared last so the threads are joined before the members they use are destroyed.
    std::vector<std::jthread> workers_;
};

}  // namespace sysguard
