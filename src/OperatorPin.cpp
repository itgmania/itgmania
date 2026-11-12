#include "OperatorPin.h"

#include <algorithm>
#include <vector>

#include "CryptManager.h"
#include "Preference.h"
#include "PrefsManager.h"
#include "RageTimer.h"
#include "RageUtil.h"
#include "global.h"
#include "tomcrypt.h"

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
  unsigned long length = sizeof(output);
  const int hash = register_hash(&sha256_desc);
  if (hash < 0 || pkcs_5_alg2(
                      reinterpret_cast<const unsigned char*>(pin.data()),
                      static_cast<unsigned long>(pin.size()),
                      reinterpret_cast<const unsigned char*>(salt.data()),
                      static_cast<unsigned long>(salt.size()), iterations, hash,
                      output, &length) != CRYPT_OK) {
    return "";
  }
  return BinaryToHex(output, length);
}
}  // namespace

bool OperatorPin::IsConfigured() { return !pinHash.Get().empty(); }

bool OperatorPin::CanAttempt() {
  return RageTimer::GetTimeSinceStart() >= nextAttempt;
}

bool OperatorPin::Check(const std::string& pin) {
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

bool OperatorPin::Set(const std::string& pin) {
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
