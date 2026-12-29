#include "Finder.h"
#include "NamSlot.h"
#include "GainTrees.h"
#include <set>

namespace lupe
{
juce::AudioFormatManager& formats()
{
    static juce::AudioFormatManager fm;
    static const bool ready = [] { fm.registerBasicFormats(); return true; }();
    juce::ignoreUnused (ready);
    return fm;
}
juce::String readablePatterns() { return formats().getWildcardForAllFormats(); }

//==============================================================================
bool Recording::open (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats().createReaderFor (f));
    if (r == nullptr || r->lengthInSamples < 1 || r->sampleRate < 8000 || r->numChannels == 0) { error = "Nicht lesbar: " + f.getFileName(); return false; }
    if ((double) r->lengthInSamples < 1.5 * r->sampleRate) { error = juce::String::fromUTF8 ("Die Aufnahme ist zu kurz. Ein paar Sekunden sollten es sein"); return false; }
    std::vector<float> p ((size_t) numPeaks, 0.0f);
    constexpr int block = 32768;
    juce::AudioBuffer<float> b ((int) juce::jmin (2u, r->numChannels), block);
    float top = 0;
    for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += block)
    {
        const int n = (int) juce::jmin ((juce::int64) block, r->lengthInSamples - pos);
        if (! r->read (&b, 0, n, pos, true, b.getNumChannels() > 1)) { error = "Nicht lesbar: " + f.getFileName(); return false; }
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < n; ++i)
            {
                const float v = std::abs (b.getSample (c, i));
                if (! std::isfinite (v)) { error = "Fehlerhafte Datei: " + f.getFileName(); return false; }
                auto& q = p[(size_t) ((pos + i) * numPeaks / r->lengthInSamples)];
                q = juce::jmax (q, v); top = juce::jmax (top, v);
            }
    }
    if (top < 1.0e-4f) { error = "In dieser Aufnahme ist nichts zu hören"; error = juce::String::fromUTF8 ("In dieser Aufnahme ist nichts zu hören"); return false; }
    for (float& v : p) v /= top;
    file = f; seconds = (double) r->lengthInSamples / r->sampleRate; sampleRate = r->sampleRate; channels = (int) r->numChannels; peaks = std::move (p);
    return true;
}

double Recording::findStart (double length) const
{
    if (seconds <= length) return 0;
    const int w = juce::jlimit (1, numPeaks, (int) (length / seconds * numPeaks));
    double best = -1; int at = 0;
    for (int i = 0; i + w <= numPeaks; i += juce::jmax (1, w / 4))
    {
        double s = 0;
        for (int k = 0; k < w; ++k) s += peaks[(size_t) (i + k)];
        if (s > best) { best = s; at = i; }
    }
    return (double) at / numPeaks * seconds;
}

bool Recording::readExcerpt (const juce::File& f, double start, double length, Source source, double targetRate, juce::AudioBuffer<float>& out)
{
    std::unique_ptr<juce::AudioFormatReader> r (formats().createReaderFor (f));
    if (r == nullptr || r->sampleRate < 8000) return false;
    const auto from = juce::jlimit ((juce::int64) 0, r->lengthInSamples, (juce::int64) (start * r->sampleRate));
    const int n = (int) juce::jmin (r->lengthInSamples - from, (juce::int64) (juce::jlimit (0.5, 30.0, length) * r->sampleRate));
    if (n < 4096) return false;
    juce::AudioBuffer<float> b (2, n);
    if (! r->read (&b, 0, n, from, true, true)) return false;
    if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n);
    out.setSize (2, 0);
    for (int c = 0; c < 2; ++c)
    {
        irtools::Buf x ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const float l = b.getSample (0, i), q = b.getSample (1, i);
            const float v = source == left ? l : source == right ? q : source == sides ? 0.5f * (l - q) : b.getSample (c, i);
            x[(size_t) i] = std::isfinite (v) ? v : 0.0f;
        }
        x = irtools::resample (x, r->sampleRate / targetRate);
        if (c == 0) out.setSize (2, (int) x.size());
        out.copyFrom (c, 0, x.data(), juce::jmin (out.getNumSamples(), (int) x.size()));
        if (source != whole) { out.copyFrom (1, 0, out, 0, 0, out.getNumSamples()); break; }
    }
    return true;
}

