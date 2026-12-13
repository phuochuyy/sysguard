#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <filesystem>

#include "sysguard/file_integrity.hpp"
#include "sysguard/hash.hpp"
#include "temp_dir.hpp"

using sysguard::ChangeKind;
using sysguard::diff;
using sysguard::FileChange;
using sysguard::scan_directory;
using testing::IsEmpty;
using testing::UnorderedElementsAre;

TEST(ScanDirectory, HashesFilesRecursively) {
    const TempDir dir;
    const auto a = dir.write("a.txt", "abc");
    const auto b = dir.write("sub/deeper/b.txt", "hello");

    const auto result = scan_directory(dir.path(), 4);

    EXPECT_THAT(result.unreadable, IsEmpty());
    ASSERT_EQ(result.snapshot.size(), 2u);
    EXPECT_EQ(result.snapshot.at(a), sysguard::sha256("abc"));
    EXPECT_EQ(result.snapshot.at(b), sysguard::sha256("hello"));
}

TEST(ScanDirectory, SkipsSymlinks) {
    const TempDir dir;
    const auto target = dir.write("target", "data");
    std::filesystem::create_symlink(target, dir.path() / "link");
    std::filesystem::create_directory_symlink(dir.path(), dir.path() / "loop");

    const auto result = scan_directory(dir.path(), 2);

    ASSERT_EQ(result.snapshot.size(), 1u);
    EXPECT_TRUE(result.snapshot.contains(target));
}

TEST(ScanDirectory, MissingRootGivesEmptyResult) {
    const TempDir dir;
    const auto result = scan_directory(dir.path() / "missing", 2);
    EXPECT_THAT(result.snapshot, IsEmpty());
    EXPECT_THAT(result.unreadable, IsEmpty());
}

TEST(ScanDirectory, DiffDetectsChangesBetweenScans) {
    const TempDir dir;
    const auto kept = dir.write("kept", "same");
    const auto edited = dir.write("edited", "v1");
    const auto removed = dir.write("removed", "bye");
    const auto before = scan_directory(dir.path(), 3).snapshot;

    (void)dir.write("edited", "v2");
    std::filesystem::remove(removed);
    const auto added = dir.write("new/added", "hi");
    const auto after = scan_directory(dir.path(), 3).snapshot;

    EXPECT_THAT(diff(before, after), UnorderedElementsAre(FileChange{edited, ChangeKind::Modified},
                                                          FileChange{removed, ChangeKind::Removed},
                                                          FileChange{added, ChangeKind::Added}));
    EXPECT_TRUE(after.contains(kept));
}

#ifndef _WIN32
#include <unistd.h>

TEST(ScanDirectory, ReportsUnreadableFiles) {
    if (geteuid() == 0) {
        GTEST_SKIP() << "root can read files without permission";
    }
    const TempDir dir;
    const auto secret = dir.write("secret", "x");
    std::filesystem::permissions(secret, std::filesystem::perms::none);

    const auto result = scan_directory(dir.path(), 2);

    EXPECT_THAT(result.snapshot, IsEmpty());
    EXPECT_THAT(result.unreadable, UnorderedElementsAre(secret));
}
#endif
