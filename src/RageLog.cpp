#include "RageLog.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "RageFile.h"
#include "RageThreads.h"
#include "RageTimer.h"
#include "RageUtil.h"
#include "global.h"

#if defined(_WIN32)
#include <windows.h>
#endif

RageLog* LOG;  // global and accessible from anywhere in the program

/*
 * We have a couple log types and a couple logs.
 *
 * Traces are for very verbose debug information.  Use them as much as you want.
 *
 * Warnings are for things that shouldn't happen, but can be dealt with.  (If
 * they can't be dealt with, use RageException::Throw, which will also send a
 * warning.)
 *
 * Info is for important bits of information.  These should be used selectively.
 * Try to keep Info text dense; lots of information is fine, but try to keep
 * it to a reasonable total length.
 *
 * log.txt receives all logs.  This file can get rather large.
 *
 * info.txt receives warnings and infos.  This file should be fairly small;
 * small enough to be mailed without having to be edited or zipped, and small
 * enough to be very easily read.
 */

/* Map data names to logged data.
 *
 * This lets us keep individual bits of changing information to be present
 * in crash logs.  For example, we want to know which file was being processed
 * if we crash during a texture load.  However, we don't want to log every
 * load, since there are a huge number, even for log.txt.  We only want to
 * know the current one, if any.
 *
 * So, when a texture begins loading, we do:
 * LOG->MapLog("TextureManager::Load", "Loading foo.png");
 * and when it finishes loading without crashing,
 * LOG->UnmapLog("TextureManager::Load");
 *
 * Each time a mapped log changes, we update a block of static text to be put
 * in info.txt, so we see "Loading foo.png".
 *
 * The identifier is never displayed, so we can use a simple local object to
 * map/unmap, using any mechanism to generate unique IDs. */
static std::map<std::string, std::string> log_maps;

#define LOG_PATH "/Logs/log.txt"
#define INFO_PATH "/Logs/info.txt"
#define USER_PATH "/Logs/userlog.txt"

static RageFile *file_log, *file_info, *file_user_log;

/* Mutex writes to the files.  Writing to files is not thread-aware, and this is
 * the only place we write to the same file from multiple threads. */
static RageMutex* mutex;

/* staticlog gets info.txt
 * crashlog gets log.txt */
enum {
  /* If this is set, the message will also be written to info.txt. (info and
     warnings) */
  WRITE_TO_INFO = 0x01,

  /* If this is set, the message will also be written to userlog.txt. (user
     warnings only) */
  WRITE_TO_USER_LOG = 0x02,

  /* Whether this line should be loud when written to log.txt (warnings). */
  WRITE_LOUD = 0x04
};

struct RageLog::LogWriter {
  static constexpr int FLUSH_INTERVAL_MS = 250;
  static constexpr int MAX_BATCH_BYTES = 256 * 1024;
  static constexpr float FLUSH_INTERVAL_SEC =
      (float)FLUSH_INTERVAL_MS / 1000.0f;

  enum LogFileMask {
    FileLog = 0x10,
    FileInfo = 0x20,
    FileUser = 0x40
  };

  enum LogCommandType {
    RAGELOG_WRITE_LINE,
    RAGELOG_ENABLE,
    RAGELOG_REQUEST_FLUSH,
    RAGELOG_FLUSH_AND_WAIT,
    RAGELOG_HALT
  };

  struct LogCommand {
    LogCommandType type;
    int fileMask;
    std::string line;
    uint64_t token;
    bool enable;
  };

  RageLog* owner_;
  RageThread thread_;
  RageEvent event_;
  std::deque<LogCommand> queue_;
  uint64_t next_token_;
  uint64_t completed_token_;
  bool want_flush_soon_;
  bool request_shutdown_;
  int enabled_mask_;

  LogWriter(RageLog* owner);
  static int StartThreadMain(void* p);
  void Start();
  void Stop();
  void EnqueueLine(int fileMask, const std::string& line);
  void RequestFlushSoon();
  void RequestFlushAndWait();
  void RequestSetEnabledAndWait(int fileMask, bool enable);

