#include "NoteFieldPreview.h"

#include "ActorUtil.h"
#include "GameState.h"
#include "LuaBinding.h"
#include "NoteData.h"
#include "NoteDataUtil.h"
#include "PlayerNumber.h"
#include "PlayerState.h"
#include "Song.h"
#include "Steps.h"
#include "Style.h"
#include "ThemeManager.h"
#include "TimingData.h"
#include "XmlFile.h"
#include "global.h"

REGISTER_ACTOR_CLASS(NoteFieldPreview);

NoteFieldPreview::NoteFieldPreview()
    : dummy_note_data_(new NoteData()), loaded_note_data_(nullptr) {
  // Keep an empty chart available when no compatible steps are selected.
  dummy_note_data_->Init();
  dummy_note_data_->SetNumTracks(4);
}

NoteFieldPreview::~NoteFieldPreview() {
  delete loaded_note_data_;
  delete dummy_note_data_;
}

void NoteFieldPreview::LoadFromNode(const XNode* node) {
  ActorFrame::LoadFromNode(node);

  // Match the standard Player notefield dimensions.
  const int receptor_y_standard =
      THEME->GetMetricF("Player", "ReceptorArrowsYStandard");
  const int receptor_y_reverse =
      THEME->GetMetricF("Player", "ReceptorArrowsYReverse");
  const int note_field_height = receptor_y_reverse - receptor_y_standard;

  y_reverse_offset_pixels_ = note_field_height;
  draw_distance_after_targets_pixels_ =
      THEME->GetMetricI("Player", "DrawDistanceAfterTargetsPixels");
  draw_distance_before_targets_pixels_ =
      THEME->GetMetricI("Player", "DrawDistanceBeforeTargetsPixels");

  ApplyPlayerOptions(PLAYER_1);
  Init(&preview_player_state_, note_field_height, false);

  LoadSteps(nullptr, false);
}

void NoteFieldPreview::HandleMessage(const Message& msg) {
  NoteField::HandleMessage(msg);
  if (msg.GetName() == "CurrentSongChanged") {
    // NoteField already subscribes to this message.
    LoadSteps(nullptr, false);
  }
}

void NoteFieldPreview::LoadSteps(Steps* steps, bool transform) {
  const PlayerState* player_state = GetPlayerState();
  if (steps == nullptr && player_state != nullptr) {
    const PlayerNumber player = player_state->player_number_;
    const Style* style = GAMESTATE->GetCurrentStyle(player);
    const Song* song = GAMESTATE->cur_song_;
    if (style != nullptr && song != nullptr) {
      const std::vector<Steps*>& candidates =
          song->GetStepsByStepsType(style->steps_type_);
      const Difficulty preferred_difficulty =
          GAMESTATE->preferred_difficulty_[player];
      for (Steps* candidate : candidates) {
        if (candidate->GetDifficulty() == preferred_difficulty) {
          steps = candidate;
          break;
        }
      }
      if (steps == nullptr && !candidates.empty()) {
        steps = candidates.front();
      }
    }
  }

  if (steps == nullptr) {
    LoadNoteData(dummy_note_data_);
  } else {
    // GetNoteData can lazily decompress the chart from its simfile.
    delete loaded_note_data_;
    loaded_note_data_ = new NoteData(steps->GetNoteData());
    TimingData* timing_data = steps->GetTimingData();
    float min_bpm;
    float max_bpm;
    timing_data->GetActualBPM(min_bpm, max_bpm);
    if (max_bpm > 0.0f) {
      preview_player_state_.read_bpm_ = max_bpm;
    }

    if (transform) {
      NoteDataUtil::TransformNoteData(
          *loaded_note_data_, *timing_data,
          player_state->player_options_.GetCurrent(), steps->steps_type_);
    }

    LoadNoteData(loaded_note_data_);
  }
}

