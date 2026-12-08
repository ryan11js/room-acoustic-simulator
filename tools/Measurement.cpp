#include "Measurement.h"

#include <roomcore/Fft.h>

#include <cstdio>
#include <limits>

using namespace rc;

namespace measure
{
namespace
{
using cplx = std::complex<double>;
constexpr double kF1 = 20.0, kF2 = 20000.0, kSweepS = 8.0, kGapS = 3.0, kLeadS = 1.0, kPlayFs = 48000.0;
constexpr double kPeriodS = kSweepS + kGapS;
const double kNaN = std::numeric_limits<double>::quiet_NaN();
const char* kIrNames[3] = { "L only", "R only", "L+R" };

juce::String arg (const juce::StringArray& a, const juce::String& key, const juce::String& def)
{
    const int i = a.indexOf (key);
    return (i >= 0 && i + 1 < a.size()) ? a[i + 1] : def;
}

/** Exponential sweep, -6 dBFS, 50 ms fade-in, 5 ms fade-out (the analytic signal is the same at any
    sample rate, so the reference can be rebuilt at the recording's rate). */
std::vector<float> makeSweep (double fs)
{
    const int n = (int) std::lround (kSweepS * fs);
    std::vector<float> s ((size_t) n);
    const double w1 = 2.0 * kPi * kF1, L = kSweepS / std::log (kF2 / kF1);
    const int fadeIn = (int) (0.05 * fs), fadeOut = (int) (0.005 * fs);
    for (int i = 0; i < n; ++i)
    {
        double g = 0.5;
        if (i < fadeIn) g *= 0.5 - 0.5 * std::cos (kPi * i / fadeIn);
        if (i >= n - fadeOut) g *= 0.5 - 0.5 * std::cos (kPi * (n - 1 - i) / fadeOut);
        s[(size_t) i] = (float) (g * std::sin (w1 * L * (std::exp ((i / fs) / L) - 1.0)));
    }
    return s;
}

/** h = rec (*) sweep^-1 by regularised spectral division; the sweep band is kept with smooth edges. */
std::vector<double> deconvolve (const std::vector<float>& rec, const std::vector<float>& sweep, double fs)
{
    const int N = nextPow2 ((int) (rec.size() + sweep.size()));
    Fft fft (N);
    std::vector<cplx> R ((size_t) N), S ((size_t) N);
    for (size_t i = 0; i < rec.size(); ++i) R[i] = rec[i];
    for (size_t i = 0; i < sweep.size(); ++i) S[i] = sweep[i];
    fft.forward (R.data());
    fft.forward (S.data());
    double smax = 0;
    for (auto& v : S) smax = std::max (smax, std::norm (v));
    const double fTop = std::min (kF2, 0.45 * fs);
    for (int k = 0; k < N; ++k)
    {
        const double f = (k <= N / 2 ? k : N - k) * fs / N;
        double w = 1.0;   // raised-cosine band edges: 20-30 Hz and 0.8-1.0 x top
        if (f < kF1) w = 0;
        else if (f < 1.5 * kF1) w = 0.5 - 0.5 * std::cos (kPi * (f - kF1) / (0.5 * kF1));
        if (f > fTop) w = 0;
        else if (f > 0.8 * fTop) w *= 0.5 + 0.5 * std::cos (kPi * (f - 0.8 * fTop) / (0.2 * fTop));
        R[(size_t) k] = w * R[(size_t) k] * std::conj (S[(size_t) k]) / (std::norm (S[(size_t) k]) + 1e-8 * smax);
    }
    fft.inverse (R.data());
    std::vector<double> h ((size_t) N);
    for (int i = 0; i < N; ++i) h[(size_t) i] = R[(size_t) i].real();
    return h;
}

/** Per-band metrics of a MEASURED IR with background noise: Lundeby-style truncation where the
    decay meets the noise floor, noise subtracted, exponential tail added back (ISO 3382-1 method B
    in spirit). Also reports the per-band peak-to-noise ratio. */
struct NoisyMetrics
{
    BandMetrics m;
    BandArray c50 {}, snrDb {};
};

NoisyMetrics metricsWithNoise (const std::vector<float>& ir, double fs)
{
    NoisyMetrics out;
    auto& m = out.m;
    m.t20.fill (kNaN); m.t30.fill (kNaN); m.edt.fill (kNaN); m.c80.fill (kNaN); m.d50.fill (kNaN);
    out.c50.fill (kNaN); out.snrDb.fill (kNaN);
    double peak = 0;
    for (float v : ir) peak = std::max (peak, (double) v * v);
    int onset = 0;
    for (int i = 0; i < (int) ir.size(); ++i)
        if ((double) ir[(size_t) i] * ir[(size_t) i] >= peak * 0.01) { onset = i; break; }
    m.onsetSample = onset;
    const auto bands = splitIntoBands (ir, fs, true);
    const int w = std::max (1, (int) std::lround (0.010 * fs));
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& x = bands[(size_t) b];
        const int n = (int) x.size();
        const int nb = (n - onset) / w;
        if (nb < 20) continue;
        std::vector<double> env ((size_t) nb);
        for (int i = 0; i < nb; ++i)
        {
            double e = 0;
            for (int k = onset + i * w; k < onset + (i + 1) * w; ++k) e += (double) x[(size_t) k] * x[(size_t) k];
            env[(size_t) i] = e / w;
        }
        double noise = 0;
        const int n0 = nb - nb / 5;
        for (int i = n0; i < nb; ++i) noise += env[(size_t) i];
        noise = std::max (noise / (nb - n0), 1e-30);
        double pk = 0;
        for (int i = 0; i < std::min (nb, 5); ++i) pk = std::max (pk, env[(size_t) i]);
        out.snrDb[(size_t) b] = 10.0 * std::log10 (pk / noise);
        // regression on the decay from (peak - 5 dB) down to (noise + 10 dB)
        int i0 = 0;
        while (i0 < nb && env[(size_t) i0] > pk * 0.316) ++i0;
        int i1 = i0;
        while (i1 < nb && env[(size_t) i1] > noise * 10.0) ++i1;
        if (i1 - i0 < 3) continue;   // decay buried in noise
        double sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (int i = i0; i < i1; ++i)
        {
            const double y = 10.0 * std::log10 (env[(size_t) i]);
            sx += i; sy += y; sxx += (double) i * i; sxy += i * y;
        }
        const int cnt = i1 - i0;
        const double slope = (cnt * sxy - sx * sy) / (cnt * sxx - sx * sx);   // dB per bin
        const double icpt = (sy - slope * sx) / cnt;
        if (slope >= 0) continue;
        const double cross = (10.0 * std::log10 (noise) - icpt) / slope;     // bin where the decay meets the noise
        const int nc = std::clamp (onset + (int) std::lround (cross * w), onset + 4 * w, n);
        // noise-subtracted backward integral + exponential tail beyond the truncation point
        const double kPerSample = -slope / (10.0 * w) * std::log (10.0);   // energy decay rate (1/sample)
        const double tail = noise / std::max (1e-12, 1.0 - std::exp (-kPerSample));
        std::vector<double> edc ((size_t) (nc - onset));
        double acc = tail;
        for (int i = nc - 1; i >= onset; --i)
        {
            acc += std::max (0.0, (double) x[(size_t) i] * x[(size_t) i] - noise);
            edc[(size_t) (i - onset)] = acc;
        }
        const double e0 = edc.front();
        std::vector<double> db (edc.size());
        for (size_t i = 0; i < edc.size(); ++i) db[i] = 10.0 * std::log10 (std::max (edc[i] / e0, 1e-30));
        m.t20[(size_t) b] = decayFromEdc (db, fs, -5.0, -25.0);
        m.t30[(size_t) b] = decayFromEdc (db, fs, -5.0, -35.0);
        m.edt[(size_t) b] = decayFromEdc (db, fs, 0.0, -10.0);
        const int n50 = (int) std::lround (0.05 * fs), n80 = (int) std::lround (0.08 * fs);
        auto energyAfter = [&] (int k) { return k < (int) edc.size() ? edc[(size_t) k] : tail * std::exp (-kPerSample * (k - (int) edc.size())); };
        const double e50 = e0 - energyAfter (n50), e80 = e0 - energyAfter (n80);
        m.d50[(size_t) b] = e50 / e0;
        if (e0 - e80 > 0) m.c80[(size_t) b] = 10.0 * std::log10 (e80 / (e0 - e80));
        if (e0 - e50 > 0) out.c50[(size_t) b] = 10.0 * std::log10 (e50 / (e0 - e50));
    }
    return out;
}

NoisyMetrics metricsClean (const std::vector<float>& ir, double fs)
{
    NoisyMetrics out;
    out.m = computeMetrics (ir, fs);
    out.snrDb.fill (kNaN);
    const auto bands = splitIntoBands (ir, fs, true);
    const int n50 = (int) std::lround (0.05 * fs);
    for (int b = 0; b < kNumBands; ++b)
    {
        double e50 = 0, eAll = 0;
        const auto& x = bands[(size_t) b];
        for (int i = out.m.onsetSample; i < (int) x.size(); ++i)
        {
            const double e = (double) x[(size_t) i] * x[(size_t) i];
            eAll += e;
            if (i - out.m.onsetSample < n50) e50 += e;
        }
        out.c50[(size_t) b] = eAll > e50 && e50 > 0 ? 10.0 * std::log10 (e50 / (eAll - e50)) : kNaN;
    }
    return out;
}

/** |h| smoothed over ~0.25 ms, in dB re its maximum, sampled every 0.1 ms from -2 to +60 ms re onset. */
Curve earlyEnvelope (const std::vector<float>& ir, double fs, int onset)
{
    Curve c;
    const int half = std::max (1, (int) std::lround (0.000125 * fs));
    double mx = 1e-30;
    std::vector<double> e;
    for (double t = -0.002; t <= 0.060; t += 0.0001)
    {
        const int i = onset + (int) std::lround (t * fs);
        double acc = 0;
        int cnt = 0;
        for (int k = i - half; k <= i + half; ++k)
            if (k >= 0 && k < (int) ir.size()) { acc += (double) ir[(size_t) k] * ir[(size_t) k]; ++cnt; }
        e.push_back (cnt > 0 ? acc / cnt : 0.0);
        c.x.push_back (t * 1000.0);
        mx = std::max (mx, e.back());
    }
    for (double v : e) c.y.push_back (10.0 * std::log10 (std::max (v / mx, 1e-12)));
    return c;
}

Curve responseNormalised (const std::vector<float>& ir, double fs)
{
    auto c = magnitudeResponseDb (ir, fs, 20.0, std::min (20000.0, 0.45 * fs), 24, 1.0 / 6.0);
    double ref = 0;
    int cnt = 0;
    for (size_t i = 0; i < c.x.size(); ++i)
        if (c.x[i] >= 500 && c.x[i] <= 2000) { ref += c.y[i]; ++cnt; }
    ref = cnt > 0 ? ref / cnt : 0.0;
    for (auto& v : c.y) v -= ref;
    return c;
}

std::vector<double> resampleCurve (const Curve& c, const std::vector<double>& xs)
{
    std::vector<double> out;
    for (double x : xs)
    {
        size_t i = 0;
        while (i + 1 < c.x.size() && c.x[i + 1] < x) ++i;
        if (i + 1 >= c.x.size()) { out.push_back (c.y.empty() ? kNaN : c.y.back()); continue; }
        const double t = (x - c.x[i]) / (c.x[i + 1] - c.x[i]);
        out.push_back (c.y[i] + std::clamp (t, 0.0, 1.0) * (c.y[i + 1] - c.y[i]));
    }
    return out;
}
} // namespace

