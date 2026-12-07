#pragma once

#include "roomcore/IRSynth.h"

namespace rc
{
/** Offline FFT overlap-add convolution of a stereo signal with a true-stereo IR set:
      outL = inL * h[L][left]  + inR * h[R][left]
      outR = inL * h[L][right] + inR * h[R][right]
    Output length = input length + IR length - 1. Used for demo renders and the Designer's
    audition player. */
std::array<std::vector<float>, 2> convolveTrueStereo (const std::vector<float>& inL, const std::vector<float>& inR,
                                                      const TrueStereoIR& ir, double gain = 1.0,
                                                      const std::atomic<bool>* cancel = nullptr);
} // namespace rc
