#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
using Attr = juce::AudioParameterFloatAttributes;

juce::String u (const char* s) { return juce::String::fromUTF8 (s); }
juce::String num (double v, int d) { return juce::String (v, d).replaceCharacter ('.', ','); }
float parse (const juce::String& s) { return s.replaceCharacter (',', '.').getFloatValue(); }
Attr text (std::function<juce::String (float)> f)
{
    return Attr().withStringFromValueFunction ([f] (float v, int) { return f (v); })
                 .withValueFromStringFunction ([] (const juce::String& s) { return parse (s) * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); });
}
Attr dbAttr() { return text ([] (float v) { return (v > 0.0f ? "+" : "") + num (v, 1) + " dB"; }); }
Attr hzAttr() { return text ([] (float v) { return v >= 1000.0f ? num (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }); }
juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float n) { return a * std::pow (b / a, n); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float a, float b, float v) { return juce::jlimit (a, b, v); } };
}
constexpr float gateOff = -90.0f, targetLufs = -18.0f;

juce::String pack (const irtools::Curve& c) { return juce::MemoryBlock (c.data(), sizeof (float) * c.size()).toBase64Encoding(); }
bool unpack (const juce::String& s, irtools::Curve& c)
{
    juce::MemoryBlock mb;
    if (s.isEmpty() || ! mb.fromBase64Encoding (s) || mb.getSize() != sizeof (float) * c.size()) return false;
    irtools::Curve r;
    std::memcpy (r.data(), mb.getData(), mb.getSize());
    for (float v : r) if (! std::isfinite (v)) return false;
    c = r;
    return true;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout LupeAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l] (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> r, float def, Attr a)
    { l.add (std::make_unique<APF> (juce::ParameterID { id, 1 }, name, r, def, a)); };
    add ("in", "Eingang", { -20.0f, 20.0f, 0.01f }, 0.0f, dbAttr());
    add ("gate", "Noise Gate", { gateOff, -30.0f, 0.1f }, gateOff,
         Attr().withStringFromValueFunction ([] (float v, int) { return v <= gateOff + 0.05f ? juce::String ("Aus") : juce::String (v, 0) + " dB"; })
               .withValueFromStringFunction ([] (const juce::String& s) { return s.trim().startsWithIgnoreCase ("aus") ? gateOff : parse (s); }));
    add ("match", "Angleichen", { 0.0f, 100.0f, 0.1f }, 35.0f, text ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
    add ("lowcut", "Low Cut", logRange (20.0f, 400.0f), 20.0f, hzAttr());
    add ("highcut", "High Cut", logRange (2000.0f, 20000.0f), 20000.0f, hzAttr());
    add ("out", "Ausgang", { -24.0f, 12.0f, 0.01f }, 0.0f, dbAttr());
    const auto percent = [] (float v) { return v < 0.5f ? juce::String ("Aus") : juce::String (juce::roundToInt (v)) + " %"; };
    add ("echotime", "Echo Zeit", logRange (60.0f, 700.0f), 350.0f, text ([] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; }));
    add ("echorep", "Echo Wiederholungen", { 0.0f, 9.0f, 0.01f }, 3.0f, text ([] (float v) { return num (v, 1); }));
    add ("echomix", "Echo Anteil", { 0.0f, 100.0f, 0.1f }, 0.0f, text (percent));
    add ("halltime", "Hall Zeit", logRange (0.3f, 8.0f), 1.8f, text ([] (float v) { return num (v, 1) + " s"; }));
    add ("hallmix", "Hall Anteil", { 0.0f, 100.0f, 0.1f }, 0.0f, text (percent));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "fx", 1 }, "Effekt", juce::StringArray { "Aus", "Chorus", "Phaser", "Tremolo" }, 0));
    add ("fxrate", "Effekt Tempo", logRange (0.1f, 10.0f), 0.8f, text ([] (float v) { return num (v, v < 3.0f ? 2 : 1) + " Hz"; }));
    add ("fxdepth", u ("Effekt Stärke"), { 0.0f, 100.0f, 0.1f }, 50.0f, text ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }));
    return l;
}

LupeAudioProcessor::LupeAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildLupe", createLayout())
{
    pIn = apvts.getRawParameterValue ("in"); pGate = apvts.getRawParameterValue ("gate"); pMatch = apvts.getRawParameterValue ("match");
    pLow = apvts.getRawParameterValue ("lowcut"); pHigh = apvts.getRawParameterValue ("highcut"); pOut = apvts.getRawParameterValue ("out");
    pEchoTime = apvts.getRawParameterValue ("echotime"); pEchoRep = apvts.getRawParameterValue ("echorep"); pEchoMix = apvts.getRawParameterValue ("echomix");
    pFx = apvts.getRawParameterValue ("fx"); pFxRate = apvts.getRawParameterValue ("fxrate"); pFxDepth = apvts.getRawParameterValue ("fxdepth");
    pHallTime = apvts.getRawParameterValue ("halltime"); pHallMix = apvts.getRawParameterValue ("hallmix");
}

LupeAudioProcessor::~LupeAudioProcessor() { finder.stop(); practice.cancel(); }

bool LupeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono || in == stereo) && (out == mono || out == stereo) && in.size() <= out.size();
}

