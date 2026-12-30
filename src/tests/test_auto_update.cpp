#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "AutoUpdate.h"

namespace {

using AutoUpdate::FormatByteSize;
using AutoUpdate::GetPlatformDisplayName;
using AutoUpdate::IsTrustedUpdateUrl;
using AutoUpdate::IsVersionNewer;
using AutoUpdate::ParseGitHubReleasesJson;
using AutoUpdate::ParseSemanticVersion;
using AutoUpdate::PlatformInfo;
using AutoUpdate::ReleaseAsset;
using AutoUpdate::ReleaseInfo;
using AutoUpdate::SanitizeDownloadFilename;
using AutoUpdate::SelectAssetForPlatform;
using AutoUpdate::SelectLatestRelease;
using AutoUpdate::SemanticVersion;
using AutoUpdate::UpdateArch;
using AutoUpdate::UpdateOS;

ReleaseAsset MakeAsset(const std::string& name, uint64_t size = 100000000) {
  ReleaseAsset asset;
  asset.name = name;
  asset.download_url =
      "https://github.com/itgmania/itgmania/releases/download/v1.4.0/" + name;
  asset.size = size;
  return asset;
}

TEST(AutoUpdateVersion, ParsesStandardAndPrereleaseVersions) {
  SemanticVersion v;
  ASSERT_TRUE(ParseSemanticVersion("v1.3.0", v));
  EXPECT_EQ(v.major, 1);
  EXPECT_EQ(v.minor, 3);
  EXPECT_EQ(v.patch, 0);
  EXPECT_TRUE(v.prerelease.empty());

  ASSERT_TRUE(ParseSemanticVersion("1.4.0-BETA-git-46321613c3", v));
  EXPECT_EQ(v.major, 1);
  EXPECT_EQ(v.minor, 4);
  EXPECT_EQ(v.patch, 0);
  EXPECT_EQ(v.prerelease, "BETA-git-46321613c3");

  ASSERT_TRUE(ParseSemanticVersion("V2.5", v));
  EXPECT_EQ(v.major, 2);
  EXPECT_EQ(v.minor, 5);
  EXPECT_EQ(v.patch, 0);

  ASSERT_TRUE(ParseSemanticVersion("1.2.3+build.42", v));
  EXPECT_EQ(v.major, 1);
  EXPECT_EQ(v.minor, 2);
  EXPECT_EQ(v.patch, 3);
  EXPECT_TRUE(v.prerelease.empty());

  EXPECT_FALSE(ParseSemanticVersion("", v));
  EXPECT_FALSE(ParseSemanticVersion("not-a-version", v));
  EXPECT_FALSE(ParseSemanticVersion("1", v));
  EXPECT_FALSE(ParseSemanticVersion("1.2.3-", v));
  EXPECT_FALSE(ParseSemanticVersion("1.2.3.4", v));
}

TEST(AutoUpdateVersion, ComparesVersionsCorrectly) {
  EXPECT_TRUE(IsVersionNewer("v1.4.0", "1.3.0"));
  EXPECT_TRUE(IsVersionNewer("v1.3.1", "1.3.0"));
  EXPECT_TRUE(IsVersionNewer("v2.0.0", "1.9.9"));
  EXPECT_FALSE(IsVersionNewer("v1.3.0", "1.3.0"));
  EXPECT_FALSE(IsVersionNewer("v1.2.1", "1.3.0"));

  // Full release is newer than beta/nightly of the same major.minor.patch.
  EXPECT_TRUE(IsVersionNewer("v1.4.0", "1.4.0-BETA-git-46321613c3"));
  EXPECT_TRUE(IsVersionNewer("v1.4.0", "1.4.0-NIGHTLY-git-abc1234"));

  // Older stable release is NOT newer than a newer beta build.
  EXPECT_FALSE(IsVersionNewer("v1.3.0", "1.4.0-BETA-git-46321613c3"));

  // Prerelease ordering.
  EXPECT_TRUE(IsVersionNewer("v1.4.0-rc.1", "1.4.0-beta.2"));
  EXPECT_TRUE(IsVersionNewer("v1.4.0-beta.10", "1.4.0-beta.2"));
  EXPECT_FALSE(IsVersionNewer("v1.4.0-beta.1", "1.4.0"));
}

TEST(AutoUpdateJson, ParsesReleasesArrayAndSkipsDraftsAndPrereleases) {
  const std::string json = R"json([
    {
      "tag_name": "v1.5.0-rc.1",
      "name": "ITGmania v1.5.0 RC1",
      "prerelease": true,
      "draft": false,
      "assets": []
    },
    {
      "tag_name": "v1.6.0",
      "name": "Draft release",
      "prerelease": false,
      "draft": true,
      "assets": []
    },
    {
      "tag_name": "v1.3.0",
      "name": "ITGmania v1.3.0",
      "prerelease": false,
      "draft": false,
      "assets": [
        {
          "name": "ITGmania-1.3.0-Linux-no-songs.tar.gz",
          "size": 165996377,
          "digest": "sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
          "browser_download_url": "https://github.com/itgmania/itgmania/releases/download/v1.3.0/ITGmania-1.3.0-Linux-no-songs.tar.gz"
        }
      ]
    },
    {
      "tag_name": "v1.4.0",
      "name": "ITGmania v1.4.0",
      "prerelease": false,
      "draft": false,
      "assets": [
        {
          "name": "ITGmania-1.4.0-Windows-x86_64-no-songs.exe",
          "size": 140000000,
          "browser_download_url": "https://github.com/itgmania/itgmania/releases/download/v1.4.0/ITGmania-1.4.0-Windows-x86_64-no-songs.exe"
        }
      ]
    }
  ])json";

  std::vector<ReleaseInfo> releases;
  std::string err;
  ASSERT_TRUE(ParseGitHubReleasesJson(json, releases, err)) << err;
  ASSERT_EQ(releases.size(), 4u);
  EXPECT_EQ(
      releases[2].assets[0].sha256,
      "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");

  const ReleaseInfo* latest = SelectLatestRelease(releases, false);
  ASSERT_NE(latest, nullptr);
  EXPECT_EQ(latest->tag_name, "v1.4.0");

  const ReleaseInfo* latest_pre = SelectLatestRelease(releases, true);
  ASSERT_NE(latest_pre, nullptr);
  EXPECT_EQ(latest_pre->tag_name, "v1.5.0-rc.1");
}

