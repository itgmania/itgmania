#include "NotesWriterSSC.h"

#include <cerrno>
#include <cstring>
#include <string>
#include <vector>

#include "Attack.h"
#include "BackgroundUtil.h"
#include "Difficulty.h"
#include "EnumHelper.h"
#include "GameConstantsAndTypes.h"
#include "LocalizedString.h"
#include "NoteTypes.h"
#include "PlayerNumber.h"
#include "Profile.h"
#include "ProfileManager.h"
#include "RadarValues.h"
#include "RageFile.h"
#include "RageFileManager.h"
#include "RageLog.h"
#include "RageUtil.h"
#include "Song.h"
#include "StdString.h"
#include "Steps.h"
#include "TimingData.h"
#include "TimingSegments.h"
#include "global.h"

/**
 * @brief Turn a vector of lines into a single line joined by newline
 * characters.
 * @param lines the list of lines to join.
 * @return the joined lines. */
static std::string JoinLineList(std::vector<std::string>& lines) {
  for (unsigned i = 0; i < lines.size(); ++i) {
    TrimRight(lines[i]);
  }

  // Skip leading blanks.
  unsigned j = 0;
  while (j < lines.size() && lines.size() == 0) {
    ++j;
  }

  return join("\r\n", lines.begin() + j, lines.end());
}

// A utility class to write timing tags more easily!
struct TimingTagWriter {
  std::vector<std::string>* lines_;
  std::string next_;

  TimingTagWriter(std::vector<std::string>* lines) : lines_(lines) {}

  void Write(const int row, const char* value) {
    lines_->push_back(next_ + ssprintf("%.6f=%s", NoteRowToBeat(row), value));
    next_ = ",";
  }

  void Write(const int row, const float value) {
    Write(row, ssprintf("%.6f", value).c_str());
  }
  void Write(const int row, const int value) {
    Write(row, ssprintf("%d", value).c_str());
  }
  void Write(const int row, const int a, const int b) {
    Write(row, ssprintf("%d=%d", a, b).c_str());
  }
  void Write(const int row, const float a, const float b) {
    Write(row, ssprintf("%.6f=%.6f", a, b).c_str());
  }
  void Write(
      const int row, const float a, const float b, const unsigned short c) {
    Write(row, ssprintf("%.6f=%.6f=%hd", a, b, c).c_str());
  }

  void Init(const std::string tag) { next_ = "#" + tag + ":"; }
  void Finish() {
    lines_->push_back((next_ != "," ? next_ : std::string("")) + ";");
  }
};

