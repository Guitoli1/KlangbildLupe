#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Finder.h"
#include "NamSlot.h"
#include "SwapFade.h"
#include "Phrase.h"
#include "Riff.h"
#include "RoomEar.h"
#include "RoomFx.h"
#include "ModEar.h"
#include "ModFx.h"
#include "Practice.h"

class LupeAudioProcessor : public juce::AudioProcessor
{
public:
    LupeAudioProcessor();
    ~LupeAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    // 1. Vorbild (alles Message-Thread)
    bool openRecording (const juce::File&, juce::String& error);
    void setExcerpt (double start, double length, lupe::Source);
    struct Reference
    {
        lupe::Recording recording;
        double start = 0, length = 8;
        lupe::Source source = lupe::whole;
        lupe::Print print;                           // print.ok = Ausschnitt ist ausgewertet
        lupe::Notes notes;
        room::Heard room;                            // herausgehörtes Echo und Hall
        mod::Effects effect;                           // Chorus, Phaser oder Tremolo
        float estimated = 50;                        // geschätzte Zerre
        float wanted = -1;                           // von Hand gestellt; < 0 = Schätzung gilt
        float gain() const { return wanted >= 0 ? wanted : estimated; }
    };
    const Reference& getReference() const { return ref; }
    void setWantedGain (float g) { ref.wanted = g; changed(); }
    lupe::Instrument getInstrument() const { return what; }
    void setInstrument (lupe::Instrument);

    // Effekt, Echo und Hall: folgen dem Vorbild, bis jemand selbst dreht
    void useHeardRoom();                             // Regler auf das Gehörte stellen
    void roomByHand() { roomFollows = false; }
    bool roomIsFollowing() const { return roomFollows; }

    // Dasselbe Riff selbst nachgespielt: Dann wird Ton für Ton verglichen statt über den Daumen
    struct Riff
    {
        std::vector<float> dry;                      // 48 kHz, ohne Eingangsregler; leer = keins
        lupe::Notes notes;
        juce::File file;                             // für das nächste Öffnen des Projekts
        int number = 0;
        float match = 0;                             // Ähnlichkeit der Töne mit dem Vorbild
        bool fits() const { return ! dry.empty() && match >= 0.3f; }
    };
    const Riff& getRiff() const { return riff; }
    lupe::Take take;
    bool finishRiff();                               // Message-Thread, wenn take fertig ist; false = zu kurz
    void dropRiff();

    // 2. Suche in den Sammlungen von Kompass und Atlas
    kompass::Library amps;
    IrLibrary boxes;
    lupe::Finder finder;
    juce::String startSearch();                      // leer = läuft, sonst was fehlt

    // 3. Vorschlag anhören und angleichen
    bool choose (const lupe::Suggestion&);
    struct Choice
    {
        bool loaded = false;
        lupe::Suggestion s;
        irtools::Curve eq {};                        // was dem Vorschlag zum Vorbild noch fehlt, in dB (bei 100 %)
        irtools::Curve riff {};                      // der Amp mit dem nachgespielten Riff
        juce::String riffKey;                        // wozu riff gehört
        bool exact = false;                          // mit dem Riff verglichen
        irtools::Curve shape() const { if (! exact) return s.shape(); auto t = s; t.level = riff; return t.shape(); }
        irtools::Curve heard {};                     // der Amp mit deinem Spiel, sonst mit der eingebauten Phrase: für „gleich laut“
        juce::String error;
    };
    const Choice& getChoice() const { return choice; }
    juce::String save (const juce::String& name, juce::String& error);      // Box samt Angleichung und Presets für Duo und Box

    void setLoop (bool on);                          // Hörprobe: die zuletzt gespielten Takte in Schleife
    bool isLooping() const { return looping.load(); }
    bool loopIsOwnPlaying() const { return ownLoop; }
    void hearReference (bool on);                    // Vorbild in Schleife statt der Gitarre, gleich laut
    bool isHearingReference() const { return hearing.load() && ! practising.load(); }

