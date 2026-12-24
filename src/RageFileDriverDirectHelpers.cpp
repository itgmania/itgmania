#include "RageFileDriverDirectHelpers.h"

#include <chrono>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "RageThreads.h"
#include "RageUtil.h"
#include "RageUtil_FileDB.h"
#include "StdString.h"
#include "global.h"

#if defined(_WIN32)
// clang-format off
#include <windows.h>
// clang-format on
#endif

namespace filesystem = std::filesystem;

static bool GetFileMetadata(
    const filesystem::path& path, File& file, std::error_code& error) {
  const filesystem::file_status status = filesystem::status(path, error);
  if (error || !filesystem::exists(status)) {
    if (!error) {
      error = std::make_error_code(std::errc::no_such_file_or_directory);
    }
    return false;
  }

  file.dir_ = filesystem::is_directory(status);
  if (filesystem::is_regular_file(status)) {
    const auto size = filesystem::file_size(path, error);
    if (!error) {
      file.size_ = static_cast<int64_t>(size);
    }
  }

  error.clear();
  const auto writeTime = filesystem::last_write_time(path, error);
  if (!error) {
    file.hash_ = static_cast<int64_t>(writeTime.time_since_epoch().count());
  }
  error.clear();
  return true;
}

std::string DoPathReplace(const std::string& path) {
  std::string temp_path = path;
  return temp_path;
}

#if defined(_WIN32)
static bool WinMoveFileInternal(
    const std::string& old_path, const std::string& new_path) {
  if (MoveFileEx(
          old_path.c_str(), new_path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
    return true;
  }

  DWORD err = GetLastError();
  // Possible error values stored by GetLastError():
  //
  // - ERROR_PATH_NOT_FOUND - 3
  //  - implies something in the file path does not exist
  //
  // - ERROR_SHARING_VIOLATION - 32
  //  - implies a need to use a temporary name somewhere
  //
  // - ERROR_FILE_EXISTS, ERROR_ALREADY_EXISTS - 80
  //  - implies MOVEFILE_REPLACE_EXISTING flag is not set,
  //    but it is usually expected behavior when this occurs
  //
  // - ERROR_INVALID_PARAMETER - 87
  //  - implies the file paths are invalid
  //
  // - ERROR_NOT_SAME_DEVICE - 17
  //  - implies the file paths are on different devices

  if (err) {
    // Log the error with the specific error code
    WARN(ssprintf(
        "MoveFileEx(%s, %s) failed: %lu", old_path.c_str(), new_path.c_str(),
        err));

    // Check if the error is related to the file not existing
    if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) {
      return false;
    }
  }

  if (!DeleteFile(new_path.c_str())) {
    return false;
  }

  return !!MoveFile(old_path.c_str(), new_path.c_str());
}

bool WinMoveFile(std::string old_path, std::string new_path) {
  if (WinMoveFileInternal(DoPathReplace(old_path), DoPathReplace(new_path))) {
    return true;
  }
  if (GetLastError() != ERROR_ACCESS_DENIED) {
    return false;
  }
  /* Try turning off the read-only bit on the file we're overwriting. */
  SetFileAttributes(DoPathReplace(new_path).c_str(), FILE_ATTRIBUTE_NORMAL);

  return WinMoveFileInternal(DoPathReplace(old_path), DoPathReplace(new_path));
}
#endif

/* mkdir -p.  Doesn't fail if Path already exists and is a directory. */
bool CreateDirectories(std::string Path) {
  namespace fs = std::filesystem;
  const fs::path path = fs::u8path(Path);
  std::error_code error;
  fs::create_directories(path, error);
  if (!error && fs::is_directory(path, error)) {
    return true;
  }

  if (!error) {
    error = std::make_error_code(std::errc::not_a_directory);
  }
  WARN(ssprintf(
      "Couldn't create %s: %s", Path.c_str(), error.message().c_str()));
  return false;
}

DirectFilenameDB::DirectFilenameDB(std::string root) {
  expire_seconds_ = 30;
  SetRoot(root);
}

void DirectFilenameDB::SetRoot(std::string root) {
  root_ = root;

  // "\abcd\" -> "/abcd/":
  Replace(root_, "\\", "/");

  // "/abcd/" -> "/abcd":
  if (Right(root_, 1) == "/") {
    root_.erase(root_.size() - 1, 1);
  }
}

