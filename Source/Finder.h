#pragma once

// Klang-Finder: vergleicht eine Aufnahme mit allen Amp-Profilen und Boxen-IRs der eigenen Sammlung.
// Jeder Amp spielt dafür einmal im Hintergrund dieselbe Gitarren- oder Bassphrase, das Ergebnis bleibt gespeichert;
// die Boxen werden danach nur noch dazugerechnet. Gibt es ein nachgespieltes Riff, hören die besten Amps auch dieses.

#include <juce_audio_formats/juce_audio_formats.h>
#include "NamLibrary.h"
#include "IrLibrary.h"
#include "SoundPrint.h"
#include "BroadPhrase.h"
#include "NotePatterns.h"

namespace lupe
{
// Das Vorbild: eine Aufnahme, von der nur ein Ausschnitt gelesen wird
enum Source { whole = 0, left, right, sides, numSources };           // sides = nur was links und rechts verschieden ist

class Recording
{
public:
    static constexpr int numPeaks = 1200;
    bool open (const juce::File&, juce::String& error);              // liest einmal durch für die Wellenform
    juce::File file;
    double seconds = 0, sampleRate = 0;
    int channels = 0;
    std::vector<float> peaks;

    bool isOpen() const { return seconds > 0; }
    double findStart (double length) const;                          // eine kräftige Stelle als Vorschlag
    static bool readExcerpt (const juce::File&, double start, double length, Source, double targetRate, juce::AudioBuffer<float>& out);
};
juce::AudioFormatManager& formats();
juce::String readablePatterns();

// Zerre auf der Skala von Klangbild Kompass (0 = sauber … 100 = High-Gain), geschätzt aus dem Verhalten
float estimateGain (const Print&, Instrument);

struct Suggestion
{
    juce::File amp, box;                                             // box leer: Im Profil steckt schon eine, oder direct
    bool direct = false;                                             // ganz ohne Box, wie aus der DI-Box (nur Bass)
    juce::String ampName, boxName, ampInfo, boxInfo;
    float gain = 0, tone = 99, total = 99;                           // tone = Abweichung im Klang in dB
    irtools::Curve level {}, boxCurve {};                            // Amp mit der Phrase (absolut), Box
    int percent() const { return juce::roundToInt (100.0 * std::exp (-total * total / 22.0)); }
    irtools::Curve shape() const { auto c = level; for (size_t i = 0; i < c.size(); ++i) c[i] += boxCurve[i]; const float m = irtools::bandMean (c, 100, 5000); for (float& v : c) v = juce::jmax (-90.0f, v - m); return c; }
};

// Die Handschrift der Noten aus einem Klangunterschied herausrechnen: Was davon kommt nur daher, dass das Vorbild
// andere Töne spielt als die eingebaute Phrase? tone = Unterschied in dB, der einem anderen Klang zuzutrauen ist.
inline float noteShare (const NotePatterns& n, int pattern, float tone) { return n.variance[pattern] / (n.variance[pattern] + tone * tone); }
constexpr float toneOfStrangers = 2.2f, toneOfSuggestion = 1.5f;     // beim Suchen; beim Angleichen eines schon passenden Vorschlags
inline irtools::Curve withoutNotes (const irtools::Curve& difference, float tone, Instrument what)
{
    const auto& notes = notePatterns (what);
    auto r = difference;
    for (int p = 0; p < numPatterns; ++p)
    {
        float s = 0;
        for (size_t i = 0; i < r.size(); ++i) s += notes.probe[p][i] * difference[i];
        s *= noteShare (notes, p, tone);
        for (size_t i = 0; i < r.size(); ++i) r[i] -= s * notes.shape[p][i];
    }
    return r;
}

// Klang jedes Amps mit der eingebauten Phrase – einmal gehört, dann auf dem Rechner gemerkt
class SoundCache
{
public:
    static SoundCache& get() { static SoundCache c; return c; }
    bool find (const juce::File&, Instrument, irtools::Curve&);
    void add (const juce::File&, Instrument, const irtools::Curve&);
    void save();
private:
    SoundCache() { load(); }
    void load();
    static juce::String key (const juce::File& f, Instrument what) { return kompass::Cache::key (f) + (what == bass ? "|Bass" : ""); }
    static juce::File file() { return kompass::Cache::folder().getChildFile ("Lupe-Klaenge.bin"); }
    static constexpr int magic = 0x4b4c0002;                         // letzte Stellen: Fassung der Phrase
    juce::CriticalSection lock;
    std::map<juce::String, irtools::Curve> items;
    bool dirty = false;
};

inline irtools::Curve smoothed (const irtools::Curve& c, int half)
{
    irtools::Curve o {};
    for (int i = 0; i < irtools::numPoints; ++i)
    {
        float s = 0;
        for (int k = -half; k <= half; ++k) s += c[(size_t) juce::jlimit (0, irtools::numPoints - 1, i + k)];
        o[(size_t) i] = s / (float) (2 * half + 1);
    }
    return o;
}

class Finder : private juce::Thread
{
public:
    Finder() : juce::Thread ("Klangbild Lupe Suche") {}
    ~Finder() override { stop(); }

