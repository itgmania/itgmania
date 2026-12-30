#ifndef SCREEN_CHECK_FOR_UPDATES_H
#define SCREEN_CHECK_FOR_UPDATES_H

#include <atomic>
#include <memory>
#include <string>

#include "AutoUpdate.h"
#include "BitmapText.h"
#include "NetworkManager.h"
#include "ScreenMessage.h"
#include "ScreenWithMenuElements.h"

class ScreenCheckForUpdates : public ScreenWithMenuElements {
 public:
  ScreenCheckForUpdates();
  ~ScreenCheckForUpdates() override;

  void Init() override;
  void BeginScreen() override;
  void EndScreen() override;
  void Update(float delta_time) override;
  void HandleScreenMessage(const ScreenMessage sm) override;
  bool MenuBack(const InputEventPlus& input) override;

 protected:
  void TweenOffScreen() override;

 private:
  enum class State {
    Idle,
    Checking,
    PromptingConfirm,
    Downloading,
    Applying,
    PromptingInfo,
    Done,
  };

  void StartCheckForUpdates();
  void OnReleasesResponse(const ix::HttpResponsePtr& response);
  void StartDownload();
  void OnDownloadResponse(const ix::HttpResponsePtr& response);
  void OnDownloadFileError(const std::string& error_message);
  void ShowInfoAndReturn(const std::string& message);
  void CancelActiveRequest();
  void CleanupPartialDownload();
  void UpdateDownloadProgressText();

  State state_ = State::Idle;

  BitmapText text_status_;
  BitmapText text_detail_;

  AutoUpdate::PlatformInfo platform_;
  AutoUpdate::ReleaseInfo latest_release_;
  AutoUpdate::ReleaseAsset selected_asset_;

  std::string download_filename_;
  std::string downloaded_virtual_path_;

  HttpRequestFuturePtr active_request_;
  std::shared_ptr<std::atomic<bool>> alive_;
  std::shared_ptr<std::atomic<int>> download_current_;
  std::shared_ptr<std::atomic<int>> download_total_;
  int last_rendered_current_ = -1;
  int last_rendered_total_ = -1;
};

#endif