static void GetTimingTags(
    std::vector<std::string>& lines, const TimingData& timing,
    bool is_song = false) {
  TimingTagWriter w(&lines);

  // timing.TidyUpData(); // UGLY: done via const_cast. do we really -need- this
  // here?
  unsigned i = 0;

  w.Init("BPMS");
  const std::vector<TimingSegment*>& bpms =
      timing.GetTimingSegments(SEGMENT_BPM);
  for (; i < bpms.size(); i++) {
    const BPMSegment* bs = ToBPM(bpms[i]);
    w.Write(bs->GetRow(), bs->GetBPM());
  }
  w.Finish();

  w.Init("STOPS");
  const std::vector<TimingSegment*>& stops =
      timing.GetTimingSegments(SEGMENT_STOP);
  for (i = 0; i < stops.size(); i++) {
    const StopSegment* ss = ToStop(stops[i]);
    w.Write(ss->GetRow(), ss->GetPause());
  }
  w.Finish();

  w.Init("DELAYS");
  const std::vector<TimingSegment*>& delays =
      timing.GetTimingSegments(SEGMENT_DELAY);
  for (i = 0; i < delays.size(); i++) {
    const DelaySegment* ss = ToDelay(delays[i]);
    w.Write(ss->GetRow(), ss->GetPause());
  }
  w.Finish();

  w.Init("WARPS");
  const std::vector<TimingSegment*>& warps =
      timing.GetTimingSegments(SEGMENT_WARP);
  for (i = 0; i < warps.size(); i++) {
    const WarpSegment* ws = ToWarp(warps[i]);
    w.Write(ws->GetRow(), ws->GetLength());
  }
  w.Finish();

  const std::vector<TimingSegment*>& t_sigs =
      timing.GetTimingSegments(SEGMENT_TIME_SIG);
  ASSERT(!t_sigs.empty());
  w.Init("TIMESIGNATURES");
  for (i = 0; i < t_sigs.size(); i++) {
    const TimeSignatureSegment* ts = ToTimeSignature(t_sigs[i]);
    w.Write(ts->GetRow(), ts->GetNum(), ts->GetDen());
  }
  w.Finish();

  const std::vector<TimingSegment*>& ticks =
      timing.GetTimingSegments(SEGMENT_TICKCOUNT);
  ASSERT(!ticks.empty());
  w.Init("TICKCOUNTS");
  for (i = 0; i < ticks.size(); i++) {
    const TickcountSegment* ts = ToTickcount(ticks[i]);
    w.Write(ts->GetRow(), ts->GetTicks());
  }
  w.Finish();

  const std::vector<TimingSegment*>& combos =
      timing.GetTimingSegments(SEGMENT_COMBO);
  ASSERT(!combos.empty());
  w.Init("COMBOS");
  for (i = 0; i < combos.size(); i++) {
    const ComboSegment* cs = ToCombo(combos[i]);
    if (cs->GetCombo() == cs->GetMissCombo()) {
      w.Write(cs->GetRow(), cs->GetCombo());
    } else {
      w.Write(cs->GetRow(), cs->GetCombo(), cs->GetMissCombo());
    }
  }
  w.Finish();

  // Song Timing should only have the initial value.
  const std::vector<TimingSegment*>& speeds =
      timing.GetTimingSegments(SEGMENT_SPEED);
  w.Init("SPEEDS");
  for (i = 0; i < speeds.size(); i++) {
    SpeedSegment* ss = ToSpeed(speeds[i]);
    w.Write(ss->GetRow(), ss->GetRatio(), ss->GetDelay(), ss->GetUnit());
  }
  w.Finish();

  w.Init("SCROLLS");
  const std::vector<TimingSegment*>& scrolls =
      timing.GetTimingSegments(SEGMENT_SCROLL);
  for (i = 0; i < scrolls.size(); i++) {
    ScrollSegment* ss = ToScroll(scrolls[i]);
    w.Write(ss->GetRow(), ss->GetRatio());
  }
  w.Finish();

  if (!is_song) {
    const std::vector<TimingSegment*>& fakes =
        timing.GetTimingSegments(SEGMENT_FAKE);
    w.Init("FAKES");
    for (i = 0; i < fakes.size(); i++) {
      FakeSegment* fs = ToFake(fakes[i]);
      w.Write(fs->GetRow(), fs->GetLength());
    }
    w.Finish();
  }

  w.Init("LABELS");
  const std::vector<TimingSegment*>& labels =
      timing.GetTimingSegments(SEGMENT_LABEL);
  for (i = 0; i < labels.size(); i++) {
    LabelSegment* ls = static_cast<LabelSegment*>(labels[i]);
    if (!ls->GetLabel().empty()) {
      w.Write(ls->GetRow(), ls->GetLabel().c_str());
    }
  }
  w.Finish();
}

