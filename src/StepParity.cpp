#include "StepParity.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "EnumHelper.h"
#include "LocalizedString.h"
#include "LuaBinding.h"
#include "NoteData.h"
#include "NoteTypes.h"
#include "RageLog.h"
#include "TimingData.h"

using namespace StepParity;

// ---------------------------------------------------------------------------
// Lua enum bindings for StepParity::Foot
// ---------------------------------------------------------------------------

static const char* FootNames[] = {
    "None", "LeftHeel", "LeftToe", "RightHeel", "RightToe"};

XToString(Foot);
XToLocalizedString(Foot);
LuaFunction(
    FootToLocalizedString, FootToLocalizedString(Enum::Check<Foot>(L, 1)));
LuaXType(Foot);

namespace {

// ---------------------------------------------------------------------------
// Cost weights, timing thresholds, and bit helpers
// ---------------------------------------------------------------------------

constexpr int kDoubleStepCost = 850;
constexpr int kBracketJackCost = 20;
constexpr int kJackCost = 30;
constexpr int kSlowBracketCost = 300;
constexpr int kTwistedFootCost = 100000;
constexpr int kBracketTapCost = 400;
constexpr int kHoldSwitchCost = 55;
constexpr int kMineCost = 10000;
constexpr int kFootswitchCost = 325;
constexpr int kMissedFootswitchCost = 500;
constexpr int kFacingCost = 2;
constexpr int kDistanceCost = 6;
constexpr int kSpinCost = 1000;
constexpr int kSideswitchCost = 130;

// 0.1s = 1/16th note at 150 BPM. Jacks faster than this are penalized.
constexpr float kJackThreshold = 0.1f;
// 0.15s = 1/8th at 200 BPM or 3/16th at 150 BPM. Slower brackets are penalized.
constexpr float kSlowBracketThreshold = 0.15f;
// 0.2s = 1/8th at 150 BPM. Footswitches slower than this (up to 0.4s) are
// penalized so jacks are preferred instead.
constexpr float kSlowFootswitchThreshold = 0.2f;
constexpr float kSlowFootswitchIgnore = 0.4f;

constexpr float kInvalidTime = -1.0f;

constexpr std::array<uint8_t, NUM_Foot> kFootMasks = {0, 1, 2, 4, 8};
constexpr uint8_t kLeftFootMask =
    kFootMasks[Foot_LeftHeel] | kFootMasks[Foot_LeftToe];
constexpr uint8_t kRightFootMask =
    kFootMasks[Foot_RightHeel] | kFootMasks[Foot_RightToe];
constexpr uint8_t kHeelsMask =
    kFootMasks[Foot_LeftHeel] | kFootMasks[Foot_RightHeel];
constexpr uint8_t kToesMask =
    kFootMasks[Foot_LeftToe] | kFootMasks[Foot_RightToe];
constexpr uint8_t kAllFeetMask = kLeftFootMask | kRightFootMask;

// TODO: Replace with std::countr_zero once we're on C++20.
constexpr std::array<uint8_t, 256> MakeCtzTable() {
  std::array<uint8_t, 256> table = {};
  for (int i = 1; i < 256; i++) {
    uint8_t n = 0;
    int v = i;
    while ((v & 1) == 0) {
      v >>= 1;
      n++;
    }
    table[i] = n;
  }
  return table;
}

constexpr std::array<uint8_t, 256> kCtzTable = MakeCtzTable();

// Returns the index (0..7) of the lowest set bit in a non-zero 8-bit mask.
int CountTrailingZeros(uint8_t x) { return kCtzTable[x]; }

int PopLowestBit(uint8_t& mask) {
  int idx = CountTrailingZeros(mask);
  mask &= static_cast<uint8_t>(mask - 1);
  return idx;
}

constexpr bool HasMultipleBits(uint8_t mask) {
  return (mask & (mask - 1)) != 0;
}

constexpr bool IsSameFoot(uint8_t a, uint8_t b) {
  return a == b || a == OTHER_PART_OF_FOOT[b];
}

// Given a 4-bit mask of feet moving on the current row, returns the 4-bit mask
// of feet from the previous state that remain in place. Moving a heel also
// lifts that foot's toe (each toe bit sits one position above its heel bit).
constexpr uint8_t ComputeKeepMask(uint8_t moved_foot_mask) {
  uint8_t lifted = moved_foot_mask | ((moved_foot_mask & kHeelsMask) << 1);
  return static_cast<uint8_t>(kAllFeetMask & ~lifted);
}

// ---------------------------------------------------------------------------
// Stage geometry and foot permutations
// ---------------------------------------------------------------------------

// A valid candidate assignment of feet (L/R heel/toe) to the active panels of
// a row. Precomputed once per column bitmask in SolverLayout so the DP loop can
// apply a placement (StepState) and score the transition (EvalTransitionCost)
// using bitmasks instead of scanning all columns.
struct FootPerm {
  // Foot assigned to each panel (Foot_None for panels not in this placement).
  std::array<uint8_t, MAX_COLUMNS> columns = {};
  // Panel index for each Foot, or INVALID_COLUMN if unused.
  std::array<int8_t, NUM_Foot> foot_col = {
      INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN, INVALID_COLUMN,
      INVALID_COLUMN};
  // 4-bit mask of feet assigned in this placement.
  uint8_t foot_mask = 0;
  // 8-bit mask of panels assigned in this placement.
  uint8_t active_col_mask = 0;
  // True if a bracket places a toe behind its heel without crossing over.
  bool is_twisted_foot = false;
};

// Sign of (right_pos.y - left_pos.y) when crossed over (right_pos.x <
// left_pos.x), or 0 if not crossed over.
int8_t CrossedYCmpPoints(StagePoint lp, StagePoint rp) {
  if (rp.x_ < lp.x_) {
    if (rp.y_ > lp.y_) {
      return 1;
    }
    if (rp.y_ < lp.y_) {
      return -1;
    }
  }
  return 0;
}

struct SolverLayout : StageLayout {
  // Index 0 represents INVALID_COLUMN (-1); indices 1..MAX_COLUMNS are panels
  // 0..MAX_COLUMNS-1.
  static constexpr int kColSlots = MAX_COLUMNS + 1;
  static constexpr int kMaxPermMasks = 1 << MAX_COLUMNS;

