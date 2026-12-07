#pragma once

#include <acoustic_ui/acoustic_ui.h>

/** Composite analysis figures for the music demos: dry vs auralised programme. */
namespace demofig
{
struct SeatAnalysis
{
    juce::String room, seat;
    double segStartS = 0, segLenS = 10;
    rc::Spectrogram wetSpec;               // segment only
    rc::Curve ltasWet;                     // whole excerpt
    rc::BandFrames wetFrames;              // whole excerpt
    rc::DryWetComparison cmp;
    rc::SpeechTransmission speech;
    rc::BandMetrics metrics;               // omni IR at this seat
    rc::Curve irResponse;                  // omni IR magnitude, 1/6-oct smoothed
};

struct DryAnalysis
{
    rc::Spectrogram spec;
    rc::Curve ltas;
    rc::BandFrames frames;
};

juce::Image seatFigure (const DryAnalysis& dry, const SeatAnalysis& wet);
juce::Image summaryFigure (const std::vector<SeatAnalysis>& all);
juce::Image drySpectrogramFigure (const DryAnalysis& dry, const juce::String& title);
bool savePng (const juce::Image& img, const juce::File& f);
} // namespace demofig
