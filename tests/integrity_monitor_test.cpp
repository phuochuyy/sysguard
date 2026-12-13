#include "sysguard/integrity_monitor.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <filesystem>

#include "temp_dir.hpp"

using sysguard::ChangeKind;
using sysguard::FileChange;
using sysguard::FileEvent;
using sysguard::IntegrityMonitor;
using sysguard::PathStatus;
using testing::ElementsAre;
using testing::IsEmpty;
using testing::UnorderedElementsAre;

TEST(IntegrityMonitor, BaselineHasNoChanges) {
    const TempDir dir;
    (void)dir.write("a", "1");
    (void)dir.write("sub/b", "2");
    IntegrityMonitor monitor({dir.path()}, 2);
    monitor.take_baseline();

    EXPECT_EQ(monitor.baseline_size(), 2u);
    EXPECT_THAT(monitor.changes(), IsEmpty());
}

TEST(IntegrityMonitor, ModificationAndRevert) {
    const TempDir dir;
    const auto file = dir.write("a", "original");
    IntegrityMonitor monitor({dir.path()}, 2);
    monitor.take_baseline();

    (void)dir.write("a", "tampered");
    EXPECT_THAT(monitor.apply({file, ChangeKind::Modified}),
                ElementsAre(PathStatus{file, ChangeKind::Modified}));
    EXPECT_THAT(monitor.changes(), ElementsAre(FileChange{file, ChangeKind::Modified}));

    // Writing the original content back clears the change.
    (void)dir.write("a", "original");
    EXPECT_THAT(monitor.apply({file, ChangeKind::Modified}),
                ElementsAre(PathStatus{file, std::nullopt}));
    EXPECT_THAT(monitor.changes(), IsEmpty());
}

TEST(IntegrityMonitor, AddedThenRemovedFileIsClean) {
    const TempDir dir;
    IntegrityMonitor monitor({dir.path()}, 1);
    monitor.take_baseline();

    const auto file = dir.write("new", "x");
    EXPECT_THAT(monitor.apply({file, ChangeKind::Added}),
                ElementsAre(PathStatus{file, ChangeKind::Added}));

    std::filesystem::remove(file);
    EXPECT_THAT(monitor.apply({file, ChangeKind::Removed}),
                ElementsAre(PathStatus{file, std::nullopt}));
    EXPECT_THAT(monitor.changes(), IsEmpty());
}

TEST(IntegrityMonitor, RemovedDirectoryRemovesEverythingBelow) {
    const TempDir dir;
    const auto inner = dir.write("d/inner", "1");
    const auto deeper = dir.write("d/e/deeper", "2");
    const auto sibling = dir.write("d-sibling", "3");
    IntegrityMonitor monitor({dir.path()}, 2);
    monitor.take_baseline();

    std::filesystem::remove_all(dir.path() / "d");
    EXPECT_THAT(monitor.apply({dir.path() / "d", ChangeKind::Removed}),
                UnorderedElementsAre(PathStatus{inner, ChangeKind::Removed},
                                     PathStatus{deeper, ChangeKind::Removed}));
    EXPECT_THAT(monitor.changes(), UnorderedElementsAre(FileChange{inner, ChangeKind::Removed},
                                                        FileChange{deeper, ChangeKind::Removed}));
    (void)sibling;
}

TEST(IntegrityMonitor, EventForVanishedFileCountsAsRemoved) {
    const TempDir dir;
    const auto file = dir.write("a", "1");
    IntegrityMonitor monitor({dir.path()}, 1);
    monitor.take_baseline();

    std::filesystem::remove(file);
    // A Modified event that arrives after the file is gone.
    EXPECT_THAT(monitor.apply({file, ChangeKind::Modified}),
                ElementsAre(PathStatus{file, ChangeKind::Removed}));
}

TEST(IntegrityMonitor, RescanCatchesMissedChanges) {
    const TempDir dir;
    const auto file = dir.write("a", "1");
    IntegrityMonitor monitor({dir.path()}, 2);
    monitor.take_baseline();

    (void)dir.write("a", "2");
    const auto added = dir.write("b", "3");
    monitor.rescan();

    EXPECT_THAT(monitor.changes(), UnorderedElementsAre(FileChange{file, ChangeKind::Modified},
                                                        FileChange{added, ChangeKind::Added}));
    EXPECT_EQ(monitor.baseline_size(), 1u);
}

TEST(IntegrityMonitor, CombinesSeveralRoots) {
    const TempDir one;
    const TempDir two;
    (void)one.write("a", "1");
    (void)two.write("b", "2");
    IntegrityMonitor monitor({one.path(), two.path()}, 2);
    monitor.take_baseline();

    EXPECT_EQ(monitor.baseline_size(), 2u);
    EXPECT_THAT(monitor.roots(), ElementsAre(one.path(), two.path()));
}

TEST(IntegrityMonitor, RemovingUntrackedPathAffectsNothing) {
    const TempDir dir;
    IntegrityMonitor monitor({dir.path()}, 1);
    monitor.take_baseline();
    EXPECT_THAT(monitor.apply({dir.path() / "empty-dir", ChangeKind::Removed}), IsEmpty());
}
