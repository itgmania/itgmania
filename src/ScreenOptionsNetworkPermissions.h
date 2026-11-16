#ifndef SCREEN_OPTIONS_NETWORK_PERMISSIONS_H
#define SCREEN_OPTIONS_NETWORK_PERMISSIONS_H

#include <string>
#include <vector>

#include "ScreenOptions.h"

class ScreenNetworkPermission;

/* Uses the normal options rows and prompt for operator host approvals. */
class ScreenOptionsNetworkPermissions : public ScreenOptions {
 public:
  void Init() override;
  void BeginScreen() override;
  bool Input(const InputEventPlus& input) override;
  void HandleScreenMessage(const ScreenMessage SM) override;
  bool AllowCallbackInput() override { return false; }
  bool AllowOverlayInput() const override { return false; }

 protected:
  void ImportOptions(
      int /* row */, const std::vector<PlayerNumber>& /* players */) override {}
  void ExportOptions(
      int /* row */, const std::vector<PlayerNumber>& /* players */) override {}
  void ProcessMenuStart(const InputEventPlus& input) override;

 private:
  void LoadHosts(bool restart = false);
  bool IsAuthenticated() const;
  ScreenNetworkPermission* m_pPermissionScreen = nullptr;
  std::vector<std::string> m_vHosts;
  std::string m_sSelectedHost;
  bool m_bHostMenuOpen = false;
  bool m_bChangePin = false;
};

#endif