//==============================================================================
// Lautheit (K-bewertet) aus dem Leistungsspektrum, dahinter noch die Box
float LupeAudioProcessor::loudness (const irtools::Curve& level, const irtools::Buf* ir)
{
    irtools::Curve h {};
    if (ir != nullptr)
    {
        constexpr int order = 13, n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> d ((size_t) n * 2, 0.0f);
        std::copy_n (ir->begin(), juce::jmin ((int) ir->size(), n), d.begin());
        fft.performFrequencyOnlyForwardTransform (d.data(), true);
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i), half = std::pow (2.0, 1.0 / 12.0);
            const int a = juce::jlimit (0, n / 2, (int) std::floor (f / half * n / lupe::rate)), b = juce::jlimit (a, n / 2, (int) std::ceil (f * half * n / lupe::rate));
            double s = 0;
            for (int k = a; k <= b; ++k) s += (double) d[(size_t) k] * d[(size_t) k];
            h[(size_t) i] = (float) (10.0 * std::log10 (s / (b - a + 1) + 1.0e-12));
        }
    }
    double e = 0;
    for (int i = 0; i < irtools::numPoints; ++i)
    {
        const double f = irtools::pointFreq (i), r = f / 38.0, x = f / 1680.0;
        const double k = 10.0 * std::log10 (r * r * r * r / ((1.0 + r * r) * (1.0 + r * r))) + 4.0 * x * x / (1.0 + x * x);      // Hochpass und Höhenanhebung nach BS.1770, angenähert
        e += std::pow (10.0, (level[(size_t) i] + h[(size_t) i] + k) / 10.0);
    }
    return (float) (10.0 * std::log10 (e * std::log (1000.0) / (irtools::numPoints - 1) + 1.0e-12) - 0.691 + 3.01);
}

//==============================================================================
bool LupeAudioProcessor::openRecording (const juce::File& f, juce::String& error)
{
    lupe::Recording r;
    if (! r.open (f, error)) return false;
    ref.recording = std::move (r);
    ref.length = juce::jmin (8.0, ref.recording.seconds);
    ref.start = ref.recording.findStart (ref.length);
    ref.source = lupe::whole;
    ref.wanted = -1;
    roomFollows = true;
    readReference();
    return true;
}

void LupeAudioProcessor::setExcerpt (double start, double length, lupe::Source s)
{
    const double all = ref.recording.seconds;
    ref.length = juce::jlimit (juce::jmin (2.0, all), juce::jmin (20.0, all), length);
    ref.start = juce::jlimit (0.0, juce::jmax (0.0, all - ref.length), start);
    ref.source = s;
    readReference();
}

void LupeAudioProcessor::setInstrument (lupe::Instrument i)
{
    if (i == what) return;
    what = i;
    finder.stop();
    dropRiff();
    readReference();
}

void LupeAudioProcessor::readReference()
{
    ref.print = {}; ref.notes.clear(); ref.room = {}; ref.effect = {};
    juce::AudioBuffer<float> b;
    if (ref.recording.isOpen() && lupe::Recording::readExcerpt (ref.recording.file, ref.start, ref.length, ref.source, lupe::rate, b))
    {
        // Der Effekt steht oft nur auf einer Seite oder läuft dort versetzt, deshalb jede Seite für sich anhören
        float same = 0, apart = 0;
        for (int i = 0; i < b.getNumSamples(); ++i) { const float m = b.getSample (0, i) + b.getSample (1, i), s = b.getSample (0, i) - b.getSample (1, i); same += m * m; apart += s * s; }
        auto fx = mod::hear (b.getReadPointer (0), b.getNumSamples());
        if (apart > 0.01f * same) { const auto other = mod::hear (b.getReadPointer (1), b.getNumSamples()); if (other.sure > fx.sure) fx = other; }
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f * (b.getSample (0, i) + b.getSample (1, i)));
        const float* x = b.getReadPointer (0); const int n = b.getNumSamples();
        ref.print = lupe::makePrint (x, n, what);
        if (ref.print.ok)
        {
            ref.estimated = lupe::estimateGain (ref.print, what);
            ref.notes = lupe::makeNotes (x, n);
            ref.room = room::listen (x, n);
            room::judge (ref.room);
            ref.effect = fx;
            if (roomFollows) useHeardRoom();
        }
    }
    riff.match = lupe::sameNotes (riff.notes, ref.notes);
    refStale = true;
    if (practising.load()) { if (ref.print.ok) { practiceOrdered = 0; practice.request (practiceExcerpt(), practiceSpeed); } else setPractice (false); }
    else if (hearing.load()) loadReferenceAudio();
    compare();
    changed();
}

void LupeAudioProcessor::setParam (const char* id, float v)
{
    auto* p = apvts.getParameter (id);
    const float n = p->convertTo0to1 (v);
    if (juce::approximatelyEqual (n, p->getValue())) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture();
}

void LupeAudioProcessor::useHeardRoom()
{
    roomFollows = true;
    if (! ref.room.ok) return;
    const auto s = ref.room.settings;
    if (s.echoMix > 0) { setParam ("echotime", s.echoMs); setParam ("echorep", s.echoRepeat); }
    if (s.hallMix > 0) setParam ("halltime", s.hallSeconds);
    setParam ("echomix", s.echoMix); setParam ("hallmix", s.hallMix);
    setParam ("fx", (float) ref.effect.kind);
    if (ref.effect.kind != mod::none) { setParam ("fxrate", ref.effect.rate); setParam ("fxdepth", ref.effect.strength); }
    changed();
}

//==============================================================================
std::vector<float> LupeAudioProcessor::riffAtAmp() const
{
    auto x = riff.dry;
    const float g = juce::Decibels::decibelsToGain (pIn->load());
    for (float& v : x) v *= g;
    return x;
}

void LupeAudioProcessor::compare()
{
    if (! choice.loaded) return;
    choice.exact = false;
    if (riff.fits())
    {
        // Der Amp spielt das Riff nur neu, wenn sich Amp, Riff oder Eingang geändert haben
        const auto key = choice.s.amp.getFullPathName() + "|" + juce::String (riff.number) + "|" + juce::String (pIn->load(), 1) + "|" + juce::String ((int) what);
        if (key != choice.riffKey)
            if (const auto p = lupe::Finder::play (choice.s.amp, riffAtAmp(), what, {}); p.ok) { choice.riff = p.level; choice.riffKey = key; }
        choice.exact = key == choice.riffKey;
    }
    if (ref.print.ok) choice.eq = lupe::Finder::missing (ref.print.shape(), choice.shape(), what, choice.exact);
    updateMatch();
}

