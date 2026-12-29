#pragma once

// Hört Chorus, Phaser und Tremolo aus einer fertigen Aufnahme heraus.
// Tremolo: Alle Frequenzen werden im selben Takt lauter und leiser, auch mitten im Ton.
// Phaser: Kerben wandern durch das Spektrum, benachbarte Bänder schwanken deshalb kurz nacheinander.
// Chorus: Eine um wenige Millisekunden verzögerte, langsam schwankende Kopie, im Cepstrum eine wandernde Spitze.
// Welcher Effekt es ist und wie stark, entscheiden angelernte Bäume.

#include <juce_dsp/juce_dsp.h>
#include <complex>
#include "ModFx.h"
#include "SoundPrint.h"
#include "Sweep.h"

namespace mod
{
constexpr int numTraits = 74, firstSweepTrait = 64;
constexpr float clearContrast = 3.5f;                                // ab hier ist das gemessene Tempo verlässlich
struct Heard
{
    bool ok = false;
    float tremoloHz = 0, phaserHz = 0, chorusHz = 0;                 // stärkste Kandidaten
    std::array<float, numTraits> traits {};
};

// Was daraus folgt: das Urteil der Bäume über den ganzen Ausschnitt (ModEar.cpp)
struct Effects
{
    int kind = none;
    float rate = 1, strength = 0;
    float sure = 0;                                                  // Zuversicht der stärksten Vermutung
};
Effects hear (const float* x, int len);                              // mono, 48 kHz

inline Heard listen (const float* x, int len)                        // mono, 48 kHz
{
    Heard r;
    if (len < 2 * 48000) return r;
    using C = std::complex<float>;
    std::vector<float> t;
    std::vector<float> z ((size_t) len / 2);                         // auf 24 kHz
    for (size_t i = 0; i < z.size(); ++i) z[i] = 0.25f * (i > 0 ? x[2 * i - 1] : 0.0f) + 0.5f * x[2 * i] + 0.25f * x[2 * i + 1];
    auto median = [] (std::vector<float> v) { return lupe::percentile (std::move (v), 0.5); };

    // Pegel in Viertel-Oktaven, 100 Mal je Sekunde
    constexpr int order = 10, N = 1 << order, hop = 240, K = 26;
    juce::dsp::FFT fft (order);
    juce::dsp::WindowingFunction<float> win ((size_t) N, juce::dsp::WindowingFunction<float>::hann, false);
    const int frames = ((int) z.size() - N) / hop + 1;
    std::vector<std::vector<float>> L ((size_t) K, std::vector<float> ((size_t) frames));
    std::vector<float> d ((size_t) N * 2);
    for (int f = 0; f < frames; ++f)
    {
        std::copy_n (z.begin() + f * hop, N, d.begin());
        win.multiplyWithWindowingTable (d.data(), (size_t) N);
        fft.performFrequencyOnlyForwardTransform (d.data(), true);
        for (int k = 0; k < K; ++k)
        {
            const double c = 120.0 * std::pow (2.0, k / 4.0), h = std::pow (2.0, 0.125), bin = 24000.0 / N;
            const int a = juce::jmax (1, (int) (c / h / bin)), b = juce::jlimit (a + 1, N / 2, (int) std::ceil (c * h / bin));
            float e = 0;
            for (int i = a; i < b; ++i) e += d[(size_t) i] * d[(size_t) i];
            L[(size_t) k][(size_t) f] = 10.0f * std::log10 (e / (float) (b - a) + 1.0e-10f);
        }
    }
    std::vector<float> G ((size_t) frames, 0.0f);                    // gemeinsame Bewegung aller Bänder
    for (auto& l : L)
    {
        const float top = lupe::percentile (l, 0.95);
        for (float& v : l) v = juce::jlimit (-36.0f, 6.0f, v - top);
        for (size_t f = 0; f < l.size(); ++f) G[f] += l[f] / (float) K;
    }

    // Modulationsspektren
    constexpr int mo = 12, M = 1 << mo;                              // 0,024 Hz je Schritt
    juce::dsp::FFT mf (mo);
    const int n = juce::jmin (M, frames);
    auto spectrum = [&] (const std::vector<float>& v)
    {
        double mean = 0; for (int i = 0; i < n; ++i) mean += v[(size_t) i] / n;
        std::vector<C> in ((size_t) M), out ((size_t) M);
        for (int i = 0; i < n; ++i) in[(size_t) i] = (v[(size_t) i] - (float) mean) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n)) * 2.0f / (float) n;
        mf.perform (in.data(), out.data(), false);
        out.resize ((size_t) M / 2);
        return out;
    };
    auto idx = [] (double hz) { return (int) std::lround (hz * M / 100.0); };
    const auto SG = spectrum (G);
    std::vector<std::vector<C>> S, SD;
    for (auto& l : L)
    {
        S.push_back (spectrum (l));
        auto v = l; for (size_t f = 0; f < v.size(); ++f) v[f] -= G[f];
        SD.push_back (spectrum (v));
    }
    auto amp = [&] (const std::vector<C>& s, double hz) { float a = 0; for (int i = juce::jmax (0, idx (hz) - 3); i <= juce::jmin (M / 2 - 1, idx (hz) + 3); ++i) a = juce::jmax (a, std::abs (s[(size_t) i])); return a; };

    // Tremolo: Spitze im gemeinsamen Pegel, 1,8 … 12 Hz
    {
        std::vector<float> all;
        float best = 0; int at = idx (4.0);
        for (int i = idx (1.8); i < idx (12.5); ++i)
        {
            const float a = std::abs (SG[(size_t) i]) * (float) std::sqrt (i * 100.0 / M);    // Musik schwankt langsam stärker
            all.push_back (a);
            if (a > best) { best = a; at = i; }
        }
        const double hz = at * 100.0 / M;
        r.tremoloHz = (float) hz;
        const float a1 = amp (SG, hz), a2 = amp (SG, 2 * hz), a3 = amp (SG, 3 * hz), half = amp (SG, hz / 2), floor = juce::jmax (1.0e-4f, median (all));
        C sum = 0; float energy = 1.0e-9f;
        for (auto& s : S) { sum += s[(size_t) at]; energy += std::norm (s[(size_t) at]); }
        // Wie breit ist die Spitze? Ein Tremolo läuft gleichmäßig wie ein Uhrwerk
        float around = 1.0e-9f, inner = 0;
        for (int i = juce::jmax (1, at - 24); i <= juce::jmin (M / 2 - 1, at + 24); ++i) { const float e = std::norm (SG[(size_t) i]); around += e; if (std::abs (i - at) <= 8) inner += e; }
        for (float v : { (float) hz, best / floor, a1, a2 / a1, a3 / a1, half / a1, std::norm (sum) / (energy * (float) K), inner / around }) t.push_back (v);
        // Steigt der Pegel auch außerhalb der Anschläge? Von selbst klingt eine Saite nur aus
        std::vector<float> steps;
        for (size_t f = 3; f < G.size(); ++f) steps.push_back (G[f] - G[f - 3]);
        int up = 0, upMore = 0, down = 0;
        for (float v : steps) { up += v > 0.4f && v < 4.0f; upMore += v >= 4.0f; down += v < -0.4f; }
        for (int v : { up, upMore, down }) t.push_back ((float) v / (float) steps.size());
        for (double p : { 0.1, 0.5, 0.9, 0.97 }) t.push_back (lupe::percentile (steps, p));
        t.push_back (std::sqrt (energy / (float) K));
    }
    // Phaser (und Chorus): Bänder schwanken im selben Takt, aber versetzt. 0,1 … 8 Hz
    {
        std::vector<float> score, power;
        float best = 0; int at = idx (1.0);
        for (int i = idx (0.12); i < idx (8.5); ++i)
        {
            C c1 = 0, c2 = 0; float e = 1.0e-9f;
            for (int k = 0; k + 2 < K; ++k)
            {
                const auto a = SD[(size_t) k][(size_t) i];
                c1 += a * std::conj (SD[(size_t) k + 1][(size_t) i]); c2 += a * std::conj (SD[(size_t) k + 2][(size_t) i]);
                e += std::norm (a);
            }
            const float s = (std::abs (c1) + 0.5f * std::abs (c2)) / std::sqrt (e) * (float) std::sqrt (std::sqrt (i * 100.0 / M));
            score.push_back (s); power.push_back (e);
            if (s > best) { best = s; at = i; }
        }
        const double hz = at * 100.0 / M;
        C c1 = 0, c2 = 0, c4 = 0; float e = 1.0e-9f, low = 0, mid = 0, high = 0;
        for (int k = 0; k < K; ++k)
        {
            const auto a = SD[(size_t) k][(size_t) at];
            const float p = std::norm (a);
            e += p; (k < 9 ? low : k < 18 ? mid : high) += p;
            if (k + 1 < K) c1 += a * std::conj (SD[(size_t) k + 1][(size_t) at]);
            if (k + 2 < K) c2 += a * std::conj (SD[(size_t) k + 2][(size_t) at]);
            if (k + 4 < K) c4 += a * std::conj (SD[(size_t) k + 4][(size_t) at]);
        }
        float e2 = 0, e3 = 0;
        for (auto& s : SD) { const float a = amp (s, 2 * hz), b = amp (s, 3 * hz); e2 += a * a; e3 += b * b; }
        for (float v : { (float) hz, best / juce::jmax (1.0e-5f, median (score)), std::sqrt (e / (float) K), std::abs (c1) / e, std::abs (c2) / e, std::abs (c4) / e,
                         std::arg (c1), std::arg (c2), low / e, mid / e, high / e, std::sqrt (e2 / e), std::sqrt (e3 / e), std::sqrt (e / juce::jmax (1.0e-9f, median (power))) }) t.push_back (v);
        // Wie unruhig sind die Bänder gegeneinander, langsam und schnell?
        for (auto [a, b] : { std::pair { 0.15, 0.5 }, { 0.5, 1.5 }, { 1.5, 4.0 }, { 4.0, 10.0 }, { 10.0, 25.0 } })
        {
            double p = 0, q = 0;
            for (int i = idx (a); i < idx (b); ++i) { for (auto& s : SD) p += std::norm (s[(size_t) i]); q += std::norm (SG[(size_t) i]) * K; }
            t.push_back ((float) (10.0 * std::log10 (p / K + 1.0e-6))); t.push_back ((float) (10.0 * std::log10 ((p + 1.0e-6) / (q + 1.0e-6))));
        }
    }
    // Chorus: kurze Fenster, Cepstrum von 3 bis 26 ms
    {
        constexpr int co = 12, Q = 1 << co, step = 960;              // 170 ms, alle 40 ms
        juce::dsp::FFT cf (co);
        juce::dsp::WindowingFunction<float> cw ((size_t) Q, juce::dsp::WindowingFunction<float>::hann, false);
        constexpr int first = 72, last = 624, numBins = 12;          // Samples bei 24 kHz
        std::vector<std::vector<float>> pool ((size_t) numBins);
        std::vector<float> where, height, sharp;
        std::vector<float> s ((size_t) Q * 2), l ((size_t) Q / 2 + 1), sum ((size_t) Q / 2 + 2);
        float loud = 0;
        for (float v : z) loud = juce::jmax (loud, std::abs (v));
        for (int at = 0; at + Q <= (int) z.size(); at += step)
        {
            std::copy_n (z.begin() + at, Q, s.begin());
            float e = 0; for (int i = 0; i < Q; ++i) e += s[(size_t) i] * s[(size_t) i];
            if (std::sqrt (e / Q) < 0.01f * loud) continue;
            cw.multiplyWithWindowingTable (s.data(), (size_t) Q);
            cf.performFrequencyOnlyForwardTransform (s.data(), true);
            float top = 0; for (int i = 0; i <= Q / 2; ++i) top = juce::jmax (top, s[(size_t) i]);
            for (int i = 0; i <= Q / 2; ++i) { l[(size_t) i] = std::log (s[(size_t) i] * s[(size_t) i] + top * top * 1.0e-8f + 1.0e-20f); sum[(size_t) i + 1] = sum[(size_t) i] + l[(size_t) i]; }
            std::fill (s.begin(), s.end(), 0.0f);
            const int w = (int) (220.0 * Q / 24000.0), a = (int) (600.0 * Q / 24000.0), b = (int) (7000.0 * Q / 24000.0);
            for (int i = a; i < b; ++i)
                s[(size_t) (2 * i)] = juce::jlimit (-3.0f, 3.0f, l[(size_t) i] - (sum[(size_t) (i + w + 1)] - sum[(size_t) (i - w)]) / (float) (2 * w + 1)) * std::sin (juce::MathConstants<float>::pi * (float) (i - a) / (float) (b - a));
            cf.performRealOnlyInverseTransform (s.data());
            const float g = (float) Q / (float) (b - a);
            float best = -9; int bi = first;
            std::array<float, numBins> bins {};
            for (int i = first; i < last; ++i)
            {
                const float v = s[(size_t) i] * g;
                auto& p = bins[(size_t) ((i - first) * numBins / (last - first))];
                p = juce::jmax (p, v);
                if (v > best) { best = v; bi = i; }
            }
            for (size_t k = 0; k < numBins; ++k) pool[k].push_back (bins[k]);
            where.push_back ((float) bi / 24.0f); height.push_back (best);
            float side = 0; for (int i = juce::jmax (first, bi - 40); i < juce::jmin (last, bi + 40); ++i) side += std::abs (s[(size_t) i]) * g / 80.0f;
            sharp.push_back (best / (side + 1.0e-3f));
        }
        for (auto& p : pool) t.push_back (p.empty() ? 0.0f : median (p));
        std::vector<float> jump; int glide = 0;
        for (size_t i = 1; i < where.size(); ++i) { const float j = std::abs (where[i] - where[i - 1]); jump.push_back (j); glide += j > 0.03f && j < 0.9f; }
        const float cnt = (float) juce::jmax ((size_t) 1, jump.size());
        t.push_back (median (where)); t.push_back (lupe::percentile (where, 0.9) - lupe::percentile (where, 0.1)); t.push_back (median (jump)); t.push_back ((float) glide / cnt);
        t.push_back (median (height)); t.push_back (lupe::percentile (height, 0.9)); t.push_back (median (sharp));
        // wandert die Spitze gleichmäßig? Schwankung der mittleren Lage über die Zeit in jedem Topf
        for (int k : { 2, 4, 6, 8, 10 }) { const auto& p = pool[(size_t) k]; t.push_back (lupe::percentile (p, 0.9) - lupe::percentile (p, 0.1)); }
    }
    // Gezielte Suche nach wandernden Kerben und Verzögerungen
    {
        Sweeps s; s.prepare (x, len);
        const auto c = s.chorus(), p = s.phaser();
        r.chorusHz = c.rate; r.phaserHz = p.rate;
        for (float v : { c.score, c.contrast, c.rate, c.depth, c.centre, p.score, p.contrast, p.rate, p.depth, p.centre }) t.push_back (v);
    }
    jassert ((int) t.size() == numTraits);
    for (size_t i = 0; i < r.traits.size() && i < t.size(); ++i) r.traits[i] = std::isfinite (t[i]) ? t[i] : 0.0f;
    r.ok = true;
    return r;
}
} // namespace mod
