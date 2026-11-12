#include "ScreenNetworkPermission.h"

#include <mbedtls/pkcs5.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <vector>

#include "ActorUtil.h"
#include "CryptManager.h"
#include "InputEventPlus.h"
#include "NetworkManager.h"
#include "Preference.h"
#include "PrefsManager.h"
#include "RageInputDevice.h"
#include "RageTimer.h"
#include "RageUtil.h"
#include "ScreenManager.h"
#include "ThemeManager.h"
#include "global.h"

namespace {
/* Do not expose the password verifier through PREFSMAN:GetPreference. */
class PinPreference : public Preference<std::string> {
 public:
  PinPreference()
      : Preference<std::string>(
            "OperatorPinHash", "", nullptr, PreferenceType::Immutable) {}
  void PushValue(lua_State* L) const override { lua_pushnil(L); }
};

PinPreference pinHash;
int failedAttempts = 0;
double nextAttempt = 0;
constexpr int pinLength = 6;
constexpr int iterations = 600000;

bool IsValid(const std::string& pin) {
  return pin.size() == pinLength &&
         pin.find_first_not_of("0123456789") == std::string::npos;
}

std::string Hash(const std::string& pin, const std::string& salt) {
  unsigned char output[32];
  if (mbedtls_pkcs5_pbkdf2_hmac_ext(
          MBEDTLS_MD_SHA256, reinterpret_cast<const unsigned char*>(pin.data()),
          pin.size(), reinterpret_cast<const unsigned char*>(salt.data()),
          salt.size(), static_cast<unsigned int>(iterations),
          static_cast<std::uint32_t>(sizeof(output)), output) != 0) {
    return "";
  }
  return BinaryToHex(output, sizeof(output));
}

namespace OperatorPin {
bool IsConfigured() { return !pinHash.Get().empty(); }

bool CanAttempt() { return RageTimer::GetTimeSinceStart() >= nextAttempt; }

bool Check(const std::string& pin) {
  if (!CanAttempt()) {
    return false;
  }
  std::vector<std::string> parts;
  split(pinHash.Get(), ":", parts);
  bool matches = false;
  if (IsValid(pin) && parts.size() == 4 && parts[0] == "pbkdf2-sha256" &&
      parts[1] == std::to_string(iterations) && parts[2].size() == 32 &&
      parts[3].size() == 64) {
    const std::string actual = Hash(pin, parts[2]);
    if (actual.size() == parts[3].size()) {
      unsigned int difference = 0;
      for (size_t i = 0; i < actual.size(); ++i) {
        difference |= static_cast<unsigned char>(actual[i]) ^
                      static_cast<unsigned char>(parts[3][i]);
      }
      matches = difference == 0;
    }
  }
  if (matches) {
    failedAttempts = 0;
    nextAttempt = 0;
  } else {
    failedAttempts = std::min(failedAttempts + 1, 5);
    nextAttempt = RageTimer::GetTimeSinceStart() + (1 << failedAttempts);
  }
  return matches;
}

bool Set(const std::string& pin) {
  if (!IsValid(pin)) {
    return false;
  }
  unsigned char random[16];
  CryptManager::GetRandomBytes(random, sizeof(random));
  const std::string salt = BinaryToHex(random, sizeof(random));
  const std::string hash = Hash(pin, salt);
  if (hash.empty()) {
    return false;
  }
  pinHash.Set(
      "pbkdf2-sha256:" + std::to_string(iterations) + ":" + salt + ":" + hash);
  PREFSMAN->SavePrefsToDisk();
  failedAttempts = 0;
  nextAttempt = 0;
  return true;
}
}  // namespace OperatorPin
}  // namespace

REGISTER_SCREEN_CLASS(ScreenNetworkPermission);

