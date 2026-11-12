#ifndef SCREEN_NETWORK_PERMISSION_H
#define SCREEN_NETWORK_PERMISSION_H

#include <string>
#include <vector>

#include "BitmapText.h"
#include "ScreenWithMenuElements.h"

/* Operator-only host management. Authentication lasts for this screen visit. */
class ScreenNetworkPermission : public ScreenWithMenuElements {
 public:
  void Init() override;
  void BeginScreen() override;
  void EndScreen() override;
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
  enum class State { EnterPin, CreatePin, ConfirmPin, Manage };
  void ShowPin(State state);
  void SubmitPin();
  void RefreshHosts();
  void RefreshDisplay();
  void Move(int direction);
  void Select();

  State m_State = State::EnterPin;
  bool m_bAuthenticated = false;
  std::string m_sPin;
  std::string m_sNewPin;
  std::vector<std::string> m_vHosts;
  int m_iRow = 0;
  int m_iAction = 0;
  int m_iKey = 0;
  BitmapText m_Title;
  BitmapText m_Status;
  BitmapText m_Hosts;
  BitmapText m_Actions;
  BitmapText m_Pin;
  ActorFrame m_Keypad;
  BitmapText m_Keys[12];
};

#endif