//==============================================================================
Print Finder::play (const juce::File& amp, const std::vector<float>& phrase, Instrument what, const std::function<bool()>& stop)
{
    constexpr int block = 512;
    juce::String error;
    auto nam = NamSlot::load (amp, rate, block, error);
    if (nam == nullptr) return {};
    std::vector<float> y (phrase.size());
    std::array<double, block> in, res;
    for (size_t p = 0; p < phrase.size(); p += block)
    {
        if (stop && stop()) return {};
        const int n = (int) juce::jmin ((size_t) block, phrase.size() - p);
        for (int i = 0; i < n; ++i) in[(size_t) i] = phrase[p + (size_t) i];
        nam->process (in.data(), res.data(), n);
        for (int i = 0; i < n; ++i) y[p + (size_t) i] = std::isfinite (res[(size_t) i]) ? (float) res[(size_t) i] : 0.0f;
    }
    return makePrint (y.data(), (int) y.size(), what);
}

static const std::array<float, irtools::numPoints>& toneWeight (Instrument what)      // Summe 1; an den Rändern halb gewichtet
{
    static const auto make = [] (double lo, double lo2, double hi2, double hi)
    {
        std::array<float, irtools::numPoints> v {};
        float s = 0;
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i);
            v[(size_t) i] = f < lo || f > hi ? 0.0f : f < lo2 || f > hi2 ? 0.5f : 1.0f;
            s += v[(size_t) i];
        }
        for (float& x : v) x /= s;
        return v;
    };
    static const auto g = make (80, 120, 6500, 9000), b = make (38, 55, 3500, 5000);
    return what == bass ? b : g;
}

irtools::Curve Finder::comparable (const irtools::Curve& wanted, const irtools::Curve& have, Instrument what, bool same)
{
    const auto a = smoothed (wanted, 3), b = smoothed (have, 3);
    const auto& w = toneWeight (what);
    irtools::Curve d {};
    float m = 0;
    for (size_t i = 0; i < d.size(); ++i) { d[i] = a[i] - b[i]; m += w[i] * d[i]; }
    for (float& v : d) v -= m;
    if (! same) d = withoutNotes (d, toneOfSuggestion, what);
    for (size_t i = 0; i < d.size(); ++i) d[i] += b[i];
    return d;
}

irtools::Curve Finder::missing (const irtools::Curve& wanted, const irtools::Curve& have, Instrument what, bool same)
{
    const auto a = comparable (wanted, have, what, same), b = smoothed (have, 3);
    irtools::Curve d {};
    for (int i = 0; i < irtools::numPoints; ++i)
    {
        const double f = irtools::pointFreq (i);
        const float edge = (float) (juce::jlimit (0.0, 1.0, std::log2 (f / (what == bass ? 25.0 : 45.0)) / 0.8) * juce::jlimit (0.0, 1.0, std::log2 (15000.0 / f) / 0.8));
        // Mit denselben Tönen ist der Unterschied verlässlich, dann darf die Angleichung mehr
        d[(size_t) i] = juce::jlimit (same ? -18.0f : -14.0f, f > 7000 ? (same ? 6.0f : 4.0f) : (same ? 14.0f : 9.0f), a[(size_t) i] - b[(size_t) i]) * edge;
    }
    return smoothed (d, 2);
}

float Finder::plainError (const irtools::Curve& wanted, const irtools::Curve& have, Instrument what)
{
    const auto& w = toneWeight (what);
    float m = 0, e = 0;
    for (size_t i = 0; i < w.size(); ++i) m += w[i] * (wanted[i] - have[i]);
    for (size_t i = 0; i < w.size(); ++i) { const float d = wanted[i] - have[i] - m; e += w[i] * d * d; }
    return std::sqrt (e);
}

float Finder::toneError (const irtools::Curve& wanted, const irtools::Curve& amp, const irtools::Curve& box, Instrument what, bool same)
{
    using Shares = std::array<std::array<float, numPatterns>, 2>;
    static const auto shares = [] { Shares v {}; for (int i = 0; i < 2; ++i) for (int p = 0; p < numPatterns; ++p) v[(size_t) i][(size_t) p] = noteShare (notePatterns ((Instrument) i), p, toneOfStrangers); return v; }();
    const auto& share = shares[(size_t) what]; const auto& notes = notePatterns (what);
    const auto& w = toneWeight (what);
    std::array<float, irtools::numPoints> d;
    float m = 0, e = 0;
    for (size_t i = 0; i < d.size(); ++i) { d[i] = wanted[i] - amp[i] - box[i]; m += w[i] * d[i]; }
    for (size_t i = 0; i < d.size(); ++i) { d[i] -= m; e += w[i] * d[i] * d[i]; }
    for (int p = 0; p < numPatterns && ! same; ++p)
    {
        float s = 0;
        for (size_t i = 0; i < d.size(); ++i) s += notes.probe[p][i] * d[i];
        e -= share[(size_t) p] * (2.0f - share[(size_t) p]) * s * s;
    }
    return std::sqrt (juce::jmax (0.0f, e));
}