  uint8_t side_arrows_mask = 0;

  std::array<std::array<float, MAX_COLUMNS>, MAX_COLUMNS> distances = {};
  // Facing penalties already scaled by kFacingCost.
  std::array<std::array<float, kColSlots>, kColSlots> facing_x = {};
  std::array<std::array<float, kColSlots>, kColSlots> facing_y = {};
  // Precomputed CrossedYCmp for heel-only (non-bracketing) stances.
  std::array<std::array<int8_t, kColSlots>, kColSlots> crossed_y_cmp = {};

  // Valid foot placements indexed by column bitmask (note_mask | hold_mask).
  // perms_by_mask[0] holds a single all-Foot_None no-op placement used as a
  // fallback when a row has >4 notes or no tappable notes.
  std::array<std::vector<FootPerm>, kMaxPermMasks> perms_by_mask;

  SolverLayout(
      const std::vector<StagePoint>& cols, const std::vector<int>& up,
      const std::vector<int>& down, const std::vector<int>& side) {
    column_count_ = static_cast<int>(cols.size());
    for (int i = 0; i < column_count_; i++) {
      columns_[i] = cols[i];
    }
    up_arrows_ = up;
    down_arrows_ = down;
    side_arrows_ = side;
    PrecomputeTables();
    PrecomputePermutations();
  }

  float XFacingPenalty(int left, int right) const {
    return facing_x[left + 1][right + 1];
  }
  float YFacingPenalty(int left, int right) const {
    return facing_y[left + 1][right + 1];
  }
  int8_t CrossedYCmpHeels(int left, int right) const {
    return crossed_y_cmp[left + 1][right + 1];
  }

  const std::vector<FootPerm>& GetPerms(
      uint8_t note_mask, uint8_t hold_mask) const {
    uint8_t key = note_mask | hold_mask;
    if (!perms_by_mask[key].empty()) {
      return perms_by_mask[key];
    }
    // If no valid placement covers both notes and holds, drop holds.
    if (!perms_by_mask[note_mask].empty()) {
      return perms_by_mask[note_mask];
    }
    // Fallback to the 1-element no-op placement so the DP remains alive.
    return perms_by_mask[0];
  }

 private:
  bool BracketCheck(int c1, int c2) const {
    float dist = distances[c1][c2];
    return (dist * dist) <= 2.0f;
  }

  void PrecomputeTables() {
    side_arrows_mask = 0;
    for (int c : side_arrows_) {
      side_arrows_mask |= static_cast<uint8_t>(1u << c);
    }

    auto facing_penalty = [](float delta, float dist) -> float {
      if (delta >= 0.0f) {
        return 0.0f;
      }
      float d = std::pow(delta / dist, 4);
      return static_cast<float>(std::pow(d, 1.8) * 100) * kFacingCost;
    };

    for (int l = 0; l < column_count_; l++) {
      for (int r = 0; r < column_count_; r++) {
        float dx = columns_[r].x_ - columns_[l].x_;
        float dy = columns_[r].y_ - columns_[l].y_;
        float dist = std::sqrt(dx * dx + dy * dy);
        distances[l][r] = dist;

        if (dist != 0.0f) {
          facing_x[l + 1][r + 1] = facing_penalty(dx, dist);
          facing_y[l + 1][r + 1] = facing_penalty(dy, dist);
        }
      }
    }

    for (int l = INVALID_COLUMN; l < column_count_; l++) {
      StagePoint lp = averagePoint(l, INVALID_COLUMN);
      for (int r = INVALID_COLUMN; r < column_count_; r++) {
        StagePoint rp = averagePoint(r, INVALID_COLUMN);
        crossed_y_cmp[l + 1][r + 1] = CrossedYCmpPoints(lp, rp);
      }
    }
  }

