// Copyright: 2021 - 2024, Ziemas
// SPDX-License-Identifier: ISC
#include "synth.h"

#include <algorithm>
#include <stdexcept>

namespace snd {

static s16 ApplyVolume(s16 sample, s32 volume) {
  return (sample * volume) >> 15;
}

void Synth::Tick(s16Output* out, int samples) {
  std::fill(out, out + samples, s16Output{});

  mVoices.remove_if([](std::shared_ptr<Voice>& v) { return v->Dead(); });
  for (auto& v : mVoices) {
    v->Run(out, samples);
  }

  for (int i = 0; i < samples; i++) {
    out[i].left = ApplyVolume(out[i].left, mVolume.left.Get());
    out[i].right = ApplyVolume(out[i].right, mVolume.right.Get());

    mVolume.Run();
  }
}

void Synth::AddVoice(std::shared_ptr<Voice> voice) {
  mVoices.emplace_front(voice);
}

void Synth::SetMasterVol(u32 volume) {
  mVolume.left.Set(volume);
  mVolume.right.Set(volume);
}
}  // namespace snd