void ScreenNetworkPermission::Init() {
  ScreenWithMenuElements::Init();
  const char* names[] = {"Title", "Status", "Hosts", "Actions", "Pin"};
  BitmapText* texts[] = {&m_Title, &m_Status, &m_Hosts, &m_Actions, &m_Pin};
  for (int i = 0; i < 5; ++i) {
    texts[i]->LoadFromFont(THEME->GetPathF(m_sName, "answer"));
    texts[i]->SetName(names[i]);
    ActorUtil::LoadAllCommandsAndSetXY(*texts[i], m_sName);
    texts[i]->PlayCommand("On");
    AddChild(texts[i]);
  }
  m_Keypad.SetName("Keypad");
  ActorUtil::LoadAllCommandsAndSetXY(m_Keypad, m_sName);
  m_Keypad.PlayCommand("On");
  AddChild(&m_Keypad);
  const float spacingX = THEME->GetMetricF(m_sName, "KeySpacingX");
  const float spacingY = THEME->GetMetricF(m_sName, "KeySpacingY");
  for (int i = 0; i < 12; ++i) {
    m_Keys[i].LoadFromFont(THEME->GetPathF(m_sName, "answer"));
    m_Keys[i].SetName("Key");
    ActorUtil::LoadAllCommands(m_Keys[i], m_sName);
    m_Keys[i].PlayCommand("On");
    m_Keys[i].SetXY((i % 3 - 1) * spacingX, (i / 3) * spacingY);
    m_Keypad.AddChild(&m_Keys[i]);
  }
}

void ScreenNetworkPermission::BeginScreen() {
  ScreenWithMenuElements::BeginScreen();
  m_bAuthenticated = false;
  ShowPin(OperatorPin::IsConfigured() ? State::EnterPin : State::CreatePin);
}

void ScreenNetworkPermission::EndScreen() {
  m_bAuthenticated = false;
  m_sPin.clear();
  m_sNewPin.clear();
  ScreenWithMenuElements::EndScreen();
}

void ScreenNetworkPermission::ShowPin(State state) {
  m_State = state;
  m_sPin.clear();
  m_iKey = 0;
  const char* question = state == State::EnterPin    ? "EnterPin"
                         : state == State::CreatePin ? "CreatePin"
                                                     : "ConfirmPin";
  m_Title.SetText(THEME->GetString(m_sName, question));
  m_Status.SetText(THEME->GetString(m_sName, "PinInstructions"));
  RefreshDisplay();
}

void ScreenNetworkPermission::SubmitPin() {
  if (m_sPin.size() != 6) {
    m_Status.SetText(THEME->GetString(m_sName, "PinLength"));
    return;
  }
  if (m_State == State::CreatePin) {
    m_sNewPin = m_sPin;
    ShowPin(State::ConfirmPin);
    return;
  }
  if (m_State == State::ConfirmPin) {
    if (m_sPin != m_sNewPin) {
      m_sNewPin.clear();
      ShowPin(State::CreatePin);
      m_Status.SetText(THEME->GetString(m_sName, "PinMismatch"));
      return;
    }
    if (!OperatorPin::Set(m_sPin)) {
      m_Status.SetText(THEME->GetString(m_sName, "PinSaveFailed"));
      return;
    }
  } else if (m_State == State::EnterPin) {
    if (!OperatorPin::CanAttempt()) {
      m_Status.SetText(THEME->GetString(m_sName, "TryAgain"));
      return;
    }
    if (!OperatorPin::Check(m_sPin)) {
      m_sPin.clear();
      m_Status.SetText(THEME->GetString(m_sName, "IncorrectPin"));
      RefreshDisplay();
      return;
    }
  } else {
    return;
  }
  m_sPin.clear();
  m_sNewPin.clear();
  m_bAuthenticated = true;
  m_State = State::Manage;
  m_Title.SetText(THEME->GetString(m_sName, "Title"));
  RefreshHosts();
}

void ScreenNetworkPermission::RefreshHosts() {
  if (!m_bAuthenticated) {
    return;
  }
  std::set<std::string> hosts = NETWORK->blockedHosts;
  hosts.insert(
      NETWORK->sessionAllowedHosts.begin(), NETWORK->sessionAllowedHosts.end());
  std::vector<std::string> saved;
  split(NETWORK->httpAllowHosts.Get(), ",", saved);
  for (std::string host : saved) {
    MakeLower(host);
    if (!host.empty()) {
      hosts.insert(host);
    }
  }
  m_vHosts.assign(hosts.begin(), hosts.end());
  m_iRow = std::clamp(m_iRow, 0, static_cast<int>(m_vHosts.size()) + 2);
  m_Status.SetText(THEME->GetString(
      m_sName,
      NETWORK->httpEnabled.Get() ? "Instructions" : "NetworkDisabled"));
  RefreshDisplay();
}