  void TryAddPerm(
      const int active_cols[4], int count, const std::array<Foot, 4>& feet,
      std::vector<FootPerm>& out) const {
    FootPerm perm;
    for (int k = 0; k < count; k++) {
      int col = active_cols[k];
      Foot f = feet[k];
      perm.columns[col] = static_cast<uint8_t>(f);
      perm.foot_col[f] = static_cast<int8_t>(col);
      perm.foot_mask |= kFootMasks[f];
      perm.active_col_mask |= static_cast<uint8_t>(1u << col);
    }

    const int lh = perm.foot_col[Foot_LeftHeel];
    const int lt = perm.foot_col[Foot_LeftToe];
    const int rh = perm.foot_col[Foot_RightHeel];
    const int rt = perm.foot_col[Foot_RightToe];

    // A toe cannot be placed without its heel, and heel+toe must be
    // bracketable.
    if (lt != INVALID_COLUMN &&
        (lh == INVALID_COLUMN || !BracketCheck(lh, lt))) {
      return;
    }
    if (rt != INVALID_COLUMN &&
        (rh == INVALID_COLUMN || !BracketCheck(rh, rt))) {
      return;
    }

    if ((perm.foot_mask & kToesMask) != 0) {
      StagePoint left_pos = averagePoint(lh, lt);
      StagePoint right_pos = averagePoint(rh, rt);
      bool crossed_over = right_pos.x_ < left_pos.x_;
      bool right_backwards =
          rt != INVALID_COLUMN && columns_[rt].y_ < columns_[rh].y_;
      bool left_backwards =
          lt != INVALID_COLUMN && columns_[lt].y_ < columns_[lh].y_;
      perm.is_twisted_foot =
          !crossed_over && (right_backwards || left_backwards);
    }

    out.push_back(perm);
  }

  void PrecomputePermutations() {
    const uint32_t mask_limit = 1u << column_count_;
    for (uint32_t mask = 0; mask < mask_limit; mask++) {
      int active_cols[4];
      int count = 0;
      uint8_t m = static_cast<uint8_t>(mask);
      while (m != 0) {
        if (count == 4) {
          count = 5;
          break;
        }
        active_cols[count++] = PopLowestBit(m);
      }
      if (count > 4) {
        continue;
      }

      std::array<Foot, 4> feet = ALL_FEET;
      do {
        TryAddPerm(active_cols, count, feet, perms_by_mask[mask]);
        std::reverse(feet.begin() + count, feet.end());
      } while (std::next_permutation(feet.begin(), feet.end()));
    }
  }
};

// ---------------------------------------------------------------------------
// Extract per-row inputs from NoteData + TimingData
// ---------------------------------------------------------------------------

struct InputRow {
  float second = 0.0f;
  float beat = 0.0f;
  uint8_t note_mask = 0;            // Tap or HoldHead columns
  uint8_t hold_mask = 0;            // Active holds started on an earlier row
  uint8_t any_mine_mask = 0;        // Mines or fake mines on/preceding this row
  uint8_t non_empty_note_mask = 0;  // All non-empty non-mine non-fake notes
  bool prev_hold_prevents_doublestep = false;
};

std::vector<InputRow> ExtractInputRows(
    const NoteData& note_data, const TimingData& timing, int column_count) {
  std::vector<InputRow> rows;

  float last_second = kInvalidTime;
  float last_beat = kInvalidTime;
  uint8_t pending_note_mask = 0;
  uint8_t pending_non_empty_mask = 0;
  uint8_t cur_mine_mask = 0;
  uint8_t cur_fake_mine_mask = 0;
  uint8_t next_mine_mask = 0;
  uint8_t next_fake_mine_mask = 0;

  uint8_t active_hold_mask = 0;
  std::array<float, MAX_COLUMNS> active_hold_second = {};
  std::array<float, MAX_COLUMNS> active_hold_end_beat = {};

  bool prev_row_has_hold = false;
  float prev_row_max_hold_end = 0.0f;
  float prev_row_beat = 0.0f;

  auto emit_row = [&]() {
    InputRow& row = rows.emplace_back();
    row.second = last_second;
    row.beat = last_beat;
    row.note_mask = pending_note_mask;
    row.non_empty_note_mask = pending_non_empty_mask;
    row.any_mine_mask = next_mine_mask | next_fake_mine_mask;

    uint8_t cur_hold_mask = 0;
    float cur_max_hold_end = -FLT_MAX;
    uint8_t hm = active_hold_mask;
    while (hm != 0) {
      int c = PopLowestBit(hm);
      if (active_hold_second[c] < last_second) {
        cur_hold_mask |= static_cast<uint8_t>(1u << c);
        cur_max_hold_end = std::max(cur_max_hold_end, active_hold_end_beat[c]);
      }
    }
    row.hold_mask = cur_hold_mask;

    // A hold active on the previous row that extends past prev_row_beat or
    // continues across this row allows a doublestep without penalty.
    row.prev_hold_prevents_doublestep =
        prev_row_has_hold && (prev_row_max_hold_end > prev_row_beat ||
                              prev_row_max_hold_end >= last_beat);

    prev_row_has_hold = cur_hold_mask != 0;
    prev_row_max_hold_end = cur_max_hold_end;
    prev_row_beat = last_beat;
  };

  const bool has_fakes = timing.HasFakes();
  int last_note_row = -1;
  float cached_beat = 0.0f;
  float cached_second = 0.0f;
  bool cached_row_is_fake = false;

  NoteData::all_tracks_const_iterator it =
      note_data.GetTapNoteRangeAllTracks(0, MAX_NOTE_ROW);
  for (; !it.IsAtEnd(); ++it) {
    TapNoteType type = it->type_;
    if (type == TapNoteType_Empty || type == TapNoteType_AutoKeysound ||
        type == TapNoteType_Fake) {
      continue;
    }

    int col = it.Track();
    if (col < 0 || col >= column_count) {
      continue;
    }

    int note_row = it.Row();
    if (note_row != last_note_row) {
      last_note_row = note_row;
      cached_beat = NoteRowToBeat(note_row);
      cached_second = timing.GetElapsedTimeFromBeat(cached_beat);
      cached_row_is_fake = has_fakes && timing.IsFakeAtRow(note_row);
    }

    uint8_t bit = static_cast<uint8_t>(1u << col);

    if (type == TapNoteType_Mine) {
      // Mines at second == 0.0f are ignored; mines sharing the current row's
      // timestamp apply to the next row once at least one row has been emitted.
      uint8_t& target =
          (cached_second == last_second && !rows.empty())
              ? (cached_row_is_fake ? next_fake_mine_mask : next_mine_mask)
              : (cached_row_is_fake ? cur_fake_mine_mask : cur_mine_mask);
      if (cached_second != 0.0f) {
        target |= bit;
      } else {
        target &= static_cast<uint8_t>(~bit);
      }
      continue;
    }

    if (cached_row_is_fake) {
      continue;
    }

    if (last_second != cached_second) {
      if (last_second != kInvalidTime) {
        emit_row();
      }

      last_second = cached_second;
      last_beat = cached_beat;
      next_mine_mask = cur_mine_mask;
      next_fake_mine_mask = cur_fake_mine_mask;
      cur_mine_mask = 0;
      cur_fake_mine_mask = 0;
      pending_note_mask = 0;
      pending_non_empty_mask = 0;

      // Expire holds whose tail ended before this row's beat.
      uint8_t hm = active_hold_mask;
      while (hm != 0) {
        int c = PopLowestBit(hm);
        if (cached_beat > active_hold_end_beat[c]) {
          active_hold_mask &= static_cast<uint8_t>(~(1u << c));
        }
      }
    }

    pending_non_empty_mask |= bit;
    if (type == TapNoteType_Tap || type == TapNoteType_HoldHead) {
      pending_note_mask |= bit;
    } else {
      pending_note_mask &= static_cast<uint8_t>(~bit);
    }
    if (type == TapNoteType_HoldHead) {
      active_hold_mask |= bit;
      active_hold_second[col] = cached_second;
      active_hold_end_beat[col] = cached_beat + NoteRowToBeat(it->duration_);
    }
  }

  // Always emit a final row, including an empty placeholder row on
  // empty/mine-only charts.
  emit_row();
  return rows;
}

// ---------------------------------------------------------------------------
// Viterbi DP
// ---------------------------------------------------------------------------

struct State {
  std::array<uint8_t, MAX_COLUMNS> combined_columns = {};
  // Zero-initialized for the initial state before row 0; StepState overwrites
  // this from FootPerm::foot_col (INVALID_COLUMN for unplaced feet).
  std::array<int8_t, NUM_Foot> where_the_feet_are = {};
  uint8_t present_mask = 0;       // 4-bit mask of feet on the pad
  uint8_t occupied_col_mask = 0;  // 8-bit mask of occupied columns
  uint8_t moved_mask = 0;         // 4-bit mask of feet that moved on this row
  uint8_t holding_mask = 0;       // 4-bit mask of feet holding on this row

