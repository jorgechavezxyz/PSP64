/*
Copyright (C) 2007 StrmnNrmn

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#pragma once

#ifndef HLEAUDIO_AUDIOBUFFER_H_
#define HLEAUDIO_AUDIOBUFFER_H_

#include "Base/Types.h"

struct Sample {
  s16 L;
  s16 R;
};

// A utility class for buffering up samples, upsampling to the desired
// output frequency and copying them to the desired output buffer.
//
// One thread calls AddSamples and one thread calls Drain; neither needs a lock.
class CAudioBuffer {
public:
  CAudioBuffer(u32 buffer_size);
  ~CAudioBuffer();

  // Resamples and queues a block. Sleeps while more than the queue limit is waiting to be
  // played, which keeps a game that runs too fast at the speed of the sound.
  void AddSamples(const Sample *samples, u32 num_samples, u32 frequency,
                  u32 output_freq);
  u32 Drain(Sample *samples, u32 num_samples);

  u32 GetNumBufferedSamples() const;

  // Most output samples left waiting before AddSamples sleeps (the sound delay).
  void SetQueueLimit(u32 num_samples) { mQueueLimit = num_samples; }

  // Audio Rate Match: when the game is too slow to keep the queue filled, play up to twice as
  // slowly instead of leaving gaps. The pitch stays the same: short pieces are played again.
  void SetRateMatch(bool enable) { mRateMatch = enable; }

private:
  bool WaitForQueue(u32 max_queued);
  u32 UpdateStretch(u32 output_freq);
  u32 RepeatPiece(Sample *write_ptr, u32 fresh, s32 longest);

  Sample *mBufferBegin;
  Sample *mBufferEnd;

  const Sample *volatile mReadPtr;
  Sample *volatile mWritePtr;
  volatile u32 mDrainTime; // when Drain last took samples, in timer ticks
  u32 mTicksPerSec;

  // Used by AddSamples only
  u32 mQueueLimit;
  bool mRateMatch;
  Sample mLastIn;  // last input sample of the previous block
  u32 mPhase;      // position after mLastIn of the next output sample, 16.16
  s32 mAvgQueued;  // smoothed queue length
  s32 mMissing;    // output samples still to add by playing pieces again
  const Sample *mStuckAt; // read position when the sound output was found stopped

  // Used by Drain only
  Sample mLastOut;  // last sample played
  bool mRefilling;  // ran dry: silent until there is enough queued to go on
  u32 mFadeIn;      // samples of the fade in still to do
  u32 mHeldQueue;   // queue length at the previous silent Drain

#ifdef DAEDALUS_AUTOLOAD
public:
  // Test harness (logged by main.cpp)
  u32 mGaps;       // times the sound stopped because the queue ran dry
  u32 mGapSamples; // samples of silence played
  u32 mSleptMs;    // time AddSamples slept
  u32 mPieces;     // pieces played again
#endif
};

#endif // HLEAUDIO_AUDIOBUFFER_H_