 private:
  uint64_t NextTokenLocked();
  void CompleteTokenLocked(uint64_t token);
  void WaitForTokenLocked(uint64_t token);
  static void AppendLine(std::string& out, const std::string& line);
  void FlushOpenFiles();
  void SetEnabledInternal(int fileMask, bool enable);
  int ThreadMain();
};

RageLog::RageLog()
    : log_to_disk_(false),
      info_to_disk_(false),
      user_log_to_disk_(false),
      flush_(false),
      show_log_output_(false),
      log_writer_(nullptr) {
  file_log = new RageFile;
  file_info = new RageFile;
  file_user_log = new RageFile;

  mutex = new RageMutex("Log");

  log_writer_ = new LogWriter(this);
  log_writer_->Start();
}

RageLog::~RageLog() {
  /* Add the mapped log data to info.txt. */
  const std::string additional_log = GetAdditionalLog();
  std::vector<std::string> additional_log_lines;
  split(additional_log, "\n", additional_log_lines);
  for (unsigned i = 0; i < additional_log_lines.size(); ++i) {
    Trim(additional_log_lines[i]);
    this->Info("%s", additional_log_lines[i].c_str());
  }

  Flush();
  if (log_writer_ != nullptr) {
    log_writer_->Stop();
    delete log_writer_;
    log_writer_ = nullptr;
  }

  SetShowLogOutput(false);
  file_log->Close();
  file_info->Close();
  file_user_log->Close();

  RageUtil::SafeDelete(mutex);
  RageUtil::SafeDelete(file_log);
  RageUtil::SafeDelete(file_info);
  RageUtil::SafeDelete(file_user_log);
}

void RageLog::SetLogToDisk(bool b) {
  if (log_to_disk_ == b) {
    return;
  }

  log_to_disk_ = b;

  if (log_writer_ != nullptr) {
    log_writer_->RequestSetEnabledAndWait(LogWriter::FileLog, b);
  }
}

void RageLog::SetInfoToDisk(bool b) {
  if (info_to_disk_ == b) {
    return;
  }

  info_to_disk_ = b;

  if (log_writer_ != nullptr) {
    log_writer_->RequestSetEnabledAndWait(LogWriter::FileInfo, b);
  }
}

void RageLog::SetUserLogToDisk(bool b) {
  if (user_log_to_disk_ == b) {
    return;
  }

  user_log_to_disk_ = b;

  if (log_writer_ != nullptr) {
    log_writer_->RequestSetEnabledAndWait(LogWriter::FileUser, b);
  }
}

void RageLog::SetFlushing(bool b) { flush_ = b; }

/* Enable or disable display of output to stdout, or a console window in
 * Windows. */
void RageLog::SetShowLogOutput(bool show) {
  if (show_log_output_ == show) {
    return;
  }

  show_log_output_ = show;

#if defined(_WIN32)
  if (show_log_output_) {
    // create a new console window and attach standard handles
    AllocConsole();
    SetConsoleOutputCP(CP_UTF8);
    freopen("CONOUT$", "wb", stdout);
    freopen("CONOUT$", "wb", stderr);
  } else {
    FreeConsole();
  }
#endif
}

void RageLog::Trace(const char* fmt, ...) {
  va_list va;
  va_start(va, fmt);
  std::string buff = vssprintf(fmt, va);
  va_end(va);

  Write(0, buff);
}

/* Use this for more important information; it'll always be included
 * in crash dumps. */
void RageLog::Info(const char* fmt, ...) {
  va_list va;
  va_start(va, fmt);
  std::string buff = vssprintf(fmt, va);
  va_end(va);

  Write(WRITE_TO_INFO, buff);
}

void RageLog::Warn(const char* fmt, ...) {
  va_list va;
  va_start(va, fmt);
  std::string buff = vssprintf(fmt, va);
  va_end(va);

  Write(WRITE_TO_INFO | WRITE_LOUD, buff);
}

void RageLog::UserLog(
    const std::string& type, const std::string& element, const char* fmt, ...) {
  va_list va;
  va_start(va, fmt);
  std::string buf = vssprintf(fmt, va);
  va_end(va);

  if (!type.empty()) {
    buf = ssprintf("%s \"%s\" %s", type.c_str(), element.c_str(), buf.c_str());
  }

  Write(WRITE_TO_USER_LOG, buf);
}