    struct Job
    {
        Print print;                                                 // Vorbild
        float gain = 50;                                             // gewünschte Zerre
        Instrument what = guitar;
        std::vector<float> riff;                                     // dieselben Töne trocken nachgespielt, wie sie in den Amp gehen; leer = keins
        float estimated = 50;                                        // Zerre des Vorbilds, mit denselben Bäumen geschätzt wie gleich beim Riff
        bool gainByHand = false;
        std::vector<kompass::EntryPtr> amps;
        std::vector<std::shared_ptr<const IrEntry>> boxes;
    };
    void start (Job);
    void stop() { signalThreadShouldExit(); stopThread (20000); }
    bool isRunning() const { return isThreadRunning(); }
    std::vector<Suggestion> results() const { const juce::ScopedLock sl (lock); return best; }
    // Weitere Boxen für einen Amp, die besten zuerst
    std::vector<Suggestion> otherBoxes (const Suggestion&, int count) const;
    std::atomic<int> version { 0 }, done { 0 }, total { 0 }, numAmps { 0 };      // hinter numAmps kommt der Durchgang mit dem Riff

    static constexpr int maxResults = 12;
    static constexpr float phraseLevel = -24.0f;                     // üblicher Spielpegel am Amp-Eingang
    static constexpr int riffAmps = 40;                              // so viele hören das Riff
    static Print play (const juce::File& amp, const std::vector<float>& phrase, Instrument, const std::function<bool()>& stop);
    // Abweichung in dB; bei anderen Noten um deren Einfluss bereinigt; alle Kurven schon geglättet
    static float toneError (const irtools::Curve& wanted, const irtools::Curve& amp, const irtools::Curve& box, Instrument, bool sameNotes = false);
    // Vorbild, wie es mit den Noten der eingebauten Phrase klänge, verglichen mit have
    static irtools::Curve comparable (const irtools::Curve& wanted, const irtools::Curve& have, Instrument, bool sameNotes = false);
    // Was have zum Vorbild noch fehlt, geglättet und begrenzt
    static irtools::Curve missing (const irtools::Curve& wanted, const irtools::Curve& have, Instrument, bool sameNotes = false);
    static float plainError (const irtools::Curve& wanted, const irtools::Curve& have, Instrument);

private:
    void run() override;
    void judge (const kompass::EntryPtr&, const irtools::Curve& level, const Print* riff = nullptr);
    void inParallel (size_t count, const std::function<void (size_t)>&);
    void merge();

    Job job;
    irtools::Curve wanted {};
    std::vector<irtools::Curve> smooth;                              // geglättete Kurven der Boxen
    std::vector<Suggestion> pool, exact;                             // je Amp die besten Boxen; exact = mit dem Riff gehört
    mutable juce::CriticalSection lock;
    std::vector<Suggestion> best;
    // Die Suche soll das Spielen nicht stören: höchstens die halben Kerne, mit niedrigem Vorrang
    juce::ThreadPool helpers { juce::ThreadPoolOptions{}.withThreadName ("Klangbild Lupe Helfer").withNumberOfThreads (juce::jlimit (1, 4, juce::SystemStats::getNumPhysicalCpus() / 2)).withDesiredThreadPriority (juce::Thread::Priority::low) };
};
} // namespace lupe
