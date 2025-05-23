#ifndef NOTE_FIELD_PREVIEW_H
#define NOTE_FIELD_PREVIEW_H

#include "NoteData.h"
#include "NoteField.h"
#include "PlayerNumber.h"
#include "PlayerState.h"
#include "Steps.h"

// Let's create a convenience wrapper class exclusively for preview purposes.
// This lets us define a simpler interface for interacting with the object
// through lua.
class NoteFieldPreview : public NoteField {
 public:
  NoteFieldPreview();
  ~NoteFieldPreview();

  // Needed for REGISTER_ACTOR_CLASS
  void LoadFromNode(const XNode* node) override;
  void HandleMessage(const Message& msg) override;
  virtual NoteFieldPreview* Copy() const override;
  void DrawPrimitives() override;

  // Needed for LUA_REGISTER_DERIVED_CLASS.
  void PushSelf(lua_State* L) override;

  // Sets the note data to preview in the notefield from the specified steps.
  // Will optionally apply any transformations to the notedata if requested.
  // As a side effect, it will internally adjust the number of columns in the
  // dummy note data to match the incoming note data.
  void LoadSteps(Steps* steps, bool transform = false);

  void ApplyPlayerOptions(PlayerNumber player_number);

 private:
  void LoadNoteData(NoteData* node_data);

  // The preview mirrors the selected player's options without modifying the
  // live PlayerState used by gameplay.
  PlayerState preview_player_state_;

  // NOTE(teejusb): Would be nice if these were smart pointers, but unique_ptr
  // will implicitly delete the copy constructor/limit copying which is
  // required for lua bindings and shared_ptrs make the logic a bit hairy
  // without a significant refactor for underlying function calls.
  // For now, we'll manually memory manage ourselves.
  NoteData* dummy_note_data_;
  NoteData* loaded_note_data_;
};

#endif

/**
 * @file
 * @author teejusb (c) 2025
 * @section LICENSE
 * All rights reserved.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
