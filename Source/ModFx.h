#pragma once

// Chorus, Phaser und Tremolo der Lupe: dieselbe Rechnung wie in Klangbild Chorus, Phaser und Vibe.
// Einstellbar sind Tempo und Stärke; was daraus für die einzelnen Regler folgt, steht in „recipe“ und geht so auch ins Preset.

#include <juce_audio_basics/juce_audio_basics.h>
#include "ChorusDsp.h"
#include "PhaserDsp.h"
#include "VibeDsp.h"

namespace mod
{
enum Kind { none = 0, chorusFx, phaserFx, tremoloFx, numKinds };

struct Recipe { float depth = 0, mix = 0, manual = 0; };             // alles in Prozent
inline Recipe recipe (int kind, float strength)                      // strength 0 … 100
{
    switch (kind)
    {
        case chorusFx: return { 20.0f + 0.5f * strength, 0.5f * strength, 30.0f };
        case phaserFx: return { 30.0f + 0.4f * strength, 0.5f * strength, 50.0f };
        default:       return { strength, 100.0f, 0.0f };
    }
}
constexpr float tremoloShape = 2.0f;                                 // 0 … 10 wie in Klangbild Vibe

class Effect
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& l : lines) l.prepare ((int) (0.030 * sr) + 16);
        for (auto& f : lp) { f.reset(); f.set (sr, 6500.0); }
        for (auto& f : lp2) { f.reset(); f.set (sr, 6500.0 * 1.3); }
        for (auto& c : chains) c.reset();
        for (auto& f : phLp) { f.reset(); f.set (sr, 11000.0); }
        for (auto& c : cells) { c.reset(); c.prepare (sr, 2.5, 10.0); }
        phase = 0; active = wanted; fade = 1;
        glide = (float) (1.0 - std::exp (-1.0 / (0.03 * sr)));
        now = target;
    }
    void set (int kind, float rateHz, float strength, bool stereo = true)
    {
        wanted = strength < 0.5f ? (int) none : juce::jlimit (0, (int) numKinds - 1, kind);
        rate = rateHz; wide = stereo;
        if (wanted != none) target = recipe (wanted, strength);
    }
    bool isOn() const { return active != none || wanted != none; }

    void process (float x, float& outL, float& outR) noexcept
    {
        // Anderer Effekt: kurz zum trockenen Signal, dann neu einblenden
        if (wanted != active) { fade -= 1.0f / (0.01f * (float) sr); if (fade <= 0) { fade = 0; active = wanted; now = target; } }
        else if (fade < 1) fade = juce::jmin (1.0f, fade + 1.0f / (0.01f * (float) sr));
        now.depth += (target.depth - now.depth) * glide; now.mix += (target.mix - now.mix) * glide; now.manual += (target.manual - now.manual) * glide;
        phase += rate / sr; if (phase >= 1.0) phase -= 1.0;
        float y[2] = { x, x };
        const float depth = now.depth * 0.01f, mix = now.mix * 0.01f, man = now.manual * 0.01f;
        for (int c = 0; c < (wide ? 2 : 1); ++c)
        {
            const auto i = (size_t) c;
            if (active == chorusFx)
            {
                const double ms = 0.001 * sr, base = (4.0 + 16.0 * man) * ms, dep = (0.2 + 5.5 * depth) * ms;
                float wet = lines[i].read (base + dep * chorus::triangle (phase + 0.25 * c));
                wet = lp2[i].process (lp[i].process (wet));
                lines[i].push (chorus::bbdSat (x));
                y[c] = x * std::cos (mix * juce::MathConstants<float>::halfPi) + wet * std::sin (mix * juce::MathConstants<float>::halfPi);
            }
            else if (active == phaserFx)
            {
                const float a = phaser::apCoef (phaser::centreHz (man + 0.5 * depth * phaser::sine (phase + 0.25 * c)), sr);
                const float wet = phLp[i].process (chains[i].process (phaser::vintageSat (x), a, 4));
                y[c] = (x * (1.0f - mix) + wet * mix) * (1.0f + 0.6f * mix);
            }
            else if (active == tremoloFx)
            {
                const float light = cells[i].process (vibe::lfoShape (phase, tremoloShape * 0.1f));
                y[c] = x * (1.0f - depth * (1.0f - light)) / (1.0f - 0.3f * depth);
                if (c == 0) { y[1] = y[0]; break; }
            }
        }
        if (! wide) y[1] = y[0];
        outL = x + fade * (y[0] - x); outR = x + fade * (y[1] - x);
    }
private:
    double sr = 48000, phase = 0, rate = 1;
    int active = none, wanted = none;
    bool wide = true;
    float fade = 1, glide = 0;
    Recipe now, target;
    std::array<chorus::DelayLine, 2> lines;
    std::array<chorus::LowPass, 2> lp, lp2;
    std::array<phaser::Chain, 2> chains;
    std::array<phaser::LowPass, 2> phLp;
    std::array<vibe::PhotoCell, 2> cells;
};
} // namespace mod
