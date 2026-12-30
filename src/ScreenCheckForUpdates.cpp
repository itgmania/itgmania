#include "ScreenCheckForUpdates.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ActorUtil.h"
#include "AutoUpdate.h"
#include "LocalizedString.h"
#include "NetworkManager.h"
#include "RageFileManager.h"
#include "RageLog.h"
#include "RageUtil.h"
#include "Screen.h"
#include "ScreenManager.h"
#include "ScreenMessage.h"
#include "ScreenPrompt.h"
#include "ScreenWithMenuElements.h"
#include "ThemeManager.h"
#include "arch/ArchHooks/ArchHooks.h"
#include "global.h"

AutoScreenMessage(SM_ConfirmUpdate);
AutoScreenMessage(SM_UpdateInfoDismissed);

static LocalizedString CHECKING_FOR_UPDATES(
    "ScreenCheckForUpdates", "CheckingForUpdates");
static LocalizedString CURRENT_VERSION_DETAIL(
    "ScreenCheckForUpdates", "CurrentVersionDetail");
static LocalizedString HTTP_DISABLED_ERROR(
    "ScreenCheckForUpdates", "HttpDisabledError");
static LocalizedString CHECK_FAILED_NETWORK(
    "ScreenCheckForUpdates", "CheckFailedNetwork");
static LocalizedString CHECK_FAILED_HTTP(
    "ScreenCheckForUpdates", "CheckFailedHttp");
static LocalizedString CHECK_FAILED_RATE_LIMIT(
    "ScreenCheckForUpdates", "CheckFailedRateLimit");
static LocalizedString NO_RELEASES_FOUND(
    "ScreenCheckForUpdates", "NoReleasesFound");
static LocalizedString ALREADY_UP_TO_DATE(
    "ScreenCheckForUpdates", "AlreadyUpToDate");
static LocalizedString NO_COMPATIBLE_ASSET(
    "ScreenCheckForUpdates", "NoCompatibleAsset");
static LocalizedString UNTRUSTED_DOWNLOAD_URL(
    "ScreenCheckForUpdates", "UntrustedDownloadUrl");
static LocalizedString CONFIRM_UPDATE_PROMPT(
    "ScreenCheckForUpdates", "ConfirmUpdatePrompt");
static LocalizedString DOWNLOADING_UPDATE(
    "ScreenCheckForUpdates", "DownloadingUpdate");
static LocalizedString DOWNLOAD_PROGRESS_WITH_TOTAL(
    "ScreenCheckForUpdates", "DownloadProgressWithTotal");
static LocalizedString DOWNLOAD_PROGRESS_UNKNOWN_TOTAL(
    "ScreenCheckForUpdates", "DownloadProgressUnknownTotal");
static LocalizedString DOWNLOAD_FAILED(
    "ScreenCheckForUpdates", "DownloadFailed");
static LocalizedString APPLYING_UPDATE(
    "ScreenCheckForUpdates", "ApplyingUpdate");
static LocalizedString APPLYING_DETAIL(
    "ScreenCheckForUpdates", "ApplyingDetail");
static LocalizedString APPLY_FAILED("ScreenCheckForUpdates", "ApplyFailed");

REGISTER_SCREEN_CLASS(ScreenCheckForUpdates);

ScreenCheckForUpdates::ScreenCheckForUpdates()
    : alive_(std::make_shared<std::atomic<bool>>(true)),
      download_current_(std::make_shared<std::atomic<int>>(0)),
      download_total_(std::make_shared<std::atomic<int>>(0)) {}

ScreenCheckForUpdates::~ScreenCheckForUpdates() {
  *alive_ = false;
  CancelActiveRequest();
  if (state_ == State::Downloading) {
    CleanupPartialDownload();
  }
}

void ScreenCheckForUpdates::Init() {
  ScreenWithMenuElements::Init();

  text_status_.LoadFromFont(THEME->GetPathF(name_, "Status"));
  text_status_.SetName("Status");
  LOAD_ALL_COMMANDS_AND_SET_XY(text_status_);
  this->AddChild(&text_status_);

  text_detail_.LoadFromFont(THEME->GetPathF(name_, "Detail"));
  text_detail_.SetName("Detail");
  LOAD_ALL_COMMANDS_AND_SET_XY(text_detail_);
  this->AddChild(&text_detail_);
}

