#pragma once

#include "PluginProcessor.h"
#include "VintageUI.h"

namespace lupe
{
const juce::Colour colourWanted { 0xffffc85a }, colourFound { 0xfff6ead0 }, colourPlain { 0xffff7a5c };

// Wellenform der Aufnahme mit verschiebbarem Ausschnitt
class WaveView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    WaveView (LupeAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l) { startTimerHz (30); }
    ~WaveView() override { stopTimer(); }
    std::function<void()> onOpen;                                    // Klick ins Leere: Datei wählen
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool dropping = false;
private:
    void timerCallback() override { if (proc.isHearingReference() || wasHearing) repaint(); wasHearing = proc.isHearingReference(); }
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (8.0f).withTrimmedBottom (16.0f); }
    float xFor (double t) const { const auto r = area(); return r.getX() + r.getWidth() * (float) (t / juce::jmax (0.01, proc.getReference().recording.seconds)); }
    int grip (float x) const;                                        // 1 links, 2 rechts, 3 Mitte
    LupeAudioProcessor& proc;
    VintageLookAndFeel& lnf;
    int mode = 0;
    double start = 0, length = 0, from = 0;
    bool wasHearing = false;
};

// Zerre von Clean bis High-Gain: geschätzt, von Hand verschiebbar
class GainBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    GainBar (LupeAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l) {}
    std::function<void()> onChange;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { if (onChange) onChange(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { proc.setWantedGain (-1.0f); repaint(); }
private:
    juce::Rectangle<float> bar() const { return getLocalBounds().toFloat().reduced (10.0f, 0.0f).withTrimmedTop (20.0f).withHeight (12.0f); }
    LupeAudioProcessor& proc;
    VintageLookAndFeel& lnf;
};

// Üben: Tempo, Lautstärke des Vorbilds, von Runde zu Runde schneller. Steht statt der Zerre-Leiste
class PracticeBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    PracticeBar (LupeAudioProcessor& p, VintageLookAndFeel& l);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { grabbed = level().expanded (6.0f, 8.0f).contains (e.position) ? 2 : tempo().expanded (6.0f, 14.0f).contains (e.position) ? 1 : 0; mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent&) override;
    void refresh();
private:
    juce::Rectangle<float> tempo() const { return getLocalBounds().toFloat().reduced (10.0f, 0.0f).withTrimmedTop (20.0f).withHeight (12.0f).withWidth ((float) getWidth() - 184.0f); }
    juce::Rectangle<float> level() const { return { (float) getWidth() - 92.0f, 40.0f, 82.0f, 6.0f }; }
    LupeAudioProcessor& proc;
    VintageLookAndFeel& lnf;
    juce::TextButton faster;
    int grabbed = 0;
};

// Vorbild gegen Vorschlag
class CurveView : public juce::Component
{
public:
    CurveView (LupeAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l) { setInterceptsMouseClicks (false, false); }
    void setPreview (const Suggestion* s) { hasPreview = s != nullptr; if (s != nullptr) preview = *s; repaint(); }
    void paint (juce::Graphics&) override;
private:
    LupeAudioProcessor& proc;
    VintageLookAndFeel& lnf;
    Suggestion preview;
    bool hasPreview = false;
};
} // namespace lupe
