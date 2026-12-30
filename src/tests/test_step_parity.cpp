#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "GameConstantsAndTypes.h"
#include "NoteAnnotation.h"
#include "NoteData.h"
#include "NoteTypes.h"
#include "PlayerNumber.h"
#include "Song.h"
#include "StepParity.h"
#include "Steps.h"
#include "TechCounts.h"
#include "TimingData.h"
#include "TimingSegments.h"

namespace {

TechCounts AnalyzePattern(
    StepsType steps_type, const std::vector<std::string>& pattern,
    float bpm = 120.0f, int rows_per_step = 24,
    std::vector<NoteAnnotation>* annotations_out = nullptr) {
  const StepParity::StageLayout* layout =
      StepParity::GetStageLayout(steps_type);
  EXPECT_NE(layout, nullptr);

  NoteData nd;
  nd.SetNumTracks(layout->column_count_);
  for (size_t i = 0; i < pattern.size(); i++) {
    int row = static_cast<int>(i) * rows_per_step;
    for (int col = 0; col < layout->column_count_; col++) {
      char ch = pattern[i][col];
      if (ch == '1') {
        nd.SetTapNote(col, row, TAP_ORIGINAL_TAP);
      } else if (ch == 'M') {
        nd.SetTapNote(col, row, TAP_ORIGINAL_MINE);
      }
    }
  }

  TimingData timing;
  timing.AddSegment(BPMSegment(0, bpm));

  std::vector<StepParity::Row> rows = StepParity::Analyze(*layout, nd, timing);
  TechCounts counts;
  counts.Zero();
  TechCounts::CalculateTechCountsFromRows(
      rows, layout, counts, annotations_out);
  return counts;
}

TEST(StepParityTest, SingleCrossover) {
  // L R (establishes normal facing) then L D R D L -> one full crossover.
  TechCounts counts = AnalyzePattern(
      StepsType_dance_single,
      {"1000", "0001", "1000", "0100", "0001", "0100", "1000"});
  EXPECT_EQ(counts[TechCountsCategory_Crossovers], 1);
  EXPECT_EQ(counts[TechCountsCategory_FullCrossovers], 1);
  EXPECT_EQ(counts[TechCountsCategory_HalfCrossovers], 0);
  EXPECT_EQ(counts[TechCountsCategory_Doublesteps], 0);
  EXPECT_EQ(counts[TechCountsCategory_Footswitches], 0);
  EXPECT_EQ(counts[TechCountsCategory_Jacks], 0);
  EXPECT_EQ(counts[TechCountsCategory_Brackets], 0);
}

TEST(StepParityTest, SingleFootswitch) {
  // L U (mine on L) U R -> footswitch on U.
  TechCounts counts = AnalyzePattern(
      StepsType_dance_single, {"1000", "0010", "M010", "0001"}, 150.0f, 12);
  EXPECT_EQ(counts[TechCountsCategory_Footswitches], 1);
  EXPECT_EQ(counts[TechCountsCategory_UpFootswitches], 1);
  EXPECT_EQ(counts[TechCountsCategory_Crossovers], 0);
  EXPECT_EQ(counts[TechCountsCategory_Jacks], 0);
}

TEST(StepParityTest, SingleJack) {
  // L R R (16th notes at 120 BPM = 0.125s < JACK_CUTOFF) -> jack on R.
  TechCounts counts = AnalyzePattern(
      StepsType_dance_single, {"1000", "0001", "0001"}, 120.0f, 12);
  EXPECT_EQ(counts[TechCountsCategory_Jacks], 1);
  EXPECT_EQ(counts[TechCountsCategory_Crossovers], 0);
  EXPECT_EQ(counts[TechCountsCategory_Footswitches], 0);
  EXPECT_EQ(counts[TechCountsCategory_Doublesteps], 0);
}

TEST(StepParityTest, SingleBracket) {
  // L D (L+D+R bracket)
  TechCounts counts =
      AnalyzePattern(StepsType_dance_single, {"1000", "0100", "1101"});
  EXPECT_EQ(counts[TechCountsCategory_Brackets], 1);
  EXPECT_EQ(counts[TechCountsCategory_Crossovers], 0);
}

TEST(StepParityTest, DoubleBasicStream) {
  // Center alternating pattern across P1 and P2 pads (x_L < x_R throughout):
  // P1 R (LF), P2 L (RF), P1 D (LF), P2 U (RF), P1 L (LF), P2 R (RF).
  TechCounts counts = AnalyzePattern(
      StepsType_dance_double,
      {"00010000", "00001000", "01000000", "00000010", "10000000", "00000001"});
  EXPECT_EQ(counts[TechCountsCategory_Crossovers], 0);
  EXPECT_EQ(counts[TechCountsCategory_Doublesteps], 0);
  EXPECT_EQ(counts[TechCountsCategory_Footswitches], 0);
  EXPECT_EQ(counts[TechCountsCategory_Jacks], 0);
  EXPECT_EQ(counts[TechCountsCategory_Brackets], 0);
}

TEST(StepParityTest, EmptyChart) {
  TechCounts counts = AnalyzePattern(StepsType_dance_single, {});
  FOREACH_ENUM(TechCountsCategory, cat) { EXPECT_EQ(counts[cat], 0); }
}

TEST(StepParityTest, NoteAnnotations) {
  std::vector<NoteAnnotation> annotations;
  AnalyzePattern(
      StepsType_dance_single,
      {"1000", "0001", "1000", "0100", "0001", "0100", "1000"}, 120.0f, 24,
      &annotations);
  ASSERT_EQ(annotations.size(), 7u);
  EXPECT_FLOAT_EQ(annotations[0].beat_, 0.0f);
  EXPECT_FLOAT_EQ(annotations[4].beat_, 2.0f);
  EXPECT_EQ(annotations[0].where_the_feet_are_[StepParity::Foot_LeftHeel], 0);
  EXPECT_TRUE(annotations[4].tech_.test(TechCountsCategory_Crossovers));
  EXPECT_TRUE(annotations[4].tech_.test(TechCountsCategory_FullCrossovers));
  EXPECT_FALSE(annotations[4].tech_.test(TechCountsCategory_Jacks));
}

TEST(StepParityTest, StepsGetNoteAnnotationsOnDemand) {
  Song song;
  song.song_timing_.AddSegment(BPMSegment(0, 120.0f));

  Steps* single = song.CreateSteps();
  single->steps_type_ = StepsType_dance_single;
  single->SetSMNoteData("1000\n0001\n1000\n0100\n0001\n0100\n1000\n0000\n");
  song.AddSteps(single);

  std::vector<NoteAnnotation> annotations =
      single->GetNoteAnnotations(PLAYER_1);
  ASSERT_EQ(annotations.size(), 7u);
  EXPECT_FLOAT_EQ(annotations[0].beat_, 0.0f);
  EXPECT_TRUE(annotations[4].tech_.test(TechCountsCategory_FullCrossovers));

  Steps* couple = song.CreateSteps();
  couple->steps_type_ = StepsType_dance_couple;
  // P1 has 1 tap on beat 0; P2 has 2 taps on beats 0 and 1.
  couple->SetSMNoteData("10001000\n00000001\n00000000\n00000000\n");
  song.AddSteps(couple);

  EXPECT_EQ(couple->GetNoteAnnotations(PLAYER_1).size(), 1u);
  EXPECT_EQ(couple->GetNoteAnnotations(PLAYER_2).size(), 2u);

  Steps* pump = song.CreateSteps();
  pump->steps_type_ = StepsType_pump_single;
  pump->SetSMNoteData("10000\n01000\n00100\n00010\n");
  song.AddSteps(pump);

  EXPECT_TRUE(pump->GetNoteAnnotations(PLAYER_1).empty());
}

}  // namespace

