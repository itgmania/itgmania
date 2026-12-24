#include "ScreenOperatorPin.h"

#include "ActorUtil.h"
#include "InputEventPlus.h"
#include "OperatorPin.h"
#include "RageInputDevice.h"
#include "RageUtil.h"
#include "ScreenManager.h"
#include "ThemeManager.h"
#include "global.h"

REGISTER_SCREEN_CLASS(ScreenOperatorPin);

void ScreenOperatorPin::Init() {
  ScreenWithMenuElements::Init();
  const char* names[] = {"Title", "Status", "Pin"};
  BitmapText* texts[] = {&m_Title, &m_Status, &m_Pin};
  for (int i = 0; i < 3; ++i) {
    texts[i]->LoadFromFont(THEME->GetPathF(name_, "answer"));
    texts[i]->SetName(names[i]);
    ActorUtil::LoadAllCommandsAndSetXY(*texts[i], name_);
    texts[i]->PlayCommand("On");
    AddChild(texts[i]);
  }
  m_Keypad.SetName("Keypad");
  ActorUtil::LoadAllCommandsAndSetXY(m_Keypad, name_);
  m_Keypad.PlayCommand("On");
  AddChild(&m_Keypad);
  const float spacingX = THEME->GetMetricF(name_, "KeySpacingX");
  const float spacingY = THEME->GetMetricF(name_, "KeySpacingY");
  for (int i = 0; i < 12; ++i) {
    m_Keys[i].LoadFromFont(THEME->GetPathF(name_, "answer"));
    m_Keys[i].SetName("Key");
    ActorUtil::LoadAllCommands(m_Keys[i], name_);
    m_Keys[i].PlayCommand("On");
    m_Keys[i].SetXY((i % 3 - 1) * spacingX, (i / 3) * spacingY);
    m_Keypad.AddChild(&m_Keys[i]);
  }
}

void ScreenOperatorPin::BeginScreen() {
  m_bAuthenticated = false;
  SetVisible(true);
  ScreenWithMenuElements::BeginScreen();
  const bool changePin = THEME->GetMetricB(name_, "ChangePin");
  if (changePin && !SCREENMAN->IsOperatorAuthorized(this)) {
    Cancel(SM_GoToPrevScreen);
    return;
  }
  ShowPin(
      changePin || !OperatorPin::IsConfigured() ? State::CreatePin
                                                : State::EnterPin);
}

void ScreenOperatorPin::EndScreen() {
  m_bAuthenticated = false;
  m_sPin.clear();
  m_sNewPin.clear();
  ScreenWithMenuElements::EndScreen();
}

void ScreenOperatorPin::ShowPin(State state) {
  m_State = state;
  m_sPin.clear();
  m_iKey = 0;
  const char* question = state == State::EnterPin    ? "EnterPin"
                         : state == State::CreatePin ? "CreatePin"
                                                     : "ConfirmPin";
  m_Title.SetText(THEME->GetString(name_, question));
  m_Status.SetText(THEME->GetString(name_, "PinInstructions"));
  RefreshDisplay();
}

void ScreenOperatorPin::SubmitPin() {
  if (m_sPin.size() != 6) {
    m_Status.SetText(THEME->GetString(name_, "PinLength"));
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
      m_Status.SetText(THEME->GetString(name_, "PinMismatch"));
      return;
    }
    if (!OperatorPin::Set(m_sPin)) {
      m_Status.SetText(THEME->GetString(name_, "PinSaveFailed"));
      return;
    }
  } else if (m_State == State::EnterPin) {
    if (!OperatorPin::CanAttempt()) {
      m_Status.SetText(THEME->GetString(name_, "TryAgain"));
      return;
    }
    if (!OperatorPin::Check(m_sPin)) {
      m_sPin.clear();
      m_Status.SetText(THEME->GetString(name_, "IncorrectPin"));
      RefreshDisplay();
      return;
    }
  } else {
    return;
  }
  m_sPin.clear();
  m_sNewPin.clear();
  m_bAuthenticated = true;
  m_State = State::Complete;
  StartTransitioningScreen(SM_GoToNextScreen);
}

