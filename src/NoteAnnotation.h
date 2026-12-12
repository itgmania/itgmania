#ifndef NOTE_ANNOTATION_H
#define NOTE_ANNOTATION_H

#include <array>
#include <bitset>
#include <cstdint>

#include "StepParity.h"
#include "TechCountsCategory.h"

struct NoteAnnotation {
  float beat_ = 0.0f;
  std::array<int8_t, StepParity::NUM_Foot> where_the_feet_are_ = {
      StepParity::INVALID_COLUMN, StepParity::INVALID_COLUMN,
      StepParity::INVALID_COLUMN, StepParity::INVALID_COLUMN,
      StepParity::INVALID_COLUMN};
  std::bitset<NUM_TechCountsCategory> tech_;
};

#endif
