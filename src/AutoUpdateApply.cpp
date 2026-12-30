#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "AutoUpdate.h"
#include "CryptManager.h"
#include "RageFile.h"
#include "RageFileBasic.h"
#include "RageFileManager.h"
#include "RageLog.h"
#include "RageUtil.h"
#include "global.h"
#include "ver.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off
#include <windows.h>
#include <shellapi.h>
// clang-format on
#include <miniz.h>
#if defined(_MSC_VER)
#pragma comment(lib, "shell32.lib")
#endif
#elif defined(__APPLE__)
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace AutoUpdate {

namespace {

namespace fs = std::filesystem;

std::string ToLowerCopy(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

bool EndsWithNoCase(const std::string& str, const std::string& suffix) {
  if (suffix.size() > str.size()) {
    return false;
  }
  return ToLowerCopy(str.substr(str.size() - suffix.size())) ==
         ToLowerCopy(suffix);
}

#if defined(_WIN32)

std::wstring Utf8ToWide(const std::string& str) {
  if (str.empty()) {
    return std::wstring();
  }
  int len = MultiByteToWideChar(
      CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
  if (len <= 0) {
    return std::wstring(str.begin(), str.end());
  }
  std::wstring out(static_cast<std::size_t>(len), L'\0');
  MultiByteToWideChar(
      CP_UTF8, 0, str.data(), static_cast<int>(str.size()), out.data(), len);
  return out;
}

std::string WideToUtf8(const std::wstring& wstr) {
  if (wstr.empty()) {
    return std::string();
  }
  int len = WideCharToMultiByte(
      CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), nullptr, 0,
      nullptr, nullptr);
  if (len <= 0) {
    return std::string();
  }
  std::string out(static_cast<std::size_t>(len), '\0');
  WideCharToMultiByte(
      CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), out.data(), len,
      nullptr, nullptr);
  return out;
}

std::wstring QuoteWin32Arg(const std::wstring& arg) {
  if (arg.empty()) {
    return L"\"\"";
  }
  std::wstring quoted = L"\"";
  std::size_t backslashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      ++backslashes;
    } else if (c == L'"') {
      quoted.append(backslashes * 2 + 1, L'\\');
      quoted.push_back(L'"');
      backslashes = 0;
    } else {
      quoted.append(backslashes, L'\\');
      backslashes = 0;
      quoted.push_back(c);
    }
  }
  quoted.append(backslashes * 2, L'\\');
  quoted.push_back(L'"');
  return quoted;
}

