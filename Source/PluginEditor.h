#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageUI.h"
#include "Views.h"
#include "RatingUI.h"

class LupeAudioProcessorEditor : public juce::AudioProcessorEditor,
                                 public juce::FileDragAndDropTarget,
                                 private juce::ListBoxModel,
                                 private juce::Timer
{
public:
    explicit LupeAudioProcessorEditor (LupeAudioProcessor&);
    ~LupeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { waveView.dropping = true; waveView.repaint(); }
    void fileDragExit (const juce::StringArray&) override { waveView.dropping = false; waveView.repaint(); }
    void filesDropped (const juce::StringArray&, int x, int y) override;

    void openRecording (const juce::File&);          // auch für Tests
    void search();
    void refresh();
    int getNumRows() override { return (int) rows.size(); }
    void pick (int row);
    void setInstrument (lupe::Instrument);
    void showEffect (bool on) { setShowFx (on); }    // für Tests

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Knob { juce::Slider slider; juce::String name; std::unique_ptr<SliderAttachment> attachment; bool small = false; };

    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override { pick (row); }
    juce::String getNameForRow (int r) override { return juce::isPositiveAndBelow (r, (int) rows.size()) ? rows[(size_t) r].ampName : juce::String(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent& e) override { if (e.eventComponent != this) curveView.setPreview (nullptr); }
    void timerCallback() override;
    Knob& addKnob (std::vector<std::unique_ptr<Knob>>&, const juce::String& id, const juce::String& name);
    void riffButton();
    juce::String riffText() const;
    void setupButton (juce::TextButton&, const juce::String& text, const juce::String& tip, std::function<void()>);
    void chooseRecording();
    void chooseFolder (bool ampFolder);
    void setFolder (bool ampFolder, const juce::File&);
    void rowMenu (int row);
    void rate (bool box, const lupe::Suggestion&, int row);
    void askSave();
    void say (const juce::String&);
    void updateButtons();
    void setShowFx (bool);
    void renderTextures();
    void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, juce::Justification);
    void drawStep (juce::Graphics&, int number, const juce::String&, juce::Rectangle<int>);

    LupeAudioProcessor& proc;
    VintageLookAndFeel lnf;
    std::vector<lupe::Suggestion> rows;
    int seenVersion = -1, seenFinder = -1, seenAmps = -1, seenBoxes = -1, statusTicks = 0;
    bool wasRunning = false;
    int seenTake = 0;
    juce::String status;

    lupe::WaveView waveView { proc, lnf };
    lupe::GainBar gainBar { proc, lnf };
    lupe::PracticeBar practiceBar { proc, lnf };
    lupe::CurveView curveView { proc, lnf };
    juce::TextButton openBtn, ampBtn, boxBtn, searchBtn, refBtn, loopBtn, saveBtn, guitarBtn, bassBtn, riffBtn, roomBtn, practiceBtn, roomTab, fxTab;
    std::array<juce::TextButton, mod::numKinds> fxBtns;
    juce::ComboBox sourceBox;
    juce::ListBox list { {}, this };
    std::vector<std::unique_ptr<Knob>> knobs, roomKnobs, fxKnobs;
    bool showFx = false;
    int seenFx = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> dialog;
    kb::RatingPopup ratingPopup { lnf };
    juce::TooltipWindow tooltips { this, 600 };
    VuMeter vuLeft { lnf, "L" }, vuRight { lnf, "R" };

    juce::Rectangle<int> faceplate, leftArea, rightArea, ampLine, boxLine, roomHead, roomLine, statusArea, step1, step2, step3, progressArea;
    juce::Image tolexImage, faceplateImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LupeAudioProcessorEditor)
};