  // Packs where_the_feet_are into 4 bits per foot part (LH, LT, RH, RT):
  // column 0..7, or 0xF when unplaced (INVALID_COLUMN == -1).
  uint16_t PackFeet() const {
    return static_cast<uint16_t>(
        (where_the_feet_are[Foot_LeftHeel] & 0xFu) |
        ((where_the_feet_are[Foot_LeftToe] & 0xFu) << 4) |
        ((where_the_feet_are[Foot_RightHeel] & 0xFu) << 8) |
        ((where_the_feet_are[Foot_RightToe] & 0xFu) << 12));
  }

  uint32_t PackedKey(uint16_t feet_packed) const {
    return feet_packed | (static_cast<uint32_t>(moved_mask) << 16) |
           (static_cast<uint32_t>(holding_mask) << 20);
  }
};

int8_t CrossedYCmp(const SolverLayout& layout, const State& s) {
  const int lh = s.where_the_feet_are[Foot_LeftHeel];
  const int rh = s.where_the_feet_are[Foot_RightHeel];
  if ((s.present_mask & kToesMask) == 0) {
    return layout.CrossedYCmpHeels(lh, rh);
  }
  StagePoint lp = layout.averagePoint(lh, s.where_the_feet_are[Foot_LeftToe]);
  StagePoint rp = layout.averagePoint(rh, s.where_the_feet_are[Foot_RightToe]);
  return CrossedYCmpPoints(lp, rp);
}

struct LayerNode {
  State state;
  int8_t crossed_y_cmp = 0;
  float total_cost = 0.0f;
  int32_t backptr_id = -1;
};

// Recorded once per unique DP state to reconstruct the winning path. Only each
// state's foot positions (feet_packed) and predecessor index (prev_id) are
// needed to build the output Rows for the caller; none of the other DP state
// (moved_mask, holding_mask, costs, etc.) needs to be kept across rows.
struct Backpointer {
  int32_t prev_id;
  uint16_t feet_packed;
};

// Per-row cost scalars and distance tables precomputed once per row.
struct RowCostContext {
  uint8_t any_mine_mask = 0;
  uint8_t hold_mask = 0;
  bool prev_hold_prevents_doublestep = false;
  float slow_bracket_cost = 0.0f;
  float footswitch_cost = 0.0f;
  float jack_cost = 0.0f;
  float bracket_tap_jack_cost = 0.0f;
  std::array<std::array<float, MAX_COLUMNS>, MAX_COLUMNS> dist_cost = {};
};

RowCostContext PrepareRowContext(
    const SolverLayout& layout, const InputRow& row, float elapsed_time) {
  RowCostContext ctx;
  ctx.any_mine_mask = row.any_mine_mask;
  ctx.hold_mask = row.hold_mask;
  ctx.prev_hold_prevents_doublestep = row.prev_hold_prevents_doublestep;

  if (elapsed_time > kSlowBracketThreshold &&
      HasMultipleBits(row.non_empty_note_mask)) {
    ctx.slow_bracket_cost =
        (elapsed_time - kSlowBracketThreshold) * kSlowBracketCost;
  }

  if (ctx.any_mine_mask == 0 && elapsed_time > kSlowFootswitchThreshold &&
      elapsed_time < kSlowFootswitchIgnore) {
    float time_scaled = elapsed_time - kSlowFootswitchThreshold;
    ctx.footswitch_cost =
        (time_scaled / (kSlowFootswitchThreshold + time_scaled)) *
        kFootswitchCost;
  }

  if (elapsed_time < kJackThreshold) {
    float time_scaled = kJackThreshold - elapsed_time;
    ctx.jack_cost = (1.0f / time_scaled - 1.0f / kJackThreshold) * kJackCost;
  }

  if (ctx.hold_mask != 0) {
    ctx.bracket_tap_jack_cost = kBracketTapCost * (1.0f / elapsed_time);
  }

  const int n = layout.column_count_;
  for (int l = 0; l < n; l++) {
    ctx.dist_cost[l][l] = 0.0f;
    for (int r = l + 1; r < n; r++) {
      float d = (layout.distances[l][r] * kDistanceCost) / elapsed_time;
      ctx.dist_cost[l][r] = d;
      ctx.dist_cost[r][l] = d;
    }
  }
  return ctx;
}

// Compute the resulting foot state after applying `perm` to `initial_state`,
// using sparse bitmask iteration over surviving feet.
State StepState(
    const State& initial_state, uint8_t hold_mask, const FootPerm& perm) {
  uint8_t moved_mask = perm.foot_mask;
  uint8_t holding_mask = 0;
  uint8_t held_cols = perm.active_col_mask & hold_mask;
  while (held_cols != 0) {
    int col = PopLowestBit(held_cols);
    uint8_t f = perm.columns[col];
    uint8_t fbit = kFootMasks[f];
    holding_mask |= fbit;
    if (initial_state.combined_columns[col] == f) {
      moved_mask &= static_cast<uint8_t>(~fbit);
    }
  }
  uint8_t keep_mask = ComputeKeepMask(moved_mask);

  State result;
  result.combined_columns = perm.columns;
  result.where_the_feet_are = perm.foot_col;

  uint8_t present_mask = perm.foot_mask;
  uint8_t occupied_col_mask = perm.active_col_mask;

  // Carry over feet from initial_state that did not move (and whose heel did
  // not move) and whose column is not overwritten by perm.
  uint8_t surviving =
      static_cast<uint8_t>(initial_state.present_mask & keep_mask);
  while (surviving != 0) {
    int bit_idx = PopLowestBit(surviving);
    uint8_t fbit = static_cast<uint8_t>(1u << bit_idx);
    uint8_t f = static_cast<uint8_t>(bit_idx + 1);  // Foot enum is 1-based.
    int8_t col = initial_state.where_the_feet_are[f];
    uint8_t cbit = static_cast<uint8_t>(1u << col);
    if ((perm.active_col_mask & cbit) == 0) {
      result.combined_columns[col] = f;
      result.where_the_feet_are[f] = col;
      present_mask |= fbit;
      occupied_col_mask |= cbit;
    }
  }

  result.present_mask = present_mask;
  result.occupied_col_mask = occupied_col_mask;
  result.moved_mask = moved_mask;
  result.holding_mask = holding_mask;
  return result;
}

void AddHoldCosts(
    const SolverLayout& layout, const State& initial_state,
    const State& result_state, const RowCostContext& row_ctx,
    const FootPerm& perm, float& cost) {
  float hold_switch_cost = 0.0f;
  uint8_t hm = row_ctx.hold_mask;
  while (hm != 0) {
    int c = PopLowestBit(hm);
    uint8_t rf = result_state.combined_columns[c];
    if (rf == Foot_None) {
      continue;
    }
    uint8_t init_f = initial_state.combined_columns[c];
    if (!IsSameFoot(init_f, rf)) {
      int prev_col = initial_state.where_the_feet_are[rf];
      hold_switch_cost +=
          kHoldSwitchCost *
          (prev_col == INVALID_COLUMN ? 1.0f : layout.distances[c][prev_col]);
    }
  }
  cost += hold_switch_cost;

  if ((perm.foot_mask & kToesMask) == 0) {
    return;
  }

  auto check_bracket_tap = [&](Foot heel, Foot toe, uint8_t foot_mask) {
    int h = perm.foot_col[heel];
    int t = perm.foot_col[toe];
    if (h == INVALID_COLUMN || t == INVALID_COLUMN) {
      return 0.0f;
    }
    bool h_hold = (row_ctx.hold_mask & (1u << h)) != 0;
    bool t_hold = (row_ctx.hold_mask & (1u << t)) != 0;
    if (h_hold == t_hold) {
      return 0.0f;
    }
    return ((initial_state.moved_mask & foot_mask) != 0)
               ? row_ctx.bracket_tap_jack_cost
               : static_cast<float>(kBracketTapCost);
  };

  float bracket_tap_cost =
      check_bracket_tap(Foot_LeftHeel, Foot_LeftToe, kLeftFootMask) +
      check_bracket_tap(Foot_RightHeel, Foot_RightToe, kRightFootMask);
  cost += bracket_tap_cost;
}

float CalcFootswitchCost(
    const State& initial_state, const RowCostContext& row_ctx,
    const FootPerm& perm, uint8_t overlap) {
  while (overlap != 0) {
    int col = PopLowestBit(overlap);
    if (!IsSameFoot(initial_state.combined_columns[col], perm.columns[col])) {
      return row_ctx.footswitch_cost;
    }
  }
  return 0.0f;
}

float CalcSideswitchCost(
    const State& initial_state, const State& result_state, const FootPerm& perm,
    uint8_t side_overlap) {
  float cost = 0.0f;
  while (side_overlap != 0) {
    int c = PopLowestBit(side_overlap);
    uint8_t cur_f = perm.columns[c];
    uint8_t init_f = initial_state.combined_columns[c];
    if (init_f != cur_f &&
        (result_state.moved_mask & kFootMasks[init_f]) == 0) {
      cost += kSideswitchCost;
    }
  }
  return cost;
}

float CalcBracketingMoveCost(
    const State& initial_state, const State& result_state,
    const RowCostContext& row_ctx, const FootPerm& perm) {
  float cost = 0.0f;
  for (Foot f : ALL_FEET) {
    if ((result_state.moved_mask & kFootMasks[f]) == 0) {
      continue;
    }
    int init_pos = initial_state.where_the_feet_are[f];
    if (init_pos == INVALID_COLUMN) {
      continue;
    }
    int other_pos = perm.foot_col[OTHER_PART_OF_FOOT[f]];
    if (other_pos == init_pos) {
      continue;
    }
    float d = row_ctx.dist_cost[init_pos][perm.foot_col[f]];
    if (other_pos != INVALID_COLUMN) {
      d = static_cast<float>(static_cast<double>(d) * 0.2);
    }
    cost += d;
  }
  return cost;
}

float EvalTransitionCost(
    const SolverLayout& layout, const LayerNode& initial_node,
    const State& result_state, const RowCostContext& row_ctx,
    const FootPerm& perm) {
  const State& initial_state = initial_node.state;
  const bool moved_left = (result_state.moved_mask & kLeftFootMask) != 0;
  const bool moved_right = (result_state.moved_mask & kRightFootMask) != 0;
  const uint8_t prev_tapped = static_cast<uint8_t>(
      initial_state.moved_mask & ~initial_state.holding_mask);
  const bool prev_left_tapped = (prev_tapped & kLeftFootMask) != 0;
  const bool prev_right_tapped = (prev_tapped & kRightFootMask) != 0;
  const bool did_jump = prev_left_tapped && prev_right_tapped;

  auto part_jacked = [&](Foot f) {
    int col = perm.foot_col[f];
    return col != INVALID_COLUMN && initial_state.combined_columns[col] == f &&
           (result_state.holding_mask & kFootMasks[f]) == 0;
  };
  auto did_jack = [&](bool moved, bool prev_tapped_foot, Foot heel, Foot toe) {
    return !did_jump && moved && prev_tapped_foot &&
           (part_jacked(heel) || part_jacked(toe));
  };

  const bool jacked_left =
      did_jack(moved_left, prev_left_tapped, Foot_LeftHeel, Foot_LeftToe);
  const bool jacked_right =
      did_jack(moved_right, prev_right_tapped, Foot_RightHeel, Foot_RightToe);

  float cost = 0.0f;

  // 1. Mine avoidance
  if ((result_state.occupied_col_mask & row_ctx.any_mine_mask) != 0) {
    cost += kMineCost;
  }

  // 2. Hold switch & 3. Bracket tap during hold
  if (row_ctx.hold_mask != 0) {
    AddHoldCosts(layout, initial_state, result_state, row_ctx, perm, cost);
  }

  // 4. Bracket jack & 5. Doublestep
  if (moved_left != moved_right && result_state.holding_mask == 0 &&
      !did_jump) {
    if (jacked_left &&
        (result_state.moved_mask & kLeftFootMask) == kLeftFootMask) {
      cost += kBracketJackCost;
    }
    if (jacked_right &&
        (result_state.moved_mask & kRightFootMask) == kRightFootMask) {
      cost += kBracketJackCost;
    }
    if (!row_ctx.prev_hold_prevents_doublestep) {
      if ((moved_left && !jacked_left && prev_left_tapped) ||
          (moved_right && !jacked_right && prev_right_tapped)) {
        cost += kDoubleStepCost;
      }
    }
  }

  // 6. Slow bracket
  if (moved_left != moved_right) {
    cost += row_ctx.slow_bracket_cost;
  }

  // 7. Twisted foot (precomputed per permutation)
  if (perm.is_twisted_foot) {
    cost += kTwistedFootCost;
  }

  // 8. Facing
  const int end_lh = result_state.where_the_feet_are[Foot_LeftHeel];
  const int end_lt = result_state.where_the_feet_are[Foot_LeftToe];
  const int end_rh = result_state.where_the_feet_are[Foot_RightHeel];
  const int end_rt = result_state.where_the_feet_are[Foot_RightToe];

  if ((result_state.present_mask & kToesMask) == 0) {
    cost += layout.XFacingPenalty(end_lh, end_rh) * 2.0f;
  } else {
    int lt = end_lt == INVALID_COLUMN ? end_lh : end_lt;
    int rt = end_rt == INVALID_COLUMN ? end_rh : end_rt;
    cost += layout.XFacingPenalty(end_lh, end_rh) +
            layout.XFacingPenalty(lt, rt) + layout.YFacingPenalty(end_lh, lt) +
            layout.YFacingPenalty(end_rh, rt);
  }

  // 9. Spin
  if (initial_node.crossed_y_cmp != 0 &&
      CrossedYCmp(layout, result_state) == -initial_node.crossed_y_cmp) {
    cost += kSpinCost;
  }

  // 10. Footswitch & 11. Sideswitch
  uint8_t overlap = perm.active_col_mask & initial_state.occupied_col_mask;
  if (overlap != 0) {
    if (row_ctx.footswitch_cost != 0.0f) {
      cost += CalcFootswitchCost(initial_state, row_ctx, perm, overlap);
    }
    uint8_t side_overlap = overlap & layout.side_arrows_mask;
    if (side_overlap != 0) {
      cost +=
          CalcSideswitchCost(initial_state, result_state, perm, side_overlap);
    }
  }

  // 12. Missed footswitch
  if ((jacked_left || jacked_right) && row_ctx.any_mine_mask != 0) {
    cost += kMissedFootswitchCost;
  }

  // 13. Fast jack
  if (moved_left != moved_right && (jacked_left || jacked_right)) {
    cost += row_ctx.jack_cost;
  }

  // 14. Fast big movements
  if ((perm.foot_mask & kToesMask) == 0) {
    float move_cost = 0.0f;
    for (Foot f : {Foot_LeftHeel, Foot_RightHeel}) {
      if ((result_state.moved_mask & kFootMasks[f]) != 0) {
        int init_pos = initial_state.where_the_feet_are[f];
        if (init_pos != INVALID_COLUMN) {
          move_cost += row_ctx.dist_cost[init_pos][perm.foot_col[f]];
        }
      }
    }
    cost += move_cost;
  } else {
    cost += CalcBracketingMoveCost(initial_state, result_state, row_ctx, perm);
  }

  return cost;
}

// Reusable flat hash table mapping a 32-bit packed state key to its index in
// the current DP layer. Used instead of std::unordered_map to avoid per-row
// heap allocations and bucket clearing across thousands of rows; Clear()
// invalidates all slots in O(1) by bumping stamp_.
class FlatStateMap {
 public:
  void Clear() {
    size_ = 0;
    if (++stamp_ == 0) {
      slots_.assign(mask_ + 1, Slot{});
      stamp_ = 1;
    }
  }

