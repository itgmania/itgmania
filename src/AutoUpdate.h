#ifndef AUTO_UPDATE_H
#define AUTO_UPDATE_H

#include <cstdint>
#include <string>
#include <vector>

namespace AutoUpdate {

inline constexpr const char* kReleasesApiUrl =
    "https://api.github.com/repos/itgmania/itgmania/releases?per_page=10";
inline constexpr const char* kReleasesPageUrl =
    "https://github.com/itgmania/itgmania/releases";

enum class UpdateOS {
  Windows,
  MacOS,
  Linux,
  Unknown,
};

enum class UpdateArch {
  X86_64,
  Arm64,
  X86,
  Unknown,
};

struct PlatformInfo {
  UpdateOS os = UpdateOS::Unknown;
  UpdateArch arch = UpdateArch::Unknown;
  bool is_portable = false;
};

struct SemanticVersion {
  int major = 0;
  int minor = 0;
  int patch = 0;
  std::string prerelease;
  bool valid = false;
};

struct ReleaseAsset {
  std::string name;
  std::string download_url;
  uint64_t size = 0;
  std::string sha256;
};

struct ReleaseInfo {
  std::string tag_name;
  std::string name;
  std::string html_url;
  std::string body;
  bool prerelease = false;
  bool draft = false;
  SemanticVersion version;
  std::vector<ReleaseAsset> assets;
};

// Compile-time OS and architecture detection (without filesystem portable
// check).
PlatformInfo DetectCompileTimePlatform();

// Runtime platform detection (includes checking for /Portable.ini).
PlatformInfo DetectCurrentPlatform();

// Returns the running ITGmania version (or ITGMANIA_UPDATE_CURRENT_VERSION if
// set for testing).
std::string GetCurrentVersion();

std::string GetOSName(UpdateOS os);
std::string GetArchName(UpdateArch arch);
std::string GetPlatformDisplayName(const PlatformInfo& platform);

// Semantic version parsing and comparison.
bool ParseSemanticVersion(const std::string& version_str, SemanticVersion& out);
int CompareSemanticVersions(const SemanticVersion& a, const SemanticVersion& b);
bool IsVersionNewer(const std::string& candidate, const std::string& current);

// GitHub Releases JSON parsing and release/asset selection.
bool ParseGitHubReleasesJson(
    const std::string& json_body, std::vector<ReleaseInfo>& out_releases,
    std::string& out_error);
const ReleaseInfo* SelectLatestRelease(
    const std::vector<ReleaseInfo>& releases, bool include_prereleases = false);
const ReleaseAsset* SelectAssetForPlatform(
    const std::vector<ReleaseAsset>& assets, const PlatformInfo& platform);

// Security and formatting helpers.
bool IsTrustedUpdateUrl(const std::string& url);
std::string SanitizeDownloadFilename(const std::string& filename);
std::string FormatByteSize(uint64_t bytes);

// Download verification and platform-specific installation/application.
bool VerifyDownloadedFile(
    const std::string& virtual_path, uint64_t expected_size,
    const std::string& expected_sha256, std::string& out_error);
bool ResolveVirtualFilePath(
    const std::string& virtual_path, std::string& out_os_path);
bool ApplyDownloadedUpdate(
    const std::string& downloaded_os_path, const std::string& asset_name,
    const PlatformInfo& platform, std::string& out_error,
    bool& out_should_quit);

}  // namespace AutoUpdate

#endif
