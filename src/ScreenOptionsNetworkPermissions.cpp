#include "ScreenOptionsNetworkPermissions.h"

#include <algorithm>
#include <set>

#include "Command.h"
#include "GameState.h"
#include "NetworkManager.h"
#include "OptionRowHandler.h"
#include "RageInputDevice.h"
#include "RageUtil.h"
#include "ScreenDimensions.h"
#include "ScreenManager.h"
#include "ScreenMiniMenu.h"
#include "ScreenNetworkPermission.h"
#include "ThemeManager.h"
#include "global.h"

AutoScreenMessage(SM_BackFromNetworkHostActions);

namespace {
MenuDef hostMenu("ScreenMiniMenuNetworkPermission");
}

REGISTER_SCREEN_CLASS(ScreenOptionsNetworkPermissions);

void ScreenOptionsNetworkPermissions::Init() {
  ScreenOptions::Init();
  SetNavigation(NAV_THREE_KEY_MENU);
  SetInputMode(INPUTMODE_SHARE_CURSOR);
}

bool ScreenOptionsNetworkPermissions::IsAuthenticated() const {
  return m_pPermissionScreen != nullptr &&
         m_pPermissionScreen->m_bAuthenticated;
}

bool ScreenOptionsNetworkPermissions::Input(const InputEventPlus& input) {
  if (!IsAuthenticated()) {
    return true;
  }
  if (input.type == IET_FIRST_PRESS &&
      input.DeviceI == DeviceInput(DEVICE_KEYBOARD, KEY_ESC)) {
    return MenuBack(input);
  }
  return ScreenOptions::Input(input);
}

void ScreenOptionsNetworkPermissions::BeginScreen() {
  Screen* previous = nullptr;
  for (int i = 0; Screen* screen = SCREENMAN->GetScreen(i); ++i) {
    if (screen == this) {
      m_pPermissionScreen = dynamic_cast<ScreenNetworkPermission*>(previous);
      break;
    }
    previous = screen;
  }
  if (!IsAuthenticated()) {
    PostScreenMessage(SM_GoToPrevScreen, 0);
    return;
  }
  m_bChangePin = false;
  m_bHostMenuOpen = false;
  LoadHosts();
  ScreenOptions::BeginScreen();
}

void ScreenOptionsNetworkPermissions::LoadHosts() {
  std::set<std::string> hosts = NETWORK->blockedHosts;
  hosts.insert(
      NETWORK->sessionAllowedHosts.begin(), NETWORK->sessionAllowedHosts.end());
  std::vector<std::string> saved;
  std::string allowed = NETWORK->httpAllowHosts.Get();
  MakeLower(allowed);
  split(allowed, ",", saved);
  for (const std::string& host : saved) {
    if (!host.empty()) {
      hosts.insert(host);
    }
  }
  m_vHosts.assign(hosts.begin(), hosts.end());
  std::vector<OptionRowHandler*> handlers;
  for (const std::string& host : m_vHosts) {
    OptionRowHandler* handler =
        OptionRowHandlerUtil::Make(ParseCommands("gamecommand;name,dummy"));
    OptionRowDefinition& row = handler->m_Def;
    row.m_layoutType = LAYOUT_SHOW_ALL_IN_ROW;
    row.m_bAllowThemeTitle = false;
    row.m_bAllowThemeItems = false;
    row.m_sName = host;
    row.m_sExplanationName = "Network Permissions";
    const char* status =
        std::find(saved.begin(), saved.end(), host) != saved.end()
            ? "AllowedAlways"
        : NETWORK->sessionAllowedHosts.count(host) != 0 ? "AllowedSession"
                                                        : "Blocked";
    row.m_vsChoices.clear();
    row.m_vsChoices.push_back(
        THEME->GetString("ScreenNetworkPermission", status));
    handlers.push_back(handler);
  }
  const char* actions[] = {"ChangePin", "ClearBlocked", "Back"};
  for (const char* action : actions) {
    OptionRowHandler* handler =
        OptionRowHandlerUtil::Make(ParseCommands("gamecommand;name,dummy"));
    OptionRowDefinition& row = handler->m_Def;
    row.m_layoutType = LAYOUT_SHOW_ALL_IN_ROW;
    row.m_bAllowThemeTitle = false;
    row.m_bAllowThemeItems = false;
    row.m_sName = THEME->GetString("ScreenNetworkPermission", action);
    row.m_sExplanationName = "Network Permissions";
    row.m_vsChoices.clear();
    row.m_vsChoices.push_back("");
    handlers.push_back(handler);
  }
  InitMenu(handlers);
}

