#include "CommandLine.h"

#include "global.h"

// clang-format off
#include <windows.h>
#include <shellapi.h>
// clang-format on

#include <cstring>
#include <string>
#include <vector>

/* Use CommandLineToArgvW to parse the command line arguments. */
int GetWin32CmdLine(char**& argv) {
  LPWSTR* argv_w = nullptr;
  int argc = 0;
  argv_w = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv_w == nullptr) {
    argv = nullptr;
    return -1;
  }

  std::vector<std::string> args;
  for (int i = 0; i < argc; ++i) {
    int size_needed = WideCharToMultiByte(
        CP_UTF8, 0, argv_w[i], -1, nullptr, 0, nullptr, nullptr);
    if (size_needed == 0) {
      LocalFree(argv_w);
      argv = nullptr;
      return -1;
    }
    std::string arg(static_cast<size_t>(size_needed), '\0');
    if (WideCharToMultiByte(
            CP_UTF8, 0, argv_w[i], -1, &arg[0], size_needed, nullptr,
            nullptr) == 0) {
      LocalFree(argv_w);
      argv = nullptr;
      return -1;
    }
    arg.resize(static_cast<size_t>(size_needed) - 1);
    args.push_back(arg);
  }

  LocalFree(argv_w);

  const size_t array_size = args.size();
  char** buf_temp = new char*[array_size];

  for (size_t i = 0; i < array_size; ++i) {
    size_t len = args[i].size();
    buf_temp[i] = new char[len + 1];  // +1 for a NUL
    std::memcpy(buf_temp[i], args[i].data(), len);
    buf_temp[i][len] = '\0';
  }

  argv = buf_temp;
  return argc;
}

/*
 * (c) 2006 Chris Danford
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
