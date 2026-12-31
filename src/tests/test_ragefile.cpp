#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "RageFile.h"
#include "RageFileManager.h"

namespace {

const char* kTestDir = "/unit_test_ragefile/";

void RemoveTestDir() {
  // FIXME: CreateDir leaves a newdir.temp.newdir file behind, and the stale
  // cache hides it from DeleteRecursive. Flush first so cleanup can see it.
  FILEMAN->FlushDirCache(kTestDir);
  FILEMAN->DeleteRecursive(kTestDir);
}

class RageFileManagerCacheTest : public ::testing::Test {
 protected:
  void SetUp() override { RemoveTestDir(); }
  void TearDown() override { RemoveTestDir(); }
};

}  // namespace

TEST_F(RageFileManagerCacheTest, CreateDirUpdatesParentCache) {
  ASSERT_FALSE(FILEMAN->DoesFileExist(kTestDir));

  FILEMAN->CreateDir(kTestDir);

  EXPECT_TRUE(FILEMAN->DoesFileExist(kTestDir));
  EXPECT_TRUE(FILEMAN->IsADirectory(kTestDir));
  EXPECT_EQ(FILEMAN->GetFileType(kTestDir), RageFileManager::TYPE_DIR);
}

TEST_F(RageFileManagerCacheTest, CannotOpenDirectoryForWrite) {
  FILEMAN->CreateDir(kTestDir);

  RageFile file;
  EXPECT_FALSE(file.Open(kTestDir, RageFile::WRITE));
}

TEST_F(RageFileManagerCacheTest, ImplicitDirectoryCreationUpdatesCache) {
  const std::string nestedFile = std::string(kTestDir) + "a/b/c/file.txt";

  RageFile file;
  ASSERT_TRUE(file.Open(nestedFile, RageFile::WRITE));
  ASSERT_EQ(file.Write("hello"), 5);
  file.Close();

  EXPECT_TRUE(FILEMAN->IsADirectory(std::string(kTestDir) + "a/"));
  EXPECT_TRUE(FILEMAN->IsADirectory(std::string(kTestDir) + "a/b/"));
  EXPECT_TRUE(FILEMAN->IsADirectory(std::string(kTestDir) + "a/b/c/"));
  EXPECT_TRUE(FILEMAN->IsAFile(nestedFile));

  RageFile readFile;
  ASSERT_TRUE(readFile.Open(nestedFile, RageFile::READ));
  std::string data;
  ASSERT_NE(readFile.Read(data), -1);
  EXPECT_EQ(data, "hello");
}

TEST_F(RageFileManagerCacheTest, ReadStringFullPartialAndSeek) {
  const std::string path = std::string(kTestDir) + "large.bin";
  std::string payload(150000, '\0');
  for (size_t i = 0; i < payload.size(); ++i) {
    payload[i] = static_cast<char>((i * 31 + 7) & 0xFF);
  }

  {
    RageFile out;
    ASSERT_TRUE(out.Open(path, RageFile::WRITE));
    ASSERT_EQ(out.Write(payload), static_cast<int>(payload.size()));
    out.Close();
  }

  RageFile in;
  ASSERT_TRUE(in.Open(path, RageFile::READ));
  EXPECT_EQ(in.GetFileSize(), static_cast<int>(payload.size()));

  // Full read into non-empty string clears prior contents and reaches EOF.
  std::string data = "stale-data";
  EXPECT_EQ(in.Read(data), static_cast<int>(payload.size()));
  EXPECT_EQ(data, payload);
  EXPECT_TRUE(in.AtEOF());

  // Zero-byte read returns empty string.
  ASSERT_EQ(in.Seek(100), 100);
  EXPECT_EQ(in.Read(data, 0), 0);
  EXPECT_TRUE(data.empty());
  EXPECT_EQ(in.Tell(), 100);

  // Partial read after Seek.
  EXPECT_EQ(in.Read(data, 5000), 5000);
  EXPECT_EQ(data, payload.substr(100, 5000));
  EXPECT_FALSE(in.AtEOF());

  // Read more bytes than remaining.
  ASSERT_EQ(
      in.Seek(static_cast<int>(payload.size()) - 25),
      static_cast<int>(payload.size()) - 25);
  EXPECT_EQ(in.Read(data, 100), 25);
  EXPECT_EQ(data, payload.substr(payload.size() - 25));
  EXPECT_TRUE(in.AtEOF());
}

TEST_F(RageFileManagerCacheTest, GetFileSizeMatchesWrittenBytes) {
  for (int expected_size : {0, 17, 100000}) {
    const std::string path =
        std::string(kTestDir) + "size_" + std::to_string(expected_size);
    {
      RageFile out;
      ASSERT_TRUE(out.Open(path, RageFile::WRITE));
      std::string payload(expected_size, 'x');
      ASSERT_EQ(out.Write(payload), expected_size);
      out.Close();
    }

    RageFile in;
    ASSERT_TRUE(in.Open(path, RageFile::READ));
    EXPECT_EQ(in.GetFileSize(), expected_size);
    if (expected_size > 5) {
      ASSERT_EQ(in.Seek(5), 5);
      EXPECT_EQ(in.GetFileSize(), expected_size);
      EXPECT_EQ(in.Tell(), 5);
    }
  }
}