TEST(AutoUpdateJson, RejectsInvalidJsonAndApiErrorObject) {
  std::vector<ReleaseInfo> releases;
  std::string err;
  EXPECT_FALSE(ParseGitHubReleasesJson("{not valid json", releases, err));
  EXPECT_FALSE(err.empty());

  EXPECT_FALSE(ParseGitHubReleasesJson(
      R"({"message": "API rate limit exceeded"})", releases, err));
  EXPECT_EQ(err, "API rate limit exceeded");
}

TEST(AutoUpdateAssets, MatchesModernCPackAssetsByOsAndArch) {
  const std::vector<ReleaseAsset> assets = {
      MakeAsset("ITGmania-1.4.0-Linux-no-songs.tar.gz"),
      MakeAsset("ITGmania-1.4.0-Linux.tar.gz"),
      MakeAsset("ITGmania-1.4.0-Linux-arm64-no-songs.tar.gz"),
      MakeAsset("ITGmania-1.4.0-Linux-arm64.tar.gz"),
      MakeAsset("ITGmania-1.4.0-macOS-Intel-no-songs.dmg"),
      MakeAsset("ITGmania-1.4.0-macOS-Intel.dmg"),
      MakeAsset("ITGmania-1.4.0-macOS-M1-no-songs.dmg"),
      MakeAsset("ITGmania-1.4.0-macOS-M1.dmg"),
      MakeAsset("ITGmania-1.4.0-Windows-x86_64-no-songs.exe"),
      MakeAsset("ITGmania-1.4.0-Windows-x86_64.exe"),
      MakeAsset("ITGmania-1.4.0-Windows-arm64-no-songs.exe"),
      MakeAsset("ITGmania-1.4.0-Windows-arm64.exe"),
      MakeAsset("ITGmania-1.4.0-portable.zip"),
  };

  const ReleaseAsset* win_x64 = SelectAssetForPlatform(
      assets, PlatformInfo{UpdateOS::Windows, UpdateArch::X86_64, false});
  ASSERT_NE(win_x64, nullptr);
  EXPECT_EQ(win_x64->name, "ITGmania-1.4.0-Windows-x86_64-no-songs.exe");

  const ReleaseAsset* win_x64_portable = SelectAssetForPlatform(
      assets, PlatformInfo{UpdateOS::Windows, UpdateArch::X86_64, true});
  ASSERT_NE(win_x64_portable, nullptr);
  EXPECT_EQ(win_x64_portable->name, "ITGmania-1.4.0-portable.zip");

  const ReleaseAsset* win_arm64 = SelectAssetForPlatform(
      assets, PlatformInfo{UpdateOS::Windows, UpdateArch::Arm64, false});
  ASSERT_NE(win_arm64, nullptr);
  EXPECT_EQ(win_arm64->name, "ITGmania-1.4.0-Windows-arm64-no-songs.exe");

  const ReleaseAsset* mac_m1 = SelectAssetForPlatform(
      assets, PlatformInfo{UpdateOS::MacOS, UpdateArch::Arm64, false});
  ASSERT_NE(mac_m1, nullptr);
  EXPECT_EQ(mac_m1->name, "ITGmania-1.4.0-macOS-M1-no-songs.dmg");

  const ReleaseAsset* mac_intel = SelectAssetForPlatform(
      assets, PlatformInfo{UpdateOS::MacOS, UpdateArch::X86_64, false});
  ASSERT_NE(mac_intel, nullptr);
  EXPECT_EQ(mac_intel->name, "ITGmania-1.4.0-macOS-Intel-no-songs.dmg");

  const ReleaseAsset* linux_x64 = SelectAssetForPlatform(
      assets, PlatformInfo{UpdateOS::Linux, UpdateArch::X86_64, false});
  ASSERT_NE(linux_x64, nullptr);
  EXPECT_EQ(linux_x64->name, "ITGmania-1.4.0-Linux-no-songs.tar.gz");

  const ReleaseAsset* linux_arm64 = SelectAssetForPlatform(
      assets, PlatformInfo{UpdateOS::Linux, UpdateArch::Arm64, false});
  ASSERT_NE(linux_arm64, nullptr);
  EXPECT_EQ(linux_arm64->name, "ITGmania-1.4.0-Linux-arm64-no-songs.tar.gz");
}

