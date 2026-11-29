#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <system_error>

#include "ActorUtil.h"
#include "CommonMetrics.h"
#include "GameManager.h"
#include "GameState.h"
#include "LuaManager.h"
#include "MessageManager.h"
#include "PrefsManager.h"
#include "RageFileManager.h"
#include "RageLog.h"
#include "RageUtil.h"
#include "SongManager.h"
#include "ThemeManager.h"
#include "global.h"

namespace {

std::filesystem::path g_scratch_dir;

void InitTestEnvironment(const std::string& argv0) {
  LUA = new LuaManager;
  ActorUtil::InitFileTypeLists();
  LOG = new RageLog;

  FILEMAN = new RageFileManager(argv0);

  g_scratch_dir = std::filesystem::path(RageFileManagerUtil::sDirOfExecutable) /
                  "unit_test_scratch";
  std::error_code ec;
  std::filesystem::remove_all(g_scratch_dir, ec);
  std::filesystem::create_directories(g_scratch_dir);

  const std::string src_root = ITGMANIA_SOURCE_DIR;
  ASSERT_M(
      std::filesystem::is_directory(src_root + "/Themes/_fallback"),
      ssprintf(
          "Missing fallback theme directory: %s/Themes/_fallback",
          src_root.c_str()));
  FILEMAN->Mount("dirro", src_root + "/Themes/_fallback", "/Themes/_fallback");
  FILEMAN->Mount("dirro", src_root + "/Scripts", "/Scripts");
  FILEMAN->Mount("dirro", src_root + "/Data", "/Data");
  FILEMAN->Mount("dir", g_scratch_dir.generic_string(), "/");

  PREFSMAN = new PrefsManager;
  MESSAGEMAN = new MessageManager;
  GAMEMAN = new GameManager;
  GAMESTATE = new GameState;
  GAMESTATE->SetCurGame(GAMEMAN->StringToGame("dance"));
  THEME = new ThemeManager;
  THEME->LoadFallbackTheme();
  SONGMAN = new SongManager;
}

void ShutdownTestEnvironment() {
  RageUtil::SafeDelete(MESSAGEMAN);
  RageUtil::SafeDelete(SONGMAN);
  RageUtil::SafeDelete(PREFSMAN);
  RageUtil::SafeDelete(GAMESTATE);
  RageUtil::SafeDelete(GAMEMAN);
  RageUtil::SafeDelete(THEME);
  LOG->UnmapLog("theme");
  LOG->UnmapLog("language");
  RageUtil::SafeDelete(LOG);
  RageUtil::SafeDelete(FILEMAN);
  RageUtil::SafeDelete(LUA);

  std::error_code ec;
  std::filesystem::remove_all(g_scratch_dir, ec);
}

TEST(TestEnvironment, FallbackThemeAndSingletonsLoaded) {
  EXPECT_TRUE(THEME->IsThemeLoaded());
  EXPECT_EQ(THEME->GetCurThemeName(), "_fallback");
  EXPECT_FALSE(CommonMetrics::IMAGES_TO_CACHE.GetValue().empty());
  EXPECT_FALSE(CommonMetrics::OPERATOR_MENU_SCREEN.GetValue().empty());
  EXPECT_FALSE(CommonMetrics::STEPS_TYPES_TO_SHOW.GetValue().empty());
  EXPECT_EQ(CommonMetrics::WINDOW_TITLE.GetValue(), "StepMania");
  EXPECT_NE(GAMESTATE->GetCurrentGame(), nullptr);
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  InitTestEnvironment(argc > 0 ? argv[0] : std::string());
  const int result = RUN_ALL_TESTS();
  ShutdownTestEnvironment();
  return result;
}