void ScreenNetworkPermission::RefreshDisplay() {
  const bool pin = m_State != State::Manage;
  if (m_sprUnderlay.IsLoaded()) {
    m_sprUnderlay->PlayCommand(pin ? "PinEntry" : "Manage");
  }
  m_Pin.SetVisible(pin);
  m_Keypad.SetVisible(pin);
  m_Hosts.SetVisible(!pin);
  m_Actions.SetVisible(!pin);
  if (pin) {
    m_Pin.SetText(std::string(m_sPin.size(), '*'));
    for (int i = 0; i < 12; ++i) {
      std::string label = i < 9     ? std::to_string(i + 1)
                          : i == 9  ? THEME->GetString(m_sName, "Erase")
                          : i == 10 ? "0"
                                    : THEME->GetString(m_sName, "Done");
      m_Keys[i].SetText(i == m_iKey ? "[" + label + "]" : label);
      m_Keys[i].PlayCommand(i == m_iKey ? "GainFocus" : "LoseFocus");
    }
    return;
  }
  if (!m_bAuthenticated) {
    return;
  }
  std::vector<std::string> saved;
  std::string allowed = NETWORK->httpAllowHosts.Get();
  MakeLower(allowed);
  split(allowed, ",", saved);
  std::vector<std::string> rows;
  for (const std::string& host : m_vHosts) {
    const char* status =
        std::find(saved.begin(), saved.end(), host) != saved.end()
            ? "AllowedAlways"
        : NETWORK->sessionAllowedHosts.count(host) != 0 ? "AllowedSession"
                                                        : "Blocked";
    rows.push_back(host + " (" + THEME->GetString(m_sName, status) + ")");
  }
  rows.push_back(THEME->GetString(m_sName, "ChangePin"));
  rows.push_back(THEME->GetString(m_sName, "ClearBlocked"));
  rows.push_back(THEME->GetString(m_sName, "Back"));
  const int first =
      std::clamp(m_iRow - 4, 0, std::max(0, static_cast<int>(rows.size()) - 9));
  std::string display;
  for (int i = first; i < std::min(first + 9, static_cast<int>(rows.size()));
       ++i) {
    display += (i == m_iRow ? "> " : "  ") + rows[i] + "\n";
  }
  m_Hosts.SetText(display);
  std::string actions;
  if (m_iRow < static_cast<int>(m_vHosts.size())) {
    const char* labels[] = {"AllowSession", "AlwaysAllow", "Revoke"};
    for (int i = 0; i < 3; ++i) {
      std::string label = THEME->GetString(m_sName, labels[i]);
      actions += (i == m_iAction ? "[" + label + "]" : label) + "   ";
    }
  }
  m_Actions.SetText(actions);
}

void ScreenNetworkPermission::Move(int direction) {
  if (m_State == State::Manage) {
    m_iRow = std::clamp(
        m_iRow + direction, 0, static_cast<int>(m_vHosts.size()) + 2);
  } else {
    m_iKey = (m_iKey + direction + 12) % 12;
  }
  RefreshDisplay();
}

void ScreenNetworkPermission::Select() {
  if (m_State != State::Manage) {
    if (m_iKey == 11) {
      SubmitPin();
    } else if (m_iKey == 9) {
      if (!m_sPin.empty()) {
        m_sPin.pop_back();
      }
    } else if (m_sPin.size() < 6) {
      m_sPin += m_iKey == 10 ? '0' : static_cast<char>('1' + m_iKey);
      if (m_sPin.size() == 6) {
        m_iKey = 11;
      }
    }
    RefreshDisplay();
    return;
  }
  if (!m_bAuthenticated) {
    return;
  }
  const int hosts = static_cast<int>(m_vHosts.size());
  if (m_iRow < hosts) {
    const std::string host = m_vHosts[m_iRow];
    if (m_iAction == 2) {
      NETWORK->RevokePermission(host);
    } else {
      NETWORK->GrantPermission(host, m_iAction == 1);
    }
    RefreshHosts();
  } else if (m_iRow == hosts) {
    ShowPin(State::CreatePin);
  } else if (m_iRow == hosts + 1) {
    NETWORK->blockedHosts.clear();
    RefreshHosts();
  } else {
    m_bAuthenticated = false;
    StartTransitioningScreen(SM_GoToNextScreen);
  }
}

