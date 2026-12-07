#pragma once

namespace acoustics
{
/** File export helpers for paper figures and IR files. */
struct Export
{
    /** Write channels as a WAV file (24-bit by default). If normalise, peak is scaled to -1 dBFS. */
    static bool writeWav (const juce::File& file, const std::vector<std::vector<float>>& channels, double sampleRate,
                          int bitsPerSample = 24, bool normalise = false);

    /** Write channels as WAV or FLAC depending on the file extension (.wav / .flac). */
    static bool writeAudio (const juce::File& file, const std::vector<std::vector<float>>& channels, double sampleRate,
                            int bitsPerSample = 24);

    /** Write equally long numeric columns as CSV with a header row. */
    static bool writeCsv (const juce::File& file, const juce::StringArray& header,
                          const std::vector<std::vector<double>>& columns);

    /** Read the first channels of an audio file (for auditioning in the Designer). */
    static bool readAudio (const juce::File& file, juce::AudioBuffer<float>& out, double& sampleRate);
};
} // namespace acoustics