static void WriteTimingTags(
    RageFile& f, const TimingData& timing, bool is_song = false) {
  f.PutLine(ssprintf(
      "#BPMS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_BPM, 6)).c_str()));
  f.PutLine(ssprintf(
      "#STOPS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_STOP, 6)).c_str()));
  f.PutLine(ssprintf(
      "#DELAYS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_DELAY, 6)).c_str()));
  f.PutLine(ssprintf(
      "#WARPS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_WARP, 6)).c_str()));
  f.PutLine(ssprintf(
      "#TIMESIGNATURES:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_TIME_SIG, 6)).c_str()));
  f.PutLine(ssprintf(
      "#TICKCOUNTS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_TICKCOUNT, 6)).c_str()));
  f.PutLine(ssprintf(
      "#COMBOS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_COMBO, 6)).c_str()));
  f.PutLine(ssprintf(
      "#SPEEDS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_SPEED, 6)).c_str()));
  f.PutLine(ssprintf(
      "#SCROLLS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_SCROLL, 6)).c_str()));
  f.PutLine(ssprintf(
      "#FAKES:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_FAKE, 6)).c_str()));
  f.PutLine(ssprintf(
      "#LABELS:%s;",
      join(",\r\n", timing.ToVectorString(SEGMENT_LABEL, 6)).c_str()));
}

/**
 * @brief Write out the common tags for .SSC files.
 * @param f the file in question.
 * @param out the Song in question. */
static void WriteGlobalTags(RageFile& f, const Song& out) {
  f.PutLine(ssprintf("#VERSION:%.2f;", STEPFILE_VERSION_NUMBER));
  f.PutLine(ssprintf("#TITLE:%s;", SmEscape(out.main_title_).c_str()));
  f.PutLine(ssprintf("#SUBTITLE:%s;", SmEscape(out.sub_title_).c_str()));
  f.PutLine(ssprintf("#ARTIST:%s;", SmEscape(out.artist_).c_str()));
  f.PutLine(ssprintf(
      "#TITLETRANSLIT:%s;", SmEscape(out.main_title_translit_).c_str()));
  f.PutLine(ssprintf(
      "#SUBTITLETRANSLIT:%s;", SmEscape(out.sub_title_translit_).c_str()));
  f.PutLine(
      ssprintf("#ARTISTTRANSLIT:%s;", SmEscape(out.artist_translit_).c_str()));
  f.PutLine(ssprintf("#GENRE:%s;", SmEscape(out.genre_).c_str()));
  f.PutLine(ssprintf("#ORIGIN:%s;", SmEscape(out.origin_).c_str()));
  f.PutLine(ssprintf("#CREDIT:%s;", SmEscape(out.credit_).c_str()));
  f.PutLine(ssprintf("#BANNER:%s;", SmEscape(out.banner_file_).c_str()));
  f.PutLine(
      ssprintf("#BACKGROUND:%s;", SmEscape(out.background_file_).c_str()));
  f.PutLine(
      ssprintf("#PREVIEWVID:%s;", SmEscape(out.preview_vid_file_).c_str()));
  f.PutLine(ssprintf("#JACKET:%s;", SmEscape(out.jacket_file_).c_str()));
  f.PutLine(ssprintf("#CDIMAGE:%s;", SmEscape(out.cd_file_).c_str()));
  f.PutLine(ssprintf("#DISCIMAGE:%s;", SmEscape(out.disc_file_).c_str()));
  f.PutLine(ssprintf("#LYRICSPATH:%s;", SmEscape(out.lyrics_file_).c_str()));
  f.PutLine(ssprintf("#CDTITLE:%s;", SmEscape(out.cd_title_file_).c_str()));
  f.PutLine(ssprintf("#MUSIC:%s;", SmEscape(out.music_file_).c_str()));
  if (!out.preview_file_.empty()) {
    f.PutLine(ssprintf("#PREVIEW:%s;", SmEscape(out.preview_file_).c_str()));
  }

  f.PutLine(
      ssprintf("#OFFSET:%.6f;", out.song_timing_.beat0_offset_in_seconds_));
  f.PutLine(ssprintf("#SAMPLESTART:%.6f;", out.music_sample_start_seconds_));
  f.PutLine(ssprintf("#SAMPLELENGTH:%.6f;", out.music_sample_length_seconds_));

  f.Write("#SELECTABLE:");
  switch (out.selection_display_) {
    default:
      ASSERT_M(0, "An invalid selectable value was found for this song!");
      [[fallthrough]];
    case Song::SHOW_ALWAYS:
      f.Write("YES");
      break;
    case Song::SHOW_NEVER:
      f.Write("NO");
      break;
  }
  f.PutLine(";");

  switch (out.display_bpm_type_) {
    case DISPLAY_BPM_ACTUAL:
      // write nothing
      break;
    case DISPLAY_BPM_SPECIFIED:
      if (out.specified_bpm_min_ == out.specified_bpm_max_) {
        f.PutLine(ssprintf("#DISPLAYBPM:%.6f;", out.specified_bpm_min_));
      } else {
        f.PutLine(ssprintf(
            "#DISPLAYBPM:%.6f:%.6f;", out.specified_bpm_min_,
            out.specified_bpm_max_));
      }
      break;
    case DISPLAY_BPM_RANDOM:
      f.PutLine(ssprintf("#DISPLAYBPM:*;"));
      break;
    default:
      break;
  }

  WriteTimingTags(f, out.song_timing_, true);

  if (out.GetSpecifiedLastSecond() > 0) {
    f.PutLine(ssprintf("#LASTSECONDHINT:%.6f;", out.GetSpecifiedLastSecond()));
  }

  FOREACH_BackgroundLayer(b) {
    if (b == 0) {
      f.Write("#BGCHANGES:");
    } else if (out.GetBackgroundChanges(b).empty()) {
      continue;  // skip
    } else {
      f.Write(ssprintf("#BGCHANGES%d:", b + 1));
    }

    for (const BackgroundChange& bgc : out.GetBackgroundChanges(b)) {
      f.PutLine(bgc.ToString() + ",");
    }

    /* If there's an animation plan at all, add a dummy "-nosongbg-" tag to
     * indicate that this file doesn't want a song BG entry added at the end.
     * See SSCLoader::TidyUpData. This tag will be removed on load. Add it
     * at a very high beat, so it won't cause problems if loaded in older
     * versions. */
    if (b == 0 && !out.GetBackgroundChanges(b).empty()) {
      f.PutLine(
          "99999=-nosongbg-=1.000=0=0=0 // don't automatically add "
          "-songbackground-");
    }
    f.PutLine(";");
  }

  if (out.GetForegroundChanges().size()) {
    f.Write("#FGCHANGES:");
    for (const BackgroundChange& bgc : out.GetForegroundChanges()) {
      f.PutLine(bgc.ToString() + ",");
    }
    f.PutLine(";");
  }

  f.Write("#KEYSOUNDS:");
  for (unsigned i = 0; i < out.keysound_file_.size(); i++) {
    // some keysound files has the first sound that starts with #,
    // which makes MsdFile fail parsing the whole declaration.
    // in this case, add a backslash at the front
    // (#KEYSOUNDS:\#bgm.wav,01.wav,02.wav,..) and handle that on load.
    if (i == 0 && out.keysound_file_[i].size() > 0 &&
        out.keysound_file_[i][0] == '#') {
      f.Write("\\");
    }
    f.Write(out.keysound_file_[i]);
    if (i != out.keysound_file_.size() - 1) {
      f.Write(",");
    }
  }
  f.PutLine(";");

  // attacks section
  // f.PutLine( ssprintf("#ATTACKS:%s;", out.GetAttackString().c_str()) );
  f.PutLine("#ATTACKS:");
  for (unsigned j = 0; j < out.attacks_.size(); j++) {
    const Attack& a = out.attacks_[j];
    f.Write(ssprintf(
        "  TIME=%.2f:LEN=%.2f:MODS=%s", a.start_second_, a.secs_remaining_,
        a.modifiers_.c_str()));

    if (j + 1 < out.attacks_.size()) {
      f.Write(":");
    }
  }
  f.Write(";");
  f.PutLine("");
}

/**
 * @brief Retrieve the individual batches of NoteData.
 * @param song the Song in question.
 * @param in the Steps in question.
 * @return the NoteData in std::string form. */
static std::string GetSSCNoteData(const Song& song, const Steps& in) {
  std::vector<std::string> lines;

  lines.push_back("");
  // Escape to prevent some clown from making a comment of "\r\n;"
  lines.push_back(ssprintf(
      "//---------------%s - %s----------------", in.steps_type_str_.c_str(),
      SmEscape(in.GetDescription()).c_str()));
  lines.push_back("#NOTEDATA:;");  // our new separator.
  lines.push_back(
      ssprintf("#CHARTNAME:%s;", SmEscape(in.GetChartName()).c_str()));
  lines.push_back(ssprintf("#STEPSTYPE:%s;", in.steps_type_str_.c_str()));
  lines.push_back(
      ssprintf("#DESCRIPTION:%s;", SmEscape(in.GetDescription()).c_str()));
  lines.push_back(
      ssprintf("#CHARTSTYLE:%s;", SmEscape(in.GetChartStyle()).c_str()));
  lines.push_back(ssprintf(
      "#DIFFICULTY:%s;", DifficultyToString(in.GetDifficulty()).c_str()));
  lines.push_back(ssprintf("#METER:%d;", in.GetMeter()));

  const std::string& music = in.GetMusicFile();
  if (!music.empty()) {
    lines.push_back(ssprintf("#MUSIC:%s;", SmEscape(music).c_str()));
  }

  std::vector<std::string> radar_values;
  FOREACH_PlayerNumber(pn) {
    const RadarValues& rv = in.GetRadarValues(pn);
    FOREACH_ENUM(RadarCategory, rc)
    radar_values.push_back(ssprintf("%.6f", rv[rc]));
  }
  lines.push_back(
      ssprintf("#RADARVALUES:%s;", join(",", radar_values).c_str()));

  lines.push_back(ssprintf("#CREDIT:%s;", SmEscape(in.GetCredit()).c_str()));

  // If the Steps TimingData is not empty, then they have their own
  // timing.  Write out the corresponding tags.
  if (!in.timing_.empty()) {
    lines.push_back(
        ssprintf("#OFFSET:%.6f;", in.timing_.beat0_offset_in_seconds_));
    GetTimingTags(lines, in.timing_);
  }

  // todo: get this to output similar to course mods -aj
  std::string step_attacks = in.GetStepsAttackString();
  if (!step_attacks.empty()) {
    lines.push_back(ssprintf("#ATTACKS:%s;", step_attacks.c_str()));
  }

  switch (in.GetDisplayBPM()) {
    case DISPLAY_BPM_ACTUAL:
      // write nothing
      break;
    case DISPLAY_BPM_SPECIFIED: {
      float small = in.GetMinBPM();
      float big = in.GetMaxBPM();
      if (small == big) {
        lines.push_back(ssprintf("#DISPLAYBPM:%.6f;", small));
      } else {
        lines.push_back(ssprintf("#DISPLAYBPM:%.6f:%.6f;", small, big));
      }
      break;
    }
    case DISPLAY_BPM_RANDOM:
      lines.push_back(ssprintf("#DISPLAYBPM:*;"));
      break;
    default:
      break;
  }
  std::string note_data;
  in.GetSMNoteData(note_data);

  lines.push_back(song.keysound_file_.empty() ? "#NOTES:" : "#NOTES2:");

  TrimLeft(note_data);
  split(note_data, "\n", lines, true);
  lines.push_back(";");
  return JoinLineList(lines);
}

bool NotesWriterSSC::Write(
    std::string path, const Song& out,
    const std::vector<Steps*>& steps_to_save) {
  // Materialize all step tags before opening/truncating path, since unedited
  // disk-backed Steps read their note data from path.
  std::vector<std::string> step_tags;
  step_tags.reserve(steps_to_save.size());
  for (const Steps* steps : steps_to_save) {
    step_tags.push_back(GetSSCNoteData(out, *steps));
  }

  // Enable SLOW_FLUSH to prevent data loss.
  int flags = RageFile::WRITE | RageFile::SLOW_FLUSH;

  RageFile f;
  if (!f.Open(path, flags)) {
    LOG->UserLog(
        "Song file", path, "couldn't be opened for writing: %s",
        f.GetError().c_str());
    return false;
  }

  WriteGlobalTags(f, out);

  // Save specified Steps to this file
  for (const std::string& tag : step_tags) {
    f.PutLine(tag);
  }
  if (f.Flush() == -1) {
    return false;
  }

  return true;
}

/*
 * (c) 2011 Jason Felds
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