bool ScreenNetworkPermission::Input(const InputEventPlus& input) {
  if (IsTransitioning() || m_fLockInputSecs > 0 ||
      input.type != IET_FIRST_PRESS) {
    return true;
  }
  if (input.DeviceI.device == DEVICE_KEYBOARD) {
    const DeviceButton key = input.DeviceI.button;
    if (m_State != State::Manage) {
      int digit = -1;
      if (key >= KEY_C0 && key <= KEY_C9) {
        digit = key - KEY_C0;
      } else if (key >= KEY_KP_C0 && key <= KEY_KP_C9) {
        digit = key - KEY_KP_C0;
      }
      if (digit >= 0) {
        if (m_sPin.size() < 6) {
          m_sPin += static_cast<char>('0' + digit);
          if (m_sPin.size() == 6) {
            m_iKey = 11;
          }
        }
        RefreshDisplay();
        return true;
      }
      if (key == KEY_BACK) {
        if (!m_sPin.empty()) {
          m_sPin.pop_back();
        }
        RefreshDisplay();
        return true;
      }
      if (key == KEY_ENTER || key == KEY_KP_ENTER) {
        Select();
        return true;
      }
    }
    switch (key) {
      case KEY_UP:
        return MenuUp(input);
      case KEY_DOWN:
        return MenuDown(input);
      case KEY_LEFT:
        return MenuLeft(input);
      case KEY_RIGHT:
        return MenuRight(input);
      case KEY_ENTER:
      case KEY_KP_ENTER:
        return MenuStart(input);
      case KEY_ESC:
        return MenuBack(input);
      default:
        break;
    }
  }
  switch (input.MenuI) {
    case GAME_BUTTON_MENUUP:
      return MenuUp(input);
    case GAME_BUTTON_MENUDOWN:
      return MenuDown(input);
    case GAME_BUTTON_MENULEFT:
      return MenuLeft(input);
    case GAME_BUTTON_MENURIGHT:
      return MenuRight(input);
    case GAME_BUTTON_START:
      return MenuStart(input);
    case GAME_BUTTON_BACK:
      return MenuBack(input);
    default:
      return true;
  }
}

bool ScreenNetworkPermission::MenuUp(const InputEventPlus& input) {
  Move(m_State == State::Manage ? -1 : -3);
  return true;
}

bool ScreenNetworkPermission::MenuDown(const InputEventPlus& input) {
  Move(m_State == State::Manage ? 1 : 3);
  return true;
}

bool ScreenNetworkPermission::MenuLeft(const InputEventPlus& input) {
  if (m_State == State::Manage) {
    m_iAction = (m_iAction + 2) % 3;
    RefreshDisplay();
  } else {
    Move(-1);
  }
  return true;
}

bool ScreenNetworkPermission::MenuRight(const InputEventPlus& input) {
  if (m_State == State::Manage) {
    m_iAction = (m_iAction + 1) % 3;
    RefreshDisplay();
  } else {
    Move(1);
  }
  return true;
}

bool ScreenNetworkPermission::MenuStart(const InputEventPlus& input) {
  Select();
  return true;
}

bool ScreenNetworkPermission::MenuBack(const InputEventPlus& input) {
  if (m_State != State::Manage && m_bAuthenticated) {
    m_sPin.clear();
    m_sNewPin.clear();
    m_State = State::Manage;
    m_Title.SetText(THEME->GetString(m_sName, "Title"));
    RefreshHosts();
  } else {
    m_bAuthenticated = false;
    Cancel(SM_GoToPrevScreen);
  }
  return true;
}