  // Returns {existing_index, false} if key is already present, or inserts key
  // with the next sequential index and returns {new_index, true}.
  std::pair<uint32_t, bool> Emplace(uint32_t key) {
    if (size_ * 2 >= mask_) {
      Grow();
    }
    uint32_t idx = Hash(key);
    while (slots_[idx].stamp == stamp_) {
      if (slots_[idx].key == key) {
        return {slots_[idx].value, false};
      }
      idx = (idx + 1) & mask_;
    }
    uint32_t new_index = size_++;
    slots_[idx] = Slot{key, new_index, stamp_};
    return {new_index, true};
  }

 private:
  struct Slot {
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t stamp = 0;
  };

  uint32_t Hash(uint32_t k) const { return (k * 2654435769u) >> shift_; }

  void Grow() {
    std::vector<Slot> old_slots = std::move(slots_);
    uint32_t old_stamp = stamp_;
    shift_--;
    mask_ = (mask_ << 1) | 1u;
    slots_.assign(mask_ + 1, Slot{});
    stamp_ = 1;
    for (const Slot& s : old_slots) {
      if (s.stamp != old_stamp) {
        continue;
      }
      uint32_t idx = Hash(s.key);
      while (slots_[idx].stamp == stamp_) {
        idx = (idx + 1) & mask_;
      }
      slots_[idx] = Slot{s.key, s.value, stamp_};
    }
  }

