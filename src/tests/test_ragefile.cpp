#include <gtest/gtest.h>

#include <string>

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
