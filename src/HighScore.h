#ifndef HIGH_SCORE_H
#define HIGH_SCORE_H

#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "DateTime.h"
#include "GameConstantsAndTypes.h"
#include "Grade.h"
#include "PlayerNumber.h"
#include "RadarValues.h"
#include "global.h"

class XNode;
struct lua_State;

/** @brief The high score that is earned by a player.
 *
 * This is scoring data that is persisted between sessions. */
struct HighScore {
  /**
   * @brief Retrieve the name of the player that set the high score.
   * @return the name of the player. */
  std::string GetName() const { return name_; }
  /**
   * @brief Retrieve the grade earned from this score.
   * @return the grade.
   */
  Grade GetGrade() const { return grade_; }
  /**
   * @brief Retrieve the score earned.
   * @return the score. */
  unsigned int GetScore() const { return score_; }
  /**
   * @brief Determine if any judgments were tallied during this run.
   * @return true if no judgments were recorded, false otherwise. */
  bool IsEmpty() const;
  float GetPercentDP() const { return percent_dp_; }
  /**
   * @brief Determine how many seconds the player had left in Survival mode.
   * @return the number of seconds left. */
  float GetSurviveSeconds() const { return survive_seconds_; }
  float GetSurvivalSeconds() const {
    return survive_seconds_ + life_remaining_seconds_;
  }
  unsigned int GetMaxCombo() const { return max_combo_; }
  StageAward GetStageAward() const { return stage_award_; }
  PeakComboAward GetPeakComboAward() const { return peak_combo_award_; }
  /**
   * @brief Get the modifiers used for this run.
   * @return the modifiers. */
  std::string GetModifiers() const { return modifiers_; }
  DateTime GetDateTime() const { return date_time_; }
  int GetTapNoteScore(TapNoteScore tns) const { return tap_note_scores_[tns]; }
  int GetHoldNoteScore(HoldNoteScore hns) const {
    return hold_note_scores_[hns];
  }
  const RadarValues& GetRadarValues() const { return radar_values_; }
  float GetLifeRemainingSeconds() const { return life_remaining_seconds_; }
  /**
   * @brief Determine if this score was from a situation that would cause
   * disqualification.
   * @return true if the score would be disqualified, false otherwise. */
  bool GetDisqualified() const { return disqualified_; }
  bool IsRoutine() const { return static_cast<bool>(routine_data_); }

  /**
   * @brief Set the name of the Player that earned the score.
   * @param name the name of the Player. */
  void SetName(const std::string& name) { name_ = name; }
  void SetGrade(Grade g) { grade_ = g; }
  void SetScore(unsigned int score) { score_ = score; }
  void SetPercentDP(float f) { percent_dp_ = f; }
  void SetAliveSeconds(float f) { survive_seconds_ = f; }
  void SetMaxCombo(unsigned int i) { max_combo_ = i; }
  void SetStageAward(StageAward a) { stage_award_ = a; }
  void SetPeakComboAward(PeakComboAward a) { peak_combo_award_ = a; }
  void SetModifiers(std::string s) { modifiers_ = std::move(s); }
  void SetDateTime(DateTime d) { date_time_ = d; }
  void SetPlayerGuid(std::string s) { player_guid_ = std::move(s); }
  void SetMachineGuid(std::string s) { machine_guid_ = std::move(s); }
  void SetProductID(int i) { product_id_ = i; }
  void SetTapNoteScore(TapNoteScore tns, int i) { tap_note_scores_[tns] = i; }
  void SetHoldNoteScore(HoldNoteScore hns, int i) {
    hold_note_scores_[hns] = i;
  }
  void SetRadarValues(const RadarValues& rv) { radar_values_ = rv; }
  void SetLifeRemainingSeconds(float f) { life_remaining_seconds_ = f; }
  void SetDisqualified(bool b) { disqualified_ = b; }
  void SetRoutine(bool b) {
    if (b) {
      routine_data_.Ensure();
    } else {
      routine_data_.Reset();
    }
  }

