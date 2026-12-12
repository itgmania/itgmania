#include <gtest/gtest.h>

#include <utility>
#include <vector>

#include "NoteData.h"
#include "NoteDataUtil.h"
#include "NoteTypes.h"
#include "TimingData.h"
#include "TimingSegments.h"

namespace {

TEST(NoteDataTest, SetTapNoteMonotonicOutOfOrderOverwriteErase) {
  NoteData nd;
  nd.SetNumTracks(4);

  // Monotonic append fast-path.
  nd.SetTapNote(0, 0, TAP_ORIGINAL_TAP);
  nd.SetTapNote(0, 48, TAP_ORIGINAL_MINE);
  nd.SetTapNote(0, 96, TAP_ORIGINAL_LIFT);

  // Out-of-order insert.
  nd.SetTapNote(0, 24, TAP_ORIGINAL_FAKE);

  // Negative rows ignored.
  nd.SetTapNote(0, -1, TAP_ORIGINAL_TAP);

  // Overwrite existing row.
  nd.SetTapNote(0, 48, TAP_ORIGINAL_TAP);

  // Erase existing & non-existing rows.
  nd.SetTapNote(0, 96, TAP_EMPTY);
  nd.SetTapNote(0, 192, TAP_EMPTY);

  std::vector<std::pair<int, TapNoteType>> actual;
  for (auto it = nd.begin(0); it != nd.end(0); ++it) {
    actual.emplace_back(it->first, it->second.type_);
  }

  ASSERT_EQ(actual.size(), 3u);
  EXPECT_EQ(actual[0], std::make_pair(0, TapNoteType_Tap));
  EXPECT_EQ(actual[1], std::make_pair(24, TapNoteType_Fake));
  EXPECT_EQ(actual[2], std::make_pair(48, TapNoteType_Tap));
  EXPECT_EQ(nd.GetTapNote(0, 96).type_, TapNoteType_Empty);
}

TEST(NoteDataTest, AddHoldNoteAndClearRangeSplitsHold) {
  NoteData nd;
  nd.SetNumTracks(4);

  nd.SetTapNote(1, 24, TAP_ORIGINAL_TAP);
  nd.SetTapNote(1, 96, TAP_ORIGINAL_TAP);
  nd.AddHoldNote(1, 0, 96, TAP_ORIGINAL_HOLD_HEAD);

  // Taps underneath and at end_row should be cleared.
  EXPECT_EQ(nd.GetTapNote(1, 0).type_, TapNoteType_HoldHead);
  EXPECT_EQ(nd.GetTapNote(1, 0).duration_, 96);
  EXPECT_EQ(nd.GetTapNote(1, 24).type_, TapNoteType_Empty);
  EXPECT_EQ(nd.GetTapNote(1, 96).type_, TapNoteType_Empty);

  // Clearing the middle splits the hold into [0, 24] and [72, 96].
  nd.ClearRangeForTrack(24, 72, 1);
  EXPECT_EQ(nd.GetTapNote(1, 0).type_, TapNoteType_HoldHead);
  EXPECT_EQ(nd.GetTapNote(1, 0).duration_, 24);
  EXPECT_EQ(nd.GetTapNote(1, 72).type_, TapNoteType_HoldHead);
  EXPECT_EQ(nd.GetTapNote(1, 72).duration_, 24);
}

TEST(NoteDataTest, BulkRemovalsAndRangeTransforms) {
  NoteData nd;
  nd.SetNumTracks(4);
  for (int i = 0; i < 100; ++i) {
    int row = i * 12;
    nd.SetTapNote(0, row, TAP_ORIGINAL_TAP);
    nd.SetTapNote(1, row, TAP_ORIGINAL_MINE);
    nd.SetTapNote(2, row, TAP_ORIGINAL_AUTO_KEYSOUND);
    nd.SetTapNote(3, row, TAP_ORIGINAL_FAKE);
  }

  // RemoveMines in sub-range [240, 480).
  NoteData mines_test = nd;
  NoteDataUtil::RemoveMines(mines_test, 240, 480);
  EXPECT_EQ(mines_test.GetTapNote(1, 228).type_, TapNoteType_Mine);
  EXPECT_EQ(mines_test.GetTapNote(1, 240).type_, TapNoteType_Empty);
  EXPECT_EQ(mines_test.GetTapNote(1, 468).type_, TapNoteType_Empty);
  EXPECT_EQ(mines_test.GetTapNote(1, 480).type_, TapNoteType_Mine);

  // RemoveFakes removes explicit Fake notes and notes inside FakeSegment.
  NoteData fakes_test = nd;
  TimingData td;
  td.AddSegment(FakeSegment(120, 1.0f));  // 1 beat = rows [120, 168) are fake
  NoteDataUtil::RemoveFakes(fakes_test, td, 0, MAX_NOTE_ROW);
  EXPECT_TRUE(fakes_test.IsTrackEmpty(3));
  EXPECT_EQ(fakes_test.GetTapNote(0, 108).type_, TapNoteType_Tap);
  EXPECT_EQ(fakes_test.GetTapNote(0, 120).type_, TapNoteType_Empty);
  EXPECT_EQ(fakes_test.GetTapNote(0, 156).type_, TapNoteType_Empty);
  EXPECT_EQ(fakes_test.GetTapNote(0, 168).type_, TapNoteType_Tap);

  // Little keeps only quarter-note rows (row % 48 == 0).
  NoteData little_test = nd;
  NoteDataUtil::Little(little_test, 0, MAX_NOTE_ROW);
  EXPECT_EQ(little_test.GetTapNote(0, 0).type_, TapNoteType_Tap);
  EXPECT_EQ(little_test.GetTapNote(0, 12).type_, TapNoteType_Empty);
  EXPECT_EQ(little_test.GetTapNote(0, 48).type_, TapNoteType_Tap);

  // RemoveAllTapsOfType & RemoveAllTapsExceptForType.
  NoteData ak_removed = nd;
  NoteDataUtil::RemoveAllTapsOfType(ak_removed, TapNoteType_AutoKeysound);
  EXPECT_TRUE(ak_removed.IsTrackEmpty(2));
  EXPECT_FALSE(ak_removed.IsTrackEmpty(0));

  NoteData ak_only = nd;
  NoteDataUtil::RemoveAllTapsExceptForType(ak_only, TapNoteType_AutoKeysound);
  EXPECT_TRUE(ak_only.IsTrackEmpty(0));
  EXPECT_TRUE(ak_only.IsTrackEmpty(1));
  EXPECT_FALSE(ak_only.IsTrackEmpty(2));
  EXPECT_TRUE(ak_only.IsTrackEmpty(3));
}

TEST(NoteDataTest, LoadFromSMNoteDataStringComposite) {
  NoteData nd;
  nd.SetNumTracks(4);
  const std::string sm =
      "1000\n0100\n0010\n0001\n,\n1000\n0000\n0000\n0000\n"
      "&\n"
      "0000\n0000\n0000\n0000\n,\n0001\n0010\n0100\n1000\n";
  NoteDataUtil::LoadFromSMNoteDataString(nd, sm, /*composite=*/true);

  EXPECT_EQ(nd.GetTapNote(0, 0).type_, TapNoteType_Tap);
  EXPECT_EQ(nd.GetTapNote(0, 0).pn_, PLAYER_1);
  EXPECT_EQ(nd.GetTapNote(3, 192).type_, TapNoteType_Tap);
  EXPECT_EQ(nd.GetTapNote(3, 192).pn_, PLAYER_2);
}

}  // namespace