TEST(StepParityTest, CompletePosePreservesHeldFootOnLaterRows) {
  const auto* layout = StepParity::GetStageLayout(StepsType_dance_single);
  NoteData notes;
  notes.SetNumTracks(4);
  TapNote hold = TAP_ORIGINAL_HOLD_HEAD;
  hold.duration_ = 192;
  notes.SetTapNote(0, 0, hold);
  notes.SetTapNote(3, 48, TAP_ORIGINAL_TAP);
  notes.SetTapNote(1, 96, TAP_ORIGINAL_TAP);
  TimingData timing;
  timing.AddSegment(BPMSegment(0, 120.0f));
  const auto rows = StepParity::Analyze(*layout, notes, timing);
  ASSERT_EQ(rows.size(), 3u);
  const auto held_foot = rows.front().columns_[0];
  ASSERT_NE(held_foot, StepParity::Foot_None);
  for (const auto& row : rows) {
    EXPECT_EQ(row.pose_columns_[held_foot], 0);
    for (int c = 0; c < 4; ++c) {
      if (row.columns_[c] != StepParity::Foot_None) {
        EXPECT_EQ(row.pose_columns_[row.columns_[c]], c);
      }
    }
  }
  EXPECT_EQ(rows.back().columns_[0], StepParity::Foot_None);
}