void ScreenOperatorPin::HandleScreenMessage(const ScreenMessage SM) {
  if (SM == SM_GoToNextScreen || SM == SM_GoToPrevScreen) {
    if (SCREENMAN->operator_pin_screen_.empty()) {
      /* A PIN-change screen is already protected by ScreenManager. */
      if (SM == SM_GoToNextScreen && !m_bAuthenticated) {
        return;
      }
      ScreenWithMenuElements::HandleScreenMessage(SM);
    } else {
      SCREENMAN->FinishOperatorPin(this, SM == SM_GoToNextScreen);
    }
    return;
  }
  ScreenWithMenuElements::HandleScreenMessage(SM);
}

void ScreenOperatorPin::RefreshDisplay() {
  if (spr_underlay_.IsLoaded()) {
    spr_underlay_->PlayCommand("PinEntry");
  }
  m_Pin.SetText(std::string(m_sPin.size(), '*'));
  for (int i = 0; i < 12; ++i) {
    std::string label = i < 9     ? std::to_string(i + 1)
                        : i == 9  ? THEME->GetString(name_, "Back")
                        : i == 10 ? "0"
                                  : THEME->GetString(name_, "Done");
    m_Keys[i].SetText(i == m_iKey ? "[" + label + "]" : label);
    m_Keys[i].PlayCommand(i == m_iKey ? "GainFocus" : "LoseFocus");
  }
}

void ScreenOperatorPin::Move(int direction) {
  m_iKey = (m_iKey + direction + 12) % 12;
  RefreshDisplay();
}

void ScreenOperatorPin::Select() {
  if (m_iKey == 11) {
    SubmitPin();
    return;
  }
  if (m_iKey == 9) {
    m_bAuthenticated = false;
    Cancel(SM_GoToPrevScreen);
    return;
  }
  if (m_sPin.size() < 6) {
    m_sPin += m_iKey == 10 ? '0' : static_cast<char>('1' + m_iKey);
    if (m_sPin.size() == 6) {
      m_iKey = 11;
    }
  }
  RefreshDisplay();
}

bool ScreenOperatorPin::Input(const InputEventPlus& input) {
  if (IsTransitioning() || lock_input_secs_ > 0 ||
      input.type_ != IET_FIRST_PRESS) {
    return true;
  }
  if (input.device_i_ == DeviceInput(DEVICE_KEYBOARD, KEY_ESC)) {
    return MenuBack(input);
  }
  // Honor game mappings before optional direct keyboard entry.
  switch (input.menu_i_) {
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
    case GAME_BUTTON_SELECT:
      if (m_State != State::Complete && !m_sPin.empty()) {
        m_sPin.pop_back();
        RefreshDisplay();
      }
      return true;
    default:
      break;
  }
  if (m_State != State::Complete &&
      input.device_i_.device_ == DEVICE_KEYBOARD) {
    const DeviceButton key = input.device_i_.button_;
    int digit = -1;
    if (key >= KEY_C0 && key <= KEY_C9) {
      digit = key - KEY_C0;
    } else if (key >= KEY_KP_C0 && key <= KEY_KP_C9) {
      digit = key - KEY_KP_C0;
    }
    if (digit >= 0 && m_sPin.size() < 6) {
      m_sPin += static_cast<char>('0' + digit);
      if (m_sPin.size() == 6) {
        m_iKey = 11;
      }
    } else if (key == KEY_BACK && !m_sPin.empty()) {
      m_sPin.pop_back();
    }
    RefreshDisplay();
  }
  return true;
}

bool ScreenOperatorPin::MenuUp(const InputEventPlus& input) {
  Move(-3);
  return true;
}

bool ScreenOperatorPin::MenuDown(const InputEventPlus& input) {
  Move(3);
  return true;
}

bool ScreenOperatorPin::MenuLeft(const InputEventPlus& input) {
  Move(-1);
  return true;
}

bool ScreenOperatorPin::MenuRight(const InputEventPlus& input) {
  Move(1);
  return true;
}

bool ScreenOperatorPin::MenuStart(const InputEventPlus& input) {
  Select();
  return true;
}

bool ScreenOperatorPin::MenuBack(const InputEventPlus& input) {
  m_bAuthenticated = false;
  m_sPin.clear();
  m_sNewPin.clear();
  Cancel(SM_GoToPrevScreen);
  return true;
}
