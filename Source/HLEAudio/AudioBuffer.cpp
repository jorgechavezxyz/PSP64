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

#include "Base/Types.h"

#include "HLEAudio/AudioBuffer.h"
#include "System/Thread/Thread.h"
#include "System/Timing/Timing.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>

static u32 GetTicks() {
  u64 now = 0;
  NTiming::GetPreciseTime(&now);
  return (u32)now;
}

// Length of the fades around a gap: a sudden stop or start is heard as a click.
static const u32 kFadeSamples = 64;
// After a gap, sound starts again with this much queued. Starting sooner would run dry again
// at once, and many short gaps sound worse than one longer one.
static const u32 kRefillSamples = 2048;
// Usual size of a Drain (pspaudiolib)
static const u32 kDrainSamples = 1024;
// Pieces played again to fill the time of a slow game: about 9 to 32 ms, a few waves of most sounds.
static const u32 kMinPiece = 400;
static const u32 kMaxPiece = 1400;
static const s32 kUsualPiece = 900;
// Samples over which the sound changes over to the repeated piece
static const u32 kBlendSamples = 256;
// If nothing is played for this long the sound output has stopped: drop samples, don't hang.
static const u32 kStuckMs = 250;

CAudioBuffer::CAudioBuffer(u32 buffer_size)
    : mBufferBegin(new Sample[buffer_size]()),
      mBufferEnd(mBufferBegin + buffer_size), mReadPtr(mBufferBegin),
      mWritePtr(mBufferBegin), mDrainTime(0), mTicksPerSec(0),
      mQueueLimit(buffer_size - 1), mRateMatch(false), mLastIn{0, 0},
      mPhase(1 << 16), mAvgQueued(buffer_size - 1), mMissing(0),
      mStuckAt(nullptr), mLastOut{0, 0}, mRefilling(true), mFadeIn(0), mHeldQueue(0) {
  u64 frequency = 0;
  if (NTiming::GetPreciseFrequency(&frequency))
    mTicksPerSec = (u32)frequency;
#ifdef DAEDALUS_AUTOLOAD
  mGaps = mGapSamples = mSleptMs = mPieces = 0;
#endif
}

CAudioBuffer::~CAudioBuffer() { delete[] mBufferBegin; }

u32 CAudioBuffer::GetNumBufferedSamples() const {
  s32 diff = mWritePtr - mReadPtr;

  if (diff < 0) {
    diff += (mBufferEnd - mBufferBegin); // Add on buffer length
  }

  return diff;
}

// Sleeps until no more than max_queued samples are waiting. Returns false if they aren't
// being played.
bool CAudioBuffer::WaitForQueue(u32 max_queued) {
  u32 queued = GetNumBufferedSamples();
  u32 stuck_ms = 0;

  while (queued > max_queued) {
    if (mReadPtr == mStuckAt)
      return false; // still stopped: don't wait again for every block
    if (stuck_ms >= kStuckMs) {
      mStuckAt = mReadPtr;
      return false;
    }
    ThreadSleepMs(1);
#ifdef DAEDALUS_AUTOLOAD
    ++mSleptMs;
#endif
    const u32 now = GetNumBufferedSamples();
    stuck_ms = (now == queued) ? stuck_ms + 1 : 0;
    queued = now;
  }
  mStuckAt = nullptr;
  return true;
}

// How much longer than normal to play the next block, 16.16. Follows the smoothed queue length.
u32 CAudioBuffer::UpdateStretch(u32 output_freq) {
  static const u32 kOne = 1 << 16;
  const s32 limit = mQueueLimit;

  // Drain takes a large block at a time. Subtract what has been played of the last one, or the
  // length would wobble with the steps.
  s32 queued = std::min<s32>(GetNumBufferedSamples(), limit);
  if (mTicksPerSec != 0) {
    const u32 elapsed = GetTicks() - mDrainTime;
    const u64 played = (u64)elapsed * output_freq / mTicksPerSec;
    queued -= (s32)std::min<u64>(played, kDrainSamples);
  }

  mAvgQueued += (queued - mAvgQueued) / 8;

  if (!mRateMatch || limit < 2)
    return kOne;
  // Normal speed down to 2/3 of the limit, half speed at 5/12 of it
  const s32 range = limit / 4;
  const s32 missing = std::clamp<s32>(limit * 2 / 3 - mAvgQueued, 0, range);
  return kOne + (u32)missing * kOne / range;
}

