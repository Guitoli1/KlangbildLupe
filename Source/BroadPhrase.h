#pragma once

// Eingebaute Gitarrenphrase für die Suche: tiefe und hohe Akkorde, Dämpfer und Einzeltöne über das ganze Griffbrett,
// im mittleren Klang einer E-Gitarre direkt am Kabel. Eine kurze eigene Phrase deckt nur ein paar Töne ab; zusammen
// mit dieser hier hört man einem Amp an, wie er im Ganzen klingt.

#include "MicSeries.h"
#include "SoundPrint.h"

namespace lupe
{
inline std::vector<float> rawBroadPhrase (double sr)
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

// Mittlerer Frequenzgang von 65 trocken aufgenommenen Gitarrenphrasen (Leistung je 1/6 Oktave)
inline const irtools::Curve& typicalGuitar()
{
    static const irtools::Curve c { {
            -27.9f, -26.6f, -25.4f, -24.3f, -23.2f, -22.1f, -21.1f, -20.1f, -19.2f, -17.4f, -16.5f, -15.7f, -14.1f, -13.4f, -11.9f, -11.2f,
            -9.9f, -8.6f, -7.4f, -6.3f, -5.2f, -4.1f, -3.1f, -2.1f, -0.7f, 0.2f, 1.5f, 2.7f, 3.9f, 6.2f, 6.4f, 6.6f,
            6.9f, 7.2f, 7.6f, 8.0f, 8.5f, 9.0f, 9.4f, 9.9f, 10.2f, 10.5f, 10.5f, 10.4f, 10.2f, 10.0f, 9.8f, 9.8f,
            9.9f, 10.1f, 10.4f, 10.9f, 11.5f, 12.2f, 12.8f, 13.1f, 13.0f, 12.7f, 12.6f, 12.3f, 11.9f, 11.4f, 10.7f, 10.1f,
            9.8f, 9.4f, 9.2f, 9.1f, 9.0f, 9.1f, 9.1f, 9.0f, 8.4f, 7.7f, 7.4f, 6.9f, 6.3f, 5.4f, 4.4f, 3.6f,
            2.9f, 2.6f, 2.1f, 1.5f, 0.9f, 0.4f, -0.2f, -0.7f, -1.4f, -2.1f, -2.6f, -3.0f, -3.5f, -4.1f, -4.7f, -5.1f,
            -5.5f, -5.9f, -6.2f, -6.5f, -6.9f, -7.2f, -7.7f, -8.2f, -8.7f, -9.1f, -9.5f, -9.9f, -10.4f, -11.1f, -11.6f, -12.2f,
            -12.8f, -13.5f, -14.2f, -14.9f, -15.5f, -16.0f, -16.4f, -16.8f, -17.1f, -17.4f, -17.6f, -17.8f, -18.1f, -18.5f, -19.1f, -19.8f,
            -20.5f, -21.2f, -22.1f, -23.2f, -24.4f, -25.4f, -26.3f, -27.1f, -28.0f, -29.0f, -29.9f, -30.9f, -31.7f, -32.5f, -33.4f, -34.3f,
            -35.1f, -35.8f, -36.4f, -36.9f, -37.5f, -37.9f, -38.2f, -38.4f, -38.8f, -39.0f, -39.3f, -39.5f, -39.7f, -39.9f, -40.0f, -40.1f
    } };
    return c;
}

// Fertig entzerrt, 48 kHz, gespielte Stellen bei level dBFS
inline std::vector<float> broadPhrase (float level)
{
    static const std::vector<float> ready = []
    {
        auto x = rawBroadPhrase (rate);
        const auto have = makePrint (x.data(), (int) x.size()).shape();
        const juce::dsp::FFT fft (mic::order);
        std::vector<float> l ((size_t) mic::fftSize);
        irtools::Curve d {};
        for (size_t i = 0; i < d.size(); ++i) d[i] = juce::jlimit (-45.0f, 30.0f, typicalGuitar()[i] - have[i]);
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
    }();
    auto y = ready;
    const float g = juce::Decibels::decibelsToGain (level - makePrint (y.data(), (int) y.size()).activeDb);
    for (float& v : y) v *= g;
    return y;
}
} // namespace lupe