void NoteFieldPreview::ApplyPlayerOptions(PlayerNumber player_number) {
  if (player_number < PLAYER_1 || player_number >= NUM_PlayerNumber) {
    return;
  }

  const PlayerState* player_state = GAMESTATE->player_state_[player_number];
  if (player_state == nullptr) {
    return;
  }

  // Copy the selected player's context and preferred options into the preview.
  preview_player_state_ = *player_state;
  preview_player_state_.SetPlayerNumber(player_number);

  // These caches describe the live gameplay chart, not the preview chart.
  preview_player_state_.cache_displayed_beat_.clear();
  preview_player_state_.cache_note_stat_.clear();
  if (preview_player_state_.read_bpm_ <= 0.0f) {
    preview_player_state_.read_bpm_ = 1.0f;
  }
  preview_player_state_.player_options_.Assign(
      ModsLevel_Preferred, player_state->player_options_.GetPreferred());
}

void NoteFieldPreview::LoadNoteData(NoteData* note_data) {
  if (note_data == nullptr) {
    return;
  }

  const Style* style =
      GAMESTATE->GetCurrentStyle(GetPlayerState()->player_number_);
  if (style == nullptr) {
    return;
  }

  const int expected_columns = style->cols_per_player_;

  // NoteField allocates its NoteDisplay arrays in Init(), using the style
  // active at that time. Rebuild them when a preview is reused after a style
  // change (for example, singles to doubles) before Load() rebuilds renderers.
  if (!column_renderers_.empty() &&
      static_cast<int>(column_renderers_.size()) != expected_columns) {
    Unload();
    Init(GetPlayerState(), y_reverse_offset_pixels_, false);
  }

  if (dummy_note_data_ == note_data) {
    if (dummy_note_data_->GetNumTracks() != expected_columns) {
      dummy_note_data_->SetNumTracks(expected_columns);
    }
  } else {
    // A style change can happen before Lua has supplied steps for the new
    // style. Keep the preview valid by showing its empty field until then.
    if (note_data->GetNumTracks() != expected_columns) {
      note_data = dummy_note_data_;
      dummy_note_data_->SetNumTracks(expected_columns);
    }
  }

  // Nothing to do if this exact note data is already loaded. Check after the
  // style refresh above so a style change still rebuilds the column displays.
  if (note_data == note_data_) {
    return;
  }

  if (dummy_note_data_ != note_data) {
    // If the number of columns in our dummy data is different, update it for
    // future updates.
    if (dummy_note_data_->GetNumTracks() != note_data->GetNumTracks()) {
      dummy_note_data_->SetNumTracks(note_data->GetNumTracks());
    }
  }

  Load(
      note_data, draw_distance_after_targets_pixels_,
      draw_distance_before_targets_pixels_);
}

void NoteFieldPreview::DrawPrimitives() {
  // GetDisplayedPosition() may use the private state in step-timing mode.
  if (GetPlayerState() == &preview_player_state_) {
    preview_player_state_.position_ = GAMESTATE->position_;
  }
  NoteField::DrawPrimitives();
}

class LunaNoteFieldPreview : public Luna<NoteFieldPreview> {
 public:
  static int LoadSteps(T* p, lua_State* L) {
    // Loading nullptr steps is equivalent to setting it to the dummy notedata.
    Steps* s = nullptr;
    bool transform = false;

    if (!lua_isnil(L, 1)) {
      s = Luna<Steps>::check(L, 1);
    }

    if (!lua_isnoneornil(L, 2)) {
      transform = BArg(2);
    }

    p->LoadSteps(s, transform);
    COMMON_RETURN_SELF;
  }

  static int ApplyPlayerOptions(T* p, lua_State* L) {
    PlayerNumber pn = Enum::Check<PlayerNumber>(L, 1);
    p->ApplyPlayerOptions(pn);
    COMMON_RETURN_SELF;
  }

  LunaNoteFieldPreview() {
    ADD_METHOD(LoadSteps);
    ADD_METHOD(ApplyPlayerOptions);
  }
};

LUA_REGISTER_DERIVED_CLASS(NoteFieldPreview, NoteField)
