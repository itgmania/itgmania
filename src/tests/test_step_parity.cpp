#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "GameConstantsAndTypes.h"
#include "NoteAnnotation.h"
#include "NoteData.h"
#include "NoteTypes.h"
#include "StepParity.h"
#include "TechCounts.h"
#include "TimingData.h"
#include "TimingSegments.h"

namespace {

TechCounts AnalyzePattern(
    StepsType steps_type, const std::vector<std::string>& pattern,
    float bpm = 120.0f, int rows_per_step = 24) {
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
  std::vector<NoteAnnotation> annotations;
  TechCounts::CalculateTechCountsFromRows(rows, layout, counts, annotations);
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

}  // namespace
