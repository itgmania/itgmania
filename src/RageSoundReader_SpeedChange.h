/* RageSoundReader_SpeedChange - change the speed of an audio stream without
 * changing its pitch. */

#ifndef RAGE_SOUND_READER_SPEED_CHANGE_H
#define RAGE_SOUND_READER_SPEED_CHANGE_H

#include <string>
#include <vector>

#include "RageSoundReader.h"
#include "RageSoundReader_Filter.h"

class RageSoundReader_SpeedChange : public RageSoundReader_Filter {
 public:
  RageSoundReader_SpeedChange(RageSoundReader* source);

  virtual int SetPosition(int frame);
  virtual int Read(float* buf, int frames);
  virtual RageSoundReader_SpeedChange* Copy() const {
    return new RageSoundReader_SpeedChange(*this);
  }
  virtual bool SetProperty(const std::string& property, float value);
  virtual int GetNextSourceFrame() const;
  virtual float GetStreamToSourceRatio() const;

  void SetSpeedRatio(float ratio);

  /* Return true if the next Read() will start a new block, allowing GetRatio()
   * to be updated to a new value.  Used by RageSoundReader_PitchChange. */
  bool NextReadWillStep() const { return GetCursorAvail() == 0; }

  /* Get the ratio last set by SetSpeedRatio. */
  float GetRatio() const { return speed_ratio_; }

 protected:
  int FillData(int max);
  void EraseData(int to_delete);
  int Step();
  void Reset();

  int GetCursorAvail() const;
  float GetHeardRatio() const;
  float GetBlockRatio() const;

  int GetWindowSizeFrames() const;
  int GetToleranceFrames() const { return GetWindowSizeFrames() / 4; }

  int data_buffer_avail_frames_;
  struct ChannelInfo {
    std::vector<float> data_buffer_;
    int correlated_pos_;
    int last_correlated_pos_;
  };
  std::vector<ChannelInfo> channels_;

  int uncorrelated_pos_;
  int pos_;

  float speed_ratio_;
  float trailing_speed_ratio_;
  float error_frames_;

  float position_lead_;
};

#endif

/*
 * Copyright (c) 2006 Glenn Maynard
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
