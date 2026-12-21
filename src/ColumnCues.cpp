#include "ColumnCues.h"

#include <vector>

#include "GameConstantsAndTypes.h"
#include "GameState.h"
#include "LuaManager.h"
#include "NoteData.h"
#include "NoteDataUtil.h"
#include "NoteTypes.h"

namespace {
void CalculateColumnCuesOnePlayer(
    const NoteData& in, const TimingData* timing, std::vector<ColumnCue>& out,
    float min_duration) {
  out.clear();
  if (timing == nullptr) {
    return;
  }

  NoteData::all_tracks_const_iterator curr_note =
      in.GetTapNoteRangeAllTracks(0, MAX_NOTE_ROW);
  int curr_row = -1;

  std::vector<ColumnCue> all_column_cues;
  ColumnCue current_cue;

  while (!curr_note.IsAtEnd()) {
    if (curr_note.Row() != curr_row) {
      if (current_cue.start_time_ != -1) {
        all_column_cues.push_back(current_cue);
      }
      current_cue = ColumnCue();
      current_cue.start_time_ =
          timing->GetElapsedTimeFromBeat(NoteRowToBeat(curr_note.Row()));
      curr_row = curr_note.Row();
    }

    if (curr_note->type_ == TapNoteType_Tap ||
        curr_note->type_ == TapNoteType_HoldHead ||
        curr_note->type_ == TapNoteType_Mine ||
        curr_note->type_ == TapNoteType_Lift) {
      current_cue.columns_.emplace_back(
          curr_note.Track() + 1, curr_note->type_);
    }

    ++curr_note;
  }

  // If there's a remaining columnCue from the last row, add it
  if (current_cue.start_time_ != -1) {
    all_column_cues.push_back(current_cue);
  }

  float previous_cue_time = 0;
  for (const ColumnCue& column_cue : all_column_cues) {
    float duration = column_cue.start_time_ - previous_cue_time;
    if (duration > min_duration || previous_cue_time == 0) {
      out.emplace_back(previous_cue_time, duration, column_cue.columns_);
    }
    previous_cue_time = column_cue.start_time_;
  }
}
}  // namespace

void ColumnCue::CalculateColumnCues(
    const NoteData& in, const TimingData* timing, std::vector<ColumnCue>& out,
    float min_duration) {
  CalculateColumnCuesOnePlayer(in, timing, out, min_duration);
}

void ColumnCue::CalculateColumnCues(
    const NoteData& in, TimingData* timing, std::vector<ColumnCue>& out,
    PlayerNumber pn, float min_duration, StepsType steps_type) {
  std::vector<NoteData> split_note_data;
  if (NoteDataUtil::SplitCompositeOrStackedNoteData(
          in, split_note_data, steps_type)) {
    CalculateColumnCuesOnePlayer(
        split_note_data[pn], timing, out, min_duration);
  } else {
    CalculateColumnCuesOnePlayer(in, timing, out, min_duration);
  }
}

void ColumnCue::PushColumnCuesToLua(
    lua_State* L, const std::vector<ColumnCue>& cues) {
  lua_createtable(L, cues.size(), 0);

  for (unsigned i = 0; i < cues.size(); i++) {
    lua_newtable(L);
    lua_pushstring(L, "startTime");
    lua_pushnumber(L, cues[i].start_time_);
    lua_settable(L, -3);

    lua_pushstring(L, "duration");
    lua_pushnumber(L, cues[i].duration_);
    lua_settable(L, -3);

    lua_pushstring(L, "columns");
    lua_createtable(L, cues[i].columns_.size(), 0);

    for (unsigned c = 0; c < cues[i].columns_.size(); c++) {
      lua_newtable(L);
      lua_pushstring(L, "colNum");
      lua_pushinteger(L, cues[i].columns_[c].col_num_);
      lua_settable(L, -3);

      lua_pushstring(L, "noteType");
      lua_pushinteger(L, cues[i].columns_[c].note_type_);
      lua_settable(L, -3);

      lua_rawseti(L, -2, c + 1);
    }

    lua_settable(L, -3);
    lua_rawseti(L, -2, i + 1);
  }
}