bool LaunchDetachedPowerShell(
    const fs::path& script_path,
    const std::vector<std::pair<std::wstring, std::wstring>>& named_args,
    std::string& out_error) {
  std::wstring cmdline =
      L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass "
      L"-WindowStyle Hidden -File " +
      QuoteWin32Arg(script_path.wstring());
  for (const auto& entry : named_args) {
    // PowerShell -File requires parameter names (e.g. -ParentPid) to be
    // unquoted, otherwise they are parsed as positional string arguments.
    cmdline += L" -" + entry.first + L" " + QuoteWin32Arg(entry.second);
  }

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;

  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> mutable_cmd(cmdline.begin(), cmdline.end());
  mutable_cmd.push_back(L'\0');

  std::wstring cwd = script_path.parent_path().parent_path().wstring();
  BOOL ok = CreateProcessW(
      nullptr, mutable_cmd.data(), nullptr, nullptr, FALSE,
      CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, nullptr,
      cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
  if (!ok) {
    out_error = ssprintf(
        "Failed to launch update helper (error %lu).",
        static_cast<unsigned long>(GetLastError()));
    return false;
  }

  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

bool ExtractZipToDir(
    const fs::path& zip_path, const fs::path& dest_dir,
    std::string& out_error) {
  mz_zip_archive zip{};
  std::string zip_utf8 = WideToUtf8(zip_path.wstring());
  if (!mz_zip_reader_init_file(&zip, zip_utf8.c_str(), 0)) {
    out_error = ssprintf(
        "Failed to open update archive: %s",
        mz_zip_get_error_string(zip.m_last_error));
    return false;
  }

  std::error_code ec;
  fs::create_directories(dest_dir, ec);
  const fs::path canonical_dest = fs::weakly_canonical(dest_dir, ec);

  const mz_uint num_files = mz_zip_reader_get_num_files(&zip);
  bool ok = true;
  for (mz_uint i = 0; i < num_files; ++i) {
    mz_zip_archive_file_stat st{};
    if (!mz_zip_reader_file_stat(&zip, i, &st)) {
      out_error = "Failed to read update archive entry.";
      ok = false;
      break;
    }

    std::string entry_name(st.m_filename);
    fs::path rel_path = fs::path(Utf8ToWide(entry_name)).lexically_normal();
    if (rel_path.is_absolute() ||
        (!rel_path.empty() && *rel_path.begin() == L"..")) {
      out_error = "Update archive contains an invalid path.";
      ok = false;
      break;
    }

    fs::path out_path = fs::weakly_canonical(dest_dir / rel_path, ec);
    // Ensure extracted file remains strictly within dest_dir.
    fs::path rel_to_dest = out_path.lexically_relative(canonical_dest);
    if (rel_to_dest.empty() ||
        (!rel_to_dest.empty() && *rel_to_dest.begin() == L"..")) {
      out_error = "Update archive path escaped extraction directory.";
      ok = false;
      break;
    }

    if (mz_zip_reader_is_file_a_directory(&zip, i)) {
      fs::create_directories(out_path, ec);
    } else {
      fs::create_directories(out_path.parent_path(), ec);
      std::string out_utf8 = WideToUtf8(out_path.wstring());
      if (!mz_zip_reader_extract_to_file(&zip, i, out_utf8.c_str(), 0)) {
        out_error = ssprintf(
            "Failed to extract %s: %s", entry_name.c_str(),
            mz_zip_get_error_string(zip.m_last_error));
        ok = false;
        break;
      }
    }
  }

  mz_zip_reader_end(&zip);
  return ok;
}

fs::path FindPortableRoot(const fs::path& extract_dir) {
  std::error_code ec;
  if (fs::exists(extract_dir / "Program" / "ITGmania.exe", ec)) {
    return extract_dir;
  }
  for (auto it = fs::recursive_directory_iterator(extract_dir, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (it.depth() > 3) {
      it.disable_recursion_pending();
      continue;
    }
    if (it->is_directory(ec) &&
        fs::exists(it->path() / "Program" / "ITGmania.exe", ec)) {
      return it->path();
    }
  }
  return fs::path();
}

bool ApplyWindowsUpdate(
    const fs::path& downloaded_path, const std::string& asset_name,
    std::string& out_error, bool& out_should_quit) {
  out_should_quit = false;

  wchar_t exe_buf[MAX_PATH * 4]{};
  DWORD exe_len = GetModuleFileNameW(
      nullptr, exe_buf, static_cast<DWORD>(std::size(exe_buf)));
  if (exe_len == 0 || exe_len >= std::size(exe_buf)) {
    out_error = "Could not determine current ITGmania executable path.";
    return false;
  }

  const fs::path exe_path(exe_buf);
  const fs::path exe_dir = exe_path.parent_path();
  // Standard Windows layout is <InstallDir>\Program\ITGmania.exe.
  const fs::path install_dir =
      (ToLowerCopy(WideToUtf8(exe_dir.filename().wstring())) == "program")
          ? exe_dir.parent_path()
          : exe_dir;

  const DWORD pid = GetCurrentProcessId();
  std::error_code ec;
  fs::path temp_root = fs::temp_directory_path(ec);
  if (ec || temp_root.empty()) {
    out_error = "Could not locate temporary directory.";
    return false;
  }

  fs::path work_dir = temp_root / ("ITGmania-Update-" + std::to_string(pid));
  fs::remove_all(work_dir, ec);
  ec.clear();
  if (!fs::create_directories(work_dir, ec) && ec) {
    out_error = "Could not create temporary update directory.";
    return false;
  }

  const std::string safe_name = SanitizeDownloadFilename(asset_name);
  const fs::path staged_file = work_dir / Utf8ToWide(safe_name);
  fs::copy_file(
      downloaded_path, staged_file, fs::copy_options::overwrite_existing, ec);
  if (ec) {
    out_error = "Failed to stage update file: " + ec.message();
    return false;
  }

  if (EndsWithNoCase(safe_name, ".zip")) {
    const fs::path extract_dir = work_dir / "extracted";
    if (!ExtractZipToDir(staged_file, extract_dir, out_error)) {
      fs::remove_all(work_dir, ec);
      return false;
    }

    const fs::path source_root = FindPortableRoot(extract_dir);
    if (source_root.empty()) {
      out_error =
          "Extracted portable archive does not contain Program\\ITGmania.exe.";
      fs::remove_all(work_dir, ec);
      return false;
    }

    const fs::path script_path = work_dir / "apply_portable_update.ps1";
    {
      std::ofstream script(script_path, std::ios::binary);
      if (!script) {
        out_error = "Could not create portable update script.";
        fs::remove_all(work_dir, ec);
        return false;
      }
      script
          << "param(\n"
          << "  [int]$ParentPid,\n"
          << "  [string]$SourceDir,\n"
          << "  [string]$InstallDir,\n"
          << "  [string]$ExePath,\n"
          << "  [string]$WorkDir\n"
          << ")\n"
          << "$deadline = (Get-Date).AddSeconds(60)\n"
          << "while ((Get-Date) -lt $deadline) {\n"
          << "  if (-not (Get-Process -Id $ParentPid -ErrorAction "
             "SilentlyContinue)) { break }\n"
          << "  Start-Sleep -Milliseconds 250\n"
          << "}\n"
          << "$slDir = Join-Path $InstallDir 'Themes\\Simply Love'\n"
          << "$slBackup = Join-Path $WorkDir 'sl_preserve'\n"
          << "if (Test-Path -LiteralPath $slDir) {\n"
          << "  New-Item -ItemType Directory -Force -Path $slBackup | "
             "Out-Null\n"
          << "  foreach ($rel in @('Other\\SongManager PreferredCourses.txt', "
             "'Other\\SongManager PreferredSongs.txt', 'Modules')) {\n"
          << "    $p = Join-Path $slDir $rel\n"
          << "    if (Test-Path -LiteralPath $p) {\n"
          << "      $dst = Join-Path $slBackup $rel\n"
          << "      New-Item -ItemType Directory -Force -Path (Split-Path "
             "-Parent $dst) | Out-Null\n"
          << "      Copy-Item -LiteralPath $p -Destination $dst -Recurse "
             "-Force\n"
          << "    }\n"
          << "  }\n"
          << "  Remove-Item -LiteralPath $slDir -Recurse -Force -ErrorAction "
             "SilentlyContinue\n"
          << "}\n"
          << "$preserveTop = @('Save', 'Songs', 'Cache', 'Logs', "
             "'Screenshots', 'Portable.ini')\n"
          << "Get-ChildItem -LiteralPath $SourceDir -Force | ForEach-Object {\n"
          << "  if ($preserveTop -contains $_.Name) {\n"
          << "    $existing = Join-Path $InstallDir $_.Name\n"
          << "    if (Test-Path -LiteralPath $existing) { return }\n"
          << "  }\n"
          << "  Copy-Item -LiteralPath $_.FullName -Destination $InstallDir "
             "-Recurse -Force\n"
          << "}\n"
          << "if (Test-Path -LiteralPath $slBackup) {\n"
          << "  Get-ChildItem -LiteralPath $slBackup -Recurse -File | "
             "ForEach-Object {\n"
          << "    $rel = $_.FullName.Substring($slBackup.Length + 1)\n"
          << "    $dst = Join-Path $slDir $rel\n"
          << "    if (-not (Test-Path -LiteralPath $dst)) {\n"
          << "      New-Item -ItemType Directory -Force -Path (Split-Path "
             "-Parent $dst) | Out-Null\n"
          << "      Copy-Item -LiteralPath $_.FullName -Destination $dst "
             "-Force\n"
          << "    }\n"
          << "  }\n"
          << "}\n"
          << "if (Test-Path -LiteralPath $ExePath) {\n"
          << "  Start-Process -FilePath $ExePath\n"
          << "}\n"
          << "Remove-Item -LiteralPath $WorkDir -Recurse -Force -ErrorAction "
             "SilentlyContinue\n";
    }

    std::vector<std::pair<std::wstring, std::wstring>> ps_args = {
        {L"ParentPid", std::to_wstring(pid)},
        {L"SourceDir", source_root.wstring()},
        {L"InstallDir", install_dir.wstring()},
        {L"ExePath", exe_path.wstring()},
        {L"WorkDir", work_dir.wstring()},
    };
    if (!LaunchDetachedPowerShell(script_path, ps_args, out_error)) {
      fs::remove_all(work_dir, ec);
      return false;
    }

    out_should_quit = true;
    return true;
  }

  // Standard NSIS .exe installer: wait for ITGmania to exit, then launch the
  // installer with /D=<install_dir> (NSIS requires /D= last and unquoted).
  const fs::path script_path = work_dir / "launch_installer.ps1";
  {
    std::ofstream script(script_path, std::ios::binary);
    if (!script) {
      out_error = "Could not create installer launch script.";
      return false;
    }
    script << "param(\n"
           << "  [int]$ParentPid,\n"
           << "  [string]$InstallerPath,\n"
           << "  [string]$InstallDir\n"
           << ")\n"
           << "$deadline = (Get-Date).AddSeconds(60)\n"
           << "while ((Get-Date) -lt $deadline) {\n"
           << "  if (-not (Get-Process -Id $ParentPid -ErrorAction "
              "SilentlyContinue)) { break }\n"
           << "  Start-Sleep -Milliseconds 250\n"
           << "}\n"
           << "if ($InstallDir -and (Test-Path -LiteralPath $InstallDir)) {\n"
           << "  Start-Process -FilePath $InstallerPath -ArgumentList ('/D=' + "
              "$InstallDir)\n"
           << "} else {\n"
           << "  Start-Process -FilePath $InstallerPath\n"
           << "}\n";
  }

  std::vector<std::pair<std::wstring, std::wstring>> ps_args = {
      {L"ParentPid", std::to_wstring(pid)},
      {L"InstallerPath", staged_file.wstring()},
      {L"InstallDir", install_dir.wstring()},
  };
  if (!LaunchDetachedPowerShell(script_path, ps_args, out_error)) {
    // Fallback: launch installer directly via ShellExecuteExW.
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"open";
    sei.lpFile = staged_file.c_str();
    std::wstring params = L"/D=" + install_dir.wstring();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
      out_error = ssprintf(
          "Failed to launch installer (error %lu).",
          static_cast<unsigned long>(GetLastError()));
      return false;
    }
  }

  out_should_quit = true;
  return true;
}

#else  // POSIX (macOS / Linux)

bool SpawnDetachedShellScript(
    const std::string& script_path, const std::vector<std::string>& args,
    std::string& out_error) {
  pid_t child = fork();
  if (child < 0) {
    out_error = "Failed to fork updater process.";
    return false;
  }

  if (child == 0) {
    setsid();

    int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
      dup2(devnull, STDIN_FILENO);
      dup2(devnull, STDOUT_FILENO);
      dup2(devnull, STDERR_FILENO);
      if (devnull > STDERR_FILENO) {
        close(devnull);
      }
    }

    std::vector<char*> argv;
    std::string sh = "/bin/sh";
    argv.push_back(sh.data());
    std::string script_arg = script_path;
    argv.push_back(script_arg.data());

    std::vector<std::string> mutable_args = args;
    for (auto& a : mutable_args) {
      argv.push_back(a.data());
    }
    argv.push_back(nullptr);

    execv("/bin/sh", argv.data());
    _exit(127);
  }

  return true;
}

bool CreateTempWorkDir(fs::path& out_dir, std::string& out_error) {
  std::error_code ec;
  fs::path temp_root = fs::temp_directory_path(ec);
  if (ec || temp_root.empty()) {
    temp_root = "/tmp";
  }

  std::string tmpl = (temp_root / "itgmania-update-XXXXXX").string();
  std::vector<char> buf(tmpl.begin(), tmpl.end());
  buf.push_back('\0');
  char* created = mkdtemp(buf.data());
  if (created == nullptr) {
    out_error = "Could not create temporary update directory.";
    return false;
  }

  out_dir = fs::path(created);
  return true;
}

#if defined(__APPLE__)

fs::path DetectCurrentMacAppBundle() {
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  if (size == 0) {
    return fs::path();
  }
  std::vector<char> buf(size);
  if (_NSGetExecutablePath(buf.data(), &size) != 0) {
    return fs::path();
  }

  std::error_code ec;
  fs::path exe = fs::weakly_canonical(fs::path(buf.data()), ec);
  if (ec || exe.empty()) {
    exe = fs::path(buf.data());
  }

  // Expect <Bundle>.app/Contents/MacOS/<Executable>.
  fs::path macos_dir = exe.parent_path();
  fs::path contents_dir = macos_dir.parent_path();
  fs::path bundle_dir = contents_dir.parent_path();
  if (macos_dir.filename() == "MacOS" &&
      contents_dir.filename() == "Contents" &&
      EndsWithNoCase(bundle_dir.filename().string(), ".app")) {
    return bundle_dir;
  }
  return fs::path();
}

bool ApplyMacOSUpdate(
    const fs::path& downloaded_path, const std::string& asset_name,
    std::string& out_error, bool& out_should_quit) {
  out_should_quit = false;

  fs::path work_dir;
  if (!CreateTempWorkDir(work_dir, out_error)) {
    return false;
  }

  const std::string safe_name = SanitizeDownloadFilename(asset_name);
  const fs::path staged_dmg = work_dir / safe_name;

  std::error_code ec;
  fs::copy_file(
      downloaded_path, staged_dmg, fs::copy_options::overwrite_existing, ec);
  if (ec) {
    out_error = "Failed to stage update DMG: " + ec.message();
    fs::remove_all(work_dir, ec);
    return false;
  }

  const fs::path app_bundle = DetectCurrentMacAppBundle();
  const fs::path script_path = work_dir / "apply_update.sh";
  {
    std::ofstream script(script_path);
    if (!script) {
      out_error = "Could not create macOS update script.";
      fs::remove_all(work_dir, ec);
      return false;
    }
    script
        << "#!/bin/sh\n"
        << "PARENT_PID=\"$1\"\n"
        << "DMG_PATH=\"$2\"\n"
        << "TARGET_APP=\"$3\"\n"
        << "WORK_DIR=\"$4\"\n"
        << "i=0\n"
        << "while [ \"$i\" -lt 300 ]; do\n"
        << "  if ! kill -0 \"$PARENT_PID\" 2>/dev/null; then break; fi\n"
        << "  sleep 0.2\n"
        << "  i=$((i + 1))\n"
        << "done\n"
        << "if [ -n \"$TARGET_APP\" ] && [ -w \"$(dirname \"$TARGET_APP\")\" "
           "]; then\n"
        << "  MOUNT_DIR=\"$WORK_DIR/mount\"\n"
        << "  mkdir -p \"$MOUNT_DIR\"\n"
        << "  if hdiutil attach -nobrowse -quiet -mountpoint \"$MOUNT_DIR\" "
           "\"$DMG_PATH\"; then\n"
        << "    NEW_APP=\"$(find \"$MOUNT_DIR\" -maxdepth 2 -name '*.app' "
           "-type d | head -n 1)\"\n"
        << "    if [ -n \"$NEW_APP\" ]; then\n"
        << "      BACKUP_APP=\"${TARGET_APP}.bak\"\n"
        << "      rm -rf \"$BACKUP_APP\"\n"
        << "      if mv \"$TARGET_APP\" \"$BACKUP_APP\" && ditto \"$NEW_APP\" "
           "\"$TARGET_APP\"; then\n"
        << "        rm -rf \"$BACKUP_APP\"\n"
        << "        xattr -dr com.apple.quarantine \"$TARGET_APP\" 2>/dev/null "
           "|| true\n"
        << "        hdiutil detach \"$MOUNT_DIR\" -quiet 2>/dev/null || true\n"
        << "        rm -rf \"$WORK_DIR\"\n"
        << "        open \"$TARGET_APP\"\n"
        << "        exit 0\n"
        << "      else\n"
        << "        [ -d \"$BACKUP_APP\" ] && [ ! -d \"$TARGET_APP\" ] && mv "
           "\"$BACKUP_APP\" \"$TARGET_APP\"\n"
        << "      fi\n"
        << "    fi\n"
        << "    hdiutil detach \"$MOUNT_DIR\" -quiet 2>/dev/null || true\n"
        << "  fi\n"
        << "fi\n"
        << "# Fallback: open the downloaded DMG in Finder so the user can "
           "drag-install.\n"
        << "open \"$DMG_PATH\"\n";
  }
  chmod(script_path.c_str(), 0700);

  std::vector<std::string> args = {
      std::to_string(static_cast<long>(getpid())),
      staged_dmg.string(),
      app_bundle.string(),
      work_dir.string(),
  };
  if (!SpawnDetachedShellScript(script_path.string(), args, out_error)) {
    fs::remove_all(work_dir, ec);
    return false;
  }

  out_should_quit = true;
  return true;
}

#else  // Linux / Unix

bool IsExecutableInPath(const std::string& name) {
  const char* path_env = std::getenv("PATH");
  if (path_env == nullptr) {
    return false;
  }
  std::string path_str(path_env);
  std::size_t start = 0;
  while (true) {
    std::size_t pos = path_str.find(':', start);
    std::string dir = (pos == std::string::npos)
                          ? path_str.substr(start)
                          : path_str.substr(start, pos - start);
    if (!dir.empty()) {
      fs::path candidate = fs::path(dir) / name;
      if (access(candidate.c_str(), X_OK) == 0) {
        return true;
      }
    }
    if (pos == std::string::npos) {
      break;
    }
    start = pos + 1;
  }
  return false;
}

bool ApplyLinuxUpdate(
    const fs::path& downloaded_path, const std::string& asset_name,
    std::string& out_error, bool& out_should_quit) {
  out_should_quit = false;

  std::error_code ec;
  fs::path exe_path = fs::weakly_canonical("/proc/self/exe", ec);
  if (ec || exe_path.empty()) {
    exe_path = fs::path(RageFileManagerUtil::sDirOfExecutable) / "itgmania";
  }
  const fs::path install_dir = exe_path.parent_path();

  fs::path work_dir;
  if (!CreateTempWorkDir(work_dir, out_error)) {
    return false;
  }

  const std::string safe_name = SanitizeDownloadFilename(asset_name);
  const fs::path staged_archive = work_dir / safe_name;

  fs::copy_file(
      downloaded_path, staged_archive, fs::copy_options::overwrite_existing,
      ec);
  if (ec) {
    out_error = "Failed to stage update archive: " + ec.message();
    fs::remove_all(work_dir, ec);
    return false;
  }

  const bool writable = (access(install_dir.c_str(), W_OK) == 0);
  const bool use_pkexec = !writable && IsExecutableInPath("pkexec");
  if (!writable && !use_pkexec) {
    out_error = ssprintf(
        "Write permission is required to update %s.\n"
        "The update package was saved to:\n%s\n"
        "Extract it and run setup.sh with sudo.",
        install_dir.string().c_str(), staged_archive.string().c_str());
    return false;
  }

  // Helper script executed either directly or via pkexec when root is required.
  const fs::path install_script = work_dir / "install_files.sh";
  {
    std::ofstream inst(install_script);
    if (!inst) {
      out_error = "Could not create Linux install helper script.";
      fs::remove_all(work_dir, ec);
      return false;
    }
    inst
        << "#!/bin/sh\n"
        << "set -eu\n"
        << "SRC_DIR=\"$1\"\n"
        << "INSTALL_DIR=\"$2\"\n"
        << "SL_DIR=\"$INSTALL_DIR/Themes/Simply Love\"\n"
        << "SL_OLD=\"$INSTALL_DIR/Themes/Simply Love.old\"\n"
        << "if [ -d \"$SL_DIR\" ]; then\n"
        << "  rm -rf \"$SL_OLD\"\n"
        << "  mv \"$SL_DIR\" \"$SL_OLD\"\n"
        << "fi\n"
        << "cp -R --preserve=mode,timestamps \"$SRC_DIR/.\" \"$INSTALL_DIR/\"\n"
        << "if [ -d \"$SL_OLD\" ]; then\n"
        << "  for rel in 'Other/SongManager PreferredCourses.txt' "
           "'Other/SongManager PreferredSongs.txt'; do\n"
        << "    if [ -f \"$SL_OLD/$rel\" ]; then\n"
        << "      mkdir -p \"$(dirname \"$SL_DIR/$rel\")\"\n"
        << "      cp \"$SL_OLD/$rel\" \"$SL_DIR/$rel\"\n"
        << "    fi\n"
        << "  done\n"
        << "  if [ -d \"$SL_OLD/Modules\" ]; then\n"
        << "    cp -r -n \"$SL_OLD/Modules\" \"$SL_DIR/\" 2>/dev/null || true\n"
        << "  fi\n"
        << "  rm -rf \"$SL_OLD\"\n"
        << "fi\n";
  }
  chmod(install_script.c_str(), 0700);

  const fs::path script_path = work_dir / "apply_update.sh";
  {
    std::ofstream script(script_path);
    if (!script) {
      out_error = "Could not create Linux update script.";
      fs::remove_all(work_dir, ec);
      return false;
    }
    script << "#!/bin/sh\n"
           << "PARENT_PID=\"$1\"\n"
           << "ARCHIVE=\"$2\"\n"
           << "INSTALL_DIR=\"$3\"\n"
           << "EXE_PATH=\"$4\"\n"
           << "WORK_DIR=\"$5\"\n"
           << "USE_PKEXEC=\"$6\"\n"
           << "INSTALL_HELPER=\"$7\"\n"
           << "i=0\n"
           << "while [ \"$i\" -lt 300 ]; do\n"
           << "  if ! kill -0 \"$PARENT_PID\" 2>/dev/null; then break; fi\n"
           << "  sleep 0.2\n"
           << "  i=$((i + 1))\n"
           << "done\n"
           << "EXTRACT_DIR=\"$WORK_DIR/extract\"\n"
           << "mkdir -p \"$EXTRACT_DIR\"\n"
           << "if ! tar -xzf \"$ARCHIVE\" -C \"$EXTRACT_DIR\"; then\n"
           << "  exit 1\n"
           << "fi\n"
           << "BIN_PATH=\"$(find \"$EXTRACT_DIR\" -maxdepth 4 -type f -name "
              "'itgmania' | head -n 1)\"\n"
           << "if [ -z \"$BIN_PATH\" ]; then\n"
           << "  exit 1\n"
           << "fi\n"
           << "SRC_DIR=\"$(dirname \"$BIN_PATH\")\"\n"
           << "SETUP_SH=\"$(dirname \"$SRC_DIR\")/setup.sh\"\n"
           << "if [ \"$USE_PKEXEC\" = \"1\" ]; then\n"
           << "  if [ \"$INSTALL_DIR\" = \"/opt/itgmania\" ] && [ -f "
              "\"$SETUP_SH\" ]; then\n"
           << "    pkexec /bin/bash \"$SETUP_SH\" || exit 1\n"
           << "  else\n"
           << "    pkexec /bin/sh \"$INSTALL_HELPER\" \"$SRC_DIR\" "
              "\"$INSTALL_DIR\" || exit 1\n"
           << "  fi\n"
           << "else\n"
           << "  /bin/sh \"$INSTALL_HELPER\" \"$SRC_DIR\" \"$INSTALL_DIR\" || "
              "exit 1\n"
           << "fi\n"
           << "rm -rf \"$WORK_DIR\"\n"
           << "if [ -x \"$EXE_PATH\" ]; then\n"
           << "  \"$EXE_PATH\" >/dev/null 2>&1 &\n"
           << "fi\n";
  }
  chmod(script_path.c_str(), 0700);

  std::vector<std::string> args = {
      std::to_string(static_cast<long>(getpid())),
      staged_archive.string(),
      install_dir.string(),
      exe_path.string(),
      work_dir.string(),
      use_pkexec ? "1" : "0",
      install_script.string(),
  };
  if (!SpawnDetachedShellScript(script_path.string(), args, out_error)) {
    fs::remove_all(work_dir, ec);
    return false;
  }

  out_should_quit = true;
  return true;
}

#endif  // __APPLE__ / Linux
#endif  // _WIN32

}  // namespace

