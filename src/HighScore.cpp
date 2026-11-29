#include "HighScore.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "EnumHelper.h"
#include "GameConstantsAndTypes.h"
#include "Grade.h"
#include "LuaManager.h"
#include "PlayerNumber.h"
#include "PrefsManager.h"
#include "RadarValues.h"
#include "RageLog.h"
#include "RageUtil.h"
#include "ThemeMetric.h"
#include "XmlFile.h"
#include "global.h"

ThemeMetric<std::string> EMPTY_NAME("HighScore", "EmptyName");

bool HighScore::IsEmpty() const {
  if (tap_note_scores_[TNS_W1] || tap_note_scores_[TNS_W2] ||
      tap_note_scores_[TNS_W3] || tap_note_scores_[TNS_W4] ||
      tap_note_scores_[TNS_W5]) {
    return false;
  }
  if (hold_note_scores_[HNS_Held] > 0) {
    return false;
  }
  return true;
}

bool HighScore::operator<(const HighScore& other) const {
  /* Make sure we treat AAAA as higher than AAA, even though the score
   * is the same. */
  if (PREFSMAN->percentage_scoring_) {
    if (GetPercentDP() != other.GetPercentDP()) {
      return GetPercentDP() < other.GetPercentDP();
    }
  } else {
    if (GetScore() != other.GetScore()) {
      return GetScore() < other.GetScore();
    }
  }

  return GetGrade() < other.GetGrade();
}

bool HighScore::operator>=(const HighScore& other) const {
  return !operator<(other);
}

bool HighScore::operator==(const HighScore& other) const {
  return name_ == other.name_ && grade_ == other.grade_ &&
         score_ == other.score_ && max_combo_ == other.max_combo_ &&
         stage_award_ == other.stage_award_ &&
         peak_combo_award_ == other.peak_combo_award_ &&
         percent_dp_ == other.percent_dp_ &&
         survive_seconds_ == other.survive_seconds_ &&
         modifiers_ == other.modifiers_ && date_time_ == other.date_time_ &&
         player_guid_ == other.player_guid_ &&
         machine_guid_ == other.machine_guid_ &&
         product_id_ == other.product_id_ &&
         tap_note_scores_ == other.tap_note_scores_ &&
         hold_note_scores_ == other.hold_note_scores_ &&
         radar_values_ == other.radar_values_ &&
         life_remaining_seconds_ == other.life_remaining_seconds_ &&
         disqualified_ == other.disqualified_ &&
         routine_data_ == other.routine_data_;
}

