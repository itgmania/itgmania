#ifndef STEP_PARITY_H
#define STEP_PARITY_H

#include <array>
#include <cstdint>
#include <vector>

#include "GameConstantsAndTypes.h"

class NoteData;
class TimingData;

namespace StepParity {

constexpr int INVALID_COLUMN = -1;
// Currently we only support 4-panel and 8-panel layouts. StepParity.cpp uses
// 8-bit column masks that assume MAX_COLUMNS <= 8.
constexpr int MAX_COLUMNS = 8;

enum Foot {
  Foot_None = 0,
  Foot_LeftHeel,
  Foot_LeftToe,
  Foot_RightHeel,
  Foot_RightToe,
  NUM_Foot,
  Foot_Invalid
};

constexpr std::array<Foot, 4> ALL_FEET = {
    Foot_LeftHeel, Foot_LeftToe, Foot_RightHeel, Foot_RightToe};

// Maps each foot part to the other part of the same foot
// (e.g. OTHER_PART_OF_FOOT[Foot_LeftHeel] == Foot_LeftToe).
constexpr std::array<Foot, NUM_Foot> OTHER_PART_OF_FOOT = {
    Foot_None, Foot_LeftToe, Foot_LeftHeel, Foot_RightToe, Foot_RightHeel};

struct StagePoint {
  float x_;
  float y_;
};

/// @brief Read-only geometry of a dance stage (panel coordinates and arrow
/// roles). Concrete instances are owned internally and retrieved via
/// GetStageLayout().
struct StageLayout {
  int column_count_ = 0;
  std::array<StagePoint, MAX_COLUMNS> columns_ = {};
  std::vector<int> up_arrows_;
  std::vector<int> down_arrows_;
  std::vector<int> side_arrows_;

  StagePoint averagePoint(int left_index, int right_index) const {
    if (left_index == INVALID_COLUMN && right_index == INVALID_COLUMN) {
      return {0.0f, 0.0f};
    }
    if (left_index == INVALID_COLUMN) {
      return columns_[right_index];
    }
    if (right_index == INVALID_COLUMN) {
      return columns_[left_index];
    }
    return {
        (columns_[left_index].x_ + columns_[right_index].x_) / 2.0f,
        (columns_[left_index].y_ + columns_[right_index].y_) / 2.0f,
    };
  }

  StageLayout(const StageLayout&) = delete;
  StageLayout& operator=(const StageLayout&) = delete;

 protected:
  StageLayout() = default;
  ~StageLayout() = default;
};

/// @brief Solved foot placement for a single note row, consumed by TechCounts.
struct Row {
  std::array<Foot, MAX_COLUMNS> columns_ = {};
  std::array<int8_t, NUM_Foot> where_the_feet_are_ = {
      INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN,
      INVALID_COLUMN};
  // Complete solver pose, including resting feet and ongoing holds.
  std::array<int8_t, NUM_Foot> pose_columns_ = {
      INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN,
      INVALID_COLUMN};
  float second_ = 0.0f;
  float beat_ = 0.0f;
  int note_count_ = 0;
};

/// @brief Returns the cached StageLayout for supported StepsTypes (dance
/// single, couple, double, routine), or nullptr if unsupported.
const StageLayout* GetStageLayout(StepsType type);

/// @brief Analyzes NoteData with the given StageLayout and TimingData,
/// returning the minimum-cost foot placement for each row.
std::vector<Row> Analyze(
    const StageLayout& layout, const NoteData& note_data,
    const TimingData& timing);

}  // namespace StepParity

#endif
