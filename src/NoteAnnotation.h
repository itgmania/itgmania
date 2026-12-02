#ifndef NOTE_ANNOTATION_H
#define NOTE_ANNOTATION_H

#include <cstdint>
#include <vector>

#include "StepParityDatastructs.h"
#include "TechCountsCategory.h"

struct NoteAnnotation {
  float beat_;
  std::vector<int8_t> where_the_feet_are_;
  std::vector<TechCountsCategory> tech_;

  static void Deserialize(
      const std::vector<uint8_t>& input, std::vector<NoteAnnotation>& out);
  static std::vector<uint8_t> Serialize(
      const std::vector<NoteAnnotation>& annotations);
};

#endif
