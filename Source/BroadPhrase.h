#pragma once

// Eingebaute Gitarrenphrase für die Suche: tiefe und hohe Akkorde, Dämpfer und Einzeltöne über das ganze Griffbrett,
// im mittleren Klang einer E-Gitarre direkt am Kabel. Eine kurze eigene Phrase deckt nur ein paar Töne ab; zusammen
// mit dieser hier hört man einem Amp an, wie er im Ganzen klingt. Für Bass gibt es eine eigene Phrase.

#include "MicSeries.h"
#include "SoundPrint.h"

namespace lupe
{
inline std::vector<float> rawBroadPhrase (double sr, Instrument what)
{
    std::vector<float> b ((size_t) (6.0 * sr), 0.0f);
    juce::Random rnd (21);
    auto pluck = [&] (double at, double f, double len, float amp, double damp = 0.4985)
    {
        std::vector<float> d ((size_t) juce::jmax (2, (int) std::round (sr / f)));
        for (auto& v : d) v = rnd.nextFloat() * 2.0f - 1.0f;
        float prev = 0; size_t j = 0;
        const int start = (int) (at * sr), n = juce::jmin ((int) (len * sr), (int) b.size() - start);
        for (int i = 0; i < n; ++i)
        {
            const float c = d[j]; d[j] = (float) damp * (c + prev); prev = c;
            if (++j >= d.size()) j = 0;
            b[(size_t) (start + i)] += amp * c * juce::jmin (1.0f, (float) (n - i) / 400.0f);
        }
    };
    if (what == bass)
    {
        // Finger-Bass: tiefe Grundtöne, Oktaven, ein Lauf bis in die hohe Lage und ein paar kurze Töne
        const double groove[] = { 41.2, 41.2, 82.4, 61.7, 55.0, 55.0, 110.0, 82.4, 49.0, 98.0, 73.4, 36.7 };
        for (int k = 0; k < 12; ++k) pluck (0.02 + 0.27 * k, groove[k], k % 4 == 1 ? 0.13 : 0.26, 0.9f, 0.4992);
        const double run[] = { 65.4, 82.4, 98.0, 110.0, 123.5, 146.8, 164.8, 196.0, 220.0, 261.6, 196.0, 146.8, 98.0 };
        for (int k = 0; k < 13; ++k) pluck (3.28 + 0.2 * k, run[k], 0.19, 0.85f, 0.499);
        return b;
    }
    auto chord = [&] (double at, std::initializer_list<double> notes, double len, float amp, double damp = 0.4985) { int k = 0; for (double f : notes) pluck (at + 0.009 * k++, f, len, amp, damp); };
    chord (0.02, { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }, 0.95, 0.42f);                                   // E-Dur
    chord (0.98, { 82.4, 123.5, 164.8 }, 0.17, 0.6f, 0.488); chord (1.16, { 82.4, 123.5, 164.8 }, 0.17, 0.6f, 0.488);     // gedämpft
    chord (1.34, { 98.0, 146.8, 196.0 }, 0.34, 0.55f);
    chord (1.70, { 110.0, 164.8, 220.0, 277.2, 329.6 }, 0.75, 0.42f);                                          // A-Dur
    chord (2.46, { 146.8, 220.0, 293.7, 370.0 }, 0.55, 0.45f);                                                 // D-Dur
    chord (3.02, { 196.0, 246.9, 293.7, 392.0 }, 0.45, 0.45f);
    const double run[] = { 164.8, 196.0, 220.0, 246.9, 293.7, 329.6, 392.0, 440.0, 523.3, 587.3, 659.3, 784.0, 659.3, 523.3 };
    for (int k = 0; k < 14; ++k) pluck (3.50 + 0.175 * k, run[k], k == 13 ? 0.22 : 0.26, 0.95f);
    return b;
}

// Mittlerer Frequenzgang von 66 trocken aufgenommenen Gitarrenphrasen (Leistung je 1/6 Oktave)
inline const irtools::Curve& typicalGuitar()
{
    static const irtools::Curve c { {
            -41.5f, -40.4f, -39.3f, -38.1f, -37.0f, -35.9f, -34.8f, -33.6f, -32.5f, -31.4f, -30.2f, -29.1f, -28.0f, -26.9f, -25.7f, -24.6f,
            -23.5f, -22.3f, -21.2f, -20.1f, -19.0f, -17.8f, -16.7f, -15.6f, -14.5f, -13.3f, -12.2f, -11.1f, -9.9f, -8.8f, -7.2f, -5.7f,
            -4.3f, -3.0f, -1.7f, -0.5f, 0.6f, 1.5f, 2.3f, 3.0f, 3.4f, 3.7f, 3.8f, 3.7f, 3.6f, 3.6f, 3.7f, 3.8f,
            4.1f, 4.6f, 5.3f, 6.2f, 7.4f, 8.5f, 9.4f, 10.0f, 10.2f, 10.2f, 10.3f, 10.3f, 10.1f, 9.5f, 8.8f, 8.2f,
            7.8f, 7.6f, 7.7f, 7.8f, 8.0f, 8.2f, 8.6f, 8.8f, 8.4f, 8.1f, 8.1f, 7.8f, 7.3f, 6.5f, 5.8f, 5.1f,
            4.5f, 4.3f, 4.0f, 3.5f, 3.2f, 2.7f, 2.2f, 1.8f, 1.2f, 0.6f, 0.4f, 0.0f, -0.4f, -0.9f, -1.3f, -1.6f,
            -1.9f, -2.2f, -2.6f, -2.7f, -2.9f, -3.3f, -3.7f, -4.3f, -4.7f, -5.2f, -5.5f, -6.1f, -6.9f, -7.7f, -8.2f, -8.8f,
            -9.3f, -10.1f, -11.0f, -11.8f, -12.6f, -13.4f, -14.1f, -14.9f, -15.6f, -16.3f, -16.8f, -17.1f, -17.6f, -18.1f, -18.7f, -19.3f,
            -20.1f, -21.0f, -22.0f, -23.2f, -24.6f, -25.6f, -26.5f, -27.3f, -28.3f, -29.5f, -30.5f, -31.3f, -32.0f, -32.8f, -33.8f, -34.9f,
            -36.0f, -36.9f, -37.3f, -37.9f, -38.8f, -39.5f, -40.1f, -40.7f, -41.4f, -42.0f, -42.8f, -43.6f, -44.3f, -44.9f, -45.3f, -45.8f
    } };
    return c;
}

// Dasselbe von 33 Bassphrasen
inline const irtools::Curve& typicalBass()
{
    static const irtools::Curve c { {
            -5.2f, -4.0f, -2.9f, -1.8f, -0.6f, 0.5f, 1.6f, 2.7f, 3.9f, 5.0f, 6.1f, 7.3f, 8.4f, 9.5f, 10.6f, 11.5f,
            12.2f, 12.8f, 13.4f, 14.0f, 14.6f, 15.1f, 15.6f, 16.0f, 16.4f, 16.7f, 17.0f, 17.3f, 17.5f, 17.7f, 18.0f, 18.2f,
            18.5f, 18.7f, 19.0f, 19.4f, 19.7f, 20.0f, 20.3f, 20.4f, 20.5f, 20.5f, 20.3f, 20.2f, 20.0f, 19.7f, 19.6f, 19.4f,
            19.4f, 19.4f, 19.4f, 19.5f, 19.5f, 19.5f, 19.3f, 19.0f, 18.6f, 18.2f, 17.7f, 17.2f, 16.6f, 15.9f, 15.1f, 14.5f,
            14.0f, 13.5f, 12.7f, 11.9f, 11.1f, 10.4f, 9.4f, 8.4f, 7.3f, 6.3f, 5.3f, 4.3f, 3.1f, 1.7f, 0.3f, -0.9f,
            -2.0f, -3.0f, -4.2f, -5.1f, -5.9f, -6.5f, -6.9f, -7.3f, -7.6f, -8.0f, -8.5f, -8.9f, -9.2f, -9.5f, -9.7f, -10.0f,
            -10.2f, -10.2f, -10.3f, -10.3f, -10.6f, -11.2f, -11.9f, -12.6f, -13.2f, -13.4f, -13.7f, -13.9f, -14.2f, -14.8f, -15.4f, -15.9f,
            -16.2f, -16.6f, -17.5f, -18.5f, -19.0f, -19.1f, -18.9f, -18.5f, -18.4f, -18.2f, -18.1f, -18.0f, -18.2f, -18.8f, -19.7f, -20.6f,
            -21.1f, -21.5f, -22.0f, -22.8f, -23.6f, -24.1f, -24.8f, -25.4f, -26.1f, -26.8f, -27.7f, -28.6f, -29.4f, -30.0f, -30.5f, -30.8f,
            -31.1f, -31.4f, -31.8f, -32.1f, -32.4f, -32.4f, -32.4f, -32.3f, -32.3f, -32.2f, -32.2f, -32.2f, -32.1f, -32.0f, -32.0f, -32.0f
    } };
    return c;
}

// Fertig entzerrt, 48 kHz, gespielte Stellen bei level dBFS
inline std::vector<float> broadPhrase (float level, Instrument what = guitar)
{
    const auto make = [] (Instrument w)
    {
        auto x = rawBroadPhrase (rate, w);
        const auto& typical = w == bass ? typicalBass() : typicalGuitar();
        const auto have = makePrint (x.data(), (int) x.size(), w).shape();
        const juce::dsp::FFT fft (mic::order);
        std::vector<float> l ((size_t) mic::fftSize);
        irtools::Curve d {};
        for (size_t i = 0; i < d.size(); ++i) d[i] = juce::jlimit (-45.0f, 30.0f, typical[i] - have[i]);
        for (int i = 0; i < mic::fftSize; ++i)
        {
            const double f = juce::jmax (1.0, (double) juce::jmin (i, mic::fftSize - i) * rate / mic::fftSize);
            const double p = juce::jlimit (0.0, (double) irtools::numPoints - 1.001, std::log (f / 20.0) / std::log (1000.0) * (irtools::numPoints - 1));
            const size_t k = (size_t) p;
            l[(size_t) i] = (d[k] + (float) (p - (double) k) * (d[k + 1] - d[k])) * 0.115129f;
        }
        const auto ir = mic::fromLogSpectrum (l, fft);
        std::vector<float> y (x.size(), 0.0f);
        for (size_t i = 0; i < y.size(); ++i)
        {
            float s = 0;
            const size_t n = juce::jmin (i + 1, ir.size());
            for (size_t k = 0; k < n; ++k) s += ir[k] * x[i - k];
            y[i] = s;
        }
        return y;
    };
    static const auto forGuitar = make (guitar), forBass = make (bass);
    auto y = what == bass ? forBass : forGuitar;
    const float g = juce::Decibels::decibelsToGain (level - makePrint (y.data(), (int) y.size(), what).activeDb);
    for (float& v : y) v *= g;
    return y;
}
} // namespace lupe
