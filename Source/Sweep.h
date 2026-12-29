#pragma once

// Suche nach wandernden Kerben und Verzögerungen (Phaser, Chorus) in einer fertigen Aufnahme.
// Betrachtet wird nur, wie sich das Spektrum von Bild zu Bild ÄNDERT: Ein stehender Ton hebt sich dabei weg, Anschläge zählen
// nicht mit. Übrig bleibt, was der Effekt bewegt. Damit werden alle glaubhaften LFO-Bewegungen verglichen, die beste gewinnt.

#include <juce_dsp/juce_dsp.h>
#include "EQDsp.h"

namespace mod
{
struct SweepResult
{
    float score = 0, contrast = 0;                                   // Übereinstimmung; Abstand zu den übrigen Bewegungen
    float rate = 0, depth = 0, centre = 0, phase = 0;                // Hz; Chorus: ms und ms, Phaser: 0 … 1 und 0 … 1
};

class Sweeps
{
public:
    // x: mono, 48 kHz
    void prepare (const float* x, int len)
    {
        // auf 12 kHz, 42-ms-Fenster, alle 10 ms
        std::vector<float> y ((size_t) len / 4);
        std::array<eq::Coeffs, 3> c { eq::makeLowPass (48000.0, 4800.0, 0.518), eq::makeLowPass (48000.0, 4800.0, 0.707), eq::makeLowPass (48000.0, 4800.0, 1.932) };
        std::array<eq::BiquadState, 3> z;
        for (int i = 0; i < len; ++i) { float v = x[i]; for (size_t k = 0; k < 3; ++k) v = (float) z[k].process (c[k], v); if (i % 4 == 3) y[(size_t) i / 4] = v; }
        juce::dsp::FFT fft (order);
        juce::dsp::WindowingFunction<float> win ((size_t) N, juce::dsp::WindowingFunction<float>::hann, false);
        const int all = ((int) y.size() - N) / hop + 1;
        std::vector<std::vector<float>> L ((size_t) all, std::vector<float> ((size_t) N / 2 + 1));
        std::vector<float> d ((size_t) N * 2), top ((size_t) all);
        for (int f = 0; f < all; ++f)
        {
            std::copy_n (y.begin() + f * hop, N, d.begin());
            win.multiplyWithWindowingTable (d.data(), (size_t) N);
            fft.performFrequencyOnlyForwardTransform (d.data(), true);
            for (int i = 0; i <= N / 2; ++i) { L[(size_t) f][(size_t) i] = 20.0f * std::log10 (d[(size_t) i] + 1.0e-6f); top[(size_t) f] = i == 0 ? -200.0f : juce::jmax (top[(size_t) f], L[(size_t) f][(size_t) i]); }
        }
        float loud = -200; for (float v : top) loud = juce::jmax (loud, v);
        frames = all - 2 * maxReach;
        if (frames < 60) { frames = 0; return; }
        // Langsame Bewegungen sieht man erst über einen größeren Abstand: 20, 40 und 80 ms
        for (int g = 0; g < numGaps; ++g)
        {
            auto& G = gaps[(size_t) g]; const int h = reach[g];
            G.delta.assign ((size_t) frames, std::vector<float> ((size_t) N / 2 + 1, 0.0f)); G.weight = G.delta; G.quiet.assign ((size_t) frames, 1.0f); G.used = 0;
            for (int f = 0; f < frames; ++f)
            {
                const int c0 = f + maxReach;
                const auto& a = L[(size_t) (c0 - h)]; const auto& m = L[(size_t) c0]; const auto& b = L[(size_t) (c0 + h)];
                float rise = 0, sum = 0;
                for (int i = 3; i <= N / 2; ++i)
                {
                    const float w = juce::jlimit (0.0f, 1.0f, (m[(size_t) i] - top[(size_t) c0] + 50.0f) / 30.0f);
                    G.weight[(size_t) f][(size_t) i] = w; rise += w * (b[(size_t) i] - a[(size_t) i]); sum += w;
                }
                rise /= juce::jmax (1.0e-3f, sum);
                float jump = 0;                                      // ein Anschlag irgendwo dazwischen (samt Fensterlänge)?
                for (int q = c0 - h - 1; q <= c0 + h + 1; ++q) if (q > 0 && q < all) jump = juce::jmax (jump, top[(size_t) q] - top[(size_t) q - 1]);
                if (jump > 2.5f || rise > 3.5f || rise < -8.0f || top[(size_t) c0] < loud - 45.0f) { G.quiet[(size_t) f] = 0.0f; continue; }
                for (int i = 3; i <= N / 2; ++i) G.delta[(size_t) f][(size_t) i] = juce::jlimit (-6.0f, 6.0f, b[(size_t) i] - a[(size_t) i] - rise) * G.weight[(size_t) f][(size_t) i];
                G.used += 1;
            }
        }
    }