void RageLog::Write(int where, const std::string& line) {
  LockMut(*mutex);

  const char* const warning_separator =
      "/////////////////////////////////////////";
  std::vector<std::string> lines;
  split(line, "\n", lines, false);
  if (where & WRITE_LOUD) {
    if (log_writer_ != nullptr) {
      log_writer_->EnqueueLine(LogWriter::FileLog, warning_separator);
    }
    puts(warning_separator);
  }

  std::string timestamp =
      MicrosecondsToMMSSMsMsMs(RageTimer::GetTimeSinceStartMicroseconds()) +
      ": ";
  std::string warning;
  if (where & WRITE_LOUD) {
    warning = "WARNING: ";
  }

  for (unsigned i = 0; i < lines.size(); ++i) {
    std::string& str = lines[i];

    if (warning.size()) {
      str.insert(0, warning);
    }

    // NOTE: On Windows, m_bShowLogOutput determines whether we
    // will open a console window for log output.
    // But, on Linux/macOS, that preference won't open a new
    // console window. Instead it determines whether or not
    // info & trace logs are printed to stdout. This way,
    // we have a consistent logging behavior across platforms,
    // since typically in macOS or Linux, if one wants to see
    // the stdout output, they'll run the game from a terminal.
#ifdef _WIN32
    if (show_log_output_ || (where & WRITE_TO_INFO)) {
      puts(str.c_str());  // fputws( (const wchar_t *)str.c_str(), stdout );
    }
    if (where & WRITE_TO_INFO) {
      AddToInfo(str);
    }
#else
    if (where & WRITE_TO_INFO) {
      puts(str.c_str());
      AddToInfo(str);
    }
#endif

    if (log_to_disk_ && (where & WRITE_TO_INFO) && file_info->IsOpen()) {
      file_info->PutLine(str);
    }
    if (user_log_to_disk_ && (where & WRITE_TO_USER_LOG) &&
        file_user_log->IsOpen()) {
      file_user_log->PutLine(str);
    }

    /* Add a timestamp to log.txt and RecentLogs, but not the rest of info.txt
     * and stdout. */
    str.insert(0, timestamp);

    if (log_writer_ != nullptr) {
      if (log_to_disk_) {
        log_writer_->EnqueueLine(LogWriter::FileLog, str);
      }
    }

    AddToRecentLogs(str);
  }

  if (where & WRITE_LOUD) {
    if (log_writer_ != nullptr) {
      log_writer_->EnqueueLine(LogWriter::FileLog, warning_separator);
    }
    puts(warning_separator);
  }
  if (flush_ || (where & WRITE_TO_INFO)) {
    // Hint the writer to flush sooner for info/warn so users see important
    // lines on disk quickly without forcing a synchronous flush.
    if (log_writer_ != nullptr) {
      if (where & WRITE_TO_INFO) {
        log_writer_->RequestFlushSoon();
      }
    }
    if (flush_) {
      Flush();
    }
  }
}

void RageLog::Flush() {
  if (log_writer_ != nullptr) {
    log_writer_->RequestFlushAndWait();
  }
}

const char* ragelog_thread_name = "RageLog";
RageLog::LogWriter::LogWriter(RageLog* owner)
    : owner_(owner),
      event_(ragelog_thread_name),
      next_token_(1),
      completed_token_(0),
      want_flush_soon_(false),
      request_shutdown_(false),
      enabled_mask_(0) {
  thread_.SetName(ragelog_thread_name);
}

int RageLog::LogWriter::StartThreadMain(void* p) {
  return static_cast<LogWriter*>(p)->ThreadMain();
}

void RageLog::LogWriter::Start() { thread_.Create(StartThreadMain, this); }

