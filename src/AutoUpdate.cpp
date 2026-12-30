#include "AutoUpdate.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "json/json.h"

namespace AutoUpdate {

namespace {

std::string ToLowerAscii(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

bool Contains(const std::string& haystack, const std::string& needle) {
  return haystack.find(needle) != std::string::npos;
}

bool EndsWith(const std::string& str, const std::string& suffix) {
  if (suffix.size() > str.size()) {
    return false;
  }
  return str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool StartsWith(const std::string& str, const std::string& prefix) {
  if (prefix.size() > str.size()) {
    return false;
  }
  return str.compare(0, prefix.size(), prefix) == 0;
}

bool ParseNonNegativeInt(const std::string& s, int& out) {
  if (s.empty()) {
    return false;
  }
  int64_t val = 0;
  for (unsigned char c : s) {
    if (!std::isdigit(c)) {
      return false;
    }
    val = val * 10 + (c - '0');
    if (val > 999999999) {
      return false;
    }
  }
  out = static_cast<int>(val);
  return true;
}

std::vector<std::string> SplitChar(const std::string& s, char delim) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (true) {
    std::size_t pos = s.find(delim, start);
    if (pos == std::string::npos) {
      parts.push_back(s.substr(start));
      break;
    }
    parts.push_back(s.substr(start, pos - start));
    start = pos + 1;
  }
  return parts;
}

bool IsAllDigits(const std::string& s) {
  if (s.empty()) {
    return false;
  }
  return std::all_of(
      s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
}

bool ParseSingleReleaseObject(const Json::Value& obj, ReleaseInfo& out) {
  if (!obj.isObject()) {
    return false;
  }
  if (!obj["tag_name"].isString()) {
    return false;
  }

  out = ReleaseInfo{};
  out.tag_name = obj["tag_name"].asString();
  if (obj["name"].isString()) {
    out.name = obj["name"].asString();
  }
  if (obj["html_url"].isString()) {
    out.html_url = obj["html_url"].asString();
  }
  if (obj["body"].isString()) {
    out.body = obj["body"].asString();
  }
  if (obj["prerelease"].isBool()) {
    out.prerelease = obj["prerelease"].asBool();
  }
  if (obj["draft"].isBool()) {
    out.draft = obj["draft"].asBool();
  }

  ParseSemanticVersion(out.tag_name, out.version);

  const Json::Value& assets = obj["assets"];
  if (assets.isArray()) {
    for (Json::ArrayIndex i = 0; i < assets.size(); ++i) {
      const Json::Value& asset_obj = assets[i];
      if (!asset_obj.isObject() || !asset_obj["name"].isString() ||
          !asset_obj["browser_download_url"].isString()) {
        continue;
      }

      ReleaseAsset asset;
      asset.name = asset_obj["name"].asString();
      asset.download_url = asset_obj["browser_download_url"].asString();
      if (asset_obj["size"].isUInt64()) {
        asset.size = asset_obj["size"].asUInt64();
      } else if (
          asset_obj["size"].isInt64() && asset_obj["size"].asInt64() >= 0) {
        asset.size = static_cast<uint64_t>(asset_obj["size"].asInt64());
      }

      if (asset_obj["digest"].isString()) {
        std::string digest = ToLowerAscii(asset_obj["digest"].asString());
        if (StartsWith(digest, "sha256:") && digest.size() == 7 + 64) {
          asset.sha256 = digest.substr(7);
        }
      }

      out.assets.push_back(std::move(asset));
    }
  }

  return true;
}

bool HasArm64Token(const std::string& lower_name) {
  return Contains(lower_name, "arm64") || Contains(lower_name, "aarch64");
}

bool HasX8664Token(const std::string& lower_name) {
  return Contains(lower_name, "x86_64") || Contains(lower_name, "x64") ||
         Contains(lower_name, "amd64");
}

bool HasX86OnlyToken(const std::string& lower_name) {
  return (Contains(lower_name, "-x86.") || Contains(lower_name, "-x86-") ||
          Contains(lower_name, "win32") || Contains(lower_name, "i386") ||
          Contains(lower_name, "i686")) &&
         !HasX8664Token(lower_name);
}

int ScoreAssetForPlatform(
    const ReleaseAsset& asset, const PlatformInfo& platform) {
  if (asset.name.empty() || asset.download_url.empty()) {
    return -1;
  }

  const std::string lower = ToLowerAscii(asset.name);
  const bool no_songs = Contains(lower, "no-songs");
  const bool has_arm64 = HasArm64Token(lower);
  const bool has_x86_64 = HasX8664Token(lower);
  const bool has_x86_only = HasX86OnlyToken(lower);
  const bool is_portable_zip =
      EndsWith(lower, ".zip") && Contains(lower, "portable");

  switch (platform.os) {
    case UpdateOS::Windows: {
      if (Contains(lower, "linux") || Contains(lower, "macos") ||
          Contains(lower, "darwin") || EndsWith(lower, ".dmg") ||
          EndsWith(lower, ".tar.gz")) {
        return -1;
      }

      if (platform.arch == UpdateArch::Arm64) {
        if (!has_arm64) {
          return -1;
        }
        if (is_portable_zip) {
          return platform.is_portable ? 200 : 10;
        }
        if (EndsWith(lower, ".exe") && Contains(lower, "windows")) {
          return no_songs ? 150 : 100;
        }
        return -1;
      }

      if (platform.arch == UpdateArch::X86_64) {
        if (has_arm64 || has_x86_only) {
          return -1;
        }
        if (is_portable_zip) {
          if (platform.is_portable) {
            return has_x86_64 ? 220 : 200;
          }
          return -1;
        }
        if (EndsWith(lower, ".exe") && Contains(lower, "windows")) {
          // Prefer explicit x86_64 match (v1.4.0+), then legacy Windows
          // x86_64 installer naming (v1.0.2-v1.3.0), always preferring
          // -no-songs over the bundled Club Fantastic package.
          int score = no_songs ? 150 : 100;
          if (has_x86_64) {
            score += 20;
          }
          return score;
        }
        return -1;
      }

      if (platform.arch == UpdateArch::X86) {
        if (!has_x86_only) {
          return -1;
        }
        if (is_portable_zip && platform.is_portable) {
          return 200;
        }
        if (EndsWith(lower, ".exe") && Contains(lower, "windows")) {
          return no_songs ? 150 : 100;
        }
        return -1;
      }
      return -1;
    }

    case UpdateOS::MacOS: {
      if (!EndsWith(lower, ".dmg") ||
          (!Contains(lower, "macos") && !Contains(lower, "darwin"))) {
        return -1;
      }

      const bool is_apple_silicon = Contains(lower, "-m1") || has_arm64 ||
                                    Contains(lower, "apple-silicon");
      const bool is_intel = Contains(lower, "intel") || has_x86_64;

      if (platform.arch == UpdateArch::Arm64) {
        if (!is_apple_silicon || is_intel) {
          return -1;
        }
        return no_songs ? 150 : 100;
      }

      if (platform.arch == UpdateArch::X86_64) {
        if (!is_intel || is_apple_silicon) {
          return -1;
        }
        return no_songs ? 150 : 100;
      }

      return -1;
    }

    case UpdateOS::Linux: {
      if (!EndsWith(lower, ".tar.gz") || !Contains(lower, "linux")) {
        return -1;
      }

      const bool has_arm_token =
          has_arm64 || Contains(lower, "-arm.") || Contains(lower, "-arm-");

      if (platform.arch == UpdateArch::Arm64) {
        if (!has_arm64) {
          return -1;
        }
        return no_songs ? 150 : 100;
      }

      if (platform.arch == UpdateArch::X86_64) {
        if (has_arm_token || has_x86_only || Contains(lower, "unknown")) {
          return -1;
        }
        int score = no_songs ? 150 : 100;
        if (has_x86_64) {
          score += 20;
        }
        return score;
      }

      return -1;
    }

    case UpdateOS::Unknown:
    default:
      return -1;
  }
}

}  // namespace

PlatformInfo DetectCompileTimePlatform() {
  PlatformInfo info;

#if defined(_WIN32) || defined(WINDOWS)
  info.os = UpdateOS::Windows;
#elif defined(__APPLE__) || defined(MACOSX)
  info.os = UpdateOS::MacOS;
#elif defined(__linux__) || defined(LINUX)
  info.os = UpdateOS::Linux;
#else
  info.os = UpdateOS::Unknown;
#endif

#if defined(_M_ARM64) || defined(__aarch64__) || defined(__arm64__)
  info.arch = UpdateArch::Arm64;
#elif defined(_M_X64) || defined(_M_AMD64) || defined(__x86_64__) || \
    defined(__amd64__)
  info.arch = UpdateArch::X86_64;
#elif defined(_M_IX86) || defined(__i386__)
  info.arch = UpdateArch::X86;
#else
  info.arch = UpdateArch::Unknown;
#endif

  return info;
}

std::string GetOSName(UpdateOS os) {
  switch (os) {
    case UpdateOS::Windows:
      return "Windows";
    case UpdateOS::MacOS:
      return "macOS";
    case UpdateOS::Linux:
      return "Linux";
    case UpdateOS::Unknown:
    default:
      return "Unknown OS";
  }
}

std::string GetArchName(UpdateArch arch) {
  switch (arch) {
    case UpdateArch::X86_64:
      return "x86_64";
    case UpdateArch::Arm64:
      return "arm64";
    case UpdateArch::X86:
      return "x86";
    case UpdateArch::Unknown:
    default:
      return "unknown";
  }
}

std::string GetPlatformDisplayName(const PlatformInfo& platform) {
  std::string result =
      GetOSName(platform.os) + " (" + GetArchName(platform.arch) + ")";
  if (platform.is_portable) {
    result += " [Portable]";
  }
  return result;
}

bool ParseSemanticVersion(
    const std::string& version_str, SemanticVersion& out) {
  out = SemanticVersion{};

  std::string s = version_str;
  // Trim leading/trailing whitespace.
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
    s.erase(s.begin());
  }
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
    s.pop_back();
  }