void ScreenCheckForUpdates::BeginScreen() {
  ScreenWithMenuElements::BeginScreen();

  *alive_ = true;
  state_ = State::Idle;
  platform_ = AutoUpdate::DetectCurrentPlatform();

  text_status_.PlayCommand("On");
  text_detail_.PlayCommand("On");

  StartCheckForUpdates();
}

void ScreenCheckForUpdates::EndScreen() {
  *alive_ = false;
  CancelActiveRequest();
  if (state_ == State::Downloading) {
    CleanupPartialDownload();
  }
  ScreenWithMenuElements::EndScreen();
}

void ScreenCheckForUpdates::TweenOffScreen() {
  text_status_.PlayCommand("Off");
  text_detail_.PlayCommand("Off");
  ScreenWithMenuElements::TweenOffScreen();
}

void ScreenCheckForUpdates::CancelActiveRequest() {
  if (active_request_) {
    active_request_->Cancel();
    active_request_.reset();
  }
}

void ScreenCheckForUpdates::CleanupPartialDownload() {
  if (!downloaded_virtual_path_.empty() && FILEMAN != nullptr &&
      FILEMAN->DoesFileExist(downloaded_virtual_path_)) {
    FILEMAN->Remove(downloaded_virtual_path_);
  }
}

void ScreenCheckForUpdates::ShowInfoAndReturn(const std::string& message) {
  state_ = State::PromptingInfo;
  text_status_.SetText("");
  text_detail_.SetText("");
  ScreenPrompt::Prompt(SM_UpdateInfoDismissed, message, PROMPT_OK);
}

void ScreenCheckForUpdates::StartCheckForUpdates() {
  if (NETWORK == nullptr || !NETWORK->IsHttpEnabled()) {
    ShowInfoAndReturn(HTTP_DISABLED_ERROR.GetValue());
    return;
  }

  const std::string current_version = AutoUpdate::GetCurrentVersion();
  state_ = State::Checking;
  text_status_.SetText(CHECKING_FOR_UPDATES.GetValue());
  text_detail_.SetText(ssprintf(
      CURRENT_VERSION_DETAIL.GetValue().c_str(), current_version.c_str(),
      AutoUpdate::GetPlatformDisplayName(platform_).c_str()));

  HttpRequestArgs args;
  args.url_ = AutoUpdate::kReleasesApiUrl;
  args.method_ = ix::HttpClient::kGet;
  args.headers_["Accept"] = "application/vnd.github+json";
  args.headers_["X-GitHub-Api-Version"] = "2022-11-28";
  args.connect_timeout_ = 15;
  args.transfer_timeout_ = 30;

  std::shared_ptr<std::atomic<bool>> alive = alive_;
  args.on_response_ = [this, alive](const ix::HttpResponsePtr& response) {
    if (NETWORK == nullptr || !alive->load()) {
      return;
    }
    NETWORK->EnqueueMainThreadTask([this, alive, response]() {
      if (!alive->load()) {
        return;
      }
      OnReleasesResponse(response);
    });
  };

  LOG->Info(
      "AutoUpdate: checking for updates (current=%s, platform=%s)",
      current_version.c_str(),
      AutoUpdate::GetPlatformDisplayName(platform_).c_str());
  active_request_ = NETWORK->HttpRequest(args);
}

