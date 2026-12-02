#include "NoteAnnotation.h"

#include <cstdint>
#include <cstring>

/**
 * Serializes a NoteAnnotation into an 11-byte representation
 *
 * bytes 1-4: beat
 * bytes 5-9: whereTheFeetAre
 * bytes 10-11: tech bitmask
 */
static void SerializeAnnotation(const NoteAnnotation& ann, uint8_t* dst) {
  // 4 bytes: beat (float)
  std::memcpy(dst, &ann.beat_, 4);

  // 5 bytes: whereTheFeetAre (int8_t each, -1 = no position)
  for (int i = 0; i < 5; i++) {
    dst[4 + i] = static_cast<uint8_t>(ann.where_the_feet_are_[i]);
  }

  // 2 bytes: tech bitmask
  uint16_t tech_mask = 0;
  for (TechCountsCategory cat : ann.tech_) {
    if (cat < NUM_TechCountsCategory) {
      tech_mask |= (1u << cat);
    }
  }
  dst[9] = tech_mask & 0xFF;
  dst[10] = (tech_mask >> 8) & 0xFF;
}

NoteAnnotation DeserializeAnnotation(const uint8_t* buf) {
  NoteAnnotation ann;
  size_t offset = 0;

  // 4 bytes: beat
  std::memcpy(&ann.beat_, &buf[offset], 4);
  offset += 4;

  // 5 bytes: whereTheFeetAre
  ann.where_the_feet_are_.resize(5);
  for (int i = 0; i < 5; i++) {
    ann.where_the_feet_are_[i] = static_cast<int8_t>(buf[offset++]);
  }

  // 2 bytes: tech bitmask
  uint16_t tech_mask = buf[offset] | (buf[offset + 1] << 8);
  ann.tech_.clear();
  for (int i = 0; i < NUM_TechCountsCategory; i++) {
    if (tech_mask & (1u << i)) {
      ann.tech_.push_back(static_cast<TechCountsCategory>(i));
    }
  }

  return ann;
}

void NoteAnnotation::Deserialize(
    const std::vector<uint8_t>& input, std::vector<NoteAnnotation>& out) {
  out.clear();
  if (input.size() % 11 != 0) {
    LOG->Warn(
        "Could not decode NoteAnnotations data. input.size() mod 11 = %zu",
        input.size() % 11);
    return;
  }

  size_t annotation_count = input.size() / 11;
  out.reserve(annotation_count);

  for (size_t i = 0; i < annotation_count; i++) {
    out.push_back(DeserializeAnnotation(&input[i * 11]));
  }
}

std::vector<uint8_t> NoteAnnotation::Serialize(
    const std::vector<NoteAnnotation>& annotations) {
  std::vector<uint8_t> output;
  output.reserve(annotations.size() * 11);
  for (const auto& ann : annotations) {
    uint8_t buf[11];
    SerializeAnnotation(ann, buf);
    output.insert(output.end(), buf, buf + sizeof(buf));
  }
  return output;
}