TEST(AutoUpdateAssets, RespectsLegacyV130NamingAndDoesNotCrossMatchArch) {
  const std::vector<ReleaseAsset> v130_assets = {
      MakeAsset("ITGmania-1.3.0-Linux-no-songs.tar.gz"),
      MakeAsset("ITGmania-1.3.0-Linux.tar.gz"),
      MakeAsset("ITGmania-1.3.0-macOS-Intel-no-songs.dmg"),
      MakeAsset("ITGmania-1.3.0-macOS-M1-no-songs.dmg"),
      MakeAsset("ITGmania-1.3.0-portable.zip"),
      MakeAsset("ITGmania-1.3.0-Windows-no-songs.exe"),
      MakeAsset("ITGmania-1.3.0-Windows.exe"),
  };

  // Windows x86_64 matches legacy Windows-no-songs.exe.
  const ReleaseAsset* win_x64 = SelectAssetForPlatform(
      v130_assets, PlatformInfo{UpdateOS::Windows, UpdateArch::X86_64, false});
  ASSERT_NE(win_x64, nullptr);
  EXPECT_EQ(win_x64->name, "ITGmania-1.3.0-Windows-no-songs.exe");

  // Windows arm64 MUST NOT match x86_64 legacy Windows.exe or portable.zip.
  EXPECT_EQ(
      SelectAssetForPlatform(
          v130_assets,
          PlatformInfo{UpdateOS::Windows, UpdateArch::Arm64, false}),
      nullptr);
  EXPECT_EQ(
      SelectAssetForPlatform(
          v130_assets,
          PlatformInfo{UpdateOS::Windows, UpdateArch::Arm64, true}),
      nullptr);

  // Linux arm64 MUST NOT match x86_64 Linux-no-songs.tar.gz.
  EXPECT_EQ(
      SelectAssetForPlatform(
          v130_assets, PlatformInfo{UpdateOS::Linux, UpdateArch::Arm64, false}),
      nullptr);

  // Falls back to full songs package when no-songs is absent.
  const std::vector<ReleaseAsset> songs_only = {
      MakeAsset("ITGmania-1.3.0-Linux.tar.gz"),
      MakeAsset("ITGmania-1.3.0-macOS-M1.dmg"),
  };
  const ReleaseAsset* linux_fb = SelectAssetForPlatform(
      songs_only, PlatformInfo{UpdateOS::Linux, UpdateArch::X86_64, false});
  ASSERT_NE(linux_fb, nullptr);
  EXPECT_EQ(linux_fb->name, "ITGmania-1.3.0-Linux.tar.gz");
}

