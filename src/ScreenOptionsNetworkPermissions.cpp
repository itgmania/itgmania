#include "ScreenOptionsNetworkPermissions.h"

#include <algorithm>
#include <set>

#include "Command.h"
#include "GameState.h"
#include "NetworkManager.h"
#include "OptionRowHandler.h"
#include "RageInputDevice.h"
#include "RageUtil.h"
#include "ScreenManager.h"
#include "ScreenNetworkPermission.h"
#include "ScreenPrompt.h"
#include "ThemeManager.h"
#include "global.h"

AutoScreenMessage(SM_BackFromNetworkHostActions);

namespace {
/* Reuse the prompt's native choices, cursor, and transitions. */
class ScreenNetworkHostAction : public ScreenPrompt {
 public:
  void BeginScreen() override {
    ScreenPrompt::BeginScreen();
    const char* labels[] = {"AllowSession", "AlwaysAllow", "Revoke"};
    for (int i = 0; i < NUM_PromptAnswer; ++i) {
      m_textAnswer[i].SetText(
          THEME->GetString("ScreenNetworkPermission", labels[i]));
    }
  }
  bool AllowCallbackInput() override { return false; }
  bool AllowOverlayInput() const override { return false; }
  bool Input(const InputEventPlus& input) override {
    if (IsTransitioning()) {
      return false;
    }
    if (input.type == IET_FIRST_PRESS &&
        input.DeviceI == DeviceInput(DEVICE_KEYBOARD, KEY_ESC)) {
      return MenuBack(input);
    }
    return ScreenPrompt::Input(input);
  }

 protected:
  bool MenuUp(const InputEventPlus& input) override {
    return ScreenPrompt::MenuLeft(input);
  }
  bool MenuDown(const InputEventPlus& input) override {
    return ScreenPrompt::MenuRight(input);
  }
  void End(bool cancelled) override {
    s_LastAnswer = m_Answer;
    s_bCancelledLast = cancelled;
    m_smSendOnPop = SM_BackFromNetworkHostActions;
    if (cancelled) {
      Cancel(SM_GoToNextScreen);
    } else {
      SCREENMAN->PlayStartSound();
      StartTransitioningScreen(SM_GoToNextScreen);
    }
  }
};
REGISTER_SCREEN_CLASS(ScreenNetworkHostAction);
}  // namespace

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

void ScreenOptionsNetworkPermissions::LoadHosts(bool restart) {
  std::set<std::string> hosts = NETWORK->blockedHosts;
  hosts.insert(
      NETWORK->registeredHosts.begin(), NETWORK->registeredHosts.end());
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
    const bool allowedAlways = std::any_of(
        saved.begin(), saved.end(), [&host](const std::string& allowedHost) {
          return NetworkManager::HostMatchesRule(host, allowedHost);
        });
    const bool allowedSession = std::any_of(
        NETWORK->sessionAllowedHosts.begin(),
        NETWORK->sessionAllowedHosts.end(),
        [&host](const std::string& allowedHost) {
          return NetworkManager::HostMatchesRule(host, allowedHost);
        });
    const char* status = allowedAlways    ? "AllowedAlways"
                         : allowedSession ? "AllowedSession"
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
  if (restart) {
    RestartOptions();
    /* InitMenu runs RowInitCommand, which can hide newly created rows. */
    for (OptionRow* row : m_pRows) {
      row->RunCommands(THEME->GetMetricA(m_sName, "RowOnCommand"));
    }
    m_frameContainer.SortByDrawOrder();
  }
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
    ScreenPrompt::SetPromptSettings(
        m_sSelectedHost, PROMPT_YES_NO_CANCEL, ANSWER_YES);
    m_bHostMenuOpen = true;
    SCREENMAN->AddNewScreenToTop("ScreenNetworkHostAction");
  } else if (row == hosts) {
    m_bChangePin = true;
    Cancel(SM_GoToPrevScreen);
  } else if (row == hosts + 1) {
    NETWORK->blockedHosts.clear();
    LoadHosts(true);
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
    if (!ScreenPrompt::s_bCancelledLast) {
      const int action = ScreenPrompt::s_LastAnswer;
      if (action == 2) {
        NETWORK->RevokePermission(m_sSelectedHost);
      } else if (action == 0 || action == 1) {
        NETWORK->GrantPermission(m_sSelectedHost, action == 1);
      }
    }
    const std::string selected = m_sSelectedHost;
    m_sSelectedHost.clear();
    LoadHosts(true);
    const std::vector<std::string>::const_iterator found =
        std::find(m_vHosts.begin(), m_vHosts.end(), selected);
    if (found != m_vHosts.end()) {
      MoveRowAbsolute(PLAYER_1, static_cast<int>(found - m_vHosts.begin()));
    }
    return;
  }
  ScreenOptions::HandleScreenMessage(SM);
}