    SweepResult chorus() const
    {
        // Für jedes Bild: Passt die Änderung zu einer Kopie im Abstand tau, der gerade kürzer oder länger wird?
        constexpr int T = 100;                                       // 3 … 27,75 ms in Viertelmillisekunden
        const int lo = 8, hi = 110;                                  // 190 … 2580 Hz
        SweepResult best;
        if (frames == 0) return best;
        std::array<std::vector<std::vector<float>>, numGaps> maps;
        for (auto& C : maps) C.assign ((size_t) frames, std::vector<float> ((size_t) T, 0.0f));
        std::vector<std::vector<float>> table ((size_t) T, std::vector<float> ((size_t) hi));
        for (int k = 0; k < T; ++k) for (int i = lo; i < hi; ++i) { const double f = i * 12000.0 / N; table[(size_t) k][(size_t) i] = (float) (std::sin (juce::MathConstants<double>::twoPi * f * tauOf (k) * 0.001) * std::sqrt (f * 0.001)); }
        for (int g = 0; g < numGaps; ++g) for (int f = 0; f < frames; ++f)
        {
            const auto& G = gaps[(size_t) g]; auto& C = maps[(size_t) g];
            if (G.quiet[(size_t) f] < 0.5f) continue;
            const auto& D = G.delta[(size_t) f]; const auto& W = G.weight[(size_t) f];
            float e = 1.0e-3f; for (int i = lo; i < hi; ++i) e += D[(size_t) i] * D[(size_t) i];
            for (int k = 0; k < T; ++k)
            {
                float s = 0, n = 1.0e-3f;
                for (int i = lo; i < hi; ++i) { const float t = table[(size_t) k][(size_t) i]; s += D[(size_t) i] * t; n += W[(size_t) i] * W[(size_t) i] * t * t; }
                C[(size_t) f][(size_t) k] = s / std::sqrt (e * n);
            }
        }
        std::vector<float> perRate;
        // Wie deutlich zeigt sich eine Bewegung von v ms je Sekunde bei 20, 40 und 80 ms Abstand?
        std::vector<std::array<float, numGaps>> sense (400);
        for (size_t i = 0; i < sense.size(); ++i)
        {
            float all = 1.0e-6f;
            for (int g = 0; g < numGaps; ++g)
            {
                double a = 0; int n = 0;
                for (int k = lo; k < hi; k += 4) { const double f = k * 12000.0 / N; a += std::sin (juce::MathConstants<double>::pi * f * (double) i * 0.25 * 0.001 * reach[g] * 0.02) * (f < 1000 ? 1.0 : 0.6); ++n; }
                sense[i][(size_t) g] = (float) juce::jmax (0.0, a / n); all += sense[i][(size_t) g] * sense[i][(size_t) g];
            }
            for (float& v : sense[i]) v /= std::sqrt (all);
        }
        auto score = [&] (double base, double dep, double rate, double ph, int stride)
        {
            const auto& w = sense[(size_t) juce::jlimit (0, 399, juce::roundToInt (4.0 * dep * rate * 4.0))];
            double s = 0; int n = 0;
            for (int f = 0; f < frames; f += stride)
            {
                double p = ph + rate * f * 0.01; p -= std::floor (p);
                const double tri = 1.0 - 4.0 * std::abs (p - std::floor (p + 0.5));
                const double k = (base + dep * tri - 3.0) * 4.0;
                const bool in = k >= 0 && k < T - 1;
                const size_t i = in ? (size_t) k : 0; const float a = in ? (float) (k - (double) i) : 0.0f;
                float v = 0; bool any = false;
                for (size_t g = 0; g < numGaps; ++g)
                    if (gaps[g].quiet[(size_t) f] > 0.5f) { any = true; if (in) { const auto& c = maps[g][(size_t) f]; v += w[g] * (c[i] + a * (c[i + 1] - c[i])); } }
                if (! any) continue;
                s += p < 0.5 ? v : -v;                               // Dreieck fällt in der ersten Hälfte: tau wird kürzer
                ++n;
            }
            return n > 20 ? (float) (s / std::sqrt ((double) n)) : 0.0f;
        };
        Norm norm;
        std::array<SweepResult, numGaps> bests;
        std::array<std::vector<float>, numGaps> tops;
        // Alle Lagen „base“ in einem Durchgang: Sie unterscheiden sich nur um ganze Schritte in der Tabelle
        std::vector<int> live; for (int f = 0; f < frames; f += 2) if (gaps[0].quiet[(size_t) f] + gaps[1].quiet[(size_t) f] + gaps[2].quiet[(size_t) f] > 0.5f) live.push_back (f);
        constexpr int pad = 28;
        std::vector<float> mix (live.size() * (size_t) (T + 2 * pad), 0.0f), sums ((size_t) T);
        const float scale = 1.0f / std::sqrt (juce::jmax (1.0f, (float) live.size()));
        if (live.size() > 20) for (double rate = 0.15; rate < 4.6; rate += 0.06)
        {
            float topHere = 0;
            for (double dep = 0.5; dep <= 6.0; dep *= 1.35)
            {
                const auto& w = sense[(size_t) juce::jlimit (0, 399, juce::roundToInt (4.0 * dep * rate * 4.0))];
                for (size_t n = 0; n < live.size(); ++n)
                {
                    float* m = &mix[n * (size_t) (T + 2 * pad) + pad]; std::fill (m, m + T, 0.0f);
                    for (size_t g = 0; g < numGaps; ++g) if (gaps[g].quiet[(size_t) live[n]] > 0.5f) { const float* c = maps[g][(size_t) live[n]].data(); const float v = w[g]; for (int k = 0; k < T; ++k) m[k] += v * c[k]; }
                }
                const int lags = juce::jmin (T - 1, (int) ((24.0 - 2.0 * dep) * 4.0) + 1);      // base = 3 + dep + lag/4
                for (int ph = 0; ph < 10; ++ph)
                {
                    std::fill (sums.begin(), sums.end(), 0.0f);
                    for (size_t n = 0; n < live.size(); ++n)
                    {
                        double p = ph * 0.1 + rate * live[n] * 0.01; p -= std::floor (p);
                        const double k = dep * (2.0 - 4.0 * std::abs (p - std::floor (p + 0.5))) * 4.0;       // ≥ 0
                        const int i = (int) k; const float a = (float) (k - i), sg = p < 0.5 ? 1.0f : -1.0f, u = sg * (1.0f - a), v = sg * a;
                        const float* m = &mix[n * (size_t) (T + 2 * pad) + pad + (size_t) i];
                        for (int l = 0; l < lags; ++l) sums[(size_t) l] += u * m[l] + v * m[l + 1];
                    }
                    for (int l = 0; l < lags; l += 1)
                    {
                        const float q = sums[(size_t) l] * scale;
                        norm.add (0, q); topHere = juce::jmax (topHere, q);
                        if (q > bests[0].score) bests[0] = { q, 0, (float) rate, (float) dep, (float) (3.0 + dep + 0.25 * l), (float) ph * 0.1f };
                    }
                }
            }
            if (topHere > 0) tops[0].push_back (topHere);
        }
        const int chosen = pick (norm, bests, tops, perRate);
        best = bests[(size_t) chosen];
        // fein nachstellen
        best.score = score (best.centre, best.depth, best.rate, best.phase, 1);
        for (int round = 0; round < 3; ++round)
        {
            const double k = std::pow (0.5, round);
            for (int dr = -2; dr <= 2; ++dr) for (int dd = -2; dd <= 2; ++dd) for (int db = -2; db <= 2; ++db) for (int dp = -2; dp <= 2; ++dp)
            {
                const double rate = best.rate + dr * 0.01 * k, dep = best.depth * (1 + 0.08 * dd * k), base = best.centre + 0.2 * db * k, ph = best.phase + 0.03 * dp * k;
                if (rate <= 0.05 || base - dep < 2.5) continue;
                if (const float s = score (base, dep, rate, ph, 1); s > best.score) { best.score = s; best.rate = (float) rate; best.depth = (float) dep; best.centre = (float) base; best.phase = (float) ph; }
            }
        }
        finish (best, perRate, norm.of ((size_t) chosen));
        return best;
    }