bool LupeAudioProcessor::finishRiff()
{
    double rate = sr;
    auto x = irtools::resample (take.take (rate), rate / lupe::rate);
    auto notes = lupe::makeNotes (x.data(), (int) x.size());
    if (notes.empty()) return false;
    riff.dry = std::move (x); riff.notes = std::move (notes); riff.number = ++riffCount;
    riff.match = lupe::sameNotes (riff.notes, ref.notes);

    // Aufheben, damit es beim nächsten Öffnen des Projekts noch da ist; die ältesten räumt die Lupe weg
    auto dir = riffFolder(); dir.createDirectory();
    auto old = dir.findChildFiles (juce::File::findFiles, false, "*.flac");
    if (old.size() > 60)
    {
        std::sort (old.begin(), old.end(), [] (const juce::File& a, const juce::File& b) { return a.getLastModificationTime() < b.getLastModificationTime(); });
        for (int i = 0; i < old.size() - 60; ++i) old[i].deleteFile();
    }
    riff.file = dir.getChildFile ("Riff-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt (0xffff)) + ".flac");
    bool ok = false;
    if (auto os = riff.file.createOutputStream())
    {
        juce::FlacAudioFormat fmt;
        if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), lupe::rate, 1, 24, {}, 5)); w != nullptr)
        {
            os.release();
            const float* d = riff.dry.data();
            ok = w->writeFromFloatArrays (&d, 1, (int) riff.dry.size());
        }
    }
    if (! ok) riff.file = juce::File();
    if (riff.fits()) setParam ("match", 100.0f);                     // jetzt ist der Unterschied verlässlich
    compare();
    changed();
    return true;
}

bool LupeAudioProcessor::loadRiff (const juce::File& f)
{
    riff = {};
    juce::FlacAudioFormat fmt;
    std::unique_ptr<juce::AudioFormatReader> r (f.existsAsFile() ? fmt.createReaderFor (f.createInputStream().release(), true) : nullptr);
    if (r == nullptr || r->lengthInSamples < 48000 || r->lengthInSamples > 48000 * 30 || std::abs (r->sampleRate - lupe::rate) > 1.0) return false;
    juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
    if (! r->read (&b, 0, b.getNumSamples(), 0, true, false)) return false;
    riff.dry.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    riff.notes = lupe::makeNotes (riff.dry.data(), (int) riff.dry.size());
    riff.match = lupe::sameNotes (riff.notes, ref.notes);
    riff.file = f; riff.number = ++riffCount;
    return true;
}

void LupeAudioProcessor::dropRiff()
{
    take.cancel();
    if (riff.dry.empty()) return;
    const bool was = riff.fits();
    riff = {};
    if (was && juce::approximatelyEqual (value ("match"), 100.0f)) setParam ("match", 35.0f);
    compare();
    changed();
}

juce::String LupeAudioProcessor::startSearch()
{
    if (! ref.print.ok) return ref.recording.isOpen() ? u ("In diesem Ausschnitt ist zu wenig zu hören") : u ("Erst eine Aufnahme laden");
    lupe::Finder::Job j;
    kompass::hidden().reload(); IrLibrary::hidden().reload();
    for (auto& e : amps.snapshot()) if (e->measured && ! e->broken && ! gainrun::isSeriesFile (e->file) && ! kompass::hidden().has (e->file)) j.amps.push_back (e);
    for (auto& e : boxes.snapshot()) if (e->stations == 0 && ! IrLibrary::hidden().has (e->file)) j.boxes.push_back (e);
    if (j.amps.empty()) return amps.isScanning() ? u ("Deine Amps werden noch gemessen, einen Moment bitte") : u ("Wähle erst den Ordner mit deinen Amp-Profilen");
    if (j.boxes.empty()) return boxes.isScanning() ? u ("Deine Boxen werden noch gelesen, einen Moment bitte") : u ("Wähle erst den Ordner mit deinen Boxen-IRs");

    j.print = ref.print; j.gain = ref.gain(); j.what = what;
    j.estimated = ref.estimated; j.gainByHand = ref.wanted >= 0;
    if (riff.fits()) j.riff = riffAtAmp();
    finder.start (std::move (j));
    return {};
}

//==============================================================================
bool LupeAudioProcessor::choose (const lupe::Suggestion& s)
{
    juce::String error;
    auto fresh = NamSlot::load (s.amp, sr, maxBlock, error);
    irtools::Buf ir; double r = lupe::rate;
    if (fresh == nullptr) error = "Nicht lesbar: " + s.amp.getFileName();
    else if (s.box != juce::File() && ! IrLibrary::read (s.box, ir, r)) { error = "Nicht lesbar: " + s.box.getFileName(); fresh = nullptr; }
    if (fresh == nullptr) { choice.error = error; changed(); return false; }

    boxIr = irtools::resample (ir, r / lupe::rate);
    choice.loaded = true; choice.s = s; choice.error = {};
    choice.heard = withOwnPlaying (s);
    compare();
    {
        const juce::SpinLock::ScopedLockType sl (ampLock);
        std::swap (amp, fresh);
    }
    swapFade.changed();
    active = true;
    if (amp->getLatency() != getLatencySamples()) setLatencySamples (amp->getLatency());
    kompass::rememberAmp (s.amp);
    changed();
    return true;
}

// „Gleich laut“ heißt: bei deinem Spiel. Dafür hört der Amp deine letzten Takte kurz an
irtools::Curve LupeAudioProcessor::withOwnPlaying (const lupe::Suggestion& s) const
{
    const auto p = recorder.latest();
    if (p.getNumSamples() == 0) return s.level;
    const int n = juce::jmin (p.getNumSamples(), (int) (4.0 * sr));
    std::vector<float> x (p.getReadPointer (0) + p.getNumSamples() - n, p.getReadPointer (0) + p.getNumSamples());
    const float g = juce::Decibels::decibelsToGain (pIn->load());
    for (float& v : x) v *= g;
    const auto r = lupe::Finder::play (s.amp, irtools::resample (x, sr / lupe::rate), what, {});
    return r.ok ? r.level : s.level;
}

