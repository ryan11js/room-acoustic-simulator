namespace acoustics
{
bool Export::writeWav (const juce::File& file, const std::vector<std::vector<float>>& channels, double sampleRate,
                       int bits, bool normalise)
{
    if (channels.empty()) return false;
    size_t n = 0;
    for (auto& c : channels) n = std::max (n, c.size());

    juce::AudioBuffer<float> buffer ((int) channels.size(), (int) n);
    buffer.clear();
    for (int ch = 0; ch < (int) channels.size(); ++ch)
        buffer.copyFrom (ch, 0, channels[(size_t) ch].data(), (int) channels[(size_t) ch].size());

    if (normalise)
    {
        const float peak = buffer.getMagnitude (0, (int) n);
        if (peak > 0) buffer.applyGain (juce::Decibels::decibelsToGain (-1.0f) / peak);
    }

    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr) return false;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), sampleRate,
                                                                           (unsigned int) channels.size(), bits, {}, 0));
    if (writer == nullptr) return false;
    stream.release();   // owned by the writer now
    return writer->writeFromAudioSampleBuffer (buffer, 0, (int) n);
}

bool Export::writeAudio (const juce::File& file, const std::vector<std::vector<float>>& channels, double sampleRate, int bits)
{
    if (! file.hasFileExtension ("flac"))
        return writeWav (file, channels, sampleRate, bits, false);
    if (channels.empty()) return false;
    size_t n = 0;
    for (auto& c : channels) n = std::max (n, c.size());
    juce::AudioBuffer<float> buffer ((int) channels.size(), (int) n);
    buffer.clear();
    for (int ch = 0; ch < (int) channels.size(); ++ch)
        buffer.copyFrom (ch, 0, channels[(size_t) ch].data(), (int) channels[(size_t) ch].size());

    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr) return false;
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::AudioFormatWriter> writer (flac.createWriterFor (stream.get(), sampleRate,
                                                                            (unsigned int) channels.size(), juce::jmin (bits, 24), {}, 0));
    if (writer == nullptr) return false;
    stream.release();
    return writer->writeFromAudioSampleBuffer (buffer, 0, (int) n);
}

bool Export::writeCsv (const juce::File& file, const juce::StringArray& header, const std::vector<std::vector<double>>& columns)
{
    juce::String out = header.joinIntoString (",") + "\n";
    size_t rows = 0;
    for (auto& c : columns) rows = std::max (rows, c.size());
    for (size_t r = 0; r < rows; ++r)
    {
        juce::StringArray cells;
        for (auto& c : columns)
            cells.add (r < c.size() && std::isfinite (c[r]) ? juce::String (c[r], 6) : juce::String());
        out << cells.joinIntoString (",") << "\n";
    }
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (out);
}

bool Export::readAudio (const juce::File& file, juce::AudioBuffer<float>& out, double& sampleRate)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr) return false;
    const int ch = (int) juce::jmin (2u, reader->numChannels);
    const int len = (int) juce::jmin ((juce::int64) (reader->sampleRate * 600), reader->lengthInSamples);
    out.setSize (ch, len);
    reader->read (&out, 0, len, 0, true, ch > 1);
    sampleRate = reader->sampleRate;
    return true;
}
} // namespace acoustics
