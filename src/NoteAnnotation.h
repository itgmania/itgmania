#ifndef NOTE_ANNOTATION_H
#define NOTE_ANNOTATION_H

#include <array>
#include <cstdint>
#include <vector>

#include "StepParityDatastructs.h"
#include "TechCountsCategory.h"

struct NoteAnnotation {
  float beat_ = 0.0f;
  std::array<int8_t, StepParity::NUM_Foot> where_the_feet_are_ = {
      StepParity::INVALID_COLUMN, StepParity::INVALID_COLUMN,
      StepParity::INVALID_COLUMN, StepParity::INVALID_COLUMN,
      StepParity::INVALID_COLUMN};
  std::vector<TechCountsCategory> tech_;

  static void Deserialize(
      const std::vector<uint8_t>& input, std::vector<NoteAnnotation>& out);
  static std::vector<uint8_t> Serialize(
      const std::vector<NoteAnnotation>& annotations);
};

#endif