  std::vector<Slot> slots_{64};
  uint32_t mask_ = 63;
  uint32_t shift_ = 26;
  uint32_t stamp_ = 1;
  uint32_t size_ = 0;
};

// https://en.wikipedia.org/wiki/Viterbi_algorithm
int32_t RunViterbiDP(
    const SolverLayout& layout, const std::vector<InputRow>& input_rows,
    std::vector<Backpointer>& backpointers) {
  backpointers.reserve(
      input_rows.size() * (layout.column_count_ <= 4 ? 8 : 32));

  std::vector<LayerNode> prev_layer;
  std::vector<LayerNode> curr_layer;

  // Layer -1: beginning state (where_the_feet_are zero-initialized) at
  // second = input_rows[0].second - 1.0f.
  prev_layer.push_back(LayerNode{});

  FlatStateMap state_map;
  float prev_second = input_rows[0].second - 1.0f;

  for (const InputRow& row : input_rows) {
    state_map.Clear();
    curr_layer.clear();

    const std::vector<FootPerm>& perms =
        layout.GetPerms(row.note_mask, row.hold_mask);
    const float elapsed_time = row.second - prev_second;
    const RowCostContext row_ctx = PrepareRowContext(layout, row, elapsed_time);

    for (const LayerNode& initial_node : prev_layer) {
      for (const FootPerm& perm : perms) {
        State result_state = StepState(initial_node.state, row.hold_mask, perm);
        float cost = EvalTransitionCost(
            layout, initial_node, result_state, row_ctx, perm);

        uint16_t feet_packed = result_state.PackFeet();
        uint32_t key = result_state.PackedKey(feet_packed);
        float total_cost = initial_node.total_cost + cost;

        auto [node_idx, inserted] = state_map.Emplace(key);
        if (!inserted) {
          LayerNode& existing = curr_layer[node_idx];
          if (total_cost < existing.total_cost) {
            existing.total_cost = total_cost;
            backpointers[existing.backptr_id].prev_id = initial_node.backptr_id;
          }
        } else {
          int32_t new_id = static_cast<int32_t>(backpointers.size());
          backpointers.push_back({initial_node.backptr_id, feet_packed});
          curr_layer.push_back(
              LayerNode{
                  result_state, CrossedYCmp(layout, result_state), total_cost,
                  new_id});
        }
      }
    }

    prev_second = row.second;
    std::swap(prev_layer, curr_layer);
  }

  float best_cost = FLT_MAX;
  int32_t best_final_id = -1;
  for (const LayerNode& node : prev_layer) {
    if (node.total_cost < best_cost) {
      best_cost = node.total_cost;
      best_final_id = node.backptr_id;
    }
  }
  return best_final_id;
}

// ---------------------------------------------------------------------------
// Reconstruct rows
// ---------------------------------------------------------------------------

std::vector<Row> ReconstructRows(
    const std::vector<InputRow>& input_rows,
    const std::vector<Backpointer>& backpointers, int32_t best_final_id) {
  std::vector<Row> out_rows(input_rows.size());
  for (size_t i = 0; i < input_rows.size(); i++) {
    out_rows[i].second_ = input_rows[i].second;
    out_rows[i].beat_ = input_rows[i].beat;
  }

  if (best_final_id < 0) {
    LOG->Info("StepParity::Analyze: no valid path found");
    return out_rows;
  }

  int32_t cur = best_final_id;
  for (size_t i = input_rows.size(); i-- > 0;) {
    if (cur < 0) {
      LOG->Info("StepParity::Analyze: path did not reach start node");
      return out_rows;
    }
    uint16_t feet_packed = backpointers[cur].feet_packed;
    std::array<Foot, MAX_COLUMNS> state_cols = {};
    for (int bit_idx = 0; bit_idx < 4; bit_idx++) {
      int col = (feet_packed >> (bit_idx * 4)) & 0xFu;
      if (col < MAX_COLUMNS) {
        state_cols[col] = static_cast<Foot>(bit_idx + 1);
        out_rows[i].pose_columns_[bit_idx + 1] = static_cast<int8_t>(col);
      }
    }

    uint8_t mask = input_rows[i].non_empty_note_mask;
    Row& row = out_rows[i];
    int note_count = 0;
    while (mask != 0) {
      int c = PopLowestBit(mask);
      Foot f = state_cols[c];
      row.columns_[c] = f;
      row.where_the_feet_are_[f] = static_cast<int8_t>(c);
      note_count++;
    }
    row.note_count_ = note_count;
    cur = backpointers[cur].prev_id;
  }
  return out_rows;
}

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

const StageLayout* StepParity::GetStageLayout(StepsType type) {
  switch (type) {
    case StepsType_dance_single:
    case StepsType_dance_couple: {
      static const SolverLayout kSingleLayout(
          {
              {0, 1},  // Left
              {1, 0},  // Down
              {1, 2},  // Up
              {2, 1},  // Right
          },
          {2}, {1}, {0, 3});
      return &kSingleLayout;
    }

    case StepsType_dance_double:
    case StepsType_dance_routine: {
      static const SolverLayout kDoubleLayout(
          {
              {0, 1},  // P1 Left
              {1, 0},  // P1 Down
              {1, 2},  // P1 Up
              {2, 1},  // P1 Right
              {3, 1},  // P2 Left
              {4, 0},  // P2 Down
              {4, 2},  // P2 Up
              {5, 1},  // P2 Right
          },
          {2, 6}, {1, 5}, {0, 3, 4, 7});
      return &kDoubleLayout;
    }

    default:
      return nullptr;
  }
}

std::vector<Row> StepParity::Analyze(
    const StageLayout& layout, const NoteData& note_data,
    const TimingData& timing) {
  const auto& solver_layout = static_cast<const SolverLayout&>(layout);
  const int column_count =
      std::min(note_data.GetNumTracks(), solver_layout.column_count_);

  std::vector<InputRow> input_rows =
      ExtractInputRows(note_data, timing, column_count);
  std::vector<Backpointer> backpointers;
  int32_t best_final_id = RunViterbiDP(solver_layout, input_rows, backpointers);
  return ReconstructRows(input_rows, backpointers, best_final_id);
}