void ScreenCheckForUpdates::OnReleasesResponse(
    const ix::HttpResponsePtr& response) {
  active_request_.reset();
  if (state_ != State::Checking) {
    return;
  }

  if (!response) {
    ShowInfoAndReturn(ssprintf(
        CHECK_FAILED_NETWORK.GetValue().c_str(), "Empty HTTP response."));
    return;
  }

  if (response->errorCode == ix::HttpErrorCode::Cancelled) {
    return;
  }

  if (response->errorCode != ix::HttpErrorCode::Ok) {
    std::string err =
        response->errorMsg.empty() ? "Network error." : response->errorMsg;
    LOG->Warn("AutoUpdate: check failed: %s", err.c_str());
    ShowInfoAndReturn(
        ssprintf(CHECK_FAILED_NETWORK.GetValue().c_str(), err.c_str()));
    return;
  }

  if (response->statusCode == 403 || response->statusCode == 429) {
    LOG->Warn(
        "AutoUpdate: GitHub API rate limited (HTTP %d)", response->statusCode);
    ShowInfoAndReturn(ssprintf(
        CHECK_FAILED_RATE_LIMIT.GetValue().c_str(), response->statusCode));
    return;
  }

  if (response->statusCode != 200) {
    LOG->Warn("AutoUpdate: unexpected HTTP status %d", response->statusCode);
    ShowInfoAndReturn(
        ssprintf(CHECK_FAILED_HTTP.GetValue().c_str(), response->statusCode));
    return;
  }

  std::vector<AutoUpdate::ReleaseInfo> releases;
  std::string parse_error;
  if (!AutoUpdate::ParseGitHubReleasesJson(
          response->body, releases, parse_error)) {
    LOG->Warn("AutoUpdate: JSON parse error: %s", parse_error.c_str());
    ShowInfoAndReturn(
        ssprintf(CHECK_FAILED_NETWORK.GetValue().c_str(), parse_error.c_str()));
    return;
  }

  const AutoUpdate::ReleaseInfo* latest =
      AutoUpdate::SelectLatestRelease(releases, false);
  if (latest == nullptr) {
    ShowInfoAndReturn(NO_RELEASES_FOUND.GetValue());
    return;
  }

  const std::string current_version = AutoUpdate::GetCurrentVersion();
  if (!AutoUpdate::IsVersionNewer(latest->tag_name, current_version)) {
    LOG->Info(
        "AutoUpdate: already up to date (current=%s, latest=%s)",
        current_version.c_str(), latest->tag_name.c_str());
    ShowInfoAndReturn(ssprintf(
        ALREADY_UP_TO_DATE.GetValue().c_str(), current_version.c_str(),
        latest->tag_name.c_str()));
    return;
  }

  const AutoUpdate::ReleaseAsset* asset =
      AutoUpdate::SelectAssetForPlatform(latest->assets, platform_);
  if (asset == nullptr) {
    LOG->Warn(
        "AutoUpdate: release %s has no matching asset for %s",
        latest->tag_name.c_str(),
        AutoUpdate::GetPlatformDisplayName(platform_).c_str());
    ShowInfoAndReturn(ssprintf(
        NO_COMPATIBLE_ASSET.GetValue().c_str(), latest->tag_name.c_str(),
        AutoUpdate::GetPlatformDisplayName(platform_).c_str(),
        AutoUpdate::kReleasesPageUrl));
    return;
  }

  if (!AutoUpdate::IsTrustedUpdateUrl(asset->download_url)) {
    LOG->Warn(
        "AutoUpdate: untrusted download URL rejected: %s",
        asset->download_url.c_str());
    ShowInfoAndReturn(UNTRUSTED_DOWNLOAD_URL.GetValue());
    return;
  }

  latest_release_ = *latest;
  selected_asset_ = *asset;

  state_ = State::PromptingConfirm;
  text_status_.SetText("");
  text_detail_.SetText("");

  std::string size_str = selected_asset_.size > 0
                             ? AutoUpdate::FormatByteSize(selected_asset_.size)
                             : "unknown size";
  std::string prompt_text = ssprintf(
      CONFIRM_UPDATE_PROMPT.GetValue().c_str(), current_version.c_str(),
      latest_release_.tag_name.c_str(),
      AutoUpdate::GetPlatformDisplayName(platform_).c_str(),
      selected_asset_.name.c_str(), size_str.c_str());

  ScreenPrompt::Prompt(SM_ConfirmUpdate, prompt_text, PROMPT_YES_NO, ANSWER_NO);
}