    // Üben: das Vorbild langsamer in Schleife, dazu das eigene Spiel
    void setPractice (bool on);
    bool isPractising() const { return practising.load(); }
    bool isPreparingPractice() const { return practice.isBusy(); }
    void setPracticeSpeed (int percent);             // 40 … 100
    int getPracticeSpeed() const { return practiceSpeed; }
    void setPracticeLevel (float l) { practiceLevel = juce::jlimit (0.0f, 1.0f, l); }
    float getPracticeLevel() const { return practiceLevel.load(); }
    void setPracticeFaster (bool on) { practiceFaster = on; refWraps = 0; }
    bool isPracticeFaster() const { return practiceFaster; }
    void practiceTick();                             // regelmäßig von der Oberfläche
    bool hearing0() const { return hearing.load(); } // für Tests
    double refSeconds() const { const juce::SpinLock::ScopedLockType sl (loopLock); return refAudio.getNumSamples() / sr; }
    static constexpr int roundsPerSpeed = 2;

    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    std::atomic<int> version { 0 };                  // ändert sich mit Vorbild oder Vorschlag
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> vuL { 0 }, vuR { 0 }, meterL { 0 }, meterR { 0 };
    std::atomic<float> refPosition { 0 };            // 0 … 1, wo das Vorbild gerade spielt
    std::atomic<bool> gateOpen { true };


private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void changed() { version++; }
    void readReference();
    irtools::Curve withOwnPlaying (const lupe::Suggestion&) const;
    void compare();                                  // was fehlt dem Vorschlag noch?
    std::vector<float> riffAtAmp() const;
    bool loadRiff (const juce::File&);
    static juce::File riffFolder() { return kompass::Cache::folder().getChildFile ("Lupe-Riffs"); }
    void setParam (const char* id, float value);
    void updateMatch();                              // Box und Angleichung an den Audio-Thread geben
    void loadReferenceAudio();
    mic::Series series() const;
    static float loudness (const irtools::Curve& level, const irtools::Buf* ir);

    Reference ref;
    Choice choice;
    Riff riff;
    lupe::Instrument what = lupe::guitar;
    bool roomFollows = true;
    int riffCount = 0;
    irtools::Buf boxIr;                              // 48 kHz, leer = keine Box nötig
    bool refStale = true;                            // Ausschnitt noch nicht für das Abhören geladen

    std::atomic<float>* pIn = nullptr; std::atomic<float>* pGate = nullptr; std::atomic<float>* pMatch = nullptr;
    std::atomic<float>* pLow = nullptr; std::atomic<float>* pHigh = nullptr; std::atomic<float>* pOut = nullptr;
    std::atomic<float>* pEchoTime = nullptr; std::atomic<float>* pEchoRep = nullptr; std::atomic<float>* pEchoMix = nullptr;
    std::atomic<float>* pFx = nullptr; std::atomic<float>* pFxRate = nullptr; std::atomic<float>* pFxDepth = nullptr;
    std::atomic<float>* pHallTime = nullptr; std::atomic<float>* pHallMix = nullptr;
    mod::Effect effect;
    room::Echo echo;
    room::Hall hall;
    juce::SmoothedValue<float> smEcho, smDry, smWet;
    juce::SpinLock ampLock;
    std::unique_ptr<NamSlot> amp;
    kb::SwapFade swapFade;
    mic::Fir fir;
    std::atomic<bool> active { false };
    std::atomic<float> gain0 { 1.0f }, gain1 { 1.0f };                   // Ausgleich auf −18 LUFS ohne und mit Angleichung

    live::PhraseRecorder recorder;
    mutable juce::SpinLock loopLock;
    std::vector<float> loop;
    size_t loopPos = 0;
    std::atomic<bool> looping { false }, hearing { false };
    bool ownLoop = false;
    juce::AudioBuffer<float> refAudio;               // geschützt durch loopLock
    int refPos = 0;
    lupe::Practice practice;
    lupe::Practice::Excerpt practiceExcerpt() const;
    std::atomic<bool> practising { false };
    std::atomic<float> practiceLevel { 0.8f };
    std::atomic<int> refWraps { 0 };
    int practiceSpeed = 70, practiceOrdered = 0;     // Prozent; bestellt = noch unterwegs für die nächste Runde
    bool practiceFaster = false, practiceArrived = false;
    juce::AudioBuffer<float> refNext;                // geschützt durch loopLock: löst refAudio ab
    std::atomic<int> refSwap { 0 };                  // 1 = gleich (kurz ausblenden), 2 = am Ende der Runde
    juce::SmoothedValue<float> smKeep, smRefLevel, smRefFade;

    std::array<eq::BiquadState, 2> cutState;
    std::array<eq::Coeffs, 2> cutCoeffs;
    std::array<float, 2> cutNow { -1, -1 };
    juce::SmoothedValue<float> smIn, smOut, smLoop, smRef, smNorm;
    float gateEnv = 0, gateGain = 1;
    int gateHold = 0;
    bool gateIsOpen = true;
    std::vector<double> inD, outD;
    std::vector<float> work;
    float vuStateL = 0, vuStateR = 0, vuCoef = 0.001f;
    double sr = 48000.0;
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LupeAudioProcessor)
};