// Plays the last few ms again, ending at write_ptr, so that slow games get longer sound with the same
// pitch. The piece that fits best is used, and the sound is blended into it. Only the newest samples,
// not yet given to Drain, are changed. Returns the number of samples added.
u32 CAudioBuffer::RepeatPiece(Sample *write_ptr, u32 fresh, s32 longest) {
  const s32 capacity = mBufferEnd - mBufferBegin;
  const s32 blend = std::min(fresh, kBlendSamples) & ~7;
  const s32 end = write_ptr - mBufferBegin;
  if (blend < 64)
    return 0;

  // The end of the sound, and everything a piece can start with (one sample in 4), as mono
  static const s32 kStep = 4;
  static float recent[(kMaxPiece + kBlendSamples) / kStep];
  const s32 points = blend / kStep;
  const s32 count = kMaxPiece / kStep + points;
  s32 pos = end - count * kStep;
  if (pos < 0)
    pos += capacity;
  for (s32 i = 0; i < count; ++i) {
    recent[i] = (float)(mBufferBegin[pos].L + mBufferBegin[pos].R);
    pos += kStep;
    if (pos >= capacity)
      pos -= capacity;
  }

  const float *const tail = recent + count - points;
  float best = -1.0e30f;
  s32 piece = kMinPiece;
  for (s32 lag = kMinPiece / kStep; lag <= longest / kStep; lag += 2) {
    const float *const other = tail - lag;
    float product = 0.0f, energy = 1.0f;
    for (s32 i = 0; i < points; ++i) {
      product += tail[i] * other[i];
      energy += other[i] * other[i];
    }
    const float score = product * std::abs(product) / energy;
    if (score > best) {
      best = score;
      piece = lag * kStep;
    }
  }

  // The piece again after the end, first in full: the blending below changes its last samples
  s32 from = end - piece;
  if (from < 0)
    from += capacity;
  s32 to = end;
  for (s32 i = 0; i < piece; ++i) {
    mBufferBegin[to] = mBufferBegin[from];
    if (++from == capacity)
      from = 0;
    if (++to == capacity)
      to = 0;
  }

  // Blend the old end into what comes before the piece
  s32 a = end - blend;
  if (a < 0)
    a += capacity;
  s32 b = a - piece;
  if (b < 0)
    b += capacity;
  for (s32 i = 0; i < blend; ++i) {
    const s32 gain = i * 4096 / blend;
    mBufferBegin[a].L += ((mBufferBegin[b].L - mBufferBegin[a].L) * gain) >> 12;
    mBufferBegin[a].R += ((mBufferBegin[b].R - mBufferBegin[a].R) * gain) >> 12;
    if (++a == capacity)
      a = 0;
    if (++b == capacity)
      b = 0;
  }
  return piece;
}

void CAudioBuffer::AddSamples(const Sample *samples, u32 num_samples,
                              u32 frequency, u32 output_freq) {
#ifdef DAEDALUS_DEBUG_AUDIO
  static std::ofstream fh("audio_in.raw", std::ios::binary);
  fh.write(reinterpret_cast<const char *>(samples), sizeof(Sample) * num_samples);
  fh.flush();
#endif

  if (num_samples == 0 || frequency == 0 || output_freq == 0)
    return;

  // Input samples we progress through for each output sample, 16.16
  const u64 rate = ((u64)frequency << 16) / output_freq;
  const u32 step = std::max<u32>((u32)rate, 1);
  const u32 stretch = UpdateStretch(output_freq) - (1 << 16);

  if (!WaitForQueue(mQueueLimit))
    return;

  // Linear interpolation between a pair of input samples. The position and the last sample
  // carry over from the previous block, so that blocks join without a click: input 0 is the
  // last sample of the previous block, input n is samples[n - 1].
  const u32 capacity = mBufferEnd - mBufferBegin;
  Sample *write_ptr(mWritePtr);
  u32 fresh = 0; // samples written since mWritePtr was last moved
  u32 space = capacity - 1 - GetNumBufferedSamples();
  u32 idx = mPhase >> 16;
  u32 frac = mPhase & 0xFFFF;
  const Sample last_in = mLastIn;

  while (idx < num_samples) {
    if (space == 0) {
      // A block longer than the whole buffer: let what is done so far play first
      std::atomic_thread_fence(std::memory_order_release);
      mWritePtr = write_ptr;
      fresh = 0;
      if (!WaitForQueue(capacity / 2))
        break;
      space = capacity - 1 - GetNumBufferedSamples();
    }

    const Sample a = idx == 0 ? last_in : samples[idx - 1];
    const Sample b = samples[idx];
    const s32 s = frac >> 4; // 12 bits, so that the product fits 32
    write_ptr->L = a.L + (((b.L - a.L) * s) >> 12);
    write_ptr->R = a.R + (((b.R - a.R) * s) >> 12);

    if (++write_ptr == mBufferEnd)
      write_ptr = mBufferBegin;
    --space;
    ++fresh;

    frac += step;
    idx += frac >> 16;
    frac &= 0xFFFF;
  }

  mLastIn = samples[num_samples - 1];
  mPhase = idx > num_samples ? ((idx - num_samples) << 16) | frac : frac;

  // Make up for the time a slow game takes longer than its sound
  mMissing = stretch == 0 ? 0 : std::min<s32>(mMissing + (s32)(((u64)fresh * stretch) >> 16), 2 * kMaxPiece);
  // Never more than the queue holds: the game would have to wait at the next block, and get even slower.
  const s32 queued = capacity - 1 - space;
  const s32 wanted = queued < (s32)mQueueLimit / 2 ? kMinPiece / 2 : kUsualPiece; // sooner if it may run dry
  const s32 longest = std::min<s32>(kMaxPiece, mQueueLimit - queued);
  if (mMissing >= wanted && longest >= (s32)kMinPiece) {
    const u32 added = RepeatPiece(write_ptr, fresh, longest);
    mMissing -= added;
#ifdef DAEDALUS_AUTOLOAD
    mPieces += added != 0;
#endif
    write_ptr += added;
    if (write_ptr >= mBufferEnd)
      write_ptr -= capacity;
  }

  std::atomic_thread_fence(std::memory_order_release); // samples before the pointer
  mWritePtr = write_ptr;
}