PlatformInfo DetectCurrentPlatform() {
  PlatformInfo info = DetectCompileTimePlatform();
  info.is_portable = (FILEMAN != nullptr) && DoesFileExist("/Portable.ini");
  return info;
}

std::string GetCurrentVersion() {
#if defined(_WIN32)
  char buf[256]{};
  DWORD len = GetEnvironmentVariableA(
      "ITGMANIA_UPDATE_CURRENT_VERSION", buf, static_cast<DWORD>(sizeof(buf)));
  if (len > 0 && len < sizeof(buf)) {
    return std::string(buf, len);
  }
#else
  const char* env_ver = std::getenv("ITGMANIA_UPDATE_CURRENT_VERSION");
  if (env_ver != nullptr && env_ver[0] != '\0') {
    return std::string(env_ver);
  }
#endif
  return product_version;
}

bool VerifyDownloadedFile(
    const std::string& virtual_path, uint64_t expected_size,
    const std::string& expected_sha256, std::string& out_error) {
  out_error.clear();

  if (FILEMAN == nullptr) {
    out_error = "File manager is unavailable.";
    return false;
  }

  // Flush the directory cache so FilenameDB reflects the completed streamed
  // download rather than the 0-byte entry created when the file was opened.
  FILEMAN->FlushDirCache(Dirname(virtual_path));

  std::string os_path;
  if (!ResolveVirtualFilePath(virtual_path, os_path)) {
    out_error = "Downloaded update file is missing.";
    return false;
  }

  std::error_code ec;
#if defined(_WIN32)
  const fs::path real_path(Utf8ToWide(os_path));
#else
  const fs::path real_path(os_path);
#endif
  const uint64_t actual_size = fs::file_size(real_path, ec);
  if (ec || actual_size == 0) {
    out_error = "Downloaded update file is empty or unreadable.";
    return false;
  }

  if (expected_size > 0 && actual_size != expected_size) {
    out_error = ssprintf(
        "Downloaded file size mismatch (expected %s, got %s).",
        FormatByteSize(expected_size).c_str(),
        FormatByteSize(actual_size).c_str());
    return false;
  }

  if (!expected_sha256.empty()) {
    std::string digest_bin = CryptManager::GetSHA256ForFile(virtual_path);
    if (digest_bin.empty()) {
      out_error = "Failed to compute SHA-256 checksum of downloaded update.";
      return false;
    }
    std::string actual_hex = ToLowerCopy(BinaryToHex(digest_bin));
    std::string expected_hex = ToLowerCopy(expected_sha256);
    if (actual_hex != expected_hex) {
      out_error = "Downloaded update failed SHA-256 integrity verification.";
      return false;
    }
  }

  return true;
}