TEST_F(RageFileManagerCacheTest, ReadOpenExactCaseInsensitiveAndErrors) {
  const std::string exact_path =
      std::string(kTestDir) + "MixedDir/TestFile.Txt";
  const std::string lower_path =
      std::string(kTestDir) + "mixeddir/testfile.txt";
  {
    RageFile out;
    ASSERT_TRUE(out.Open(exact_path, RageFile::WRITE));
    ASSERT_EQ(out.Write("payload"), 7);
    out.Close();
  }

  // Exact-case fast path.
  {
    RageFile in;
    ASSERT_TRUE(in.Open(exact_path, RageFile::READ));
    std::string data;
    ASSERT_EQ(in.Read(data), 7);
    EXPECT_EQ(data, "payload");
  }

  // Case-insensitive fallback via FilenameDB.
  {
    RageFile in;
    ASSERT_TRUE(in.Open(lower_path, RageFile::READ));
    std::string data;
    ASSERT_EQ(in.Read(data), 7);
    EXPECT_EQ(data, "payload");
  }

  // Missing file fails cleanly.
  {
    RageFile in;
    EXPECT_FALSE(
        in.Open(std::string(kTestDir) + "does_not_exist.txt", RageFile::READ));
  }

  // Opening a directory for read fails cleanly.
  {
    RageFile in;
    EXPECT_FALSE(in.Open(std::string(kTestDir) + "MixedDir", RageFile::READ));
  }
}

TEST_F(RageFileManagerCacheTest, RejectsRootTraversalAndEmbeddedNul) {
  const std::string canary_name = "unit_test_ragefile_escape_canary.txt";
  const std::filesystem::path canary_path =
      std::filesystem::path(RageFileManagerUtil::g_dir_of_executable) /
      canary_name;
  {
    std::ofstream canary(canary_path, std::ios::binary | std::ios::trunc);
    ASSERT_TRUE(canary.is_open());
    canary << "secret";
  }

  struct CanaryCleanup {
    std::filesystem::path path;
    ~CanaryCleanup() {
      std::error_code ec;
      std::filesystem::remove(path, ec);
    }
  } cleanup{canary_path};

  const std::vector<std::string> escaping_paths = {
      "/../" + canary_name,
      "../" + canary_name,
      std::string(kTestDir) + "../../" + canary_name,
      "\\..\\" + canary_name,
      "/..",
      std::string(kTestDir) + "../..",
  };

  for (const std::string& path : escaping_paths) {
    RageFile file;
    EXPECT_FALSE(file.Open(path, RageFile::READ)) << path;
    EXPECT_FALSE(file.Open(path, RageFile::WRITE)) << path;
    EXPECT_FALSE(FILEMAN->DoesFileExist(path)) << path;
    EXPECT_EQ(FILEMAN->GetFileType(path), RageFileManager::TYPE_NONE) << path;
    EXPECT_EQ(FILEMAN->GetFileSizeInBytes(path), -1) << path;
    EXPECT_EQ(FILEMAN->GetFileHash(path), -1) << path;
    EXPECT_FALSE(FILEMAN->Remove(path)) << path;
    EXPECT_FALSE(FILEMAN->Move(path, std::string(kTestDir) + "moved.txt"))
        << path;
    EXPECT_FALSE(FILEMAN->Move(std::string(kTestDir) + "src.txt", path))
        << path;

    std::vector<std::string> listing;
    FILEMAN->GetDirListing(path + "/*", listing, false, false);
    EXPECT_TRUE(listing.empty()) << path;
  }

  const std::string nul_path(kTestDir + std::string("a\0b.txt", 7));
  RageFile nul_file;
  EXPECT_FALSE(nul_file.Open(nul_path, RageFile::READ));
  EXPECT_FALSE(nul_file.Open(nul_path, RageFile::WRITE));
  EXPECT_EQ(FILEMAN->GetFileType(nul_path), RageFileManager::TYPE_NONE);
  EXPECT_TRUE(FILEMAN->IsPathProtected(nul_path));
}

TEST_F(RageFileManagerCacheTest, AllowsValidInteriorDotDotAndDotDotNames) {
  const std::string ok_path = std::string(kTestDir) + "ok.txt";
  const std::string dots_path = std::string(kTestDir) + "..dots.txt";
  {
    RageFile out;
    ASSERT_TRUE(out.Open(ok_path, RageFile::WRITE));
    ASSERT_EQ(out.Write("ok"), 2);
    out.Close();
  }
  {
    RageFile out;
    ASSERT_TRUE(out.Open(dots_path, RageFile::WRITE));
    ASSERT_EQ(out.Write("dots"), 4);
    out.Close();
  }

  // Interior ".." that remains under the VFS root still resolves.
  {
    const std::string interior_path = std::string(kTestDir) + "a/../ok.txt";
    RageFile in;
    ASSERT_TRUE(in.Open(interior_path, RageFile::READ));
    std::string data;
    ASSERT_EQ(in.Read(data), 2);
    EXPECT_EQ(data, "ok");
  }

  // Trailing "/.." collapses to the parent directory inside the VFS root.
  EXPECT_TRUE(FILEMAN->IsADirectory(std::string(kTestDir) + "a/.."));

  // Flush the directory cache before metadata/listing checks: RageFile::Close
  // calls CacheFile before ~RageFileObjDirect renames the temp file into place.
  FILEMAN->FlushDirCache(kTestDir);

  // Filenames starting with ".." are not traversal segments.
  {
    RageFile in;
    ASSERT_TRUE(in.Open(dots_path, RageFile::READ));
    std::string data;
    ASSERT_EQ(in.Read(data), 4);
    EXPECT_EQ(data, "dots");
  }
  EXPECT_TRUE(FILEMAN->DoesFileExist(dots_path));

  std::vector<std::string> listing;
  const std::string dots_glob = std::string(kTestDir) + "..dots*";
  FILEMAN->GetDirListing(dots_glob, listing, false, false);
  bool found_dots = false;
  for (const std::string& entry : listing) {
    if (entry == "..dots.txt") {
      found_dots = true;
    }
  }
  EXPECT_TRUE(found_dots);
}
