#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include <algorithm>

#include "proc_stat.hpp"
#include "sysguard/process.hpp"

using sysguard::detail::parse_proc_stat;

TEST(ProcStat, ParsesSimpleLine) {
    const auto info = parse_proc_stat("42 (bash) S 1 42 42 0 -1 4194560");
    ASSERT_TRUE(info);
    EXPECT_EQ(info->pid, 42u);
    EXPECT_EQ(info->parent_pid, 1u);
    EXPECT_EQ(info->name, "bash");
}

TEST(ProcStat, ParsesNameWithSpaces) {
    const auto info = parse_proc_stat("7 (Web Content) R 3 7 7 0");
    ASSERT_TRUE(info);
    EXPECT_EQ(info->name, "Web Content");
    EXPECT_EQ(info->parent_pid, 3u);
}

TEST(ProcStat, ParsesNameWithParentheses) {
    const auto info = parse_proc_stat("9 (a) b (c)) S 2 9 9 0");
    ASSERT_TRUE(info);
    EXPECT_EQ(info->name, "a) b (c)");
    EXPECT_EQ(info->parent_pid, 2u);
}

TEST(ProcStat, ParsesEmptyName) {
    const auto info = parse_proc_stat("5 () S 0");
    ASSERT_TRUE(info);
    EXPECT_EQ(info->name, "");
    EXPECT_EQ(info->parent_pid, 0u);
}

TEST(ProcStat, RejectsMalformedInput) {
    EXPECT_FALSE(parse_proc_stat(""));
    EXPECT_FALSE(parse_proc_stat("garbage"));
    EXPECT_FALSE(parse_proc_stat("(bash) S 1"));
    EXPECT_FALSE(parse_proc_stat("x (bash) S 1"));
    EXPECT_FALSE(parse_proc_stat("42 (bash)"));
    EXPECT_FALSE(parse_proc_stat("42 (bash) S"));
    EXPECT_FALSE(parse_proc_stat("42 (bash) S -1"));
    EXPECT_FALSE(parse_proc_stat("42 bash) S 1"));
}

TEST(ProcessList, ContainsCurrentProcess) {
    const auto processes = sysguard::list_processes();
    const auto self = static_cast<std::uint32_t>(getpid());
    const auto it = std::find_if(processes.begin(), processes.end(),
                                 [self](const auto& p) { return p.pid == self; });
    ASSERT_NE(it, processes.end());
    EXPECT_EQ(it->parent_pid, static_cast<std::uint32_t>(getppid()));
    EXPECT_FALSE(it->name.empty());
}