mic::Series LupeAudioProcessor::series() const
{
    mic::Series m;
    m.stations.push_back (mic::makeStation ("Box", boxIr.empty() ? irtools::Buf { 1.0f } : boxIr, mic::rate));
    // dieselbe Box mit der Angleichung obendrauf
    const juce::dsp::FFT fft (mic::order);
    auto l = mic::logSpectrum (m.stations[0].ir, fft);
    for (int i = 0; i < mic::fftSize; ++i)
    {
        const double f = juce::jmax (1.0, (double) juce::jmin (i, mic::fftSize - i) * mic::rate / mic::fftSize);
        const double x = juce::jlimit (0.0, (double) irtools::numPoints - 1.001, std::log (f / 20.0) / std::log (1000.0) * (irtools::numPoints - 1));
        const size_t k = (size_t) x;
        l[(size_t) i] += (choice.eq[k] + (float) (x - (double) k) * (choice.eq[k + 1] - choice.eq[k])) * 0.115129f;
    }
    m.stations.push_back ({ "Angeglichen", mic::fromLogSpectrum (l, fft) });
    return m;
}

void LupeAudioProcessor::updateMatch()
{
    if (! choice.loaded) return;
    const auto m = series();
    gain0 = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 40.0f, targetLufs - loudness (choice.heard, &m.stations[0].ir)));
    gain1 = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 40.0f, targetLufs - loudness (choice.heard, &m.stations[1].ir)));
    fir.set (m.grid(), sr);
}

juce::String LupeAudioProcessor::save (const juce::String& name, juce::String& error)
{
    if (! choice.loaded) { error = u ("Erst einen Vorschlag anklicken"); return {}; }
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) { error = "Der Name fehlt"; return {}; }

    // 1. Box samt Angleichung als IR
    const auto g = series().grid();
    const float x = value ("match") * 0.01f * (float) (g.size() - 1);
    const size_t i = juce::jmin (g.size() - 1, (size_t) x), k = juce::jmin (g.size() - 1, i + 1);
    auto ir = g[i];
    for (size_t j = 0; j < ir.size(); ++j) ir[j] += (x - (float) i) * (g[k][j] - ir[j]);
    float top = 1.0e-9f;
    for (float v : ir) top = juce::jmax (top, std::abs (v));
    juce::AudioBuffer<float> b (1, (int) ir.size());
    for (int j = 0; j < b.getNumSamples(); ++j) b.setSample (0, j, ir[(size_t) j] * 0.9f / top);
    const auto root = boxes.getRoot().isDirectory() ? boxes.getRoot() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    const auto wav = root.getChildFile ("Klangbild Lupe").getChildFile (clean + ".wav");
    if (! wav.getParentDirectory().createDirectory()) { error = "Ordner nicht beschreibbar: " + wav.getParentDirectory().getFullPathName(); return {}; }
    {
        const juce::TemporaryFile tmp (wav);
        bool ok = false;
        if (auto os = tmp.getFile().createOutputStream())
        {
            juce::WavAudioFormat fmt;
            if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), mic::rate, 1, 24, {}, 0)); w != nullptr)
            {
                os.release();
                ok = w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
        }
        if (! ok || ! tmp.overwriteTargetFileWithTemporary()) { error = "Sichern fehlgeschlagen: " + wav.getFileName(); return {}; }
    }

    // 2. Presets für Klangbild Duo und Box, auch als Module im Kanalzug
    auto preset = [&] (const char* device, const juce::File& path, std::initializer_list<std::pair<const char*, float>> values)
    {
        juce::ValueTree t (juce::String ("Klangbild") + device);
        for (auto& [id, v] : values)
        {
            juce::ValueTree p ("PARAM");
            p.setProperty ("id", id, nullptr); p.setProperty ("value", v, nullptr);
            t.appendChild (p, nullptr);
        }
        if (path != juce::File())
        {
            t.setProperty ("pathA", path.getFullPathName(), nullptr);
            t.setProperty ("pathB", juce::String(), nullptr);
        }
        juce::MemoryBlock mb;
        if (auto xml = t.createXml()) copyXmlToBinary (*xml, mb);
        const auto dir = kb::PresetBar::rootFolder().getChildFile (device);
        return dir.createDirectory().wasOk() && dir.getChildFile (clean + ".kbpreset").replaceWithData (mb.getData(), mb.getSize());
    };
    bool ok = preset ("Duo", choice.s.amp, { { "blend", 0.0f }, { "in", value ("in") }, { "gate", value ("gate") } })
                 && preset ("Box", wav, { { "blend", 0.0f }, { "lowcut", value ("lowcut") }, { "highcut", value ("highcut") } });
    const float em = value ("echomix"), hm = value ("hallmix");
    if (em >= 0.5f)
        ok = preset ("Echo", {}, { { "time", value ("echotime") }, { "sync", 0.0f }, { "division", 0.0f }, { "heads", 0.0f }, { "feedback", value ("echorep") }, { "age", room::echoAge },
                                   { "drive", room::echoDrive }, { "tone", room::echoTone }, { "mix", em }, { "stereo", 0.0f }, { "send", 0.0f } }) && ok;
    if (hm >= 0.5f)
        ok = preset ("Platte", {}, { { "decay", value ("halltime") }, { "predelay", room::hallPre }, { "damping", room::hallDamping }, { "lowcut", room::hallLowCut }, { "width", room::hallWidth },
                                     { "modulation", room::hallMod }, { "on", 1.0f }, { "mix", hm } }) && ok;
    if (em >= 0.5f || hm >= 0.5f)                    // im Kanalzug sitzt beides im Modul Raum, dort mit Federhall
        ok = preset ("Raum", {}, { { "d_on", 0.0f }, { "e_on", em >= 0.5f ? 1.0f : 0.0f }, { "e_time", value ("echotime") }, { "e_sync", 0.0f }, { "e_fb", juce::jmin (90.0f, value ("echorep") * room::raumFeedback) },
                                   { "e_tone", 45.0f }, { "e_wow", 15.0f }, { "e_mix", juce::jmin (100.0f, em * room::raumEcho) }, { "e_pp", 0.0f }, { "s_on", hm >= 0.5f ? 1.0f : 0.0f }, { "s_dwell", 25.0f },
                                   { "s_decay", juce::jlimit (0.5f, 5.0f, value ("halltime")) }, { "s_tone", 45.0f }, { "s_mix", juce::jmin (100.0f, 100.0f * room::raumHall * std::tan (juce::jmin (90.0f, hm) * 0.01f * juce::MathConstants<float>::halfPi)) }, { "out", 0.0f } }) && ok;
    if (const int kind = juce::roundToInt (value ("fx")); kind != mod::none && value ("fxdepth") >= 0.5f)
    {
        const auto r = mod::recipe (kind, value ("fxdepth"));
        const float hz = value ("fxrate");
        ok = (kind == mod::chorusFx ? preset ("Chorus", {}, { { "mode", 0.0f }, { "speed", hz }, { "sync", 0.0f }, { "division", 2.0f }, { "depth", r.depth }, { "manual", r.manual }, { "feedback", 0.0f }, { "mix", r.mix }, { "stereo", 1.0f }, { "bbd", 1.0f }, { "out", 0.0f } })
            : kind == mod::phaserFx ? preset ("Phaser", {}, { { "stages", 0.0f }, { "speed", hz }, { "sync", 0.0f }, { "division", 2.0f }, { "depth", r.depth }, { "manual", r.manual }, { "feedback", 0.0f }, { "mix", r.mix }, { "stereo", 1.0f }, { "vintage", 1.0f }, { "out", 0.0f } })
                                    : preset ("Vibe", {}, { { "mode", 0.0f }, { "speed", juce::jlimit (0.3f, 12.0f, hz) }, { "sync", 0.0f }, { "division", 3.0f }, { "depth", r.depth }, { "shape", mod::tremoloShape }, { "stereo", 0.0f }, { "out", 0.0f } })) && ok;
    }
    if (! ok) { error = "Die Box ist gesichert, aber die Presets nicht"; return {}; }
    {
        auto& r = IrLibrary::ratings();
        r.reload();
        if (r.get (wav).isEmpty()) r.set (wav, 0, u ("Für ") + choice.s.ampName + (ref.recording.isOpen() ? u (", nach ") + ref.recording.file.getFileNameWithoutExtension() : juce::String()));
    }
    if (boxes.getRoot().isDirectory()) boxes.scan (boxes.getRoot());
    return clean;
}

