#include "ScreenOptionsMaster.h"

#include <algorithm>
#include <string>
#include <vector>

#include "Command.h"
#include "CommonMetrics.h"
#include "GameLoop.h"
#include "GameState.h"
#include "LuaManager.h"
#include "OptionRowHandler.h"
#include "PlayerNumber.h"
#include "PrefsManager.h"
#include "ProfileManager.h"
#include "RageLog.h"
#include "RageSoundManager.h"
#include "RageThreads.h"
#include "RageUtil.h"
#include "Screen.h"
#include "ScreenManager.h"
#include "ScreenMessage.h"
#include "ScreenOptions.h"
#include "ScreenOptionsMasterPrefs.h"
#include "SongManager.h"
#include "ThemeManager.h"
#include "global.h"

#define LINE_NAMES THEME->GetMetric(name_, "LineNames")
#define LINE(sLineName) \
  THEME->GetMetric(name_, ssprintf("Line%s", sLineName.c_str()))
#define FORCE_ALL_PLAYERS THEME->GetMetricB(name_, "ForceAllPlayers")
#define INPUT_MODE THEME->GetMetric(name_, "InputMode")
#define NAVIGATION_MODE THEME->GetMetric(name_, "NavigationMode")

REGISTER_SCREEN_CLASS(ScreenOptionsMaster);

void ScreenOptionsMaster::Init() {
  std::vector<std::string> line_names;
  split(LINE_NAMES, ",", line_names);
  if (line_names.empty()) {
    LuaHelpers::ReportScriptErrorFmt(
        "\"%s:LineNames\" is empty.", name_.c_str());
  }

  if (name_ == CommonMetrics::OPERATOR_MENU_SCREEN.GetValue() &&
      THEME->HasMetric(name_, "LineCheckForUpdates") &&
      !THEME->GetMetric(name_, "LineCheckForUpdates").empty() &&
      std::find(line_names.begin(), line_names.end(), "CheckForUpdates") ==
          line_names.end()) {
    line_names.push_back("CheckForUpdates");
  }

  if (FORCE_ALL_PLAYERS) {
    FOREACH_PlayerNumber(pn) GAMESTATE->JoinPlayer(pn);
  }

  if (NAVIGATION_MODE == "toggle") {
    SetNavigation(
        PREFSMAN->arcade_options_navigation_ ? NAV_TOGGLE_THREE_KEY
                                             : NAV_TOGGLE_FIVE_KEY);
  } else if (NAVIGATION_MODE == "menu") {
    SetNavigation(NAV_THREE_KEY_MENU);
  }

  SetInputMode(StringToInputMode(INPUT_MODE));

  // Call this after enabling players, if any.
  ScreenOptions::Init();

  std::vector<OptionRowHandler*> option_row_handlers;
  for (unsigned i = 0; i < line_names.size(); ++i) {
    std::string line_name = line_names[i];
    std::string row_commands = LINE(line_name);

    Commands cmds;
    ParseCommands(row_commands, cmds, false);

    OptionRowHandler* hand = OptionRowHandlerUtil::Make(cmds);
    if (hand == nullptr) {
      LuaHelpers::ReportScriptErrorFmt(
          "Invalid OptionRowHandler \"%s\" in \"%s:Line:%s\".",
          cmds.GetOriginalCommandString().c_str(), name_.c_str(),
          line_name.c_str());
    } else {
      option_row_handlers.push_back(hand);
    }
  }
  InitMenu(option_row_handlers);
}

void ScreenOptionsMaster::ImportOptions(
    int r, const std::vector<PlayerNumber>& vpns) {
  for (const PlayerNumber& pn : vpns) {
    ASSERT(GAMESTATE->IsHumanPlayer(pn));
  }
  OptionRow& row = *rows_[r];
  row.ImportOptions(vpns);
}

void ScreenOptionsMaster::ExportOptions(
    int r, const std::vector<PlayerNumber>& vpns) {
  CHECKPOINT_M(ssprintf("%i/%i", r, int(rows_.size())));

  OptionRow& row = *rows_[r];
  bool row_has_focus[NUM_PLAYERS];
  ZERO(row_has_focus);
  for (const PlayerNumber& p : vpns) {
    int cur_row = current_row_[p];
    row_has_focus[p] = cur_row == r;
  }
  change_mask_ |= row.ExportOptions(vpns, row_has_focus);
}

void ScreenOptionsMaster::HandleScreenMessage(const ScreenMessage sm) {
  if (sm == SM_ExportOptions) {
    // Override ScreenOptions's calling of ExportOptions
    change_mask_ = 0;

    CHECKPOINT_M("Starting the export handling.");

    std::vector<PlayerNumber> vpns;
    FOREACH_OptionsPlayer(p) vpns.push_back(p);
    for (unsigned r = 0; r < rows_.size(); r++) {  // foreach row
      ExportOptions(r, vpns);
    }

    if (change_mask_ & OPT_APPLY_PROFILES) {
      // If we're changing profile settings such as sort order, we need to
      // reload them
      PROFILEMAN->RefreshLocalProfilesFromDisk();
    }

    if (change_mask_ & OPT_APPLY_ASPECT_RATIO) {
      THEME->UpdateLuaGlobals();   // This needs to be done before resetting the
                                   // projection matrix below
      THEME->ReloadSubscribers();  // SCREEN_* has changed, so re-read all
                                   // subscribing ThemeMetrics
      SCREENMAN->ThemeChanged();   // recreate ScreenSystemLayer and SharedBGA
    }

    /* If the theme changes, we need to reset RageDisplay to apply the new
     * window title and icon. If the aspect ratio changes, we need to reset
     * RageDisplay so that the projection matrix is re-created using the new
     * screen dimensions. */
    if ((change_mask_ & OPT_APPLY_THEME) ||
        (change_mask_ & OPT_APPLY_GRAPHICS) ||
        (change_mask_ & OPT_APPLY_ASPECT_RATIO)) {
      /* If the resolution or aspect ratio changes, always reload the theme.
       * Otherwise, only reload it if it changed. */
      std::string new_theme = PREFSMAN->theme_.Get();
      GameLoop::ChangeTheme(new_theme);
    }

    if (change_mask_ & OPT_SAVE_PREFERENCES) {
      // Save preferences.
      LOG->Trace("ROW_CONFIG used; saving ...");
      PREFSMAN->SavePrefsToDisk();
    }

    if (change_mask_ & OPT_CHANGE_GAME) {
      GameLoop::ChangeGame(PREFSMAN->GetCurrentGame());
    }

    if (change_mask_ & OPT_APPLY_SOUND) {
      SOUNDMAN->SetMixVolume();
    }

    if (change_mask_ & OPT_APPLY_SONG) {
      SONGMAN->SetPreferences();
    }

    if (change_mask_ & OPT_RELOAD_SONGS) {
      SCREENMAN->GetTopScreen()->SetNextScreenName("ScreenReloadSongs");
      StartTransitioningScreen(SM_GoToNextScreen);
    }

    CHECKPOINT_M("Transferring to the next screen now.");
    this->HandleScreenMessage(SM_GoToNextScreen);
    return;
  } else {
    ScreenOptions::HandleScreenMessage(sm);
  }
}

/*
 * (c) 2003-2004 Glenn Maynard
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
