#pragma once

// Üben: rechnet den Ausschnitt im Hintergrund auf ein langsameres Tempo um und legt ihn als fertige Schleife bereit

#include "Finder.h"
#include "Stretch.h"

namespace lupe
{
class Practice : private juce::Thread
{
public:
    struct Excerpt
    {
        juce::File file;
        double start = 0, length = 0, rate = 0;
        Source source = whole;
        float gain = 1;
        bool operator== (const Excerpt& o) const { return file == o.file && juce::exactlyEqual (start, o.start) && juce::exactlyEqual (length, o.length) && juce::exactlyEqual (rate, o.rate) && source == o.source; }
    };
    static constexpr int slowest = 40, fastest = 100, step = 5;      // Prozent
    static constexpr double rest = 0.4;                              // kurze Pause vor der nächsten Runde

    Practice() : juce::Thread ("Klangbild Lupe Tempo") {}
    ~Practice() override { stopThread (5000); }

    void request (const Excerpt& e, int percent)                     // Message-Thread; die neueste Bestellung gilt
    {
        { const juce::ScopedLock sl (lock); wanted = e; wantedSpeed = percent; ready = 0; }
        busy = true;
        if (! isThreadRunning()) startThread (juce::Thread::Priority::low);
        notify();
    }
    void cancel() { const juce::ScopedLock sl (lock); wantedSpeed = 0; ready = 0; busy = false; }
    bool isBusy() const { return busy.load(); }
    bool collect (juce::AudioBuffer<float>& b, int& percent)         // fertig? Dann abholen
    {
        const juce::ScopedLock sl (lock);
        if (ready == 0) return false;
        std::swap (b, result); percent = ready; ready = 0;
        return true;
    }
private:
    void run() override
    {
        while (! threadShouldExit())
        {
            Excerpt e; int percent;
            { const juce::ScopedLock sl (lock); e = wanted; percent = std::exchange (wantedSpeed, 0); }
            if (percent == 0) { if (! wait (4000)) { const juce::ScopedLock sl (lock); if (wantedSpeed == 0) break; } continue; }
            const auto stop = [this] { const juce::ScopedLock sl (lock); return threadShouldExit() || wantedSpeed != 0; };
            if (! (e == have) || parts.tones.getNumSamples() == 0)
            {
                juce::AudioBuffer<float> b;
                if (! Recording::readExcerpt (e.file, e.start, e.length, e.source, e.rate, b) || b.getNumSamples() == 0) { busy = false; continue; }
                parts = stretch::split (b, stop);
                have = e;
                if (stop()) { have = {}; parts = {}; continue; }
            }
            auto b = stretch::slower (parts, percent * 0.01, stop);
            if (stop()) continue;
            b.applyGain (e.gain);
            const int n = b.getNumSamples(), in = juce::jmin ((int) (0.01 * e.rate), n / 2), out = juce::jmin ((int) (0.03 * e.rate), n / 2);
            b.applyGainRamp (0, in, 0.0f, 1.0f); b.applyGainRamp (n - out, out, 1.0f, 0.0f);
            b.setSize (b.getNumChannels(), n + (int) (rest * e.rate), true, true);
            const juce::ScopedLock sl (lock);
            if (wantedSpeed != 0) continue;
            std::swap (result, b); ready = percent; busy = false;
        }
    }
    juce::CriticalSection lock;
    Excerpt wanted, have;
    stretch::Parts parts;                                            // gilt für have
    juce::AudioBuffer<float> result;
    int wantedSpeed = 0, ready = 0;
    std::atomic<bool> busy { false };
};
} // namespace lupe