//==============================================================================
void LupeAudioProcessor::setLoop (bool on)
{
    if (on == looping.load()) return;
    if (on)
    {
        auto p = recorder.latest();
        ownLoop = p.getNumSamples() > 0;
        if (! ownLoop) p = what == lupe::bass ? live::testBass (sr) : live::testGuitar (sr);
        std::vector<float> fresh (p.getReadPointer (0), p.getReadPointer (0) + p.getNumSamples());
        const int f = juce::jmin ((int) (0.01 * sr), (int) fresh.size() / 2);
        for (int i = 0; i < f; ++i) { const float g = (float) i / (float) f; fresh[(size_t) i] *= g; fresh[fresh.size() - 1 - (size_t) i] *= g; }
        const juce::SpinLock::ScopedLockType spin (loopLock);
        loop.swap (fresh); loopPos = 0;
    }
    looping = on;
    changed();
}

void LupeAudioProcessor::loadReferenceAudio()
{
    juce::AudioBuffer<float> b;
    if (ref.recording.isOpen() && lupe::Recording::readExcerpt (ref.recording.file, ref.start, ref.length, ref.source, sr, b))
    {
        b.applyGain (juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 40.0f, targetLufs - loudness (ref.print.level, nullptr))));
        const int f = juce::jmin ((int) (0.02 * sr), b.getNumSamples() / 2);
        b.applyGainRamp (0, f, 0.0f, 1.0f); b.applyGainRamp (b.getNumSamples() - f, f, 1.0f, 0.0f);
    }
    else b.setSize (2, 0);
    const juce::SpinLock::ScopedLockType spin (loopLock);
    std::swap (refAudio, b); refPos = 0; refSwap = 0;
    refStale = false;
}

//==============================================================================
lupe::Practice::Excerpt LupeAudioProcessor::practiceExcerpt() const
{
    lupe::Practice::Excerpt e;
    e.file = ref.recording.file; e.start = ref.start; e.length = ref.length; e.source = ref.source; e.rate = sr;
    e.gain = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 40.0f, targetLufs - loudness (ref.print.level, nullptr)));
    return e;
}

void LupeAudioProcessor::setPractice (bool on)
{
    if (on && ! ref.print.ok) on = false;
    if (on == practising.load()) return;
    if (on)
    {
        looping = false;                             // jetzt spielst du selbst
        hearing = false;                             // erst zu hören, wenn das neue Tempo gerechnet ist
        practising = true; practiceOrdered = 0; refWraps = 0;
        practice.request (practiceExcerpt(), practiceSpeed);
    }
    else
    {
        practice.cancel();
        hearing = false; practising = false; practiceOrdered = 0;
        refStale = true;
    }
    changed();
}

void LupeAudioProcessor::setPracticeSpeed (int percent)
{
    percent = juce::jlimit (lupe::Practice::slowest, lupe::Practice::fastest, percent);
    if (percent == practiceSpeed) return;
    practiceSpeed = percent; practiceOrdered = 0; refWraps = 0;
    if (practising.load()) practice.request (practiceExcerpt(), percent);
}

void LupeAudioProcessor::practiceTick()
{
    if (! practising.load()) return;
    juce::AudioBuffer<float> b; int percent = 0;
    if (practice.collect (b, percent))
    {
        const juce::SpinLock::ScopedLockType spin (loopLock);
        if (! hearing.load()) { std::swap (refAudio, b); refPos = 0; refSwap = 0; refWraps = 0; hearing = true; }
        else { std::swap (refNext, b); refSwap = percent == practiceOrdered ? 2 : 1; }
        practiceArrived = percent == practiceOrdered;
        version++;
    }
    // Schneller werden: Während der letzten Runde wird das nächste Tempo schon gerechnet
    const int next = juce::jmin (practiceSpeed + lupe::Practice::step, (int) lupe::Practice::fastest);
    if (practiceOrdered > 0 && practiceArrived && refSwap.load() == 0)
    {
        practiceSpeed = practiceOrdered; practiceOrdered = 0; refWraps = 0;
        version++;
    }
    else if (practiceFaster && practiceOrdered == 0 && hearing.load() && next > practiceSpeed && refSwap.load() == 0 && refWraps.load() >= roundsPerSpeed - 1)
    {
        practiceOrdered = next; practiceArrived = false;
        practice.request (practiceExcerpt(), next);
    }
}

void LupeAudioProcessor::hearReference (bool on)
{
    if (practising.load()) setPractice (false);
    if (on && ! ref.print.ok) on = false;
    if (on && refStale) loadReferenceAudio();
    hearing = on;
    changed();
}

//==============================================================================
void LupeAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const bool rateChanged = std::abs (sampleRate - sr) > 0.5;
    sr = sampleRate;
    maxBlock = juce::jmax (32, samplesPerBlock);
    if (rateChanged) { looping = false; practice.cancel(); practising = false; hearing = false; refStale = true; changed(); }
    inD.assign ((size_t) maxBlock, 0.0); outD.assign ((size_t) maxBlock, 0.0); work.assign ((size_t) maxBlock, 0.0f);
    {
        const juce::SpinLock::ScopedLockType sl (ampLock);
        if (amp != nullptr) amp->prepare (sr, maxBlock);
    }
    const int lat = amp != nullptr ? amp->getLatency() : 0;
    if (lat != getLatencySamples()) setLatencySamples (lat);
    fir.prepare (sr);
    updateMatch();
    swapFade.prepare (sr);
    auto init = [this] (juce::SmoothedValue<float>& s, float v, double t = 0.02) { s.reset (sr, t); s.setCurrentAndTargetValue (v); };
    init (smIn, juce::Decibels::decibelsToGain (value ("in")));
    init (smOut, juce::Decibels::decibelsToGain (value ("out")));
    init (smLoop, looping.load() ? 1.0f : 0.0f);
    init (smRef, hearing.load() ? 1.0f : 0.0f);
    init (smKeep, practising.load() ? 1.0f : 0.0f); init (smRefLevel, practising.load() ? practiceLevel.load() : 1.0f); init (smRefFade, 1.0f, 0.006);
    const float m = value ("match") * 0.01f;
    effect.set (juce::roundToInt (pFx->load()), pFxRate->load(), pFxDepth->load()); effect.prepare (sr);
    echo.prepare (sr); hall.prepare (sr);
    echo.setTime (pEchoTime->load()); echo.setFeedback (pEchoRep->load()); hall.setTime (pHallTime->load());
    init (smEcho, pEchoMix->load() * 0.01f);
    init (smDry, std::cos (pHallMix->load() * 0.01f * juce::MathConstants<float>::halfPi)); init (smWet, std::sin (pHallMix->load() * 0.01f * juce::MathConstants<float>::halfPi));
    init (smNorm, active ? gain0 * std::pow (gain1 / gain0, m) : 1.0f, 0.04);
    for (auto& s : cutState) s.reset();
    cutNow = { -1, -1 };
    recorder.prepare (sr);
    gateEnv = 0; gateGain = 1; gateHold = 0; gateIsOpen = true;
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuStateL = vuStateR = 0;
}

void LupeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels(), total = buffer.getNumSamples();
    if (inCh == 0 || outCh == 0 || total == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = outCh > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* inR = inCh > 1 ? buffer.getReadPointer (1) : nullptr;
    const bool loopOn = looping.load(), refOn = hearing.load(), on = active.load();
    if (! loopOn && ! refOn) recorder.feed (L, inR != nullptr ? inR : L, total);
    if (! loopOn) take.feed (L, inR != nullptr ? inR : L, total);
    echo.setTime (pEchoTime->load()); echo.setFeedback (pEchoRep->load()); hall.setTime (pHallTime->load());
    effect.set (juce::roundToInt (pFx->load()), pFxRate->load(), pFxDepth->load());
    const bool fxOn = effect.isOn();
    smEcho.setTargetValue (pEchoMix->load() * 0.01f);
    smDry.setTargetValue (std::cos (pHallMix->load() * 0.01f * juce::MathConstants<float>::halfPi)); smWet.setTargetValue (std::sin (pHallMix->load() * 0.01f * juce::MathConstants<float>::halfPi));

    const float match = pMatch->load() * 0.01f, g0 = gain0.load(), g1 = gain1.load();
    smIn.setTargetValue (juce::Decibels::decibelsToGain (pIn->load()));
    smOut.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    smLoop.setTargetValue (loopOn ? 1.0f : 0.0f);
    smRef.setTargetValue (refOn ? 1.0f : 0.0f);
    const bool own = practising.load();              // beim Üben hörst du dich weiter
    smKeep.setTargetValue (own ? 1.0f : 0.0f);
    smRefLevel.setTargetValue (own ? practiceLevel.load() * practiceLevel.load() * 1.4f : 1.0f);
    if (refOn && refSwap.load() == 1) smRefFade.setTargetValue (0.0f);
    smNorm.setTargetValue (on ? g0 * std::pow (g1 / g0, match) : 1.0f);
    const float gateDb = pGate->load(), gateThr = juce::Decibels::decibelsToGain (gateDb);
    const bool gateOn = gateDb > gateOff + 0.05f;
    const float gateRel = std::exp (-1.0f / (0.05f * (float) sr)), gainAtt = 1.0f - std::exp (-1.0f / (0.001f * (float) sr)), gainRel = 1.0f - std::exp (-1.0f / (0.08f * (float) sr));

    bool locked = ampLock.tryEnter();                // wird nur zum Zeigertausch gehalten
    for (int i = 0; i < 2000 && ! locked; ++i) locked = ampLock.tryEnter();
    const juce::ScopeGuard unlock { [&] { if (locked) ampLock.exit(); } };
    NamSlot* nam = locked ? amp.get() : nullptr;
    if (swapFade.begin()) smNorm.setCurrentAndTargetValue (smNorm.getTargetValue());
    const juce::SpinLock::ScopedTryLockType ll (loopLock);

    float peakL = 0, peakR = 0;
    for (int pos = 0; pos < total;)
    {
        const int n = juce::jmin (maxBlock, total - pos, 256);
        for (int i = 0; i < n; ++i)
        {
            float x = inR != nullptr ? 0.5f * (L[pos + i] + inR[pos + i]) : L[pos + i];
            if (const float lp = smLoop.getNextValue(); lp > 0.0f)
            {
                float y = 0;
                if (ll.isLocked() && ! loop.empty()) { y = loop[loopPos]; if (++loopPos >= loop.size()) loopPos = 0; }
                x += lp * (y - x);
            }
            inD[(size_t) i] = (double) (x * smIn.getNextValue());
        }
        if (nam != nullptr) nam->process (inD.data(), outD.data(), n); else std::copy_n (inD.begin(), n, outD.begin());
        for (int i = 0; i < n; ++i) work[(size_t) i] = swapFade.process ((float) outD[(size_t) i] * smNorm.getNextValue());
        if (on) fir.process (work.data(), n, match);

        // Low und High Cut gleiten je Abschnitt
        const float k = 1.0f - std::exp (-(float) n / (0.02f * (float) sr));
        for (size_t c = 0; c < 2; ++c)
        {
            const float want = (c == 0 ? pLow : pHigh)->load();
            const float before = cutNow[c];
            cutNow[c] = before < 0 ? want : before * std::pow (want / before, k);
            if (std::abs (cutNow[c] - want) < 0.001f * want) cutNow[c] = want;
            const bool act = c == 0 ? cutNow[c] > 20.5f : cutNow[c] < 19900.0f;
            if (! act) { cutState[c].reset(); continue; }
            if (! juce::exactlyEqual (before, cutNow[c])) cutCoeffs[c] = c == 0 ? eq::makeHighPass (sr, cutNow[c], 0.7071) : eq::makeLowPass (sr, juce::jmin ((double) cutNow[c], sr * 0.45), 0.7071);
            for (int i = 0; i < n; ++i) work[(size_t) i] = (float) cutState[c].process (cutCoeffs[c], work[(size_t) i]);
        }

        for (int i = 0; i < n; ++i)
        {
            float g = 1.0f;
            if (gateOn)
            {
                gateEnv = juce::jmax ((float) std::abs (inD[(size_t) i]), gateEnv * gateRel);
                if (gateEnv > gateThr) { gateIsOpen = true; gateHold = (int) (0.05 * sr); }
                else if (gateEnv < gateThr * 0.5f && --gateHold <= 0) gateIsOpen = false;
                const float t = gateIsOpen ? 1.0f : 0.0f;
                gateGain += (t - gateGain) * (t > gateGain ? gainAtt : gainRel);
                g = gateGain;
            }
            // Effekt, Echo und Hall liegen hinter der Box, wie im Studio
            float fl = work[(size_t) i] * g, fr = fl;
            if (fxOn) effect.process (fl, fl, fr);
            const float m = fxOn ? 0.5f * (fl + fr) : fl, back = smEcho.getNextValue() * echo.process (m);
            float hl, hr;
            hall.process (m + back, hl, hr);
            const float dg = smDry.getNextValue(), wg = smWet.getNextValue();
            float l = (fl + back) * dg + hl * wg, r = (fr + back) * dg + hr * wg;
            const float keep = smKeep.getNextValue(), refLevel = smRefLevel.getNextValue();
            if (const float rp = smRef.getNextValue(); rp > 0.0f)
            {
                float a = 0, b = 0;
                if (ll.isLocked() && refAudio.getNumSamples() > 0)
                {
                    const float fade = smRefFade.getNextValue();
                    a = refAudio.getSample (0, refPos) * fade; b = refAudio.getSample (1, refPos) * fade;
                    bool wrapped = false;
                    if (++refPos >= refAudio.getNumSamples()) { refPos = 0; wrapped = true; refWraps.fetch_add (1); }
                    // Anderes Tempo: gleich, dann kurz ausgeblendet und an derselben Stelle der Musik weiter, oder zur nächsten Runde
                    if (const int how = refSwap.load(); (how == 1 && fade <= 0.0f) || (how == 2 && wrapped))
                    {
                        const double at = (double) refPos / refAudio.getNumSamples();
                        std::swap (refAudio, refNext);
                        refPos = how == 2 ? 0 : juce::jlimit (0, juce::jmax (0, refAudio.getNumSamples() - 1), (int) (at * refAudio.getNumSamples()));
                        refSwap = 0; smRefFade.setTargetValue (1.0f);
                    }
                }
                l = l * (1.0f - rp * (1.0f - keep)) + rp * a * refLevel;
                r = r * (1.0f - rp * (1.0f - keep)) + rp * b * refLevel;
            }
            const float o = smOut.getNextValue();
            l *= o; r *= o;
            if (R == nullptr) l = r = 0.5f * (l + r);
            L[pos + i] = l;
            if (R != nullptr) R[pos + i] = r;
            vuStateL += (std::abs (l) - vuStateL) * vuCoef;
            vuStateR += (std::abs (r) - vuStateR) * vuCoef;
            peakL = juce::jmax (peakL, std::abs (l)); peakR = juce::jmax (peakR, std::abs (r));
        }
        pos += n;
    }
    if (ll.isLocked() && refAudio.getNumSamples() > 0)               // beim Üben folgt auf jede Runde eine kurze Pause
        refPosition = juce::jmin (1.0f, (float) refPos / (float) juce::jmax (1, refAudio.getNumSamples() - (own ? (int) (lupe::Practice::rest * sr) : 0)));
    vuL = vuStateL; vuR = vuStateR;
    meterL = juce::jmax (peakL, meterL.load());
    meterR = juce::jmax (peakR, meterR.load());
    gateOpen = ! gateOn || gateIsOpen;
}

