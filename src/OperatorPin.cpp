#include "OperatorPin.h"

#include <algorithm>
#include <cerrno>
#include <memory>

#include "IniFile.h"
#include "RageFile.h"
#include "RageFileManager.h"
#include "RageTimer.h"
#include "SpecialFiles.h"

namespace {
int failedAttempts = 0;
double nextAttempt = 0;

bool IsValid(const std::string& pin) {
  return pin.size() == 6 &&
         pin.find_first_not_of("0123456789") == std::string::npos;
}
}  // namespace

bool OperatorPin::Load(std::string& pin) {
  const std::string pinPath = "/" + SpecialFiles::OPERATOR_PIN_INI_PATH;
  int error = ENOENT;
  std::unique_ptr<RageFileBasic> file(
      FILEMAN->OpenForReading(pinPath, RageFile::READ, error));
  if (!file) {
    /* An unreadable file must not allow someone to replace an existing PIN. */
    return error != ENOENT;
  }
  IniFile ini;
  if (ini.ReadFile(*file)) {
    ini.GetValue("Operator", "Pin", pin);
  }
  return true;
}

bool OperatorPin::IsConfigured() {
  std::string pin;
  return Load(pin);
}

bool OperatorPin::CanAttempt() {
  return RageTimer::GetTimeSinceStart() >= nextAttempt;
}

bool OperatorPin::Check(const std::string& pin) {
  if (!CanAttempt()) {
    return false;
  }
  std::string savedPin;
  const bool matches = Load(savedPin) && IsValid(pin) && pin == savedPin;
  if (matches) {
    failedAttempts = 0;
    nextAttempt = 0;
  } else {
    failedAttempts = std::min(failedAttempts + 1, 5);
    nextAttempt = RageTimer::GetTimeSinceStart() + (1 << failedAttempts);
  }
  return matches;
}

bool OperatorPin::Set(const std::string& pin) {
  if (!IsValid(pin)) {
    return false;
  }
  const std::string pinPath = "/" + SpecialFiles::OPERATOR_PIN_INI_PATH;
  int error = 0;
  std::unique_ptr<RageFileBasic> file(FILEMAN->OpenForWriting(
      pinPath, RageFile::WRITE | RageFile::SLOW_FLUSH, error));
  if (!file) {
    return false;
  }
  IniFile ini;
  ini.SetValue("Operator", "Pin", pin);
  const bool saved = ini.WriteFile(*file) && file->Flush() == 0;
  FILEMAN->CacheFile(file.get(), pinPath);
  file.reset();
  std::string savedPin;
  const bool verified = saved && Load(savedPin) && savedPin == pin;
  if (verified) {
    failedAttempts = 0;
    nextAttempt = 0;
  }
  return verified;
}
