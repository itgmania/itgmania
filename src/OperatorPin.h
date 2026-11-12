#ifndef OPERATOR_PIN_H
#define OPERATOR_PIN_H

#include <string>

/* Engine-only authentication for operator settings. Never exposed to Lua. */
namespace OperatorPin {
bool IsConfigured();
bool CanAttempt();
bool Check(const std::string& pin);
bool Set(const std::string& pin);
}  // namespace OperatorPin

#endif
