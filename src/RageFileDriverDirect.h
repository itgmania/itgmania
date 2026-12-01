#ifndef RAGE_FILE_DRIVER_DIRECT_H
#define RAGE_FILE_DRIVER_DIRECT_H

#include <cstddef>
#include <string>

#include "RageFile.h"
#include "RageFileBasic.h"
#include "RageFileDriver.h"

/** @brief File driver for accessing a regular filesystem. */
class RageFileDriverDirect : public RageFileDriver {
 public:
  RageFileDriverDirect(const std::string& root);

  RageFileBasic* Open(const std::string& path, int mode, int& error);
  bool Move(const std::string& old_path, const std::string& new_path);
  bool Remove(const std::string& path);
  bool Remount(const std::string& path);

 private:
  std::string root_;
};

class RageFileDriverDirectReadOnly : public RageFileDriverDirect {
 public:
  RageFileDriverDirectReadOnly(const std::string& root);
  RageFileBasic* Open(const std::string& path, int mode, int& error);
  bool Move(const std::string& old_path, const std::string& new_path);
  bool Remove(const std::string& path);
};

/** @brief This driver handles direct file access. */

class RageFileObjDirect : public RageFileObj {
 public:
  RageFileObjDirect(
      const std::string& path, int fd, int mode, int file_size = -1);
  virtual ~RageFileObjDirect();
  virtual int ReadInternal(void* buffer, size_t bytes);
  virtual int WriteInternal(const void* buffer, size_t bytes);
  virtual int FlushInternal();
  virtual int SeekInternal(int offset);
  virtual RageFileObjDirect* Copy() const;
  virtual std::string GetDisplayPath() const { return path_; }
  virtual int GetFileSize() const;
  virtual int GetFD();

 private:
  bool FinalFlush();

  int fd_;
  int mode_;
  int file_size_;
  std::string path_; /* for Copy */

  /*
   * When not streaming to disk, we write to a temporary file, and rename to the
   * real file on completion.  If any write, this is aborted.  When streaming to
   * disk, allow recovering from errors.
   */
  bool write_failed_;
  bool WriteFailed() const {
    return !(mode_ & RageFile::STREAMED) && write_failed_;
  }

  // unused
  RageFileObjDirect& operator=(const RageFileObjDirect& rhs);
  RageFileObjDirect(const RageFileObjDirect& rhs);
};

#endif

/*
 * Copyright (c) 2003-2004 Glenn Maynard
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
