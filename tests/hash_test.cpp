#include "sysguard/hash.hpp"

#include <gtest/gtest.h>

#include <string>

#include "temp_dir.hpp"

using sysguard::sha256;
using sysguard::sha256_file;

namespace {
constexpr auto kEmptyHash = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
constexpr auto kAbcHash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
}  // namespace

TEST(Sha256, HashesKnownVectors) {
    EXPECT_EQ(sha256(""), kEmptyHash);
    EXPECT_EQ(sha256("abc"), kAbcHash);
}

TEST(Sha256, HashesFiles) {
    const TempDir dir;
    EXPECT_EQ(sha256_file(dir.write("empty", "")), kEmptyHash);
    EXPECT_EQ(sha256_file(dir.write("abc", "abc")), kAbcHash);
}

TEST(Sha256, FileLargerThanOneChunkMatchesInMemoryHash) {
    const TempDir dir;
    const std::string content(200 * 1024 + 7, 'x');
    EXPECT_EQ(sha256_file(dir.write("big", content)), sha256(content));
}

TEST(Sha256, MissingFileReturnsNullopt) {
    const TempDir dir;
    EXPECT_FALSE(sha256_file(dir.path() / "missing"));
}
