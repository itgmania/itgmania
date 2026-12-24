#ifndef SCREEN_OPERATOR_PIN_H
#define SCREEN_OPERATOR_PIN_H

#include <string>

#include "BitmapText.h"
#include "ScreenWithMenuElements.h"

/* Engine-owned PIN entry for protected screens and PIN changes. */
class ScreenOperatorPin : public ScreenWithMenuElements {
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
  friend class ScreenManager;
  enum class State { EnterPin, CreatePin, ConfirmPin, Complete };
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
