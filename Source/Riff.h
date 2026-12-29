#pragma once

// Das nachgespielte Riff: aufnehmen und prüfen, ob es dieselben Töne enthält wie das Vorbild.
// Sind es dieselben, darf direkt verglichen werden: Was dann noch anders klingt, liegt an Gitarre, Amp und Box.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "SoundPrint.h"

namespace lupe
{
// Welche Tonhöhen kommen vor? Feines Muster in Vierteltönen von 110 Hz bis 2,2 kHz, vom groben Klang befreit.
// Amp und Box ändern daran wenig, andere Noten viel.
using Notes = std::vector<float>;
inline Notes makeNotes (const float* x, int len)                     // mono, 48 kHz
{
    constexpr int order = 14, N = 1 << order, hop = 4096, count = 104;
    if (len < N + hop) return {};
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> win ((size_t) N, juce::dsp::WindowingFunction<float>::hann, false);
    std::vector<std::vector<std::pair<int, float>>> bins ((size_t) count);
    for (int i = 0; i < count; ++i)
    {
        const double c = 110.0 * std::pow (2.0, i / 24.0), bin = rate / N;
        auto& b = bins[(size_t) i];
        float sum = 0;
        for (int k = (int) (c * 0.97 / bin); k <= (int) (c * 1.03 / bin) + 1; ++k)
            if (const float w = 1.0f - (float) (std::abs (1200.0 * std::log2 (juce::jmax (1.0, k * bin) / c)) / 40.0); w > 0) { b.push_back ({ k, w }); sum += w; }
        if (b.empty()) { b.push_back ({ juce::roundToInt (c / bin), 1.0f }); sum = 1; }
        for (auto& p : b) p.second /= sum;
    }
    std::vector<std::vector<float>> frames;
    std::vector<double> energy;
    std::vector<float> d ((size_t) N * 2);
    double all = 0, top = 0;
    for (int at = 0; at + N <= len; at += hop)
    {
        std::copy_n (x + at, N, d.begin());
        win.multiplyWithWindowingTable (d.data(), (size_t) N);
        fft.performFrequencyOnlyForwardTransform (d.data(), true);
        double e = 0;
        for (int k = 0; k <= N / 2; ++k) { d[(size_t) k] *= d[(size_t) k]; e += d[(size_t) k]; }
        std::vector<float> f ((size_t) count);
        for (size_t i = 0; i < f.size(); ++i) for (auto& [k, w] : bins[i]) f[i] += w * d[(size_t) k];
        frames.push_back (std::move (f)); energy.push_back (e); all += e; top = juce::jmax (top, e);
    }
    const double floor = 1.0e-9 * all / ((double) frames.size() * (N / 2 + 1)) + 1.0e-30;
    Notes r ((size_t) count, 0.0f);
    std::vector<float> l ((size_t) count);
    for (size_t n = 0; n < frames.size(); ++n)
    {
        if (energy[n] < top * 1.0e-3) continue;
        for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (10.0 * std::log10 (frames[n][i] + floor));
        for (int i = 0; i < count; ++i)
        {
            float s = 0;
            for (int k = -12; k <= 12; ++k) s += l[(size_t) juce::jlimit (0, count - 1, i + k)];
            r[(size_t) i] += l[(size_t) i] - s / 25.0f;
        }
    }
    float m = 0, e = 0;
    for (float v : r) m += v / (float) count;
    for (float& v : r) { v -= m; e += v * v; }
    if (e < 1.0e-9f) return {};
    for (float& v : r) v /= std::sqrt (e);
    return r;
}
inline float sameNotes (const Notes& a, const Notes& b)              // −1 … 1; andere Töne liegen um 0, dieselben meist über 0,45
{
    if (a.size() != b.size()) return 0;
    float s = 0;
    for (size_t i = 0; i < a.size(); ++i) s += a[i] * b[i];
    return s;
}

// Nimmt auf, sobald gespielt wird, und hört nach einer Pause von selbst auf
class Take
{
public:
    enum State { idle = 0, waiting, recording, finished };
    static constexpr double maxSeconds = 20.0, minSeconds = 2.0, pause = 2.0;
    void arm (double sampleRate)                                     // Message-Thread
    {
        std::vector<float> fresh ((size_t) (maxSeconds * sampleRate));
        const juce::SpinLock::ScopedLockType sl (lock);
        buffer.swap (fresh); sr = sampleRate; filled = 0; quiet = 0;
        state = waiting;
    }
    void stop() { const juce::SpinLock::ScopedLockType sl (lock); if (state == recording && filled > minSeconds * sr) state = finished; else state = idle; }
    void cancel() { const juce::SpinLock::ScopedLockType sl (lock); state = idle; }
    State get() const { return (State) state.load(); }
    double seconds() const { return (double) filled.load() / sr; }
    void feed (const float* l, const float* r, int n)                // Audio-Thread
    {
        if (state != waiting && state != recording) return;
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (! sl.isLocked()) return;
        const auto a = juce::FloatVectorOperations::findMinAndMax (l, n);
        const float top = juce::jmax (-a.getStart(), a.getEnd());
        if (state == waiting) { if (top < 0.01f) return; state = recording; loudest = top; }
        loudest = juce::jmax (loudest, top);
        size_t f = (size_t) filled.load();
        for (int i = 0; i < n && f < buffer.size(); ++i) buffer[f++] = 0.5f * (l[i] + r[i]);
        filled = (int) f;
        quiet = top < juce::jmax (0.002f, loudest * 0.02f) ? quiet + n : 0;
        if (f >= buffer.size()) state = finished;
        else if (quiet > pause * sr) state = (double) f > (minSeconds + pause) * sr ? finished : waiting;
        if (state == waiting) filled = 0;                            // nur kurz geklimpert
    }
    std::vector<float> take (double& sampleRate)                     // Message-Thread, wenn finished
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        std::vector<float> r;
        if (state != finished) return r;
        r.assign (buffer.begin(), buffer.begin() + juce::jmax (0, filled.load() - juce::jmax (0, quiet - (int) (0.2 * sr))));
        sampleRate = sr; state = idle; buffer.clear(); filled = 0;
        return r;
    }
private:
    juce::SpinLock lock;
    std::vector<float> buffer;
    std::atomic<int> filled { 0 }, state { idle };
    int quiet = 0;
    float loudest = 0;
    double sr = 48000;
};
} // namespace lupe
