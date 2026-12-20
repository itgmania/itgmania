#ifndef OPERATOR_PIN_H
#define OPERATOR_PIN_H

#include <string>

class ScreenOperatorPin;

/* PIN storage and validation are only available to the engine's PIN screen. */
class OperatorPin {
 private:
  friend class ScreenOperatorPin;
  static bool IsConfigured();
  static bool CanAttempt();
  static bool Check(const std::string& pin);
  static bool Set(const std::string& pin);
  static bool Load(std::string& pin);
};

#endif
