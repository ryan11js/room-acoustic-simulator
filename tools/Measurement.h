#pragma once

#include <acoustic_model/acoustic_model.h>

/** In-situ impulse-response measurement with an exponential sine sweep (Farina 2000), for checking
    a simulated seat against the real room:

      roomcli sweep [--out sweep.wav]
          writes the test signal: left speaker, right speaker, then both, each an 8 s sweep
          20 Hz - 20 kHz with 3 s of silence after it (34 s, 48 kHz stereo).
      roomcli measure <recording> --preset <room> [--seat N|name] [--out DIR] [--quality q]
          deconvolves a recording of that signal (any mic at the listening position, ear height)
          into three impulse responses and compares them with the simulated seat. */
namespace measure
{
int cmdSweep (const juce::StringArray& args);
int cmdMeasure (const juce::StringArray& args);
} // namespace measure