// ---------------------------------------------------------------------------------------------
int cmdSweep (const juce::StringArray& a)
{
    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (arg (a, "--out", "sweep_L_R_both.wav"));
    const auto s = makeSweep (kPlayFs);
    const size_t lead = (size_t) (kLeadS * kPlayFs), per = (size_t) std::lround (kPeriodS * kPlayFs);
    const size_t total = lead + 3 * per;
    std::vector<float> L (total, 0.0f), R (total, 0.0f);
    for (size_t i = 0; i < s.size(); ++i)
    {
        L[lead + i] = s[i];                                    // 1: left speaker
        R[lead + per + i] = s[i];                              // 2: right speaker
        L[lead + 2 * per + i] = R[lead + 2 * per + i] = s[i];  // 3: both (mono)
    }
    if (! acoustics::Export::writeWav (file, { L, R }, kPlayFs, 24, false)) { std::printf ("Cannot write %s\n", file.getFullPathName().toRawUTF8()); return 1; }
    std::printf ("Wrote %s (%.0f s, 48 kHz stereo): left sweep, right sweep, both; 8 s each, 20 Hz - 20 kHz, -6 dBFS.\n\n"
                 "To measure a seat:\n"
                 "  1. Put the microphone where your head would be (ear height), pointing up; keep the room quiet\n"
                 "     (AC / fans off) and stay still or leave the room.\n"
                 "  2. Start recording (WAV or FLAC, 44.1/48 kHz; turn OFF noise suppression / auto gain if the app has it),\n"
                 "     then play this file through the speakers at a normal, fairly loud listening level. Do not clip.\n"
                 "  3. Stop a few seconds after the end, then run:\n"
                 "       roomcli measure <recording.wav> --preset \"Bedroom (desk setup)\" --seat 1\n",
                 file.getFullPathName().toRawUTF8(), total / kPlayFs);
    return 0;
}