  if (!s.empty() && (s.front() == 'v' || s.front() == 'V')) {
    s.erase(s.begin());
  }
  if (s.empty()) {
    return false;
  }

  // Strip optional +build metadata.
  std::size_t plus_pos = s.find('+');
  if (plus_pos != std::string::npos) {
    s = s.substr(0, plus_pos);
  }

  // Split optional -prerelease suffix.
  std::string core = s;
  std::string prerelease;
  std::size_t dash_pos = s.find('-');
  if (dash_pos != std::string::npos) {
    core = s.substr(0, dash_pos);
    prerelease = s.substr(dash_pos + 1);
    if (prerelease.empty()) {
      return false;
    }
  }

  std::vector<std::string> nums = SplitChar(core, '.');
  if (nums.size() < 2 || nums.size() > 3) {
    return false;
  }

  int major = 0;
  int minor = 0;
  int patch = 0;
  if (!ParseNonNegativeInt(nums[0], major) ||
      !ParseNonNegativeInt(nums[1], minor)) {
    return false;
  }
  if (nums.size() == 3 && !ParseNonNegativeInt(nums[2], patch)) {
    return false;
  }

  out.major = major;
  out.minor = minor;
  out.patch = patch;
  out.prerelease = prerelease;
  out.valid = true;
  return true;
}

int CompareSemanticVersions(
    const SemanticVersion& a, const SemanticVersion& b) {
  if (a.major != b.major) {
    return a.major < b.major ? -1 : 1;
  }
  if (a.minor != b.minor) {
    return a.minor < b.minor ? -1 : 1;
  }
  if (a.patch != b.patch) {
    return a.patch < b.patch ? -1 : 1;
  }

  const bool a_pre = !a.prerelease.empty();
  const bool b_pre = !b.prerelease.empty();
  if (!a_pre && !b_pre) {
    return 0;
  }
  // Stable release is newer than a prerelease of the same major.minor.patch.
  if (!a_pre && b_pre) {
    return 1;
  }
  if (a_pre && !b_pre) {
    return -1;
  }

  std::vector<std::string> a_ids = SplitChar(a.prerelease, '.');
  std::vector<std::string> b_ids = SplitChar(b.prerelease, '.');
  const std::size_t count = std::min(a_ids.size(), b_ids.size());
  for (std::size_t i = 0; i < count; ++i) {
    const std::string& ai = a_ids[i];
    const std::string& bi = b_ids[i];
    if (ai == bi) {
      continue;
    }

    const bool a_num = IsAllDigits(ai);
    const bool b_num = IsAllDigits(bi);
    if (a_num && b_num) {
      int av = 0;
      int bv = 0;
      if (ParseNonNegativeInt(ai, av) && ParseNonNegativeInt(bi, bv)) {
        if (av != bv) {
          return av < bv ? -1 : 1;
        }
        continue;
      }
    } else if (a_num != b_num) {
      // SemVer 2.0.0: numeric identifiers always have lower precedence than
      // non-numeric identifiers.
      return a_num ? -1 : 1;
    }

    std::string a_low = ToLowerAscii(ai);
    std::string b_low = ToLowerAscii(bi);
    if (a_low != b_low) {
      return a_low < b_low ? -1 : 1;
    }
  }

  if (a_ids.size() != b_ids.size()) {
    return a_ids.size() < b_ids.size() ? -1 : 1;
  }
  return 0;
}

bool IsVersionNewer(const std::string& candidate, const std::string& current) {
  SemanticVersion cand_ver;
  SemanticVersion cur_ver;
  if (!ParseSemanticVersion(candidate, cand_ver) ||
      !ParseSemanticVersion(current, cur_ver)) {
    return false;
  }
  return CompareSemanticVersions(cand_ver, cur_ver) > 0;
}

bool ParseGitHubReleasesJson(
    const std::string& json_body, std::vector<ReleaseInfo>& out_releases,
    std::string& out_error) {
  out_releases.clear();
  out_error.clear();

  Json::Value root;
  Json::Reader reader(Json::Features::strictMode());
  if (!reader.parse(json_body, root)) {
    out_error = "Invalid JSON response: " + reader.getFormattedErrorMessages();
    return false;
  }

  if (root.isArray()) {
    for (Json::ArrayIndex i = 0; i < root.size(); ++i) {
      ReleaseInfo info;
      if (ParseSingleReleaseObject(root[i], info)) {
        out_releases.push_back(std::move(info));
      }
    }
    return true;
  }

  if (root.isObject()) {
    if (root["message"].isString() && !root["tag_name"].isString()) {
      out_error = root["message"].asString();
      return false;
    }
    ReleaseInfo info;
    if (!ParseSingleReleaseObject(root, info)) {
      out_error = "Release object missing tag_name";
      return false;
    }
    out_releases.push_back(std::move(info));
    return true;
  }

  out_error = "Unexpected JSON root type";
  return false;
}

const ReleaseInfo* SelectLatestRelease(
    const std::vector<ReleaseInfo>& releases, bool include_prereleases) {
  const ReleaseInfo* best = nullptr;
  for (const ReleaseInfo& release : releases) {
    if (release.draft) {
      continue;
    }
    if (release.prerelease && !include_prereleases) {
      continue;
    }
    if (!release.version.valid) {
      continue;
    }
    if (best == nullptr ||
        CompareSemanticVersions(release.version, best->version) > 0) {
      best = &release;
    }
  }
  return best;
}

const ReleaseAsset* SelectAssetForPlatform(
    const std::vector<ReleaseAsset>& assets, const PlatformInfo& platform) {
  const ReleaseAsset* best = nullptr;
  int best_score = -1;
  for (const ReleaseAsset& asset : assets) {
    int score = ScoreAssetForPlatform(asset, platform);
    if (score > best_score) {
      best_score = score;
      best = &asset;
    }
  }
  return best;
}

bool IsTrustedUpdateUrl(const std::string& url) {
  const std::string prefix = "https://";
  if (url.size() <= prefix.size()) {
    return false;
  }
  std::string lower_prefix = ToLowerAscii(url.substr(0, prefix.size()));
  if (lower_prefix != prefix) {
    return false;
  }

  // Extract authority up to '/', '?', or '#'.
  std::size_t host_start = prefix.size();
  std::size_t authority_end = url.find_first_of("/?#", host_start);
  std::string authority =
      (authority_end == std::string::npos)
          ? url.substr(host_start)
          : url.substr(host_start, authority_end - host_start);

  // Reject userinfo (user@host) and empty authorities.
  if (authority.empty() || authority.find('@') != std::string::npos) {
    return false;
  }

  // Strip optional :port (only allow standard 443 or omitted).
  std::string host = authority;
  std::size_t colon = authority.find(':');
  if (colon != std::string::npos) {
    std::string port = authority.substr(colon + 1);
    if (port != "443") {
      return false;
    }
    host = authority.substr(0, colon);
  }

  host = ToLowerAscii(host);
  if (host == "github.com" || host == "api.github.com") {
    return true;
  }

  const std::string gh_content_suffix = ".githubusercontent.com";
  if (host.size() > gh_content_suffix.size() &&
      EndsWith(host, gh_content_suffix)) {
    // Ensure subdomain characters are valid hostname chars and no trailing dot.
    std::string sub = host.substr(0, host.size() - gh_content_suffix.size());
    if (sub.empty() || sub.front() == '.' || sub.back() == '.') {
      return false;
    }
    for (unsigned char c : sub) {
      if (!std::isalnum(c) && c != '-' && c != '.') {
        return false;
      }
    }
    return true;
  }

  return false;
}

std::string SanitizeDownloadFilename(const std::string& filename) {
  // Take only the last path component.
  std::size_t last_sep = filename.find_last_of("/\\");
  std::string base = (last_sep == std::string::npos)
                         ? filename
                         : filename.substr(last_sep + 1);

  std::string sanitized;
  sanitized.reserve(base.size());
  for (unsigned char c : base) {
    if (std::isalnum(c) || c == '.' || c == '-' || c == '_') {
      sanitized.push_back(static_cast<char>(c));
    } else {
      sanitized.push_back('_');
    }
  }

  // Remove leading dots to avoid hidden files or "." / "..".
  while (!sanitized.empty() && sanitized.front() == '.') {
    sanitized.erase(sanitized.begin());
  }

  if (sanitized.empty()) {
    return "ITGmania-update.bin";
  }
  return sanitized;
}

std::string FormatByteSize(uint64_t bytes) {
  char buf[64];
  constexpr double kKB = 1024.0;
  constexpr double kMB = 1024.0 * 1024.0;
  constexpr double kGB = 1024.0 * 1024.0 * 1024.0;

  if (bytes >= static_cast<uint64_t>(kGB)) {
    std::snprintf(buf, sizeof(buf), "%.2f GB", bytes / kGB);
  } else if (bytes >= static_cast<uint64_t>(kMB)) {
    std::snprintf(buf, sizeof(buf), "%.1f MB", bytes / kMB);
  } else if (bytes >= static_cast<uint64_t>(kKB)) {
    std::snprintf(buf, sizeof(buf), "%.1f KB", bytes / kKB);
  } else {
    std::snprintf(
        buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
  }
  return std::string(buf);
}

}  // namespace AutoUpdate
