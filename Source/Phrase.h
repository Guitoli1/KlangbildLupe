#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Hörprobe: merkt sich die zuletzt gespielten Takte; als Ersatz gibt es eine eingebaute Testgitarre
namespace live
{
// Merkt sich die letzten Sekunden, in denen wirklich gespielt wurde (Pausen zählen nicht)
class PhraseRecorder
{
public:
    static constexpr double keepSeconds = 8.0, needSeconds = 4.0;
    void prepare (double sampleRate);
    void feed (const float* l, const float* r, int n);               // Audio-Thread
    juce::AudioBuffer<float> latest() const;                         // Message-Thread; leer = noch zu wenig gespielt
    float level (float fallback) const                               // Effektivwert des Gespielten in dBFS
    {
        const auto b = latest();
        return b.getNumSamples() > 0 ? juce::Decibels::gainToDecibels (b.getRMSLevel (0, 0, b.getNumSamples()), -100.0f) : fallback;
    }
private:
    mutable juce::SpinLock lock;
    std::vector<float> ring;
    size_t pos = 0, filled = 0;
    int hang = 0;
    double sr = 48000;
};

inline void PhraseRecorder::prepare (double sampleRate)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if (juce::approximatelyEqual (sr, sampleRate) && ! ring.empty()) return;      // Gespieltes über einen Neustart behalten
    sr = sampleRate; ring.assign ((size_t) (keepSeconds * sr), 0.0f); pos = filled = 0; hang = 0;
}

inline void PhraseRecorder::feed (const float* l, const float* r, int n)
{
    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked() || ring.empty()) return;
    const auto a = juce::FloatVectorOperations::findMinAndMax (l, n);
    if (juce::jmax (-a.getStart(), a.getEnd()) > 0.002f) hang = (int) (0.4 * sr);
    if (hang <= 0) return;
    hang -= n;
    for (int i = 0; i < n; ++i)
    {
        ring[pos] = 0.5f * (l[i] + r[i]);
        if (++pos >= ring.size()) pos = 0;
    }
    filled = juce::jmin (ring.size(), filled + (size_t) n);
}

inline juce::AudioBuffer<float> PhraseRecorder::latest() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if ((double) filled < needSeconds * sr) return {};
    juce::AudioBuffer<float> b (1, (int) filled);
    for (size_t i = 0; i < filled; ++i) b.setSample (0, (int) i, ring[(pos + ring.size() - filled + i) % ring.size()]);
    return b;
}

// Gezupfte Saiten (Karplus-Strong): zwei Akkorde und eine Melodie, Spitze −12 dBFS
inline juce::AudioBuffer<float> testGuitar (double sr)
{
    juce::AudioBuffer<float> b (1, (int) (6.0 * sr)); b.clear();
    juce::Random rnd (7);
    auto pluck = [&] (double at, double f, double len, float amp)
    {
        std::vector<float> d ((size_t) juce::jmax (2, (int) std::round (sr / f)));
        for (auto& v : d) v = rnd.nextFloat() * 2.0f - 1.0f;
        float prev = 0; size_t j = 0;
        const int start = (int) (at * sr), n = juce::jmin ((int) (len * sr), b.getNumSamples() - start);
        for (int i = 0; i < n; ++i)
        {
            const float c = d[j]; d[j] = 0.4985f * (c + prev); prev = c;
            if (++j >= d.size()) j = 0;
            b.addSample (0, start + i, amp * c * juce::jmin (1.0f, (float) (n - i) / 400.0f));
        }
    };
    const double chordA[] = { 110.0, 164.8, 220.0, 261.6, 329.6 }, chordD[] = { 146.8, 220.0, 293.7, 349.2 };
    int k = 0;
    for (double f : chordA) { pluck (0.02 + 0.012 * k, f, 1.4, 0.5f); pluck (0.76 + 0.010 * k++, f, 0.7, 0.45f); }
    k = 0;
    for (double f : chordD) { pluck (1.50 + 0.012 * k, f, 1.4, 0.5f); pluck (2.24 + 0.010 * k++, f, 0.7, 0.45f); }
    const double tune[] = { 440.0, 523.3, 587.3, 659.3, 587.3, 523.3, 440.0, 392.0, 440.0 };
    for (k = 0; k < 9; ++k) pluck (3.0 + 0.33 * k, tune[k], k == 8 ? 0.36 : 0.45, 0.8f);
    b.applyGain (0.25f / juce::jmax (1.0e-6f, b.getMagnitude (0, b.getNumSamples())));
    return b;
}
} // namespace live
