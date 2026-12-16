#ifndef SCREEN_NETWORK_PERMISSION_H
#define SCREEN_NETWORK_PERMISSION_H

#include <string>

#include "BitmapText.h"
#include "ScreenWithMenuElements.h"

AutoScreenMessage(SM_ChangeOperatorPin);
AutoScreenMessage(SM_CloseNetworkPermissions);

/* Operator-only host management. Authentication lasts for this screen visit. */
class ScreenNetworkPermission : public ScreenWithMenuElements {
 public:
  void Init() override;
  void BeginScreen() override;
  void EndScreen() override;
  void HandleScreenMessage(const ScreenMessage SM) override;
  bool Input(const InputEventPlus& input) override;
  bool AllowCallbackInput() override { return false; }
  bool AllowOverlayInput() const override { return false; }

 protected:
  bool MenuUp(const InputEventPlus& input) override;
  bool MenuDown(const InputEventPlus& input) override;
  bool MenuLeft(const InputEventPlus& input) override;
  bool MenuRight(const InputEventPlus& input) override;
  bool MenuStart(const InputEventPlus& input) override;
  bool MenuBack(const InputEventPlus& input) override;

 private:
  friend class ScreenOptionsNetworkPermissions;
  enum class State { EnterPin, CreatePin, ConfirmPin, Manage };
  void ShowPin(State state);
  void SubmitPin();
  void RefreshDisplay();
  void Move(int direction);
  void Select();

  State m_State = State::EnterPin;
  bool m_bAuthenticated = false;
  std::string m_sPin;
  std::string m_sNewPin;
  int m_iKey = 0;
  BitmapText m_Title;
  BitmapText m_Status;
  BitmapText m_Pin;
  ActorFrame m_Keypad;
  BitmapText m_Keys[12];
};

#endif
