#include "CommandLineActions.h"

#include <cstdlib>
#include <string>
#include <vector>

#include "DateTime.h"
#include "LuaManager.h"
#include "Preference.h"
#include "ProductInfo.h"
#include "RageUtil.h"
#include "XmlFile.h"
#include "XmlFileUtil.h"
#include "arch/LoadingWindow/LoadingWindow.h"
#include "ver.h"

// only used for Version()
// clang-format off
#if defined(_WIN32)
#include <windows.h>
#include <conio.h>
#endif
// clang-format on

std::vector<CommandLineActions::CommandLineArgs> CommandLineActions::ToProcess;

static void LuaInformation() {
  XNode* node = LuaHelpers::GetLuaInformation();
  node->AppendAttr("xmlns", "http://www.stepmania.com");
  node->AppendAttr("xmlns:xsi", "http://www.w3.org/2001/XMLSchema-instance");
  node->AppendAttr("xsi:schemaLocation", "http://www.stepmania.com Lua.xsd");

  node->AppendChild("Version", std::string(PRODUCT_FAMILY) + product_version);
  node->AppendChild("Date", DateTime::GetNowDate().GetString());

  XmlFileUtil::SaveToFile(node, "Lua.xml", "Lua.xsl");

  delete node;
}

/**
 * @brief Print out version information.
 *
 * HACK: This function is primarily needed for Windows users.
 * macOS and Linux print out version information on the command line
 * regardless of any preferences (tested by shakesoda on Mac). -aj */
static void Version() {
#if defined(_WIN32)
  std::string product_id =
      ssprintf("%s", (std::string(PRODUCT_FAMILY) + product_version).c_str());
  std::string version = ssprintf(
      "build %s\nCompile Date: %s @ %s", ::sm_version_git_hash, version_date,
      version_time);

  bool has_console = GetConsoleWindow() != nullptr;
  bool allocated_console = false;
  if (!has_console) {
    has_console = AttachConsole(ATTACH_PARENT_PROCESS) != FALSE;
    if (!has_console) {
      allocated_console = AllocConsole() != FALSE;
      has_console = allocated_console;
    }
  }
  if (has_console && freopen("CONOUT$", "w", stdout) != nullptr) {
    fprintf(
        stdout, "Version Information:\n%s %s\n", product_id.c_str(),
        version.c_str());
    if (allocated_console) {
      fprintf(stdout, "Press any key to exit.\n");
      std::ignore = _getch();
    }
  }
  if (allocated_console) {
    FreeConsole();
  }
#endif  // WIN32
}

void CommandLineActions::Handle(LoadingWindow* lw) {
  CommandLineArgs args;
  for (int i = 0; i < g_argc; ++i) {
    args.argv_.push_back(g_argv[i]);
  }
  ToProcess.push_back(args);

  bool exit_after = false;
  if (GetCommandlineArgument("ExportLuaInformation")) {
    LuaInformation();
    exit_after = true;
  }
  if (GetCommandlineArgument("version")) {
    Version();
    exit_after = true;
  }
  if (exit_after) {
    exit(0);
  }
}

/*
 * (c) 2006 Chris Danford, Steve Checkoway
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