bool ResolveVirtualFilePath(
    const std::string& virtual_path, std::string& out_os_path) {
  out_os_path.clear();
  if (FILEMAN == nullptr) {
    return false;
  }
  int error = 0;
  std::unique_ptr<RageFileBasic> file(
      FILEMAN->Open(virtual_path, RageFile::READ, error));
  if (!file) {
    return false;
  }
  out_os_path = file->GetDisplayPath();
  return !out_os_path.empty();
}

bool ApplyDownloadedUpdate(
    const std::string& downloaded_os_path, const std::string& asset_name,
    const PlatformInfo& platform, std::string& out_error,
    bool& out_should_quit) {
  out_error.clear();
  out_should_quit = false;

  if (downloaded_os_path.empty()) {
    out_error = "Could not resolve path to downloaded update file.";
    return false;
  }

  LOG->Info(
      "AutoUpdate: applying '%s' (%s) for %s", asset_name.c_str(),
      downloaded_os_path.c_str(), GetPlatformDisplayName(platform).c_str());

#if defined(_WIN32)
  return ApplyWindowsUpdate(
      fs::path(Utf8ToWide(downloaded_os_path)), asset_name, out_error,
      out_should_quit);
#elif defined(__APPLE__)
  return ApplyMacOSUpdate(
      fs::path(downloaded_os_path), asset_name, out_error, out_should_quit);
#else
  return ApplyLinuxUpdate(
      fs::path(downloaded_os_path), asset_name, out_error, out_should_quit);
#endif
}

}  // namespace AutoUpdate
