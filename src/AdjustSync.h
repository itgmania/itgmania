#ifndef AdjustSync_H
#define AdjustSync_H

#include <string>
#include <utility>
#include <vector>

class TimingData;
/**
 * @brief Allows for adjusting the sync of a song.
 *
 * This class defines two ways of adjusting the sync of a song.
 * The first adjusts only the offset, "on the fly". It can adjust either the
 * song itself or the machine. The other style adjusts both the BPM and the
 * offset of the song, but it needs more data.
 */
class AdjustSync {
 public:
  /**
   * @brief The original TimingData before adjustments were made.
   *
   * This is designed to work with Split Timing. */
  static std::vector<TimingData> timing_data_original_;

  static float global_offset_seconds_original_;
  /* We only want to call the Reset methods before a song, not immediately after
   * a song. If we reset it at the end of a song, we have to carefully check
   * the logic to make sure we never reset it before the user gets a chance to
   * save or revert the change. Resetting at the start of the song is
   * sufficient. */
  static void ResetOriginalSyncData();
  static void ResetAutosync();
  static bool IsSyncDataChanged();

  static void SaveSyncChanges();
  static void RevertSyncChanges();
  static void HandleAutosync(float note_off_by_seconds, float step_time);
  static void HandleSongEnd();
  static void AutosyncOffset();
  static void AutosyncTempo();
  static void GetSyncChangeTextGlobal(std::vector<std::string>& add_to);
  static void GetSyncChangeTextSong(std::vector<std::string>& add_to);

  /** @brief The minimum number of steps to hit for syncing purposes. */
  static const int kOffsetSampleCount = 24;

  static float autosync_offset_[kOffsetSampleCount];
  static int autosync_offset_sample_;
  static float standard_deviation_;

  // After collecting the kOffsetSampleCount samples to adjust sync,
  // throw away kOffsetSampleOutlierDiscardCount with the largest
  // offsets prior to calculating mean and std_dev. This is to minimize
  // the effects of having a bad step or two during the autosync.
  static const int kOffsetSampleOutlierDiscardCount = 2;

  // Measured in seconds.  If the average error is too high, we
  // reject the recorded data for the Least Squares Regression.
  static const float kErrorTooHigh;

  static std::vector<std::pair<float, float>> autosync_tempo_data_;
  static float average_error_;
  static int steps_filtered_;
};

#endif

/**
 * @file
 * @author Chris Danford, John Bauer (c) 2003-2006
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
