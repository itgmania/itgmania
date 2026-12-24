#ifndef SCREEN_H
#define SCREEN_H

#include <map>
#include <string>
#include <vector>

#include "ActorFrame.h"
#include "CodeSet.h"
#include "EnumHelper.h"
#include "InputQueue.h"
#include "LightsManager.h"
#include "LuaReference.h"
#include "ScreenMessage.h"
#include "ThemeMetric.h"

class InputEventPlus;
class Screen;
typedef Screen* (*CreateScreenFn)(const std::string& sClassName);
/**
 * @brief Allow registering the screen for easier access.
 *
 * Each Screen class should have a REGISTER_SCREEN_CLASS in its CPP file.
 */
struct RegisterScreenClass {
  RegisterScreenClass(const std::string& class_name, CreateScreenFn pfn);
};
#define REGISTER_SCREEN_CLASS(className)                       \
  static Screen* Create##className(const std::string& sName) { \
    LuaThreadVariable var("LoadingScreen", sName);             \
    Screen* pRet = new className;                              \
    pRet->SetName(sName);                                      \
    Screen::InitScreen(pRet);                                  \
    return pRet;                                               \
  }                                                            \
  static RegisterScreenClass register_##className(#className, Create##className)

/** @brief The different types of screens available. */
enum ScreenType {
  attract,   /**< The attract/demo mode, inviting players to play. */
  game_menu, /**< The menu screens, where options can be set before playing. */
  gameplay,  /**< The gameplay screen, where the actual game takes place. */
  system_menu, /**< The system/operator menu, where special options are set. */
  NUM_ScreenType, /**< The number of screen types. */
  ScreenType_Invalid
};
const std::string& ScreenTypeToString(ScreenType st);
LuaDeclareType(ScreenType);

/** @brief Class that holds a screen-full of Actors. */
class Screen : public ActorFrame {
 public:
  static void InitScreen(Screen* screen);

  virtual ~Screen();

  /**
   * @brief This is called immediately after construction,
   * to allow initializing after all derived classes exist.
   *
   * Don't call it directly; use InitScreen instead. */
  virtual void Init();

  /** @brief This is called immediately before the screen is used. */
  virtual void BeginScreen();

  /** @brief This is called when the screen is popped. */
  virtual void EndScreen();

  virtual void Update(float delta_time);
  virtual bool Input(const InputEventPlus& input);
  /* Credential entry can keep input out of overlay screens and Lua. */
  virtual bool AllowOverlayInput() const { return true; }
  virtual void HandleScreenMessage(const ScreenMessage sm);
  void SetLockInputSecs(float f) { lock_input_secs_ = f; }

  /**
   * @brief Put the specified message onto the screen for a specified time.
   * @param SM the message to put on the screen.
   * @param fDelay The length of time it stays up. */
  void PostScreenMessage(const ScreenMessage sm, float delay);
  /** @brief Clear the entire message queue. */
  void ClearMessageQueue();
  /**
   * @brief Clear the message queue of a specific ScreenMessage.
   * @param SM the specific ScreenMessage to get out of the Queue. */
  void ClearMessageQueue(const ScreenMessage sm);

  virtual ScreenType GetScreenType() const {
    return ALLOW_OPERATOR_MENU_BUTTON ? game_menu : system_menu;
  }
  bool AllowOperatorMenuButton() const { return ALLOW_OPERATOR_MENU_BUTTON; }
  /**
   * @brief Determine if we allow extra players to join in on this screen.
   * @return false, for players should never be able to join while in progress.
   */
  virtual bool AllowLateJoin() const { return false; }

  // Lua
  virtual void PushSelf(lua_State* L);

 protected:
  /** @brief Holds the messages sent to a Screen. */
  struct QueuedScreenMessage {
    /** @brief The message being held. */
    ScreenMessage sm_;
    /** @brief How long the message is up. */
    float delay_remaining_;
  };
  /** @brief The list of messages that are sent to a Screen. */
  std::vector<QueuedScreenMessage> queued_messages_;
  static bool SortMessagesByDelayRemaining(
      const QueuedScreenMessage& m1, const QueuedScreenMessage& m2);

  InputQueueCodeSet codes_;

  /** @brief Do we allow the operator menu button to be pressed here? */
  ThemeMetric<bool> ALLOW_OPERATOR_MENU_BUTTON;
  /** @brief Do we handle the back button being pressed here? */
  ThemeMetric<bool> HANDLE_BACK_BUTTON;
  ThemeMetric<float> REPEAT_RATE;
  ThemeMetric<float> REPEAT_DELAY;
  ThemeMetric<LightsMode> LIGHTS_MODE;

  /**
   * @brief The next screen to go to once this screen is done.
   *
   * If this is blank, the NextScreen metric will be used. */
  std::string next_screen_;
  std::string prev_screen_;
  ScreenMessage send_on_pop_;

  float lock_input_secs_;

  // If currently between BeginScreen/EndScreen calls:
  bool running_;

 public:
  std::string GetNextScreenName() const;
  std::string GetPrevScreen() const;
  void SetNextScreenName(const std::string& name);
  void SetPrevScreenName(const std::string& name);

  bool PassInputToLua(const InputEventPlus& input);
  void AddInputCallbackFromStack(lua_State* L);
  void RemoveInputCallback(lua_State* L);
  virtual bool AllowCallbackInput() { return true; }

  // let subclass override if they want
  virtual bool MenuUp(const InputEventPlus&) { return false; }
  virtual bool MenuDown(const InputEventPlus&) { return false; }
  virtual bool MenuLeft(const InputEventPlus&) { return false; }
  virtual bool MenuRight(const InputEventPlus&) { return false; }
  virtual bool MenuStart(const InputEventPlus&) { return false; }
  virtual bool MenuSelect(const InputEventPlus&) { return false; }
  virtual bool MenuRestart(const InputEventPlus&) { return false; }
  virtual bool MenuBack(const InputEventPlus&) { return false; }
  virtual bool MenuCoin(const InputEventPlus&) { return false; }
  // todo? -aj
  // virtual bool LeftClick(const InputEventPlus &) { }
  // virtual bool RightClick(const InputEventPlus &) { }
  // virtual bool MiddleClick(const InputEventPlus &) { }
  // virtual bool MouseWheelUp(const InputEventPlus &) { }
  // virtual bool MouseWheelDown(const InputEventPlus &) { }

 private:
  // void* is the key so that we can use lua_topointer to find the callback
  // to remove when removing a callback.
  typedef const void* callback_key_t;
  std::map<callback_key_t, LuaReference> input_callbacks_;
  std::vector<callback_key_t> delayed_callback_removals_;
  bool calling_input_callbacks_;
  void InternalRemoveCallback(callback_key_t key);
};

#endif

/**
 * @file
 * @author Chris Danford (c) 2001-2004
 * @section LICENSE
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
