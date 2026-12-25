#include <gtest/gtest.h>

#include <vector>

#include "ColumnCues.h"
#include "GameConstantsAndTypes.h"
#include "NoteData.h"
#include "NoteDataUtil.h"
#include "NoteTypes.h"
#include "TimingData.h"
#include "TimingSegments.h"

namespace {

TEST(ColumnCuesTest, ReflectsTurnAndRangedRemoveMinesTransforms) {
  // 120 BPM => 2 beats/sec => 1 beat = 0.5s; min_duration = 1.5s (> 3 beats).
  TimingData td;
  td.AddSegment(BPMSegment(0, 120.0f));

  NoteData nd;
  nd.SetNumTracks(4);

  // Beat 4: first note on col 1 (track 0) + mine on col 3 (before nomines).
  nd.SetTapNote(0, BeatToNoteRow(4.0f), TAP_ORIGINAL_TAP);
  nd.SetTapNote(2, BeatToNoteRow(4.0f), TAP_ORIGINAL_MINE);
  // Beat 5: consecutive note (gap 0.5s <= 1.5s, no cue).
  nd.SetTapNote(1, BeatToNoteRow(5.0f), TAP_ORIGINAL_TAP);
  // Beat 10: after 2.5s gap, tap on col 1 (track 0) + mine on col 2.
  nd.SetTapNote(0, BeatToNoteRow(10.0f), TAP_ORIGINAL_TAP);
  nd.SetTapNote(1, BeatToNoteRow(10.0f), TAP_ORIGINAL_MINE);
  // Beat 15: after 2.5s gap, tap on col 4 (track 3).
  nd.SetTapNote(3, BeatToNoteRow(15.0f), TAP_ORIGINAL_TAP);

  // Apply mirror + ranged nomines as Player::ApplyWaitingTransforms() does
  // for timed course attacks (e.g., Driven / Energizer mirror, nomines).
  NoteDataUtil::Turn(
      nd, StepsType_dance_single, NoteDataUtil::mirror, BeatToNoteRow(8.0f),
      BeatToNoteRow(20.0f));
  NoteDataUtil::RemoveMines(nd, BeatToNoteRow(8.0f), BeatToNoteRow(20.0f));

  std::vector<ColumnCue> cues;
  ColumnCue::CalculateColumnCues(nd, &td, cues, 1.5f);

  const float t4 = td.GetElapsedTimeFromBeat(4.0f);
  const float t5 = td.GetElapsedTimeFromBeat(5.0f);
  const float t10 = td.GetElapsedTimeFromBeat(10.0f);
  const float t15 = td.GetElapsedTimeFromBeat(15.0f);

  ASSERT_EQ(cues.size(), 3u);

  // Cue 0: beat 4 mirrored (col 3 mine -> col 2, col 1 tap -> col 4);
  // mine outside [8, 20) is preserved.
  EXPECT_NEAR(cues[0].start_time_, 0.0f, 1e-4f);
  EXPECT_NEAR(cues[0].duration_, t4, 1e-4f);
  ASSERT_EQ(cues[0].columns_.size(), 2u);
  EXPECT_EQ(cues[0].columns_[0].col_num_, 2);
  EXPECT_EQ(cues[0].columns_[0].note_type_, TapNoteType_Mine);
  EXPECT_EQ(cues[0].columns_[1].col_num_, 4);
  EXPECT_EQ(cues[0].columns_[1].note_type_, TapNoteType_Tap);

  // Cue 1: beat 10 mirrored (col 1 -> col 4), and mine inside [8, 20) removed.
  EXPECT_NEAR(cues[1].start_time_, t5, 1e-4f);
  EXPECT_NEAR(cues[1].duration_, t10 - t5, 1e-4f);
  ASSERT_EQ(cues[1].columns_.size(), 1u);
  EXPECT_EQ(cues[1].columns_[0].col_num_, 4);
  EXPECT_EQ(cues[1].columns_[0].note_type_, TapNoteType_Tap);

  // Cue 2: beat 15 mirrored (col 4 -> col 1).
  EXPECT_NEAR(cues[2].start_time_, t10, 1e-4f);
  EXPECT_NEAR(cues[2].duration_, t15 - t10, 1e-4f);
  ASSERT_EQ(cues[2].columns_.size(), 1u);
  EXPECT_EQ(cues[2].columns_[0].col_num_, 1);
  EXPECT_EQ(cues[2].columns_[0].note_type_, TapNoteType_Tap);
}

TEST(ColumnCuesTest, NullTimingSafelyReturnsEmpty) {
  NoteData nd;
  nd.SetNumTracks(4);
  nd.SetTapNote(0, BeatToNoteRow(4.0f), TAP_ORIGINAL_TAP);

  std::vector<ColumnCue> cues;
  cues.emplace_back();
  ColumnCue::CalculateColumnCues(nd, nullptr, cues, 1.5f);
  EXPECT_TRUE(cues.empty());
}

}  // namespace