u32 CAudioBuffer::Drain(Sample *samples, u32 num_samples) {
  const Sample *read_ptr(mReadPtr);
  const u32 queued = GetNumBufferedSamples();
  std::atomic_thread_fence(std::memory_order_acquire);

  // After a gap wait for enough samples, unless no more are coming (the end of a sound).
  if (mRefilling) {
    const bool growing = queued != mHeldQueue;
    mHeldQueue = queued;
    if (queued == 0 || (queued < kRefillSamples && growing)) {
#ifdef DAEDALUS_AUTOLOAD
      mGapSamples += num_samples;
#endif
      memset(samples, 0, num_samples * sizeof(Sample));
      return 0;
    }
    mRefilling = false;
    mFadeIn = kFadeSamples;
  }

  const u32 count = std::min(queued, num_samples);
  const u32 first = std::min<u32>(count, mBufferEnd - read_ptr);
  memcpy(samples, read_ptr, first * sizeof(Sample));
  memcpy(samples + first, mBufferBegin, (count - first) * sizeof(Sample));
  read_ptr += count;
  if (read_ptr >= mBufferEnd)
    read_ptr -= mBufferEnd - mBufferBegin;

  std::atomic_thread_fence(std::memory_order_release); // copied before the space is reused
  mDrainTime = GetTicks();
  mReadPtr = read_ptr;

  u32 fade_in = mFadeIn;
  for (u32 i = 0; i < count && fade_in > 0; ++i, --fade_in) {
    const s32 gain = kFadeSamples - fade_in;
    samples[i].L = samples[i].L * gain / (s32)kFadeSamples;
    samples[i].R = samples[i].R * gain / (s32)kFadeSamples;
  }
  mFadeIn = fade_in;

  if (count > 0)
    mLastOut = samples[count - 1];

  if (count < num_samples) {
    // Ran dry: fade out from the last sample, then silence
    const Sample last = mLastOut;
    const u32 missing = num_samples - count;
    const u32 fade = std::min(missing, kFadeSamples);
    for (u32 i = 0; i < fade; ++i) {
      const s32 gain = kFadeSamples - 1 - i;
      samples[count + i].L = last.L * gain / (s32)kFadeSamples;
      samples[count + i].R = last.R * gain / (s32)kFadeSamples;
    }
    memset(samples + count + fade, 0, (missing - fade) * sizeof(Sample));
    mLastOut = {0, 0};
    mRefilling = true;
    mHeldQueue = 0;
#ifdef DAEDALUS_AUTOLOAD
    ++mGaps;
    mGapSamples += missing;
#endif
  }

#ifdef DAEDALUS_DEBUG_AUDIO
  static std::ofstream fh("audio_out.raw", std::ios::binary);
  fh.write(reinterpret_cast<const char *>(samples), sizeof(Sample) * num_samples);
  fh.flush();
#endif

  return count;
}