  // Getters and setters for player attributes (routine mode)
  std::string GetPlayerGuid(const PlayerNumber& pn) const {
    if (!routine_data_ || pn < 0 || pn >= NUM_PLAYERS) {
      return "";
    }
    return (*routine_data_)[pn].player_guid_;
  }
  void SetPlayerGrade(const PlayerNumber& pn, const Grade g) {
    routine_data_.Ensure()[pn].grade_ = g;
  }
  void SetPlayerScore(const PlayerNumber& pn, unsigned int score) {
    routine_data_.Ensure()[pn].score_ = score;
  }
  void SetPlayerPercentDP(const PlayerNumber& pn, float f) {
    routine_data_.Ensure()[pn].percent_dp_ = f;
  }
  void SetPlayerMaxCombo(const PlayerNumber& pn, unsigned int i) {
    routine_data_.Ensure()[pn].max_combo_ = i;
  }
  void SetPlayerGuid(const PlayerNumber& pn, const std::string& guid) {
    routine_data_.Ensure()[pn].player_guid_ = guid;
  }
  void SetPlayerTapNoteScore(
      const PlayerNumber& pn, const TapNoteScore tap_note_score, int i) {
    routine_data_.Ensure()[pn].tap_note_scores_[tap_note_score] = i;
  }
  void SetPlayerHoldNoteScore(
      const PlayerNumber& pn, const HoldNoteScore hold_note_score, int i) {
    routine_data_.Ensure()[pn].hold_note_scores_[hold_note_score] = i;
  }

  /* We normally don't give direct access to the members.  We need this one
   * for NameToFillIn; use a special accessor so it's easy to find where this
   * is used. */
  std::string* GetNameMutable() { return &name_; }
  const std::string* GetNameMutable() const { return &name_; }

  bool operator<(const HighScore& other) const;
  bool operator>=(const HighScore& other) const;
  bool operator==(const HighScore& other) const;
  bool operator!=(const HighScore& other) const { return !(*this == other); }

  XNode* CreateNode() const;
  void LoadFromNode(const XNode* node);

  std::string GetDisplayName() const;

  // Lua
  void PushSelf(lua_State* L);

 private:
  struct RoutinePlayerData {
    Grade grade_ = Grade_NoData;
    unsigned int score_ = 0;
    float percent_dp_ = 0.0f;
    unsigned int max_combo_ = 0;
    std::string player_guid_;
    std::array<int, NUM_TapNoteScore> tap_note_scores_{};
    std::array<int, NUM_HoldNoteScore> hold_note_scores_{};

    bool operator==(const RoutinePlayerData& other) const {
      return grade_ == other.grade_ && score_ == other.score_ &&
             percent_dp_ == other.percent_dp_ &&
             max_combo_ == other.max_combo_ &&
             player_guid_ == other.player_guid_ &&
             tap_note_scores_ == other.tap_note_scores_ &&
             hold_note_scores_ == other.hold_note_scores_;
    }
  };

  using RoutineData = std::array<RoutinePlayerData, NUM_PLAYERS>;

  struct RoutineDataPtr {
    std::unique_ptr<RoutineData> ptr_;

    RoutineDataPtr() = default;
    RoutineDataPtr(const RoutineDataPtr& other)
        : ptr_(
              other.ptr_ ? std::make_unique<RoutineData>(*other.ptr_)
                         : nullptr) {}
    RoutineDataPtr& operator=(const RoutineDataPtr& other) {
      if (this != &other) {
        if (other.ptr_) {
          if (ptr_) {
            *ptr_ = *other.ptr_;
          } else {
            ptr_ = std::make_unique<RoutineData>(*other.ptr_);
          }
        } else {
          ptr_.reset();
        }
      }
      return *this;
    }
    RoutineDataPtr(RoutineDataPtr&&) noexcept = default;
    RoutineDataPtr& operator=(RoutineDataPtr&&) noexcept = default;
    ~RoutineDataPtr() = default;