//==============================================================================
void LupeAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto t = apvts.copyState();
    t.setProperty ("vorbild", ref.recording.file.getFullPathName(), nullptr);
    t.setProperty ("start", ref.start, nullptr); t.setProperty ("laenge", ref.length, nullptr);
    t.setProperty ("instrument", (int) what, nullptr); t.setProperty ("raumFolgt", roomFollows, nullptr);
    t.setProperty ("tempo", practiceSpeed, nullptr); t.setProperty ("tempoPegel", practiceLevel.load(), nullptr); t.setProperty ("tempoSchneller", practiceFaster, nullptr);
    t.setProperty ("riff", riff.file.getFullPathName(), nullptr);
    t.setProperty ("quelle", (int) ref.source, nullptr); t.setProperty ("zerre", ref.wanted, nullptr);
    t.setProperty ("amp", choice.s.amp.getFullPathName(), nullptr);
    t.setProperty ("box", choice.s.box.getFullPathName(), nullptr);
    if (choice.s.amp != juce::File())
    {
        t.setProperty ("angleichung", pack (choice.eq), nullptr); t.setProperty ("ohneBox", choice.s.direct, nullptr);
        t.setProperty ("ampPegel", pack (choice.s.level), nullptr);
        t.setProperty ("gehoert", pack (choice.heard), nullptr);
        t.setProperty ("boxKurve", pack (choice.s.boxCurve), nullptr);
        t.setProperty ("treffer", choice.s.total, nullptr);
        t.setProperty ("ampZerre", choice.s.gain, nullptr);
    }
    if (auto xml = t.createXml()) copyXmlToBinary (*xml, dest);
}

void LupeAudioProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    const auto t = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (t);

    finder.stop();
    setPractice (false);
    practiceSpeed = juce::jlimit (lupe::Practice::slowest, lupe::Practice::fastest, (int) t.getProperty ("tempo", 70));
    practiceLevel = juce::jlimit (0.0f, 1.0f, (float) t.getProperty ("tempoPegel", 0.8f)); practiceFaster = t.getProperty ("tempoSchneller", false);
    hearing = false;
    ref = {};
    juce::String error;
    if (const juce::File f (t.getProperty ("vorbild").toString()); t.getProperty ("vorbild").toString().isNotEmpty() && f.existsAsFile())
        ref.recording.open (f, error);
    if (ref.recording.isOpen())
    {
        ref.wanted = juce::jlimit (-1.0f, 100.0f, (float) t.getProperty ("zerre", -1.0f));
        const double all = ref.recording.seconds, len = t.getProperty ("laenge", 8.0), start = t.getProperty ("start", 0.0);
        ref.length = std::isfinite (len) ? juce::jlimit (juce::jmin (2.0, all), juce::jmin (20.0, all), len) : juce::jmin (8.0, all);
        ref.start = std::isfinite (start) ? juce::jlimit (0.0, juce::jmax (0.0, all - ref.length), start) : 0.0;
        ref.source = (lupe::Source) juce::jlimit (0, (int) lupe::numSources - 1, (int) t.getProperty ("quelle", 0));
    }
    choice = {}; riff = {}; take.cancel();
    what = (int) t.getProperty ("instrument", 0) == 1 ? lupe::bass : lupe::guitar;
    roomFollows = false;                             // die Regler stehen schon richtig
    if (t.getProperty ("riff").toString().isNotEmpty()) loadRiff (juce::File (t.getProperty ("riff").toString()));
    readReference();
    roomFollows = t.getProperty ("raumFolgt", true);

    lupe::Suggestion s;
    s.amp = juce::File (t.getProperty ("amp").toString());
    if (t.getProperty ("amp").toString().isNotEmpty())
    {
        if (const auto b = t.getProperty ("box").toString(); b.isNotEmpty()) { s.box = juce::File (b); s.boxName = s.box.getFileNameWithoutExtension(); }
        s.ampName = s.amp.getFileNameWithoutExtension();
        s.total = s.tone = t.getProperty ("treffer", 0.0f); s.gain = t.getProperty ("ampZerre", 0.0f);
        s.ampInfo = juce::String (kompass::gainName (s.gain));
        s.direct = t.getProperty ("ohneBox", false);
        unpack (t.getProperty ("ampPegel").toString(), s.level);
        unpack (t.getProperty ("boxKurve").toString(), s.boxCurve);
        if (choose (s))
        {
            unpack (t.getProperty ("angleichung").toString(), choice.eq);
            unpack (t.getProperty ("gehoert").toString(), choice.heard);
            updateMatch();
        }
        else choice.s = s;                           // Namen zeigen, auch wenn eine Datei gerade fehlt
    }
    else
    {
        std::unique_ptr<NamSlot> old;
        { const juce::SpinLock::ScopedLockType sl (ampLock); std::swap (amp, old); }
        active = false;
        swapFade.changed();
        setLatencySamples (0);
    }
    changed();
}

juce::AudioProcessorEditor* LupeAudioProcessor::createEditor() { return new kb::ScaledEditor (*this, new LupeAudioProcessorEditor (*this)); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LupeAudioProcessor(); }
