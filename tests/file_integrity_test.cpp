#include <gtest/gtest.h>

#include "sysguard/file_integrity.hpp"

using sysguard::ChangeKind;

TEST(FileIntegrity, ReportsEachKindOfChange) {
    const sysguard::Snapshot before{{"a", "1"}, {"b", "2"}};
    const sysguard::Snapshot after{{"b", "3"}, {"c", "4"}};

    const auto changes = sysguard::diff(before, after);

    ASSERT_EQ(changes.size(), 3u);
    EXPECT_EQ(changes[0].kind, ChangeKind::Removed);
    EXPECT_EQ(changes[1].kind, ChangeKind::Modified);
    EXPECT_EQ(changes[2].kind, ChangeKind::Added);
}