    explicit operator bool() const { return ptr_ != nullptr; }
    const RoutineData& operator*() const { return *ptr_; }
    RoutineData& Ensure() {
      if (!ptr_) {
        ptr_ = std::make_unique<RoutineData>();
      }
      return *ptr_;
    }
    void Reset() { ptr_.reset(); }

    bool operator==(const RoutineDataPtr& other) const {
      if (ptr_ == other.ptr_) {
        return true;
      }
      return ptr_ && other.ptr_ && *ptr_ == *other.ptr_;
    }
  };

  std::string name_;  // name that shows in the machine's ranking screen
  Grade grade_ = Grade_NoData;
  unsigned int score_ = 0;
  float percent_dp_ = 0.0f;
  float survive_seconds_ = 0.0f;
  unsigned int max_combo_ = 0;  // maximum combo obtained [SM5 alpha 1a+]
  StageAward stage_award_ = StageAward_Invalid;  // stage award [SM5 alpha 1a+]
  PeakComboAward peak_combo_award_ =
      PeakComboAward_Invalid;  // peak combo award [SM5 alpha 1a+]
  std::string modifiers_;
  DateTime date_time_;       // return value of time() when screenshot was taken
  std::string player_guid_;  // who made this high score
  std::string machine_guid_;  // where this high score was made
  int product_id_ = 0;
  std::array<int, NUM_TapNoteScore> tap_note_scores_{};
  std::array<int, NUM_HoldNoteScore> hold_note_scores_{};
  RadarValues radar_values_;
  float life_remaining_seconds_ = 0.0f;
  bool disqualified_ = false;
  RoutineDataPtr routine_data_;
};

/** @brief The list of high scores */
struct HighScoreList {
 public:
  /**
   * @brief Set up the HighScore List with default values.
   *
   * This used to call Init(), but it's better to be explicit here. */
  HighScoreList()
      : high_scores_(),
        high_grade_(Grade_NoData),
        num_times_played_(0),
        last_played_() {}

  void Init();

  int GetNumTimesPlayed() const { return num_times_played_; }
  DateTime GetLastPlayed() const {
    ASSERT(
        num_times_played_ >
        0);  // don't call this unless the song has been played
    return last_played_;
  }
  const HighScore& GetTopScore() const;

  void AddHighScore(HighScore hs, int& index_out, bool is_machine);
  void IncrementPlayCount(DateTime last_played);
  void RemoveAllButOneOfEachName();
  void ClampSize(bool is_machine);

  void MergeFromOtherHSL(HighScoreList& other, bool is_machine);

  XNode* CreateNode() const;
  void LoadFromNode(const XNode* node);

  std::vector<HighScore> high_scores_;
  Grade high_grade_;

  // Lua
  void PushSelf(lua_State* L);

 private:
  int num_times_played_;
  DateTime last_played_;  // meaningless if iNumTimesPlayed == 0
};

/** @brief the picture taken of the high score. */
struct Screenshot {
  /** @brief the filename of the screen shot. There is no directory part. */
  std::string file_name_;
  /** @brief The MD5 hash of the screen shot file above. */
  std::string md5_;
  /** @brief The actual high score in question. */
  HighScore high_score_;

  XNode* CreateNode() const;
  void LoadFromNode(const XNode* node);
  bool operator<(const Screenshot& rhs) const {
    return high_score_.GetDateTime() < rhs.high_score_.GetDateTime();
  }

  bool operator==(const Screenshot& rhs) const {
    return file_name_ == rhs.file_name_;
  }
};

#endif

/**
 * @file
 * @author Chris Danford (c) 2004
 * @section LICENSE
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, and/or sell copies of the Software, and to permit persons to
 * whom the Software is furnished to do so, provided that the above
 * copyright notice(s) and this permission notice appear in all copies of
 * the Software and that both the above copyright notice(s) and this
 * permission notice appear in supporting documentation.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
 * THIRD PARTY RIGHTS. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS
 * INCLUDED IN THIS NOTICE BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT
 * OR CONSEQUENTIAL DAMAGES, OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS
 * OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
 * OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */
