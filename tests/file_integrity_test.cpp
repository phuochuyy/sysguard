#include "sysguard/file_integrity.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using sysguard::ChangeKind;
using sysguard::diff;
using sysguard::FileChange;
using sysguard::Snapshot;
using testing::IsEmpty;
using testing::UnorderedElementsAre;

TEST(FileIntegrity, ReportsEachKindOfChange) {
    const Snapshot before{{"a", "1"}, {"b", "2"}};
    const Snapshot after{{"b", "3"}, {"c", "4"}};

    EXPECT_THAT(diff(before, after), UnorderedElementsAre(FileChange{"a", ChangeKind::Removed},
                                                          FileChange{"b", ChangeKind::Modified},
                                                          FileChange{"c", ChangeKind::Added}));
}

TEST(FileIntegrity, EmptySnapshotsHaveNoChanges) { EXPECT_THAT(diff({}, {}), IsEmpty()); }

TEST(FileIntegrity, IdenticalSnapshotsHaveNoChanges) {
    const Snapshot snapshot{{"a", "1"}, {"b", "2"}};
    EXPECT_THAT(diff(snapshot, snapshot), IsEmpty());
}

TEST(FileIntegrity, ReportsOnlyAddedFiles) {
    const Snapshot after{{"a", "1"}, {"b", "2"}};
    EXPECT_THAT(diff({}, after), UnorderedElementsAre(FileChange{"a", ChangeKind::Added},
                                                      FileChange{"b", ChangeKind::Added}));
}

TEST(FileIntegrity, ReportsOnlyRemovedFiles) {
    const Snapshot before{{"a", "1"}, {"b", "2"}};
    EXPECT_THAT(diff(before, {}), UnorderedElementsAre(FileChange{"a", ChangeKind::Removed},
                                                       FileChange{"b", ChangeKind::Removed}));
}
