#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "DateTime.h"
#include "GameConstantsAndTypes.h"
#include "Grade.h"
#include "HighScore.h"
#include "PlayerNumber.h"
#include "RadarValues.h"
#include "XmlFile.h"

namespace {

static_assert(
    std::is_nothrow_move_constructible_v<HighScore>,
    "HighScore should be nothrow move constructible");
static_assert(
    std::is_nothrow_move_assignable_v<HighScore>,
    "HighScore should be nothrow move assignable");

HighScore MakeSampleHighScore() {
  HighScore hs;
  hs.SetName("AAA");
  hs.SetGrade(Grade_Tier01);
  hs.SetScore(987654);
  hs.SetPercentDP(0.995f);
  hs.SetAliveSeconds(120.5f);
  hs.SetLifeRemainingSeconds(12.25f);
  hs.SetMaxCombo(432);
  hs.SetStageAward(StageAward_FullComboW1);
  hs.SetPeakComboAward(PeakComboAward_1000);
  hs.SetModifiers("1.5x, Overhead");
  DateTime dt;
  dt.FromString("2026-11-29 09:30:00");
  hs.SetDateTime(dt);
  hs.SetPlayerGuid("player-guid-1");
  hs.SetMachineGuid("machine-guid-1");
  hs.SetProductID(42);
  hs.SetTapNoteScore(TNS_W1, 300);
  hs.SetTapNoteScore(TNS_W2, 5);
  hs.SetHoldNoteScore(HNS_Held, 20);
  RadarValues rv;
  rv.Zero();
  rv[RadarCategory_TapsAndHolds] = 305.0f;
  hs.SetRadarValues(rv);
  hs.SetDisqualified(true);
  return hs;
}

HighScore MakeSampleRoutineHighScore() {
  HighScore hs = MakeSampleHighScore();
  hs.SetRoutine(true);
  hs.SetPlayerGrade(PLAYER_1, Grade_Tier02);
  hs.SetPlayerScore(PLAYER_1, 500000);
  hs.SetPlayerPercentDP(PLAYER_1, 0.98f);
  hs.SetPlayerMaxCombo(PLAYER_1, 200);
  hs.SetPlayerGuid(PLAYER_1, "p1-guid");
  hs.SetPlayerTapNoteScore(PLAYER_1, TNS_W1, 150);
  hs.SetPlayerHoldNoteScore(PLAYER_1, HNS_Held, 10);

  hs.SetPlayerGrade(PLAYER_2, Grade_Tier03);
  hs.SetPlayerScore(PLAYER_2, 487654);
  hs.SetPlayerPercentDP(PLAYER_2, 0.96f);
  hs.SetPlayerMaxCombo(PLAYER_2, 232);
  hs.SetPlayerGuid(PLAYER_2, "p2-guid");
  hs.SetPlayerTapNoteScore(PLAYER_2, TNS_W2, 5);
  hs.SetPlayerHoldNoteScore(PLAYER_2, HNS_LetGo, 1);
  return hs;
}

TEST(HighScoreTest, DefaultState) {
  HighScore hs;
  EXPECT_EQ(hs.GetName(), "");
  EXPECT_EQ(hs.GetGrade(), Grade_NoData);
  EXPECT_EQ(hs.GetScore(), 0u);
  EXPECT_FLOAT_EQ(hs.GetPercentDP(), 0.0f);
  EXPECT_FLOAT_EQ(hs.GetSurviveSeconds(), 0.0f);
  EXPECT_FLOAT_EQ(hs.GetLifeRemainingSeconds(), 0.0f);
  EXPECT_FLOAT_EQ(hs.GetSurvivalSeconds(), 0.0f);
  EXPECT_EQ(hs.GetMaxCombo(), 0u);
  EXPECT_EQ(hs.GetStageAward(), StageAward_Invalid);
  EXPECT_EQ(hs.GetPeakComboAward(), PeakComboAward_Invalid);
  EXPECT_EQ(hs.GetModifiers(), "");
  EXPECT_EQ(hs.GetTapNoteScore(TNS_W1), 0);
  EXPECT_EQ(hs.GetHoldNoteScore(HNS_Held), 0);
  EXPECT_FALSE(hs.GetDisqualified());
  EXPECT_FALSE(hs.IsRoutine());
  EXPECT_TRUE(hs.IsEmpty());
  EXPECT_EQ(hs.GetPlayerGuid(PLAYER_1), "");
  EXPECT_EQ(hs.GetPlayerGuid(PLAYER_2), "");
  EXPECT_EQ(hs.GetPlayerGuid(PLAYER_INVALID), "");

  HighScore other;
  EXPECT_EQ(hs, other);
}

TEST(HighScoreTest, CopyAndMoveSemantics) {
  const HighScore orig = MakeSampleHighScore();
  HighScore copy(orig);
  EXPECT_EQ(copy, orig);
  copy.SetName("BBB");
  EXPECT_NE(copy, orig);
  EXPECT_EQ(orig.GetName(), "AAA");

  HighScore moved(std::move(copy));
  EXPECT_EQ(moved.GetName(), "BBB");
  EXPECT_EQ(moved.GetScore(), orig.GetScore());
  EXPECT_TRUE(moved.GetDisqualified());
  EXPECT_FALSE(moved.IsRoutine());

  // Routine copy, independence, and all copy-assignment transitions.
  const HighScore routine_a = MakeSampleRoutineHighScore();
  HighScore routine_copy(routine_a);
  EXPECT_EQ(routine_copy, routine_a);
  EXPECT_TRUE(routine_copy.IsRoutine());
  EXPECT_EQ(routine_copy.GetPlayerGuid(PLAYER_1), "p1-guid");
  EXPECT_EQ(routine_copy.GetPlayerGuid(PLAYER_2), "p2-guid");

  routine_copy.SetPlayerGuid(PLAYER_1, "p1-modified");
  EXPECT_NE(routine_copy, routine_a);
  EXPECT_EQ(routine_a.GetPlayerGuid(PLAYER_1), "p1-guid");

  // non-routine = routine
  HighScore target = orig;
  EXPECT_FALSE(target.IsRoutine());
  target = routine_a;
  EXPECT_TRUE(target.IsRoutine());
  EXPECT_EQ(target, routine_a);

  // routine = routine (reuses allocation)
  target = routine_copy;
  EXPECT_TRUE(target.IsRoutine());
  EXPECT_EQ(target, routine_copy);
  EXPECT_EQ(target.GetPlayerGuid(PLAYER_1), "p1-modified");

  // self-assignment
  HighScore& self_ref = target;
  target = self_ref;
  EXPECT_EQ(target, routine_copy);

  // routine = non-routine (clears routine data)
  target = orig;
  EXPECT_FALSE(target.IsRoutine());
  EXPECT_EQ(target, orig);
  EXPECT_EQ(target.GetPlayerGuid(PLAYER_1), "");

  // move routine
  HighScore moved_routine(std::move(routine_copy));
  EXPECT_TRUE(moved_routine.IsRoutine());
  EXPECT_EQ(moved_routine.GetPlayerGuid(PLAYER_1), "p1-modified");
}

TEST(HighScoreTest, EqualityIncludesRoutineStateAndFields) {
  HighScore a = MakeSampleHighScore();
  HighScore b = MakeSampleHighScore();
  EXPECT_EQ(a, b);

  b.SetRoutine(true);
  EXPECT_NE(a, b);

  a.SetRoutine(true);
  EXPECT_EQ(a, b);

  b.SetPlayerGrade(PLAYER_1, Grade_Tier01);
  EXPECT_NE(a, b);
  a.SetPlayerGrade(PLAYER_1, Grade_Tier01);
  EXPECT_EQ(a, b);

  b.SetPlayerScore(PLAYER_1, 12345);
  EXPECT_NE(a, b);
  a.SetPlayerScore(PLAYER_1, 12345);
  EXPECT_EQ(a, b);

  b.SetPlayerPercentDP(PLAYER_2, 0.75f);
  EXPECT_NE(a, b);
  a.SetPlayerPercentDP(PLAYER_2, 0.75f);
  EXPECT_EQ(a, b);

  b.SetPlayerMaxCombo(PLAYER_2, 99);
  EXPECT_NE(a, b);
  a.SetPlayerMaxCombo(PLAYER_2, 99);
  EXPECT_EQ(a, b);

  b.SetPlayerGuid(PLAYER_2, "guid-2");
  EXPECT_NE(a, b);
  a.SetPlayerGuid(PLAYER_2, "guid-2");
  EXPECT_EQ(a, b);

  b.SetPlayerTapNoteScore(PLAYER_1, TNS_W1, 77);
  EXPECT_NE(a, b);
  a.SetPlayerTapNoteScore(PLAYER_1, TNS_W1, 77);
  EXPECT_EQ(a, b);

  b.SetPlayerHoldNoteScore(PLAYER_2, HNS_Held, 12);
  EXPECT_NE(a, b);
  a.SetPlayerHoldNoteScore(PLAYER_2, HNS_Held, 12);
  EXPECT_EQ(a, b);

  a.SetRoutine(false);
  b.SetRoutine(false);
  EXPECT_FALSE(a.IsRoutine());
  EXPECT_EQ(a, b);
}

TEST(HighScoreTest, XmlRoundTripAndReloadReset) {
  // Non-routine CreateNode -> LoadFromNode round-trip (overwriting a routine
  // score also verifies stale routine state is cleared).
  const HighScore orig = MakeSampleHighScore();
  std::unique_ptr<XNode> node(orig.CreateNode());
  EXPECT_EQ(node->GetChild("RoutineData"), nullptr);

  HighScore loaded = MakeSampleRoutineHighScore();
  loaded.LoadFromNode(node.get());
  EXPECT_EQ(loaded, orig);
  EXPECT_FALSE(loaded.IsRoutine());
  EXPECT_EQ(loaded.GetPlayerGuid(PLAYER_1), "");

  // Routine CreateNode -> LoadFromNode round-trip.
  const HighScore routine = MakeSampleRoutineHighScore();
  std::unique_ptr<XNode> routine_node(routine.CreateNode());
  EXPECT_NE(routine_node->GetChild("RoutineData"), nullptr);

  HighScore loaded_routine;
  loaded_routine.LoadFromNode(routine_node.get());
  EXPECT_EQ(loaded_routine, routine);
  EXPECT_TRUE(loaded_routine.IsRoutine());
  EXPECT_EQ(loaded_routine.GetPlayerGuid(PLAYER_1), "p1-guid");
  EXPECT_EQ(loaded_routine.GetPlayerGuid(PLAYER_2), "p2-guid");

  // Missing optional fields reset to defaults instead of keeping prior state.
  XNode minimal("HighScore");
  minimal.AppendChild("Name", std::string("MIN"));
  minimal.AppendChild("Score", 1234u);

  HighScore hs = MakeSampleRoutineHighScore();
  hs.LoadFromNode(&minimal);

  HighScore expected_minimal;
  expected_minimal.SetName("MIN");
  expected_minimal.SetGrade(Grade_Failed);
  expected_minimal.SetScore(1234u);
  EXPECT_EQ(hs, expected_minimal);
  EXPECT_FALSE(hs.GetDisqualified());
  EXPECT_FALSE(hs.IsRoutine());

  // Reloading a partial routine node clears stale fields from the prior score.
  XNode partial_routine("HighScore");
  partial_routine.AppendChild("Grade", std::string("Tier02"));
  XNode* rd = partial_routine.AppendChild("RoutineData");
  XNode* p1 = rd->AppendChild("P1");
  p1->AppendChild("PlayerGuid", std::string("only-p1"));

  loaded_routine.LoadFromNode(&partial_routine);

  HighScore expected_partial;
  expected_partial.SetGrade(Grade_Tier02);
  expected_partial.SetRoutine(true);
  expected_partial.SetPlayerGuid(PLAYER_1, "only-p1");
  EXPECT_EQ(loaded_routine, expected_partial);
  EXPECT_EQ(loaded_routine.GetPlayerGuid(PLAYER_1), "only-p1");
  EXPECT_EQ(loaded_routine.GetPlayerGuid(PLAYER_2), "");
}

}  // namespace