//==============================================================================
bool SoundCache::find (const juce::File& f, Instrument what, irtools::Curve& c)
{
    const juce::ScopedLock sl (lock);
    const auto it = items.find (key (f, what));
    if (it == items.end()) return false;
    c = it->second;
    return true;
}
void SoundCache::add (const juce::File& f, Instrument what, const irtools::Curve& c) { const juce::ScopedLock sl (lock); items[key (f, what)] = c; dirty = true; }
void SoundCache::save()
{
    const juce::ScopedLock sl (lock);
    if (! dirty) return;
    juce::InterProcessLock ipl ("KlangbildLupeKlaenge");
    const juce::InterProcessLock::ScopedLockType guard (ipl);
    auto mine = items;
    load();                                                          // was ein anderes Fenster inzwischen gehört hat, behalten
    for (auto& [k, v] : mine) items[k] = v;
    file().getParentDirectory().createDirectory();
    const juce::TemporaryFile tmp (file());
    {
        juce::FileOutputStream os (tmp.getFile());
        if (! os.openedOk()) return;
        os.writeInt (magic); os.writeInt ((int) sizeof (irtools::Curve)); os.writeInt ((int) items.size());
        for (auto& [k, v] : items) { os.writeString (k); os.write (v.data(), sizeof (irtools::Curve)); }
        os.flush();
        if (os.getStatus().failed()) return;
    }
    if (tmp.overwriteTargetFileWithTemporary()) dirty = false;
}
void SoundCache::load()
{
    juce::FileInputStream is (file());
    if (! is.openedOk() || is.readInt() != magic || is.readInt() != (int) sizeof (irtools::Curve)) return;
    const int n = is.readInt();
    for (int i = 0; i < n && ! is.isExhausted(); ++i)
    {
        const auto k = is.readString();
        irtools::Curve c;
        if (is.read (c.data(), (int) sizeof (irtools::Curve)) != (int) sizeof (irtools::Curve)) break;
        bool ok = true;
        for (float v : c) ok = ok && std::isfinite (v);
        if (ok) items[k] = c;
    }
}

void Finder::start (Job j)
{
    stop();
    job = std::move (j);
    // Was völlig anders zerrt, muss nicht erst probiert werden
    {
        std::vector<kompass::EntryPtr> near;
        for (auto& e : job.amps) if (std::abs (e->m.gain - job.gain) <= 38.0f) near.push_back (e);
        if (near.size() >= 20) job.amps = std::move (near);
    }
    wanted = smoothed (job.print.shape(), 3);
    pool.clear(); exact.clear();
    { const juce::ScopedLock sl (lock); best.clear(); }
    done = 0; numAmps = (int) job.amps.size(); total = (int) job.amps.size() + (job.riff.empty() ? 0 : juce::jmin (riffAmps, (int) job.amps.size()));
    version++;
    startThread (juce::Thread::Priority::low);
}

void Finder::judge (const kompass::EntryPtr& e, const irtools::Curve& level, const Print* riff)
{
    const bool same = riff != nullptr;
    const auto amp = smoothed (level, 3);
    // Mit dem Riff lässt sich die Zerre an denselben Tönen vergleichen, das ist genauer als der Wert aus der Sammlung
    const float off = same && ! job.gainByHand ? 0.5f * (std::abs (estimateGain (*riff, job.what) - job.estimated) + std::abs (e->m.gain - job.gain)) : std::abs (e->m.gain - job.gain);
    const float gap = juce::jmax (0.0f, off - 5.0f) * 0.06f;
    std::vector<Suggestion> mine;
    Suggestion s;
    s.amp = e->file; s.ampName = e->name; s.gain = e->m.gain; s.level = level;
    s.ampInfo = juce::String (kompass::gainName (e->m.gain)) + (e->gear.isNotEmpty() ? juce::String::fromUTF8 (" · ") + e->gear : juce::String()) + (e->folder.isNotEmpty() ? juce::String::fromUTF8 (" · ") + e->folder : juce::String());
    auto whole = [&] (bool direct)
    {
        s.box = juce::File(); s.boxName = {}; s.boxInfo = {}; s.boxCurve = {}; s.direct = direct;
        s.tone = toneError (wanted, amp, {}, job.what, same);
        s.total = std::sqrt (s.tone * s.tone + gap * gap);
        mine.push_back (s);
    };
    if (e->m.cab > 0.5f) whole (false);
    else
    {
        if (job.what == bass) whole (true);                          // Bass kommt oft ohne Box ins Pult
        s.direct = false;
        std::vector<std::pair<float, const IrEntry*>> r;
        size_t k = 0;
        for (auto& b : job.boxes) r.push_back ({ toneError (wanted, amp, smooth[k++], job.what, same), b.get() });
        const size_t n = juce::jmin ((size_t) 6, r.size());
        std::partial_sort (r.begin(), r.begin() + (std::ptrdiff_t) n, r.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < n; ++i)
        {
            s.box = r[i].second->file; s.boxName = r[i].second->name; s.boxInfo = r[i].second->folder; s.boxCurve = r[i].second->curve;
            s.tone = r[i].first; s.total = std::sqrt (s.tone * s.tone + gap * gap);
            mine.push_back (s);
        }
    }
    const juce::ScopedLock sl (lock);
    auto& to = same ? exact : pool;
    to.insert (to.end(), mine.begin(), mine.end());
    merge();
}

// Die besten Kombinationen, aber abwechslungsreich: jeder Amp höchstens zweimal, jede Box höchstens dreimal
void Finder::merge()
{
    auto& from = exact.empty() ? pool : exact;
    std::stable_sort (from.begin(), from.end(), [] (const Suggestion& a, const Suggestion& b) { return a.total < b.total; });
    std::vector<Suggestion> r;
    std::map<juce::String, int> amps, boxes;
    for (auto& s : from)
    {
        auto& a = amps[s.amp.getFullPathName()]; auto& b = boxes[s.box.getFullPathName()];
        if (a >= (r.size() < 4 ? 1 : 2) || ((s.box != juce::File() || s.direct) && b >= 3)) continue;
        ++a; ++b;
        r.push_back (s);
        if ((int) r.size() >= maxResults) break;
    }
    if (pool.size() > 3000) pool.resize (2000);
    best = std::move (r);
}

std::vector<Suggestion> Finder::otherBoxes (const Suggestion& s, int count) const
{
    std::vector<Suggestion> r;
    const juce::ScopedLock sl (lock);
    for (auto& p : exact.empty() ? pool : exact) if (p.amp == s.amp && (int) r.size() < count) r.push_back (p);
    return r;
}

void Finder::run()
{
    // Zuerst die Amps, deren Zerre am ehesten passt: So stehen die wahrscheinlichsten Vorschläge schnell da
    auto amps = job.amps;
    std::stable_sort (amps.begin(), amps.end(), [this] (const kompass::EntryPtr& a, const kompass::EntryPtr& b) { return std::abs (a->m.gain - job.gain) < std::abs (b->m.gain - job.gain); });
    const auto stopNow = [this] { return threadShouldExit(); };
    const auto phrase = broadPhrase (phraseLevel, job.what);
    smooth.clear();
    for (auto& b : job.boxes) smooth.push_back (smoothed (b->curve, 3));
    std::atomic<int> fresh { 0 };
    inParallel (amps.size(), [&] (size_t i)
    {
        irtools::Curve level;
        bool ok = SoundCache::get().find (amps[i]->file, job.what, level);
        if (! ok)
        {
            const auto p = play (amps[i]->file, phrase, job.what, stopNow);
            if (threadShouldExit()) return;
            if (ok = p.ok; ok) { level = p.level; SoundCache::get().add (amps[i]->file, job.what, level); if (++fresh % 25 == 0) SoundCache::get().save(); }
        }
        if (ok) judge (amps[i], level);
    });
    SoundCache::get().save();

    // Zweiter Durchgang: Die aussichtsreichsten Amps hören das nachgespielte Riff
    if (! job.riff.empty() && ! threadShouldExit())
    {
        std::vector<kompass::EntryPtr> close;
        {
            const juce::ScopedLock sl (lock);
            std::set<juce::String> seen;
            for (auto& s : pool)
                if ((int) close.size() < riffAmps && seen.insert (s.amp.getFullPathName()).second)
                    for (auto& e : amps) if (e->file == s.amp) { close.push_back (e); break; }
        }
        total = (int) (amps.size() + close.size());
        inParallel (close.size(), [&] (size_t i)
        {
            const auto p = play (close[i]->file, job.riff, job.what, stopNow);
            if (p.ok && ! threadShouldExit()) judge (close[i], p.level, &p);
        });
    }
    version++;
}

void Finder::inParallel (size_t count, const std::function<void (size_t)>& what)
{
    std::atomic<size_t> next { 0 };
    std::atomic<int> working { helpers.getNumThreads() };
    for (int k = helpers.getNumThreads(); --k >= 0;)
        helpers.addJob ([&]
        {
            for (size_t i; (i = next++) < count && ! threadShouldExit();) { what (i); ++done; version++; }
            --working;
        });
    while (working.load() > 0) juce::Thread::sleep (10);
}

//==============================================================================
float estimateGain (const Print& p, Instrument what)
{
    return p.ok ? juce::jlimit (0.0f, 100.0f, askTrees (p.traits.data(), what)) : 50.0f;
}
} // namespace lupe