TEST(AutoUpdateSecurity, ValidatesTrustedUrlsAndSanitizesFilenames) {
  EXPECT_TRUE(IsTrustedUpdateUrl(
      "https://github.com/itgmania/itgmania/releases/download/v1.3.0/"
      "file.exe"));
  EXPECT_TRUE(IsTrustedUpdateUrl(
      "https://objects.githubusercontent.com/github-production-release-asset/"
      "123"));
  EXPECT_TRUE(IsTrustedUpdateUrl(
      "https://release-assets.githubusercontent.com/asset.tar.gz"));
  EXPECT_TRUE(IsTrustedUpdateUrl(
      "https://api.github.com/repos/itgmania/itgmania/releases"));

  EXPECT_FALSE(IsTrustedUpdateUrl(
      "http://github.com/itgmania/itgmania/releases/download/v1.3.0/file.exe"));
  EXPECT_FALSE(IsTrustedUpdateUrl("https://evil.example.com/file.exe"));
  EXPECT_FALSE(IsTrustedUpdateUrl("https://evilgithub.com/file.exe"));
  EXPECT_FALSE(IsTrustedUpdateUrl("https://github.com.evil.com/file.exe"));
  EXPECT_FALSE(IsTrustedUpdateUrl("https://github.com@evil.com/file.exe"));
  EXPECT_FALSE(IsTrustedUpdateUrl("https://github.com:8443/file.exe"));

  EXPECT_EQ(SanitizeDownloadFilename("../../etc/passwd"), "passwd");
  EXPECT_EQ(
      SanitizeDownloadFilename("ITGmania-1.4.0-Linux-no-songs.tar.gz"),
      "ITGmania-1.4.0-Linux-no-songs.tar.gz");
  EXPECT_EQ(SanitizeDownloadFilename("..hidden;rm -rf"), "hidden_rm_-rf");
  EXPECT_EQ(
      SanitizeDownloadFilename("..hidden;rm -rf /"), "ITGmania-update.bin");
  EXPECT_EQ(SanitizeDownloadFilename("..."), "ITGmania-update.bin");
}

TEST(AutoUpdateFormatting, FormatsPlatformAndByteSizes) {
  EXPECT_EQ(
      GetPlatformDisplayName(
          PlatformInfo{UpdateOS::Windows, UpdateArch::Arm64, false}),
      "Windows (arm64)");
  EXPECT_EQ(
      GetPlatformDisplayName(
          PlatformInfo{UpdateOS::Windows, UpdateArch::X86_64, true}),
      "Windows (x86_64) [Portable]");
  EXPECT_EQ(
      GetPlatformDisplayName(
          PlatformInfo{UpdateOS::MacOS, UpdateArch::Arm64, false}),
      "macOS (arm64)");
  EXPECT_EQ(
      GetPlatformDisplayName(
          PlatformInfo{UpdateOS::Linux, UpdateArch::X86_64, false}),
      "Linux (x86_64)");

  EXPECT_EQ(FormatByteSize(512), "512 B");
  EXPECT_EQ(FormatByteSize(2048), "2.0 KB");
  EXPECT_EQ(FormatByteSize(136600209), "130.3 MB");
}

}  // namespace