XNode* HighScore::CreateNode() const {
  XNode* node = new XNode("HighScore");
  const bool write_simple_values = RadarValues::WRITE_SIMPLE_VALIES;
  const bool write_complex_values = RadarValues::WRITE_COMPLEX_VALIES;

  // TRICKY:  Don't write "name to fill in" markers.
  node->AppendChild("Name", IsRankingToFillIn(name_) ? std::string("") : name_);
  node->AppendChild("Grade", GradeToString(grade_));
  node->AppendChild("Score", score_);
  node->AppendChild("PercentDP", percent_dp_);
  node->AppendChild("SurviveSeconds", survive_seconds_);
  node->AppendChild("MaxCombo", max_combo_);
  node->AppendChild("StageAward", StageAwardToString(stage_award_));
  node->AppendChild(
      "PeakComboAward", PeakComboAwardToString(peak_combo_award_));
  node->AppendChild("Modifiers", modifiers_);
  node->AppendChild("DateTime", date_time_.GetString());
  node->AppendChild("PlayerGuid", player_guid_);
  node->AppendChild("MachineGuid", machine_guid_);
  node->AppendChild("ProductID", product_id_);
  XNode* tap_note_scores = node->AppendChild("TapNoteScores");
  FOREACH_ENUM(TapNoteScore, tns) {
    if (tns != TNS_None) {  // HACK: don't save meaningless "none" count
      tap_note_scores->AppendChild(
          TapNoteScoreToString(tns), tap_note_scores_[tns]);
    }
  }
  XNode* hold_note_scores = node->AppendChild("HoldNoteScores");
  FOREACH_ENUM(HoldNoteScore, hns) {
    if (hns != HNS_None) {  // HACK: don't save meaningless "none" count
      hold_note_scores->AppendChild(
          HoldNoteScoreToString(hns), hold_note_scores_[hns]);
    }
  }
  node->AppendChild(
      radar_values_.CreateNode(write_simple_values, write_complex_values));
  node->AppendChild("LifeRemainingSeconds", life_remaining_seconds_);
  node->AppendChild("Disqualified", disqualified_);
  if (routine_data_) {
    XNode* routine_node = node->AppendChild("RoutineData");
    // Loop through each player and add their specific data to "RoutineData"
    FOREACH_PlayerNumber(pn) {
      const RoutinePlayerData& player = (*routine_data_)[pn];
      XNode* player_node = routine_node->AppendChild(PlayerNumberToString(pn));
      player_node->AppendChild("Grade", GradeToString(player.grade_));
      player_node->AppendChild("Score", player.score_);
      player_node->AppendChild("PercentDP", player.percent_dp_);
      player_node->AppendChild("MaxCombo", player.max_combo_);
      player_node->AppendChild("PlayerGuid", player.player_guid_);

      XNode* routine_tap_note_scores =
          player_node->AppendChild("TapNoteScores");
      FOREACH_ENUM(TapNoteScore, tns) {
        if (tns != TNS_None) {  // HACK: don't save meaningless "none" count
          routine_tap_note_scores->AppendChild(
              TapNoteScoreToString(tns), player.tap_note_scores_[tns]);
        }
      }
      XNode* routine_hold_note_scores =
          player_node->AppendChild("HoldNoteScores");
      FOREACH_ENUM(HoldNoteScore, hns) {
        if (hns != HNS_None) {  // HACK: don't save meaningless "none" count
          routine_hold_note_scores->AppendChild(
              HoldNoteScoreToString(hns), player.hold_note_scores_[hns]);
        }
      }
    }
  }
  return node;
}

void HighScore::LoadFromNode(const XNode* node) {
  ASSERT(node->GetName() == "HighScore");

  *this = HighScore();

  std::string s;

  node->GetChildValue("Name", name_);
  if (node->GetChildValue("Grade", s)) {
    grade_ = StringToGrade(s);
  }
  node->GetChildValue("Score", score_);
  node->GetChildValue("PercentDP", percent_dp_);
  node->GetChildValue("SurviveSeconds", survive_seconds_);
  node->GetChildValue("MaxCombo", max_combo_);
  if (node->GetChildValue("StageAward", s)) {
    stage_award_ = StringToStageAward(s);
  }
  if (node->GetChildValue("PeakComboAward", s)) {
    peak_combo_award_ = StringToPeakComboAward(s);
  }
  node->GetChildValue("Modifiers", modifiers_);
  if (node->GetChildValue("DateTime", s)) {
    date_time_.FromString(s);
  }
  node->GetChildValue("PlayerGuid", player_guid_);
  node->GetChildValue("MachineGuid", machine_guid_);
  node->GetChildValue("ProductID", product_id_);
  const XNode* tap_note_scores = node->GetChild("TapNoteScores");
  if (tap_note_scores) {
    FOREACH_ENUM(TapNoteScore, tns) {
      tap_note_scores->GetChildValue(
          TapNoteScoreToString(tns), tap_note_scores_[tns]);
    }
  }
  const XNode* hold_note_scores = node->GetChild("HoldNoteScores");
  if (hold_note_scores) {
    FOREACH_ENUM(HoldNoteScore, hns) {
      hold_note_scores->GetChildValue(
          HoldNoteScoreToString(hns), hold_note_scores_[hns]);
    }
  }
  const XNode* radar_values = node->GetChild("RadarValues");
  if (radar_values) {
    radar_values_.LoadFromNode(radar_values);
  }
  node->GetChildValue("LifeRemainingSeconds", life_remaining_seconds_);
  node->GetChildValue("Disqualified", disqualified_);

  // Validate input.
  grade_ = std::clamp(grade_, Grade_Tier01, Grade_Failed);
  const XNode* routine_node = node->GetChild("RoutineData");

  if (routine_node) {
    // Load player-specific data
    RoutineData& routine_data = routine_data_.Ensure();
    FOREACH_PlayerNumber(pn) {
      const XNode* player_node =
          routine_node->GetChild(PlayerNumberToString(pn));
      if (player_node) {
        RoutinePlayerData& player = routine_data[pn];
        std::string grade_str;
        if (player_node->GetChildValue("Grade", grade_str)) {
          player.grade_ = StringToGrade(grade_str);
        }
        player_node->GetChildValue("Score", player.score_);
        LOG->Trace("Loaded player score %d", player.score_);
        player_node->GetChildValue("PercentDP", player.percent_dp_);
        LOG->Trace("Loaded player percentDP %f", player.percent_dp_);
        player_node->GetChildValue("MaxCombo", player.max_combo_);
        LOG->Trace("Loaded player maxCombo %d", player.max_combo_);
        player_node->GetChildValue("PlayerGuid", player.player_guid_);

        const XNode* p_tap_note_scores = player_node->GetChild("TapNoteScores");
        if (p_tap_note_scores) {
          FOREACH_ENUM(TapNoteScore, tns) {
            p_tap_note_scores->GetChildValue(
                TapNoteScoreToString(tns), player.tap_note_scores_[tns]);
          }
        }

        const XNode* p_hold_note_scores =
            player_node->GetChild("HoldNoteScores");
        if (p_hold_note_scores) {
          FOREACH_ENUM(HoldNoteScore, hns) {
            p_hold_note_scores->GetChildValue(
                HoldNoteScoreToString(hns), player.hold_note_scores_[hns]);
          }
        }
      }
    }
  }
}