void RageLog::LogWriter::Stop() {
  RequestFlushAndWait();
  {
    event_.Lock();
    LogCommand cmd;
    cmd.type = RAGELOG_HALT;
    cmd.fileMask = 0;
    cmd.token = NextTokenLocked();
    cmd.enable = false;
    queue_.push_back(cmd);
    event_.Broadcast();
    WaitForTokenLocked(cmd.token);
    event_.Unlock();
  }
  thread_.Wait();
}

void RageLog::LogWriter::EnqueueLine(int fileMask, const std::string& line) {
  if (fileMask == 0) {
    return;
  }
  event_.Lock();
  LogCommand cmd;
  cmd.type = RAGELOG_WRITE_LINE;
  cmd.fileMask = fileMask;
  cmd.line = line;
  cmd.token = 0;
  cmd.enable = false;
  queue_.push_back(cmd);
  event_.Broadcast();
  event_.Unlock();
}

void RageLog::LogWriter::RequestFlushSoon() {
  event_.Lock();
  LogCommand cmd;
  cmd.type = RAGELOG_REQUEST_FLUSH;
  cmd.fileMask = 0;
  cmd.token = 0;
  cmd.enable = false;
  queue_.push_back(cmd);
  event_.Broadcast();
  event_.Unlock();
}

void RageLog::LogWriter::RequestFlushAndWait() {
  event_.Lock();
  LogCommand cmd;
  cmd.type = RAGELOG_FLUSH_AND_WAIT;
  cmd.fileMask = 0;
  cmd.token = NextTokenLocked();
  cmd.enable = false;
  queue_.push_back(cmd);
  event_.Broadcast();
  WaitForTokenLocked(cmd.token);
  event_.Unlock();
}

void RageLog::LogWriter::RequestSetEnabledAndWait(int fileMask, bool enable) {
  event_.Lock();
  LogCommand cmd;
  cmd.type = RAGELOG_ENABLE;
  cmd.fileMask = fileMask;
  cmd.token = NextTokenLocked();
  cmd.enable = enable;
  queue_.push_back(cmd);
  event_.Broadcast();
  WaitForTokenLocked(cmd.token);
  event_.Unlock();
}

uint64_t RageLog::LogWriter::NextTokenLocked() { return next_token_++; }

void RageLog::LogWriter::CompleteTokenLocked(uint64_t token) {
  if (token > completed_token_) {
    completed_token_ = token;
  }
  event_.Broadcast();
}

void RageLog::LogWriter::WaitForTokenLocked(uint64_t token) {
  while (completed_token_ < token) {
    event_.Wait();
  }
}

void RageLog::LogWriter::AppendLine(std::string& out, const std::string& line) {
  out.append(line);
  out.append("\n");
}

void RageLog::LogWriter::FlushOpenFiles() {
  if ((enabled_mask_ & FileLog) && file_log->IsOpen()) {
    file_log->Flush();
  }
  if ((enabled_mask_ & FileInfo) && file_info->IsOpen()) {
    file_info->Flush();
  }
  if ((enabled_mask_ & FileUser) && file_user_log->IsOpen()) {
    file_user_log->Flush();
  }
}

// Enable or disable writing for the specified file mask.
// When enabling, open files as needed.
// when disabling, flush and close to avoid losing buffered logs.
void RageLog::LogWriter::SetEnabledInternal(int fileMask, bool enable) {
  if (enable) {
    enabled_mask_ |= fileMask;
    if ((fileMask & FileLog) && !file_log->IsOpen()) {
      if (!file_log->Open(LOG_PATH, RageFile::WRITE | RageFile::STREAMED)) {
        fprintf(
            stderr, "Couldn't open %s: %s\n", LOG_PATH,
            file_log->GetError().c_str());
      }
    }
    if ((fileMask & FileInfo) && !file_info->IsOpen()) {
      if (!file_info->Open(INFO_PATH, RageFile::WRITE | RageFile::STREAMED)) {
        fprintf(
            stderr, "Couldn't open %s: %s\n", INFO_PATH,
            file_info->GetError().c_str());
      }
    }
    if ((fileMask & FileUser) && !file_user_log->IsOpen()) {
      if (!file_user_log->Open(
              USER_PATH, RageFile::WRITE | RageFile::STREAMED)) {
        fprintf(
            stderr, "Couldn't open %s: %s\n", USER_PATH,
            file_user_log->GetError().c_str());
      }
    }
  } else {
    // Drain to disk before closing to avoid dropping buffered logs.
    FlushOpenFiles();
    enabled_mask_ &= ~fileMask;
    if ((fileMask & FileLog) && file_log->IsOpen()) {
      file_log->Close();
    }
    if ((fileMask & FileInfo) && file_info->IsOpen()) {
      file_info->Close();
    }
    if ((fileMask & FileUser) && file_user_log->IsOpen()) {
      file_user_log->Close();
    }
  }
}

int RageLog::LogWriter::ThreadMain() {
  RageThreadRegister registerThread(ragelog_thread_name);

  bool wroteSinceFlush = false;
  RageTimer nextFlush;
  nextFlush.SetZero();

  while (true) {
    std::deque<LogCommand> local;
    bool timedOut = false;
    event_.Lock();
    while (true) {
      if (!queue_.empty()) {
        break;
      }
      if (request_shutdown_) {
        break;
      }

      if (wroteSinceFlush) {
        if (nextFlush.IsZero()) {
          nextFlush.Touch();
          nextFlush += FLUSH_INTERVAL_SEC;
        }
        if (!event_.Wait(&nextFlush)) {
          timedOut = true;
          break;
        }
      } else {
        event_.Wait();
      }
    }

    local.swap(queue_);
    event_.Unlock();

    if (request_shutdown_ && local.empty()) {
      break;
    }

    std::string logBuf, infoBuf, userBuf;
    int batchBytes = 0;
    uint64_t completeToken = 0;
    bool doFlushNow = timedOut;
    bool setNextFlush = false;

    for (LogWriter::LogCommand& cmd : local) {
      switch (cmd.type) {
        case RAGELOG_WRITE_LINE:
          if (cmd.fileMask & FileLog) {
            AppendLine(logBuf, cmd.line);
            batchBytes += cmd.line.size() + 1;
          }
          if (cmd.fileMask & FileInfo) {
            AppendLine(infoBuf, cmd.line);
            batchBytes += cmd.line.size() + 1;
          }
          if (cmd.fileMask & FileUser) {
            AppendLine(userBuf, cmd.line);
            batchBytes += cmd.line.size() + 1;
          }
          wroteSinceFlush = true;
          setNextFlush = true;
          break;
        case RAGELOG_ENABLE:
          SetEnabledInternal(cmd.fileMask, cmd.enable);
          completeToken = std::max<uint64_t>(completeToken, cmd.token);
          break;
        case RAGELOG_REQUEST_FLUSH:
          want_flush_soon_ = true;
          break;
        case RAGELOG_FLUSH_AND_WAIT:
          doFlushNow = true;
          completeToken = std::max<uint64_t>(completeToken, cmd.token);
          break;
        case RAGELOG_HALT:
          request_shutdown_ = true;
          doFlushNow = true;
          completeToken = std::max<uint64_t>(completeToken, cmd.token);
          break;
      }

      if (batchBytes >= MAX_BATCH_BYTES) {
        doFlushNow = true;
      }
    }

    if ((enabled_mask_ & FileLog) && file_log->IsOpen() && !logBuf.empty()) {
      file_log->Write(logBuf);
    }
    if ((enabled_mask_ & FileInfo) && file_info->IsOpen() &&
        !infoBuf.empty()) {
      file_info->Write(infoBuf);
    }
    if ((enabled_mask_ & FileUser) && file_user_log->IsOpen() &&
        !userBuf.empty()) {
      file_user_log->Write(userBuf);
    }

    if (want_flush_soon_) {
      doFlushNow = true;
      want_flush_soon_ = false;
    }

    if (doFlushNow && wroteSinceFlush) {
      FlushOpenFiles();
      wroteSinceFlush = false;
      nextFlush.SetZero();
    } else if (setNextFlush) {
      nextFlush.SetZero();
    }

    if (completeToken != 0) {
      event_.Lock();
      CompleteTokenLocked(completeToken);
      event_.Unlock();
    }
  }

  FlushOpenFiles();
  return 0;
}

#define NEWLINE "\n"

static char staticlog[1024 * 32] = "";
static unsigned staticlog_size = 0;
void RageLog::AddToInfo(const std::string& str) {
  static bool limit_reached = false;
  if (limit_reached) {
    return;
  }

  unsigned len = str.size() + strlen(NEWLINE);
  if (staticlog_size + len > sizeof(staticlog)) {
    const std::string txt(NEWLINE "Staticlog limit reached" NEWLINE);

    const unsigned int pos =
        std::min<unsigned int>(staticlog_size, sizeof(staticlog) - txt.size());
    memcpy(staticlog + pos, txt.data(), txt.size());
    limit_reached = true;
    return;
  }

  memcpy(staticlog + staticlog_size, str.data(), str.size());
  staticlog_size += str.size();
  memcpy(staticlog + staticlog_size, NEWLINE, strlen(NEWLINE));
  staticlog_size += strlen(NEWLINE);
}

const char* RageLog::GetInfo() {
  staticlog[sizeof(staticlog) - 1] = 0;
  return staticlog;
}

static const int kBacklogLines = 10;
static char backlog[kBacklogLines][1024];
static int backlog_start = 0, backlog_cnt = 0;
void RageLog::AddToRecentLogs(const std::string& str) {
  unsigned len = str.size();
  if (len > sizeof(backlog[backlog_start]) - 1) {
    len = sizeof(backlog[backlog_start]) - 1;
  }

  strncpy(backlog[backlog_start], str.c_str(), len);
  backlog[backlog_start][len] = 0;

  backlog_start++;
  if (backlog_start > backlog_cnt) {
    backlog_cnt = backlog_start;
  }
  backlog_start %= kBacklogLines;
}

const char* RageLog::GetRecentLog(int n) {
  if (n >= kBacklogLines || n >= backlog_cnt) {
    return nullptr;
  }

  if (backlog_cnt == kBacklogLines) {
    n += backlog_start;
    n %= kBacklogLines;
  }
  /* Make sure it's terminated: */
  backlog[n][sizeof(backlog[n]) - 1] = 0;

  return backlog[n];
}

static char additional_log_str[10240] = "";
static int additional_log_size = 0;

void RageLog::UpdateMappedLog() {
  std::string str;
  for (const auto& i : log_maps) {
    str += ssprintf("%s" NEWLINE, i.second.c_str());
  }

  additional_log_size = std::min(sizeof(additional_log_str), str.size() + 1);
  memcpy(additional_log_str, str.c_str(), additional_log_size);
  additional_log_str[sizeof(additional_log_str) - 1] = 0;
}

const char* RageLog::GetAdditionalLog() {
  int size = std::min(additional_log_size, (int)sizeof(additional_log_str) - 1);
  additional_log_str[size] = 0;
  return additional_log_str;
}

void RageLog::MapLog(const std::string& key, const char* fmt, ...) {
  LockMut(*mutex);
  std::string s;

  va_list va;
  va_start(va, fmt);
  s += vssprintf(fmt, va);
  va_end(va);

  log_maps[key] = s;
  UpdateMappedLog();
}

void RageLog::UnmapLog(const std::string& key) {
  LockMut(*mutex);
  log_maps.erase(key);
  UpdateMappedLog();
}

void ShowWarningOrTrace(
    const char* file, int line, const std::string& message, bool warning) {
  ShowWarningOrTrace(file, line, message.c_str(), warning);
}

void ShowWarningOrTrace(
    const char* file, int line, const char* message, bool warning) {
  /* Ignore everything up to and including the first "src/". */
  const char* temp = strstr(file, "src/");
  if (temp) {
    file = temp + 4;
  }

  void (RageLog::*method)(const char* fmt, ...) =
      warning ? &RageLog::Warn : &RageLog::Trace;

  if (LOG) {
    (LOG->*method)("%s:%i: %s", file, line, message);
  } else {
    fprintf(stderr, "%s:%i: %s\n", file, line, message);
  }
}

/*
 * Copyright (c) 2001-2004 Chris Danford, Glenn Maynard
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