void ScreenCheckForUpdates::StartDownload() {
  if (NETWORK == nullptr || !NETWORK->IsHttpEnabled()) {
    ShowInfoAndReturn(HTTP_DISABLED_ERROR.GetValue());
    return;
  }

  state_ = State::Downloading;
  download_filename_ =
      AutoUpdate::SanitizeDownloadFilename(selected_asset_.name);
  downloaded_virtual_path_ = "/Downloads/" + download_filename_;
  CleanupPartialDownload();

  download_current_->store(0);
  download_total_->store(static_cast<int>(selected_asset_.size));
  last_rendered_current_ = -1;
  last_rendered_total_ = -1;

  text_status_.SetText(ssprintf(
      DOWNLOADING_UPDATE.GetValue().c_str(), selected_asset_.name.c_str()));
  UpdateDownloadProgressText();

  HttpRequestArgs args;
  args.url_ = selected_asset_.download_url;
  args.method_ = ix::HttpClient::kGet;
  args.download_file_ = download_filename_;
  args.connect_timeout_ = 30;

  std::shared_ptr<std::atomic<bool>> alive = alive_;
  std::shared_ptr<std::atomic<int>> dl_cur = download_current_;
  std::shared_ptr<std::atomic<int>> dl_tot = download_total_;

  args.on_progress_ = [alive, dl_cur, dl_tot](int current, int total) -> bool {
    dl_cur->store(current);
    if (total > 0) {
      dl_tot->store(total);
    }
    return alive->load();
  };

  args.on_file_error_ = [this, alive](const std::string& error_message) {
    if (NETWORK == nullptr || !alive->load()) {
      return;
    }
    NETWORK->EnqueueMainThreadTask([this, alive, error_message]() {
      if (!alive->load()) {
        return;
      }
      OnDownloadFileError(error_message);
    });
  };

  args.on_response_ = [this, alive](const ix::HttpResponsePtr& response) {
    if (NETWORK == nullptr || !alive->load()) {
      return;
    }
    NETWORK->EnqueueMainThreadTask([this, alive, response]() {
      if (!alive->load()) {
        return;
      }
      OnDownloadResponse(response);
    });
  };

  LOG->Info(
      "AutoUpdate: downloading '%s' from %s", selected_asset_.name.c_str(),
      selected_asset_.download_url.c_str());
  active_request_ = NETWORK->HttpRequest(args);
}

void ScreenCheckForUpdates::OnDownloadFileError(
    const std::string& error_message) {
  active_request_.reset();
  if (state_ != State::Downloading) {
    return;
  }
  CleanupPartialDownload();
  LOG->Warn("AutoUpdate: download file error: %s", error_message.c_str());
  ShowInfoAndReturn(
      ssprintf(DOWNLOAD_FAILED.GetValue().c_str(), error_message.c_str()));
}