std::string HighScore::GetDisplayName() const {
  if (name_.empty()) {
    return EMPTY_NAME;
  } else {
    return name_;
  }
}

/* begin HighScoreList */
void HighScoreList::Init() {
  num_times_played_ = 0;
  high_scores_.clear();
  high_grade_ = Grade_NoData;
}

void HighScoreList::AddHighScore(
    HighScore hs, int& index_out, bool is_machine) {
  int i;
  for (i = 0; i < (int)high_scores_.size(); i++) {
    if (hs >= high_scores_[i]) {
      break;
    }
  }
  const int max_scores = is_machine
                             ? PREFSMAN->max_high_scores_per_list_for_machine_
                             : PREFSMAN->max_high_scores_per_list_for_player_;
  const Grade grade = hs.GetGrade();
  if (i < max_scores) {
    high_scores_.insert(high_scores_.begin() + i, std::move(hs));
    index_out = i;

    // Delete extra machine high scores in RemoveAllButOneOfEachNameAndClampSize
    // and not here so that we don't end up with less than iMaxScores after
    // removing HighScores with duplicate names.
    //
    if (!is_machine) {
      ClampSize(is_machine);
    }
  }
  high_grade_ = std::min(grade, high_grade_);
}

void HighScoreList::IncrementPlayCount(DateTime last_played) {
  last_played_ = last_played;
  num_times_played_++;
}

const HighScore& HighScoreList::GetTopScore() const {
  if (high_scores_.empty()) {
    static const HighScore hs;
    return hs;
  } else {
    return high_scores_[0];
  }
}

XNode* HighScoreList::CreateNode() const {
  XNode* node = new XNode("HighScoreList");

  node->AppendChild("NumTimesPlayed", num_times_played_);
  node->AppendChild("LastPlayed", last_played_.GetString());
  if (high_grade_ != Grade_NoData) {
    node->AppendChild("HighGrade", GradeToString(high_grade_));
  }

  for (unsigned i = 0; i < high_scores_.size(); i++) {
    const HighScore& hs = high_scores_[i];
    node->AppendChild(hs.CreateNode());
  }

  return node;
}