void DirectFilenameDB::CacheFile(const std::string& path) {
  CHECKPOINT_M(root_ + path);
  std::string dir = Dirname(path);
  FileSet* file_set = GetFileSet(dir, false);
  if (file_set == nullptr) {
    // This directory isn't cached so do nothing.
    mutex_.Unlock();  // Locked by GetFileSet()
    return;
  }
  while (!file_set->filled_) {
    mutex_.Wait();
  }

  File f(Basename(path));
  std::error_code error;
  if (!GetFileMetadata(filesystem::u8path(root_ + path), f, error)) {
    if (error != std::errc::no_such_file_or_directory) {
      // Warn in this case since this is unexpected (maybe due to some actual
      // filesystem issues like perms/long paths/etc).
      // ENOENT is expected in some cases (like when we remove the file
      // intentionally on Ctrl+Shift+R reloads/using the tempfile + rename
      // flow, etc) so we don't want to log that as a warning.
      WARN(ssprintf(
          "Couldn't stat '%s' while caching file metadata: %s", path.c_str(),
          error.message().c_str()));
    }
    // Remove any old cached records and return early so we con't insert
    // any bad metadata for a file that doesn't exist.
    file_set->files_.erase(f);
    mutex_.Unlock();  // Locked by GetFileSet()
    return;
  }

  file_set->files_.insert(f);
  mutex_.Unlock();  // Locked by GetFileSet()
}

void DirectFilenameDB::PopulateFileSet(
    FileSet& fs, const std::string& raw_path) {
  std::string path = raw_path;

  // Resolve path cases (path/Path -> PATH/path).
  ResolvePath(path);

  fs.age_.GetDeltaTime();  // reset
  fs.files_.clear();

  const filesystem::path directory = filesystem::u8path(root_ + path);
  std::error_code iterationError;
  filesystem::directory_iterator entry(directory, iterationError);
  if (iterationError) {
    return;
  }

  const filesystem::directory_iterator end;
  while (entry != end) {
    const filesystem::directory_entry current = *entry;
    std::error_code statusError;
    File file(current.path().filename().u8string());
    if (!GetFileMetadata(current.path(), file, statusError)) {
      std::error_code linkError;
      if (!(current.is_symlink(linkError) && !linkError)) {
        WARN(ssprintf(
            "Got file '%s' in '%s' from list, but can't stat: %s",
            current.path().u8string().c_str(), path.c_str(),
            statusError.message().c_str()));
      }
    } else {
      fs.files_.insert(file);
    }

    entry.increment(iterationError);
    if (iterationError) {
      WARN(ssprintf(
          "Couldn't continue listing '%s': %s", directory.u8string().c_str(),
          iterationError.message().c_str()));
      break;
    }
  }

  /*
   * Check for any ".ignore" markers.  If a marker exists, hide the marker and
   * its corresponding file. For example, if "file.xml.ignore" exists, hide both
   * it and "file.xml" by removing them from the file set. Ignore markers are
   * used for convenience during build staging and are not used in
   * performance-critical situations.  To avoid incurring some of the overheard
   * due to ignore markers, delete the file instead instead of using an ignore
   * marker.
   */
  static const std::string kIgnoreMarkerBeginning = "ignore-";

  std::vector<std::string> files_to_remove;
  for (std::set<File>::iterator iter =
           fs.files_.lower_bound(kIgnoreMarkerBeginning);
       iter != fs.files_.end(); ++iter) {
    if (!BeginsWith(iter->lname_, kIgnoreMarkerBeginning)) {
      break;
    }
    std::string file_l_name_to_ignore = Right(
        iter->lname_, iter->lname_.length() - kIgnoreMarkerBeginning.length());
    files_to_remove.push_back(iter->name_);
    files_to_remove.push_back(file_l_name_to_ignore);
  }

  for (const std::string& iter : files_to_remove) {
    // Erase the file corresponding to the ignore marker
    File file_to_delete;
    file_to_delete.SetName(iter);
    std::set<File>::iterator iter2 = fs.files_.find(file_to_delete);
    if (iter2 != fs.files_.end()) {
      fs.files_.erase(iter2);
    }
  }
}

/*
 * Copyright (c) 2003-2005 Glenn Maynard, Chris Danford, Renaud Lepage
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, provided that the above
 * copyright notice(s) and this permission notice appear in all copies of
 * the Software and that both the above copyright notice(s) and this
 * permission notice appear in supporting documentation.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
 * THIRD PARTY RIGHTS. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS
 * INCLUDED IN THIS NOTICE BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT
 * OR CONSEQUENTIAL DAMAGES, OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
 * OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */
