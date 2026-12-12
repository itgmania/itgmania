#include <gtest/gtest.h>

#include <utility>
#include <vector>

#include "GameConstantsAndTypes.h"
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

TEST(NoteDataTest, AllTracksIteratorSurvivesTurnMirrorAndCopy) {
  NoteData nd;
  nd.SetNumTracks(4);

  // Give tracks very different note counts so mirror forces vector reallocation
  // when CopyAll() runs (matching course attacks like Energizer in Driven).
  for (int i = 0; i < 64; ++i) {
    nd.SetTapNote(0, i * 12, TAP_ORIGINAL_TAP);
  }
  nd.AddHoldNote(3, 0, 48, TAP_ORIGINAL_HOLD_HEAD);

  // Also test copy-construction: a temporary copy must not steal or receive
  // parent ATIs.
  NoteData::all_tracks_iterator iter =
      nd.GetTapNoteRangeAllTracks(0, MAX_NOTE_ROW);
  NoteData::all_tracks_const_iterator citer =
      static_cast<const NoteData&>(nd).GetTapNoteRangeAllTracks(
          0, MAX_NOTE_ROW);

  {
    NoteData temp_copy(nd);
    temp_copy.ClearAll();
    temp_copy.RevalidateATIs(std::vector<int>(), false);
  }

  // Mirror swaps tracks 0 <-> 3 and 1 <-> 2 via CopyAll() + RevalidateATIs().
  NoteDataUtil::Turn(nd, StepsType_dance_single, NoteDataUtil::mirror);

  int tap_count_track3 = 0;
  int hold_count_track0 = 0;
  for (; !iter.IsAtEnd(); ++iter) {
    const TapNote& tn = *iter;
    if (iter.Track() == 3) {
      EXPECT_EQ(tn.type_, TapNoteType_Tap);
      ++tap_count_track3;
    } else if (iter.Track() == 0) {
      EXPECT_EQ(tn.type_, TapNoteType_HoldHead);
      ++hold_count_track0;
    } else {
      ADD_FAILURE() << "Unexpected track " << iter.Track();
    }
  }
  EXPECT_EQ(tap_count_track3, 64);
  EXPECT_EQ(hold_count_track0, 1);

  int const_total = 0;
  for (; !citer.IsAtEnd(); ++citer) {
    EXPECT_TRUE(
        citer->type_ == TapNoteType_Tap ||
        citer->type_ == TapNoteType_HoldHead);
    ++const_total;
  }
  EXPECT_EQ(const_total, 65);
}

TEST(NoteDataTest, AllTracksIteratorSurvivesSwapBackwardsAndScaleRegion) {
  NoteData nd;
  nd.SetNumTracks(4);
  for (int i = 0; i < 32; ++i) {
    nd.SetTapNote(0, i * 24, TAP_ORIGINAL_TAP);
  }
  nd.SetTapNote(2, 0, TAP_ORIGINAL_TAP);

  NoteData::all_tracks_iterator iter =
      nd.GetTapNoteRangeAllTracks(0, MAX_NOTE_ROW);

  // Backwards() uses NoteData::swap() + RevalidateATIs().
  NoteDataUtil::Backwards(nd);
  ASSERT_FALSE(iter.IsAtEnd());
  EXPECT_EQ(iter->type_, TapNoteType_Tap);

  // ScaleRegion() also uses NoteData::swap() + RevalidateATIs().
  NoteDataUtil::ScaleRegion(nd, 2.0f, 0, 32 * 24);
  int count = 0;
  for (; !iter.IsAtEnd(); ++iter) {
    EXPECT_EQ(iter->type_, TapNoteType_Tap);
    ++count;
  }
  EXPECT_GT(count, 0);
  EXPECT_EQ(count, nd.GetNumTapNotesNoTiming());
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