void HighScoreList::LoadFromNode(const XNode* high_score_list) {
  Init();

  ASSERT(high_score_list->GetName() == "HighScoreList");
  FOREACH_CONST_Child(high_score_list, p) {
    const std::string& name = p->GetName();
    if (name == "NumTimesPlayed") {
      p->GetTextValue(num_times_played_);
    } else if (name == "LastPlayed") {
      std::string s;
      p->GetTextValue(s);
      last_played_.FromString(s);
    } else if (name == "HighGrade") {
      std::string s;
      p->GetTextValue(s);
      high_grade_ = StringToGrade(s);
    } else if (name == "HighScore") {
      high_scores_.emplace_back();
      high_scores_.back().LoadFromNode(p);

      high_grade_ = std::min(high_scores_.back().GetGrade(), high_grade_);
    }
  }
}

void HighScoreList::RemoveAllButOneOfEachName() {
  for (std::vector<HighScore>::iterator i = high_scores_.begin();
       i != high_scores_.end(); ++i) {
    for (std::vector<HighScore>::iterator j = i + 1; j != high_scores_.end();
         j++) {
      if (i->GetName() == j->GetName()) {
        j--;
        high_scores_.erase(j + 1);
      }
    }
  }
}

void HighScoreList::ClampSize(bool is_machine) {
  const int max_scores = is_machine
                             ? PREFSMAN->max_high_scores_per_list_for_machine_
                             : PREFSMAN->max_high_scores_per_list_for_player_;
  if (high_scores_.size() > unsigned(max_scores)) {
    high_scores_.erase(high_scores_.begin() + max_scores, high_scores_.end());
  }
}

void HighScoreList::MergeFromOtherHSL(HighScoreList& other, bool is_machine) {
  num_times_played_ += other.num_times_played_;
  if (other.last_played_ > last_played_) {
    last_played_ = other.last_played_;
  }
  if (other.high_grade_ > high_grade_) {
    high_grade_ = other.high_grade_;
  }
  high_scores_.insert(
      high_scores_.end(), other.high_scores_.begin(), other.high_scores_.end());
  std::sort(high_scores_.begin(), high_scores_.end());
  // Remove non-unique scores because they probably come from an accidental
  // repeated merge. -Kyz
  std::vector<HighScore>::iterator unique_end =
      std::unique(high_scores_.begin(), high_scores_.end());
  high_scores_.erase(unique_end, high_scores_.end());
  // Reverse it because sort moved the lesser scores to the top.
  std::reverse(high_scores_.begin(), high_scores_.end());

  if (!PREFSMAN->allow_multiple_high_score_with_same_name_) {
    // erase all but the highest score for each name
    RemoveAllButOneOfEachName();
  }
  ClampSize(is_machine);
}

XNode* Screenshot::CreateNode() const {
  XNode* node = new XNode("Screenshot");

  // TRICKY:  Don't write "name to fill in" markers.
  node->AppendChild("FileName", file_name_);
  node->AppendChild("MD5", md5_);
  node->AppendChild(high_score_.CreateNode());

  return node;
}

void Screenshot::LoadFromNode(const XNode* node) {
  ASSERT(node->GetName() == "Screenshot");

  node->GetChildValue("FileName", file_name_);
  node->GetChildValue("MD5", md5_);
  const XNode* high_score = node->GetChild("HighScore");
  if (high_score) {
    high_score_.LoadFromNode(high_score);
  }
}

// lua start
#include "LuaBinding.h"

/** @brief Allow Lua to have access to the HighScore. */
class LunaHighScore : public Luna<HighScore> {
 public:
  static int GetName(T* p, lua_State* L) {
    lua_pushstring(L, p->GetName().c_str());
    return 1;
  }
  static int GetScore(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetScore());
    return 1;
  }
  static int GetPercentDP(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetPercentDP());
    return 1;
  }
  static int GetDate(T* p, lua_State* L) {
    lua_pushstring(L, p->GetDateTime().GetString().c_str());
    return 1;
  }
  static int GetSurvivalSeconds(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetSurvivalSeconds());
    return 1;
  }
  static int IsFillInMarker(T* p, lua_State* L) {
    bool is_fill_in_marker = false;
    FOREACH_PlayerNumber(pn) is_fill_in_marker |=
        p->GetName() == RANKING_TO_FILL_IN_MARKER[pn];
    lua_pushboolean(L, is_fill_in_marker);
    return 1;
  }
  static int GetMaxCombo(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetMaxCombo());
    return 1;
  }
  static int GetModifiers(T* p, lua_State* L) {
    lua_pushstring(L, p->GetModifiers().c_str());
    return 1;
  }
  static int GetTapNoteScore(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetTapNoteScore(Enum::Check<TapNoteScore>(L, 1)));
    return 1;
  }
  static int GetHoldNoteScore(T* p, lua_State* L) {
    lua_pushnumber(L, p->GetHoldNoteScore(Enum::Check<HoldNoteScore>(L, 1)));
    return 1;
  }
  static int GetRadarValues(T* p, lua_State* L) {
    RadarValues& rv = const_cast<RadarValues&>(p->GetRadarValues());
    rv.PushSelf(L);
    return 1;
  }
  static int GetPlayerGuid(T* p, lua_State* L) {
    PlayerNumber pn = Enum::Check<PlayerNumber>(L, 1);
    lua_pushstring(L, p->GetPlayerGuid(pn).c_str());
    return 1;
  }
  DEFINE_METHOD(GetGrade, GetGrade())
  DEFINE_METHOD(GetStageAward, GetStageAward())
  DEFINE_METHOD(GetPeakComboAward, GetPeakComboAward())

  LunaHighScore() {
    ADD_METHOD(GetName);
    ADD_METHOD(GetScore);
    ADD_METHOD(GetPercentDP);
    ADD_METHOD(GetDate);
    ADD_METHOD(GetSurvivalSeconds);
    ADD_METHOD(IsFillInMarker);
    ADD_METHOD(GetModifiers);
    ADD_METHOD(GetTapNoteScore);
    ADD_METHOD(GetHoldNoteScore);
    ADD_METHOD(GetRadarValues);
    ADD_METHOD(GetPlayerGuid);
    ADD_METHOD(GetGrade);
    ADD_METHOD(GetMaxCombo);
    ADD_METHOD(GetStageAward);
    ADD_METHOD(GetPeakComboAward);
  }
};

LUA_REGISTER_CLASS(HighScore)

/** @brief Allow Lua to have access to the HighScoreList. */
class LunaHighScoreList : public Luna<HighScoreList> {
 public:
  static int GetHighScores(T* p, lua_State* L) {
    lua_newtable(L);
    for (int i = 0; i < (int)p->high_scores_.size(); ++i) {
      p->high_scores_[i].PushSelf(L);
      lua_rawseti(L, -2, i + 1);
    }

    return 1;
  }

  static int GetHighestScoreOfName(T* p, lua_State* L) {
    std::string name = SArg(1);
    for (size_t i = 0; i < p->high_scores_.size(); ++i) {
      if (name == p->high_scores_[i].GetName()) {
        p->high_scores_[i].PushSelf(L);
        return 1;
      }
    }
    lua_pushnil(L);
    return 1;
  }

  static int GetRankOfName(T* p, lua_State* L) {
    std::string name = SArg(1);
    size_t rank = 0;
    for (size_t i = 0; i < p->high_scores_.size(); ++i) {
      if (name == p->high_scores_[i].GetName()) {
        // Indices from Lua are one-indexed.  +1 to adjust.
        rank = i + 1;
        break;
      }
    }
    // The themer is expected to check for validity before using.
    lua_pushnumber(L, rank);
    return 1;
  }

  LunaHighScoreList() {
    ADD_METHOD(GetHighScores);
    ADD_METHOD(GetHighestScoreOfName);
    ADD_METHOD(GetRankOfName);
  }
};

LUA_REGISTER_CLASS(HighScoreList)
// lua end

/*
 * (c) 2004 Chris Danford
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