// ---------------------------------------------------------------------------------------------
int cmdMeasure (const juce::StringArray& a)
{
    if (a.size() < 2 || ! a.contains ("--preset"))
    {
        std::printf ("usage: roomcli measure <recording> --preset <room name|file.room> [--seat N|name] [--out DIR] [--quality q]\n");
        return 1;
    }
    const auto recFile = juce::File::getCurrentWorkingDirectory().getChildFile (a[1]);
    juce::AudioBuffer<float> buf;
    double fs = 0;
    if (! acoustics::Export::readAudio (recFile, buf, fs))
    {
        std::printf ("Cannot read '%s' (use WAV, FLAC, AIFF, OGG or MP3)\n", recFile.getFullPathName().toRawUTF8());
        return 1;
    }
    std::vector<float> rec ((size_t) buf.getNumSamples(), 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
        for (int i = 0; i < buf.getNumSamples(); ++i) rec[(size_t) i] += buf.getSample (c, i) / (float) buf.getNumChannels();
    float clip = 0;
    for (float v : rec) clip = std::max (clip, std::abs (v));
    std::printf ("Recording: %s, %.1f s at %.0f Hz, peak %.1f dBFS%s\n", recFile.getFileName().toRawUTF8(), rec.size() / fs, fs,
                 juce::Decibels::gainToDecibels ((double) clip), clip > 0.99f ? "  ** CLIPPED: measure again at a lower level **" : "");

    // ---- room + seat
    RoomModel room;
    const auto presetArg = arg (a, "--preset", "");
    bool found = false;
    for (auto& n : factoryPresetNames())
        if (presetArg.equalsIgnoreCase (juce::String (n))) { room = makeFactoryPreset (n); found = true; }
    if (! found)
    {
        juce::String err;
        if (! acoustics::RoomJson::load (juce::File::getCurrentWorkingDirectory().getChildFile (presetArg), room, err))
        {
            std::printf ("Cannot load room '%s': %s\n", presetArg.toRawUTF8(), err.toRawUTF8());
            return 1;
        }
    }
    int li = 0;
    const auto seatArg = arg (a, "--seat", "1");
    if (seatArg.containsOnly ("0123456789")) li = juce::jlimit (0, (int) room.listeners.size() - 1, seatArg.getIntValue() - 1);
    else
        for (int i = 0; i < (int) room.listeners.size(); ++i)
            if (juce::String (room.listeners[(size_t) i].name).containsIgnoreCase (seatArg)) { li = i; break; }
    if (room.listeners.empty()) { std::printf ("Room has no listener seats\n"); return 1; }

    // ---- deconvolve: one reference sweep finds all three impulse responses
    const auto sweep = makeSweep (fs);
    const auto h = deconvolve (rec, sweep, fs);
    const int per = (int) std::lround (kPeriodS * fs);
    const int searchEnd = std::min ((int) h.size(), (int) rec.size());
    int iMax = 0;
    for (int i = 0; i < searchEnd; ++i) if (std::abs (h[(size_t) i]) > std::abs (h[(size_t) iMax])) iMax = i;
    auto localPeak = [&] (int centre, int& at)
    {
        const int r = (int) (0.25 * fs);
        double best = 0;
        at = centre;
        for (int i = std::max (0, centre - r); i < std::min (searchEnd, centre + r); ++i)
            if (std::abs (h[(size_t) i]) > best) { best = std::abs (h[(size_t) i]); at = i; }
        return best;
    };
    int bestK = 0;
    double bestSum = -1;
    int peaks[3] = { 0, 0, 0 };
    for (int k = 0; k < 3; ++k)   // the global maximum is sweep k (0, 1 or 2)
    {
        double sum = 0;
        int pos[3];
        bool ok = true;
        for (int j = 0; j < 3; ++j)
        {
            const int c = iMax + (j - k) * per;
            if (c < 0 || c >= searchEnd) { ok = false; break; }
            sum += localPeak (c, pos[j]);
        }
        if (ok && sum > bestSum) { bestSum = sum; bestK = k; std::copy (pos, pos + 3, peaks); }
    }
    if (bestSum <= 0)
    {
        std::printf ("Could not find the three sweeps in the recording (is it the whole file, recorded from before the start?)\n");
        return 1;
    }
    juce::ignoreUnused (bestK);

    const int pre = (int) (0.005 * fs), len = (int) ((kGapS - 0.3) * fs);
    std::vector<std::vector<float>> measured (3);
    for (int j = 0; j < 3; ++j)
    {
        measured[(size_t) j].resize ((size_t) (pre + len));
        for (int i = 0; i < pre + len; ++i)
        {
            const int k = peaks[j] - pre + i;
            measured[(size_t) j][(size_t) i] = k >= 0 && k < (int) h.size() ? (float) h[(size_t) k] : 0.0f;
        }
    }

    // ---- simulate the same seat: left speakers, right speakers, all
    const auto qual = arg (a, "--quality", "normal");
    SimSettings st = room.settings;
    st.rayCount = rayCountFor (qual.equalsIgnoreCase ("high") ? SimQuality::High : qual.equalsIgnoreCase ("draft") ? SimQuality::Draft : SimQuality::Normal);
    std::printf ("Simulating '%s', seat '%s' (%d rays)...\n", room.name.c_str(), room.listeners[(size_t) li].name.c_str(), st.rayCount);
    auto sim = simulateRoom (room, &st);
    IRSynthesizer synth;
    SynthParams sp;
    sp.sampleRate = fs;
    sp.listener = li;
    sp.mode = ReceiverMode::Omni;
    const auto res = synth.synthesize (*sim, room, sp);
    std::vector<std::vector<float>> simulated (3);
    for (int j = 0; j < 3; ++j)
    {
        MixSettings mix;
        for (auto& s : room.speakers)
            mix.speakerGains.push_back (j == 2 ? 1.0 : (s.routing == (j == 0 ? SpeakerRouting::Left : SpeakerRouting::Right) ? 1.0 : 0.0));
        simulated[(size_t) j] = mixAllSpeakers (res, mix)[0];
    }

    // ---- compare
    const auto outDir = juce::File::getCurrentWorkingDirectory().getChildFile (arg (a, "--out", "measurement"));
    outDir.createDirectory();
    juce::String csv = "ir,band_hz,quantity,measured,simulated,snr_db\n";
    std::vector<int> onsets (3);
    for (int j = 0; j < 3; ++j)
    {
        const auto mm = metricsWithNoise (measured[(size_t) j], fs);
        const auto ms = metricsClean (simulated[(size_t) j], fs);
        onsets[(size_t) j] = mm.m.onsetSample;
        acoustics::Export::writeWav (outDir.getChildFile (juce::String ("measured_ir_") + (j == 0 ? "L" : j == 1 ? "R" : "LR") + ".wav"),
                                     { measured[(size_t) j] }, fs, 24, true);
        acoustics::Export::writeWav (outDir.getChildFile (juce::String ("simulated_ir_") + (j == 0 ? "L" : j == 1 ? "R" : "LR") + ".wav"),
                                     { simulated[(size_t) j] }, fs, 24, true);
        std::printf ("\n== %s   (measured | simulated)\n  band   T20            EDT            C50 dB         C80 dB       peak/noise\n", kIrNames[j]);
        for (int b = 0; b < kNumBands; ++b)
        {
            auto pair = [] (double x, double y, int d) { return juce::String (x, d).paddedLeft (' ', 6) + " |" + juce::String (y, d).paddedLeft (' ', 6); };
            std::printf ("  %-5s %s  %s  %s  %s   %5.0f dB\n", kBandLabels[(size_t) b],
                         pair (mm.m.t20[(size_t) b], ms.m.t20[(size_t) b], 2).toRawUTF8(), pair (mm.m.edt[(size_t) b], ms.m.edt[(size_t) b], 2).toRawUTF8(),
                         pair (mm.c50[(size_t) b], ms.c50[(size_t) b], 1).toRawUTF8(), pair (mm.m.c80[(size_t) b], ms.m.c80[(size_t) b], 1).toRawUTF8(),
                         mm.snrDb[(size_t) b]);
            auto row = [&] (const char* q, double x, double y)
            {
                csv << kIrNames[j] << "," << kBandCentres[(size_t) b] << "," << q << "," << (std::isfinite (x) ? juce::String (x, 4) : juce::String())
                    << "," << (std::isfinite (y) ? juce::String (y, 4) : juce::String()) << "," << juce::String (mm.snrDb[(size_t) b], 1) << "\n";
            };
            row ("T20", mm.m.t20[(size_t) b], ms.m.t20[(size_t) b]);
            row ("T30", mm.m.t30[(size_t) b], ms.m.t30[(size_t) b]);
            row ("EDT", mm.m.edt[(size_t) b], ms.m.edt[(size_t) b]);
            row ("C50", mm.c50[(size_t) b], ms.c50[(size_t) b]);
            row ("C80", mm.m.c80[(size_t) b], ms.m.c80[(size_t) b]);
        }
    }
    outDir.getChildFile ("metrics.csv").replaceWithText (csv);

    // direct-sound timing: the right speaker's arrival relative to the left one (playback latency
    // cancels). Arrival = largest peak within 0.15 ms of the onset, parabolic sub-sample estimate.
    auto arrival = [&] (const std::vector<float>& x, int onset)
    {
        int best = onset;
        for (int i = onset; i < std::min ((int) x.size() - 1, onset + (int) std::ceil (0.00015 * fs)); ++i)
            if (std::abs (x[(size_t) i]) > std::abs (x[(size_t) best])) best = i;
        if (best <= 0 || best + 1 >= (int) x.size()) return (double) best;
        const double ym = std::abs (x[(size_t) best - 1]), y0 = std::abs (x[(size_t) best]), yp = std::abs (x[(size_t) best + 1]);
        const double den = ym - 2 * y0 + yp;
        return best + (std::abs (den) > 1e-20 ? 0.5 * (ym - yp) / den : 0.0);
    };
    const double measDt = ((peaks[1] - pre + arrival (measured[1], onsets[1])) - (peaks[0] - pre + arrival (measured[0], onsets[0])) - per) / fs * 1000.0;
    const auto& L = room.listeners[(size_t) li];
    double dL = 0, dR = 0;
    for (auto& s : room.speakers)
    {
        if (s.routing == SpeakerRouting::Left)  dL = length (s.position - L.position);
        if (s.routing == SpeakerRouting::Right) dR = length (s.position - L.position);
    }
    std::printf ("\nDirect sound: right speaker arrives %+.2f ms after the left one (simulated %+.2f ms = %.0f mm path difference)\n",
                 measDt, (dR - dL) / kSpeedOfSound * 1000.0, (dR - dL) * 1000.0);

    // early part (first 60 ms) and frequency response shape, for plotting
    std::vector<double> t;
    for (double x = -2.0; x <= 60.0; x += 0.1) t.push_back (x);
    std::vector<std::vector<double>> ec { t };
    juce::StringArray eh { "time_ms" };
    std::vector<double> freqs;
    for (double f = 20; f <= 20000; f *= std::pow (2.0, 1.0 / 24.0)) freqs.push_back (f);
    std::vector<std::vector<double>> rc { freqs };
    juce::StringArray rh { "freq_hz" };
    for (int j = 0; j < 3; ++j)
    {
        const char* tag = j == 0 ? "L" : j == 1 ? "R" : "LR";
        const auto sm = computeMetrics (simulated[(size_t) j], fs);
        ec.push_back (resampleCurve (earlyEnvelope (measured[(size_t) j], fs, onsets[(size_t) j]), t));
        ec.push_back (resampleCurve (earlyEnvelope (simulated[(size_t) j], fs, sm.onsetSample), t));
        eh.add (juce::String ("measured_") + tag + "_db"); eh.add (juce::String ("simulated_") + tag + "_db");
        // response of the first 300 ms (steady-state-like), normalised to 0.5-2 kHz
        auto cut = [&] (const std::vector<float>& x, int onset)
        {
            std::vector<float> y (x.begin() + std::max (0, onset - (int) (0.002 * fs)),
                                  x.begin() + std::min ((int) x.size(), onset + (int) (0.3 * fs)));
            return y;
        };
        rc.push_back (resampleCurve (responseNormalised (cut (measured[(size_t) j], onsets[(size_t) j]), fs), freqs));
        rc.push_back (resampleCurve (responseNormalised (cut (simulated[(size_t) j], sm.onsetSample), fs), freqs));
        rh.add (juce::String ("measured_") + tag + "_db"); rh.add (juce::String ("simulated_") + tag + "_db");
    }
    acoustics::Export::writeCsv (outDir.getChildFile ("early_envelope.csv"), eh, ec);
    acoustics::Export::writeCsv (outDir.getChildFile ("response.csv"), rh, rc);
    outDir.getChildFile ("info.txt").replaceWithText (
        "room=" + juce::String (room.name) + "\nseat=" + juce::String (L.name) + "\nrecording=" + recFile.getFileName()
        + "\nsample_rate=" + juce::String (fs) + "\nright_minus_left_ms_measured=" + juce::String (measDt, 3)
        + "\nright_minus_left_ms_simulated=" + juce::String ((dR - dL) / kSpeedOfSound * 1000.0, 3) + "\n");
    std::printf ("Wrote measured/simulated IRs, metrics.csv, early_envelope.csv, response.csv to %s\n"
                 "(The response includes your microphone: trust its shape only roughly, and only above ~100 Hz for a phone.)\n",
                 outDir.getFullPathName().toRawUTF8());
    return 0;
}
} // namespace measure