void ScreenOptionsNetworkPermissions::ProcessMenuStart(
    const InputEventPlus& input) {
  if (IsTransitioning() || !IsAuthenticated() || m_bHostMenuOpen) {
    return;
  }
  const int row = m_iCurrentRow[GAMESTATE->GetMasterPlayerNumber()];
  const int hosts = static_cast<int>(m_vHosts.size());
  if (row < 0) {
    return;
  }
  if (row < hosts) {
    m_sSelectedHost = m_vHosts[row];
    hostMenu.rows.clear();
    const char* actions[] = {"AllowSession", "AlwaysAllow", "Revoke"};
    for (int i = 0; i < 3; ++i) {
      const bool enabled =
          i == 2 || (NETWORK->httpEnabled.Get() &&
                     m_sSelectedHost.find('*') == std::string::npos);
      hostMenu.rows.push_back(MenuRowDef(
          i, THEME->GetString("ScreenNetworkPermission", actions[i]), enabled,
          EditMode_Home, false, false, 0, ""));
    }
    m_bHostMenuOpen = true;
    ScreenMiniMenu::MiniMenu(
        &hostMenu, SM_BackFromNetworkHostActions, SM_BackFromNetworkHostActions,
        SCREEN_CENTER_X, SCREEN_CENTER_Y);
  } else if (row == hosts) {
    m_bChangePin = true;
    Cancel(SM_GoToPrevScreen);
  } else if (row == hosts + 1) {
    NETWORK->blockedHosts.clear();
    LoadHosts();
    RestartOptions();
    MoveRowAbsolute(PLAYER_1, static_cast<int>(m_vHosts.size()) + 1);
  } else {
    Cancel(SM_GoToPrevScreen);
  }
}

void ScreenOptionsNetworkPermissions::HandleScreenMessage(
    const ScreenMessage SM) {
  if (SM == SM_GoToPrevScreen || SM == SM_GoToNextScreen) {
    if (SCREENMAN->IsStackedScreen(this)) {
      SCREENMAN->PopTopScreen(
          m_bChangePin ? SM_ChangeOperatorPin : SM_CloseNetworkPermissions);
    } else {
      SCREENMAN->SetNewScreen("ScreenOptionsService");
    }
    return;
  }
  if (SM == SM_BackFromNetworkHostActions) {
    if (!IsAuthenticated() || !m_bHostMenuOpen ||
        SCREENMAN->GetTopScreen() != this) {
      return;
    }
    m_bHostMenuOpen = false;
    if (!ScreenMiniMenu::s_bCancelled) {
      const int action = ScreenMiniMenu::s_iLastRowCode;
      if (action == 2) {
        NETWORK->RevokePermission(m_sSelectedHost);
      } else if (action == 0 || action == 1) {
        NETWORK->GrantPermission(m_sSelectedHost, action == 1);
      }
    }
    const std::string selected = m_sSelectedHost;
    m_sSelectedHost.clear();
    LoadHosts();
    RestartOptions();
    const std::vector<std::string>::const_iterator found =
        std::find(m_vHosts.begin(), m_vHosts.end(), selected);
    if (found != m_vHosts.end()) {
      MoveRowAbsolute(PLAYER_1, static_cast<int>(found - m_vHosts.begin()));
    }
    return;
  }
  ScreenOptions::HandleScreenMessage(SM);
}
