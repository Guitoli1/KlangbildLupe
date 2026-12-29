#pragma once

// Langsamer abspielen, ohne dass es tiefer klingt (für das Üben, wird vorab berechnet).
// Zuerst werden klingende und geräuschhafte Anteile getrennt (Medianfilter im Spektrogramm). Das Klingende streckt ein
// Phasenvocoder, der die Phasen rund um jeden Teilton zusammenhält, die Anschläge eine einfache Überlappung kurzer Stücke:
// Rund um jeden Anschlag läuft die Zeit kurz im Originaltempo, gedehnt wird dazwischen. So bleiben Akkorde klar,
// Anschläge knackig und alles im Takt.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <complex>

namespace stretch
{
using Buffer = juce::AudioBuffer<float>;
using Bin = std::complex<float>;

struct Parts                                                         // tones + hits = genau das Original
{
    Buffer tones, hits;
    std::vector<int> attacks;                                        // Anschläge, in Samples
};

inline std::vector<float> hann (int n)
{
    std::vector<float> w ((size_t) n);
    for (int i = 0; i < n; ++i) w[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
    return w;
}

inline Parts split (const Buffer& in, const std::function<bool()>& stop = {})
{
    constexpr int order = 11, N = 1 << order, hop = N / 4, bins = N / 2 + 1, half = 8;
    const int len = in.getNumSamples(), channels = in.getNumChannels(), frames = len / hop + 5;
    Parts p; p.tones.setSize (channels, len); p.hits.setSize (channels, len); p.tones.clear(); p.hits.clear();
    if (len < N) { for (int c = 0; c < channels; ++c) p.tones.copyFrom (c, 0, in, c, 0, len); return p; }
    juce::dsp::FFT fft (order);
    const auto w = hann (N);
    std::vector<Bin> t ((size_t) N), f ((size_t) N);
    auto analyse = [&] (int c, int m)
    {
        const int at = (m - 2) * hop;
        const float* x = in.getReadPointer (c);
        for (int i = 0; i < N; ++i) { const int k = at + i; t[(size_t) i] = k >= 0 && k < len ? x[k] * w[(size_t) i] : 0.0f; }
        fft.perform (t.data(), f.data(), false);
    };
    std::vector<float> mag ((size_t) (frames * bins), 0.0f);
    for (int m = 0; m < frames; ++m)
        for (int c = 0; c < channels; ++c)
        {
            analyse (c, m);
            for (int k = 0; k < bins; ++k) mag[(size_t) (m * bins + k)] += std::abs (f[(size_t) k]);
        }
    // Entlang der Zeit gleichmäßig = Ton, entlang der Frequenz gleichmäßig = Anschlag
    std::vector<char> isTone ((size_t) (frames * bins));
    std::array<float, 2 * half + 1> v;
    for (int m = 0; m < frames; ++m)
    {
        if (stop && stop()) return p;
        for (int k = 0; k < bins; ++k)
        {
            for (int i = -half; i <= half; ++i) v[(size_t) (i + half)] = mag[(size_t) (juce::jlimit (0, frames - 1, m + i) * bins + k)];
            std::nth_element (v.begin(), v.begin() + half, v.end()); const float tone = v[half];
            for (int i = -half; i <= half; ++i) v[(size_t) (i + half)] = mag[(size_t) (m * bins + juce::jlimit (0, bins - 1, k + i))];
            std::nth_element (v.begin(), v.begin() + half, v.end());
            isTone[(size_t) (m * bins + k)] = tone >= v[half];
        }
    }
    // Anschläge: Wo kommt über viele Frequenzen plötzlich etwas dazu?
    {
        std::vector<float> rise ((size_t) frames, 0.0f);
        float loud = 0;
        for (float x : mag) loud = juce::jmax (loud, x);
        const float g = 1000.0f / juce::jmax (1.0e-9f, loud);
        for (int m = 2; m < frames; ++m)
            for (int k = 3; k < bins / 2; ++k)
                rise[(size_t) m] += juce::jmax (0.0f, std::log1p (g * mag[(size_t) (m * bins + k)]) - std::log1p (g * mag[(size_t) ((m - 2) * bins + k)]));
        for (int m = 2; m + 2 < frames; ++m)
        {
            std::vector<float> around;
            for (int i = juce::jmax (0, m - 24); i <= juce::jmin (frames - 1, m + 24); ++i) around.push_back (rise[(size_t) i]);
            std::nth_element (around.begin(), around.begin() + (std::ptrdiff_t) around.size() / 2, around.end());
            const float x = rise[(size_t) m];
            if (x < 1.6f * around[around.size() / 2] + 0.12f * (float) (bins / 2) || x < rise[(size_t) m - 1] || x < rise[(size_t) m + 1] || x < rise[(size_t) m - 2] || x < rise[(size_t) m + 2]) continue;
            // genaue Stelle: der steilste Pegelanstieg in Schritten von 1,3 ms
            const int centre = (m - 2) * hop + N / 2;
            float best = 0; int at = centre;
            auto level = [&] (int from) { float e = 1.0e-9f; for (int c = 0; c < channels; ++c) for (int i = juce::jmax (0, from); i < juce::jmin (len, from + 256); ++i) e += in.getSample (c, i) * in.getSample (c, i); return e; };
            for (int i = centre - 1536; i < centre + 1024; i += 64) if (const float q = level (i) / (level (i - 256) + 0.02f * level (i + 256) + 1.0e-7f); q > best) { best = q; at = i; }
            if (at > 0 && at < len && (p.attacks.empty() || at - p.attacks.back() > 1600)) p.attacks.push_back (at);
        }
    }
    for (int m = 0; m < frames; ++m)
        for (int c = 0; c < channels; ++c)
        {
            analyse (c, m);
            for (int k = 0; k < bins; ++k)
                if (isTone[(size_t) (m * bins + k)]) { f[(size_t) k] = 0; if (k > 0 && k < N / 2) f[(size_t) (N - k)] = 0; }
            fft.perform (f.data(), t.data(), true);
            float* y = p.hits.getWritePointer (c);
            const int at = (m - 2) * hop;
            for (int i = 0; i < N; ++i) if (const int k = at + i; k >= 0 && k < len) y[k] += t[(size_t) i].real() * w[(size_t) i] / 1.5f;
        }
    for (int c = 0; c < channels; ++c)
    {
        p.tones.copyFrom (c, 0, in, c, 0, len);
        p.tones.addFrom (c, 0, p.hits, c, 0, len, -1.0f);
    }
    return p;
}

// Welche Stelle des Originals klingt an der Stelle out des Ergebnisses?
class TimeMap
{
public:
    TimeMap (const Parts& p, double speed, int reach)
    {
        const double len = p.tones.getNumSamples();
        std::vector<double> t; for (int a : p.attacks) t.push_back (a);
        points.push_back ({ -1.0e6 / speed, -1.0e6 }); points.push_back ({ 0, 0 });
        for (size_t i = 0; i < t.size(); ++i)
        {
            const double before = juce::jmin ((double) reach, 0.45 * (i > 0 ? t[i] - t[i - 1] : 2.0 * t[i])), after = juce::jmin ((double) reach, 0.45 * (i + 1 < t.size() ? t[i + 1] - t[i] : 2.0 * (len - t[i])));
            points.push_back ({ t[i] / speed - before, t[i] - before });
            points.push_back ({ t[i] / speed + after, t[i] + after });
            starts.push_back (t[i] / speed - before);
            this->attacks.push_back (t[i]);
        }
        points.push_back ({ len / speed, len }); points.push_back ({ len / speed + 1.0e6 / speed, len + 1.0e6 });
    }
    double source (double out) const
    {
        auto it = std::upper_bound (points.begin(), points.end(), out, [] (double v, const std::pair<double, double>& q) { return v < q.first; });
        if (it == points.begin()) ++it;
        if (it == points.end()) --it;
        const auto& b = *it; const auto& a = *std::prev (it);
        return b.first - a.first < 1.0e-9 ? b.second : a.second + (out - a.first) * (b.second - a.second) / (b.first - a.first);
    }
    std::vector<double> starts, attacks;                             // Beginn der Originaltempo-Zonen im Ergebnis; Anschläge im Original
private:
    std::vector<std::pair<double, double>> points;                   // Ergebnis → Original
};

// speed 0,25 … 1
inline Buffer slower (const Parts& p, double speed, const std::function<bool()>& stop = {})
{
    const int len = p.tones.getNumSamples(), channels = p.tones.getNumChannels(), outLen = (int) std::ceil (len / speed);
    Buffer out (channels, outLen); out.clear();
    const TimeMap map (p, speed, 2400);
    auto read = [len] (const float* x, int k) { return k >= 0 && k < len ? x[k] : 0.0f; };
    {
        constexpr int order = 12, N = 1 << order, hop = N / 4, bins = N / 2 + 1;
        juce::dsp::FFT fft (order);
        const auto w = hann (N);
        std::vector<Bin> t ((size_t) N), turn ((size_t) bins, Bin (1.0f)), turnNew ((size_t) bins);
        std::array<std::vector<Bin>, 2> now, before, last;           // Spektrum hier, eine Schrittweite davor, das vorige Bild
        for (auto* a : { &now, &before, &last }) for (auto& x : *a) x.assign ((size_t) N, Bin());
        std::vector<float> mag ((size_t) bins), rising;
        size_t zone = 0;
        const int frames = outLen / hop + 4;
        for (int m = 0; m < frames; ++m)
        {
            if (stop && stop()) return out;
            const int to = (m - 2) * hop, from = juce::roundToInt (map.source (to + N / 2)) - N / 2;
            std::fill (mag.begin(), mag.end(), 0.0f);
            for (int c = 0; c < channels; ++c)
            {
                const float* x = p.tones.getReadPointer (c);
                for (int i = 0; i < N; ++i) t[(size_t) i] = read (x, from + i) * w[(size_t) i];
                fft.perform (t.data(), now[(size_t) c].data(), false);
                for (int i = 0; i < N; ++i) t[(size_t) i] = read (x, from - hop + i) * w[(size_t) i];
                fft.perform (t.data(), before[(size_t) c].data(), false);
                for (int k = 0; k < bins; ++k) mag[(size_t) k] += std::norm (now[(size_t) c][(size_t) k]);
            }
            // Beginnt hier ein Anschlag? Was mit ihm neu dazukommt, fängt mit der Phase des Originals an, der Rest klingt durch
            rising.clear();
            while (zone < map.starts.size() && map.starts[zone] <= to + N / 2)
            {
                rising.assign ((size_t) bins, 0.0f);
                for (int c = 0; c < channels; ++c)
                {
                    const float* x = p.tones.getReadPointer (c);
                    for (int i = 0; i < N; ++i) t[(size_t) i] = read (x, (int) map.attacks[zone] - 200 + i) * w[(size_t) i];
                    fft.perform (t.data(), before[(size_t) c].data(), false);
                    for (int k = 0; k < bins; ++k) rising[(size_t) k] += std::norm (before[(size_t) c][(size_t) k]);
                }
                ++zone;
            }
            if (! rising.empty())
            {
                for (int c = 0; c < channels; ++c)                   // wurde als Zwischenspeicher benutzt
                {
                    const float* x = p.tones.getReadPointer (c);
                    for (int i = 0; i < N; ++i) t[(size_t) i] = read (x, from - hop + i) * w[(size_t) i];
                    fft.perform (t.data(), before[(size_t) c].data(), false);
                }
                for (int k = 0; k < bins; ++k) rising[(size_t) k] = rising[(size_t) k] > 4.0f * mag[(size_t) k] ? 1.0f : 0.0f;
            }
            // Jeder Teilton (Spitze) dreht sich so weiter, wie er es im Original in einer Schrittweite getan hätte;
            // seine Umgebung bis zum Tal dreht starr mit
            int start = 0;
            for (int k = 0; k < bins;)
            {
                int peak = -1;
                for (; k < bins; ++k)
                {
                    bool top = true;
                    for (int d = 1; d <= 2; ++d) top = top && mag[(size_t) k] >= mag[(size_t) juce::jmax (0, k - d)] && mag[(size_t) k] >= mag[(size_t) juce::jmin (bins - 1, k + d)];
                    if (top) { peak = k; break; }
                }
                if (peak < 0) peak = bins - 1;
                int next = peak + 1;                                 // Tal vor der nächsten Spitze
                for (int q = peak + 1; q < bins; ++q)
                {
                    bool top = true;
                    for (int d = 1; d <= 2; ++d) top = top && mag[(size_t) q] >= mag[(size_t) juce::jmax (0, q - d)] && mag[(size_t) q] >= mag[(size_t) juce::jmin (bins - 1, q + d)];
                    next = q;
                    if (top) break;
                }
                int valley = peak;
                for (int q = peak; q <= next && q < bins; ++q) if (mag[(size_t) q] < mag[(size_t) valley]) valley = q;
                const int end = next >= bins - 1 ? bins : juce::jmax (peak + 1, valley);
                const size_t c = channels > 1 && std::norm (now[1][(size_t) peak]) > std::norm (now[0][(size_t) peak]) ? 1 : 0;
                const auto P = (size_t) peak;
                // Drehung = vorige Phase im Ergebnis + Fortschritt im Original − Phase hier
                Bin r = last[c][P] * turn[P] * std::conj (before[c][P]);
                const float a = std::abs (r);
                r = m == 0 || a < 1.0e-12f ? Bin (1.0f) : r / a;
                for (int q = start; q < end; ++q) turnNew[(size_t) q] = ! rising.empty() && rising[(size_t) q] > 0 ? Bin (1.0f) : r;
                start = end; k = juce::jmax (peak + 1, next);
                if (end >= bins) break;
            }
            turn.swap (turnNew);
            for (int c = 0; c < channels; ++c)
            {
                auto& s = last[(size_t) c];
                s = now[(size_t) c];
                for (int k = 0; k < bins; ++k) t[(size_t) k] = s[(size_t) k] * turn[(size_t) k];
                t[0] = t[0].real(); t[(size_t) N / 2] = t[(size_t) N / 2].real();
                for (int k = 1; k < N / 2; ++k) t[(size_t) (N - k)] = std::conj (t[(size_t) k]);
                fft.perform (t.data(), before[(size_t) c].data(), true);
                float* y = out.getWritePointer (c);
                for (int i = 0; i < N; ++i) if (const int k = to + i; k >= 0 && k < outLen) y[k] += before[(size_t) c][(size_t) i].real() * w[(size_t) i] / 1.5f;
            }
        }
    }
    {
        constexpr int N = 512, hop = N / 2;
        const auto w = hann (N);
        for (int m = -1; m * hop < outLen; ++m)
        {
            const int to = m * hop, from = juce::roundToInt (map.source (to + N / 2)) - N / 2;
            for (int c = 0; c < channels; ++c)
            {
                const float* x = p.hits.getReadPointer (c);
                float* y = out.getWritePointer (c);
                for (int i = 0; i < N; ++i) if (const int k = to + i; k >= 0 && k < outLen) y[k] += read (x, from + i) * w[(size_t) i];
            }
        }
    }
    return out;
}
} // namespace stretch