    // Kerben eines vierstufigen Phasers, deren Lage ein Sinus auf- und abschiebt
    SweepResult phaser() const
    {
        const int lo = 5, hi = 240, B = 30;                          // 120 … 5600 Hz in Sechstel-Oktaven
        std::vector<double> freq; std::vector<std::pair<int, int>> range;
        for (int b = 0; b < B; ++b)
        {
            const double f = 150.0 * std::pow (2.0, b / 5.6); const int a = juce::jlimit (lo, hi, (int) (f * 0.94 * N / 12000.0)), e = juce::jlimit (a + 1, hi + 1, (int) std::ceil (f * 1.06 * N / 12000.0));
            freq.push_back (f); range.push_back ({ a, e });
        }
        SweepResult best;
        if (frames == 0) return best;
        std::array<std::vector<std::vector<float>>, numGaps> maps;
        std::array<std::vector<float>, numGaps> energies;
        for (size_t g = 0; g < numGaps; ++g)
        {
            const auto& G = gaps[g]; auto& D = maps[g]; auto& energy = energies[g];
            D.assign ((size_t) frames, std::vector<float> ((size_t) B, 0.0f)); energy.assign ((size_t) frames, 1.0e-3f);
            for (int f = 0; f < frames; ++f)
            {
                if (G.quiet[(size_t) f] < 0.5f) continue;
                float mean = 0;
                for (int b = 0; b < B; ++b) { float s = 0, w = 1.0e-3f; for (int i = range[(size_t) b].first; i < range[(size_t) b].second; ++i) { s += G.delta[(size_t) f][(size_t) i]; w += G.weight[(size_t) f][(size_t) i]; } D[(size_t) f][(size_t) b] = s / (w + 0.3f); mean += D[(size_t) f][(size_t) b] / (float) B; }
                for (float& v : D[(size_t) f]) { v -= mean; energy[(size_t) f] += v * v; }
            }
        }
        // Frequenzgang als Funktion des Abstands von der Knickfrequenz (log), und seine Steigung
        constexpr int R = 800;                                       // −4 … +4 Oktaven … in 1/100
        std::vector<float> slope ((size_t) R);
        auto gain = [] (double oct) { const double u = std::pow (2.0, oct), ph = -2.0 * std::atan (u) * 4.0; const std::complex<double> h = 0.5 + 0.5 * std::polar (1.0, ph); return 10.0 * std::log10 (std::norm (h) + 0.01); };
        for (int i = 0; i < R; ++i) { const double o = (i - R / 2) * 0.01; slope[(size_t) i] = (float) ((gain (o + 0.05) - gain (o - 0.05)) / 0.1); }
        std::vector<double> lf; for (double f : freq) lf.push_back (std::log2 (f));
        std::vector<float> perRate;
        const auto gapOf = [] (double dep, double rate) { const double v = 20.9 * dep * rate; return v > 12.0 ? 0 : v > 5.0 ? 1 : 2; };      // Oktaven je Sekunde
        auto score = [&] (double centre, double dep, double rate, double ph, int stride)
        {
            const auto gp = (size_t) gapOf (dep, rate);
            const auto& D = maps[gp]; const auto& energy = energies[gp]; const auto& quiet = gaps[gp].quiet;
            double s = 0, n = 0; int used2 = 0;
            for (int f = 0; f < frames; f += stride)
            {
                if (quiet[(size_t) f] < 0.5f) continue;
                ++used2;
                const double w = juce::MathConstants<double>::twoPi * (ph + rate * f * 0.01);
                const double fc = std::log2 (60.0) + 6.6439 * juce::jlimit (0.0, 1.0, centre + 0.5 * dep * std::sin (w)), v = std::cos (w);           // v: Richtung und Schnelligkeit
                float c = 0, m = 0, q = 1.0e-3f; std::array<float, 32> t;
                for (int b = 0; b < B; ++b) { const int i = juce::jlimit (0, R - 1, (int) ((lf[(size_t) b] - fc) * 100.0) + R / 2); t[(size_t) b] = -slope[(size_t) i]; m += t[(size_t) b] / (float) B; }
                for (int b = 0; b < B; ++b) { const float x = t[(size_t) b] - m; c += x * D[(size_t) f][(size_t) b]; q += x * x; }
                s += v * c / std::sqrt (energy[(size_t) f] * q); n += v * v;
            }
            return used2 > 20 ? (float) (s / std::sqrt (n + 1.0e-6)) : 0.0f;
        };
        Norm norm;
        std::array<SweepResult, numGaps> bests;
        std::array<std::vector<float>, numGaps> tops;
        for (double rate = 0.12; rate < 5.5; rate += 0.06)
        {
            std::array<float, numGaps> top {};
            for (double dep : { 0.3, 0.45, 0.6, 0.8 }) for (double centre : { 0.35, 0.45, 0.55, 0.65 }) for (int ph = 0; ph < 10; ++ph)
            {
                const auto g = (size_t) gapOf (dep, rate);
                const float s = score (centre, dep, rate, ph * 0.1, 3);
                norm.add (g, s); top[g] = juce::jmax (top[g], s);
                if (s > bests[g].score) bests[g] = { s, 0, (float) rate, (float) dep, (float) centre, (float) ph * 0.1f };
            }
            for (size_t g = 0; g < numGaps; ++g) if (top[g] > 0) tops[g].push_back (top[g]);
        }
        const int chosen = pick (norm, bests, tops, perRate);
        best = bests[(size_t) chosen];
        best.score = score (best.centre, best.depth, best.rate, best.phase, 1);
        for (int round = 0; round < 3; ++round)
        {
            const double k = std::pow (0.5, round);
            for (int dr = -2; dr <= 2; ++dr) for (int dd = -1; dd <= 1; ++dd) for (int dc = -1; dc <= 1; ++dc) for (int dp = -2; dp <= 2; ++dp)
            {
                const double rate = best.rate + dr * 0.01 * k, dep = juce::jlimit (0.15, 1.0, best.depth + 0.08 * dd * k), ce = best.centre + 0.05 * dc * k, ph = best.phase + 0.03 * dp * k;
                if (rate <= 0.05 || gapOf (dep, rate) != chosen) continue;
                if (const float s = score (ce, dep, rate, ph, 1); s > best.score) { best.score = s; best.rate = (float) rate; best.depth = (float) dep; best.centre = (float) ce; best.phase = (float) ph; }
            }
        }
        finish (best, perRate, norm.of ((size_t) chosen));
        return best;
    }
    float usedShare() const { return frames > 0 ? gaps[0].used / (float) frames : 0.0f; }

private:
    static constexpr int order = 9, N = 1 << order, hop = 120;
    static double tauOf (int k) { return 3.0 + 0.25 * k; }
    static constexpr int numGaps = 3, reach[numGaps] = { 1, 2, 4 }, maxReach = 4;
    struct Gap { std::vector<std::vector<float>> delta, weight; std::vector<float> quiet; float used = 0; };
    // Wie groß sind die Werte ganz ohne Effekt? Fast alle Vorlagen passen nicht, ihre Streuung ist der Maßstab
    struct Norm
    {
        std::array<double, numGaps> sum {}; std::array<int, numGaps> count {};
        void add (size_t g, float s) { sum[g] += (double) s * s; ++count[g]; }
        float of (size_t g) const { return count[g] > 50 ? (float) std::sqrt (sum[g] / count[g]) : 1.0e3f; }
    };
    static int pick (const Norm& norm, const std::array<SweepResult, numGaps>& b, const std::array<std::vector<float>, numGaps>& tops, std::vector<float>& perRate)
    {
        int best = 0;
        for (int g = 1; g < numGaps; ++g) if (b[(size_t) g].score / norm.of ((size_t) g) > b[(size_t) best].score / norm.of ((size_t) best)) best = g;
        perRate = tops[(size_t) best];
        return best;
    }
    static void finish (SweepResult& b, std::vector<float> v, float norm)
    {
        if (v.empty()) return;
        std::sort (v.begin(), v.end());
        b.score /= norm;
        b.contrast = b.score / juce::jmax (0.1f, v[v.size() / 2] / norm);
    }
    int frames = 0;
    std::array<Gap, numGaps> gaps;
};
} // namespace mod