void ScreenCheckForUpdates::OnDownloadResponse(
    const ix::HttpResponsePtr& response) {
  active_request_.reset();
  if (state_ != State::Downloading) {
    CleanupPartialDownload();
    return;
  }

  if (!response) {
    CleanupPartialDownload();
    ShowInfoAndReturn(
        ssprintf(DOWNLOAD_FAILED.GetValue().c_str(), "Empty HTTP response."));
    return;
  }

  if (response->errorCode == ix::HttpErrorCode::Cancelled) {
    CleanupPartialDownload();
    return;
  }

  if (response->errorCode != ix::HttpErrorCode::Ok) {
    CleanupPartialDownload();
    std::string err =
        response->errorMsg.empty() ? "Network error." : response->errorMsg;
    LOG->Warn("AutoUpdate: download failed: %s", err.c_str());
    ShowInfoAndReturn(
        ssprintf(DOWNLOAD_FAILED.GetValue().c_str(), err.c_str()));
    return;
  }

  if (response->statusCode != 200) {
    CleanupPartialDownload();
    std::string err = ssprintf("HTTP %d", response->statusCode);
    LOG->Warn("AutoUpdate: download returned %s", err.c_str());
    ShowInfoAndReturn(
        ssprintf(DOWNLOAD_FAILED.GetValue().c_str(), err.c_str()));
    return;
  }

  state_ = State::Applying;
  text_status_.SetText(APPLYING_UPDATE.GetValue());
  text_detail_.SetText(APPLYING_DETAIL.GetValue());
  SCREENMAN->Draw();

  std::string verify_error;
  if (!AutoUpdate::VerifyDownloadedFile(
          downloaded_virtual_path_, selected_asset_.size,
          selected_asset_.sha256, verify_error)) {
    CleanupPartialDownload();
    LOG->Warn("AutoUpdate: verification failed: %s", verify_error.c_str());
    ShowInfoAndReturn(
        ssprintf(APPLY_FAILED.GetValue().c_str(), verify_error.c_str()));
    return;
  }

  std::string os_path;
  if (!AutoUpdate::ResolveVirtualFilePath(downloaded_virtual_path_, os_path)) {
    CleanupPartialDownload();
    ShowInfoAndReturn(ssprintf(
        APPLY_FAILED.GetValue().c_str(),
        "Could not resolve downloaded file path."));
    return;
  }

  std::string apply_error;
  bool should_quit = false;
  if (!AutoUpdate::ApplyDownloadedUpdate(
          os_path, selected_asset_.name, platform_, apply_error, should_quit)) {
    LOG->Warn("AutoUpdate: apply failed: %s", apply_error.c_str());
    ShowInfoAndReturn(
        ssprintf(APPLY_FAILED.GetValue().c_str(), apply_error.c_str()));
    return;
  }

  state_ = State::Done;
  if (should_quit) {
    LOG->Info("AutoUpdate: quitting ITGmania to apply update.");
    ArchHooks::SetUserQuit();
  } else {
    StartTransitioningScreen(SM_GoToNextScreen);
  }
}

void ScreenCheckForUpdates::UpdateDownloadProgressText() {
  const int cur = download_current_->load();
  const int tot = download_total_->load();
  if (cur == last_rendered_current_ && tot == last_rendered_total_) {
    return;
  }
  last_rendered_current_ = cur;
  last_rendered_total_ = tot;

  const uint64_t cur_bytes = cur > 0 ? static_cast<uint64_t>(cur) : 0;
  const uint64_t tot_bytes = tot > 0 ? static_cast<uint64_t>(tot) : 0;
  if (tot_bytes > 0) {
    int percent =
        static_cast<int>((std::min(cur_bytes, tot_bytes) * 100ULL) / tot_bytes);
    text_detail_.SetText(ssprintf(
        DOWNLOAD_PROGRESS_WITH_TOTAL.GetValue().c_str(),
        AutoUpdate::FormatByteSize(cur_bytes).c_str(),
        AutoUpdate::FormatByteSize(tot_bytes).c_str(), percent));
  } else {
    text_detail_.SetText(ssprintf(
        DOWNLOAD_PROGRESS_UNKNOWN_TOTAL.GetValue().c_str(),
        AutoUpdate::FormatByteSize(cur_bytes).c_str()));
  }
}

void ScreenCheckForUpdates::Update(float delta_time) {
  ScreenWithMenuElements::Update(delta_time);

  if (state_ == State::Downloading) {
    UpdateDownloadProgressText();
  }
}

void ScreenCheckForUpdates::HandleScreenMessage(const ScreenMessage sm) {
  if (sm == SM_ConfirmUpdate) {
    if (ScreenPrompt::last_answer_ == ANSWER_YES) {
      StartDownload();
    } else {
      state_ = State::Done;
      StartTransitioningScreen(SM_GoToPrevScreen);
    }
    return;
  }

  if (sm == SM_UpdateInfoDismissed) {
    state_ = State::Done;
    StartTransitioningScreen(SM_GoToPrevScreen);
    return;
  }

  ScreenWithMenuElements::HandleScreenMessage(sm);
}

bool ScreenCheckForUpdates::MenuBack(const InputEventPlus&) {
  if (IsTransitioning()) {
    return false;
  }

  if (state_ == State::Checking || state_ == State::Downloading) {
    const bool was_downloading = (state_ == State::Downloading);
    state_ = State::Done;
    CancelActiveRequest();
    if (was_downloading) {
      CleanupPartialDownload();
    }
    Cancel(SM_GoToPrevScreen);
    return true;
  }

  return false;
}
