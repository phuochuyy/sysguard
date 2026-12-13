#include "sysguard/thread_pool.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <future>
#include <stdexcept>
#include <vector>

using sysguard::ThreadPool;

TEST(ThreadPool, RunsAllTasksAndReturnsResults) {
    ThreadPool pool(4);
    std::vector<std::future<int>> futures;
    for (int i = 0; i < 1000; ++i) {
        futures.push_back(pool.submit([i] { return i * 2; }));
    }
    for (int i = 0; i < 1000; ++i) {
        EXPECT_EQ(futures[static_cast<std::size_t>(i)].get(), i * 2);
    }
}

TEST(ThreadPool, DrainsQueueOnDestruction) {
    std::atomic<int> count{0};
    {
        ThreadPool pool(2);
        for (int i = 0; i < 500; ++i) {
            (void)pool.submit([&count] { ++count; });
        }
    }
    EXPECT_EQ(count.load(), 500);
}

TEST(ThreadPool, PropagatesExceptions) {
    ThreadPool pool(1);
    auto future = pool.submit([]() -> int { throw std::runtime_error("boom"); });
    EXPECT_THROW(future.get(), std::runtime_error);
}

TEST(ThreadPool, ZeroThreadsMeansOne) {
    ThreadPool pool(0);
    EXPECT_EQ(pool.size(), 1u);
    EXPECT_EQ(pool.submit([] { return 7; }).get(), 7);
}
