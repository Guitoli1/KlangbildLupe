#include "PluginEditor.h"

using namespace vintage;

namespace { juce::String u (const char* s) { return juce::String::fromUTF8 (s); } }

LupeAudioProcessorEditor::LupeAudioProcessorEditor (LupeAudioProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setupButton (openBtn, "AUFNAHME LADEN", u ("Eine Aufnahme wählen (WAV, AIFF, FLAC, am Mac auch MP3 und M4A) oder einfach hereinziehen"), [this] { chooseRecording(); });
    setupButton (ampBtn, "ORDNER", u ("Ordner mit deinen Amp-Profilen (.nam), derselbe wie in Klangbild Kompass"), [this] { chooseFolder (true); });
    setupButton (boxBtn, "ORDNER", u ("Ordner mit deinen Boxen-IRs, derselbe wie in Klangbild Atlas"), [this] { chooseFolder (false); });
    setupButton (searchBtn, "SUCHEN", u ("Vergleicht das Vorbild mit allen deinen Amps und Boxen"), [this] { search(); });
    setupButton (refBtn, u ("VORBILD HÖREN"), u ("Spielt den Ausschnitt in Schleife, genauso laut wie deinen Klang"), [this] { proc.hearReference (! proc.isHearingReference()); updateButtons(); });
    setupButton (loopBtn, u ("HÖRPROBE"), u ("Spielt deine letzten Takte in Schleife, damit du beim Vergleichen die Hände frei hast"), [this] { proc.setLoop (! proc.isLooping()); updateButtons(); });
    setupButton (riffBtn, "RIFF EINSPIELEN", u ("Spiel die Stelle aus dem Vorbild mit deiner Gitarre nach. Die Aufnahme beginnt mit dem ersten Ton und endet nach einer kurzen Pause. Dann gleicht die Lupe Ton für Ton an, genau auf dein Instrument"), [this] { riffButton(); });
    setupButton (practiceBtn, u ("ÜBEN"), u ("Der Ausschnitt läuft langsamer in Schleife, ohne tiefer zu klingen, und du spielst dazu. Danach das Riff einspielen"), [this] { proc.setPractice (! proc.isPractising()); updateButtons(); });
    setupButton (roomBtn, "ERKENNEN", u ("Stellt Effekt, Echo und Hall wieder auf das, was im Vorbild zu hören ist"), [this] { proc.useHeardRoom(); refresh(); });
    setupButton (guitarBtn, "GITARRE", u ("Vergleicht mit einer Gitarrenphrase"), [this] { setInstrument (lupe::guitar); });
    setupButton (bassBtn, "BASS", u ("Vergleicht mit einer Bassphrase, auch ganz ohne Box wie aus der DI-Box"), [this] { setInstrument (lupe::bass); });
    setupButton (saveBtn, "KLANG SICHERN", u ("Schreibt die Box samt Angleichung als IR und legt Presets für Klangbild Duo und Box an, auch für den Kanalzug. Mit Echo oder Hall kommen Presets für Klangbild Echo, Platte und das Modul Raum dazu"), [this] { askSave(); });

    sourceBox.addItemList ({ "Ganze Aufnahme", "Nur links", "Nur rechts", "Nur die Seiten" }, 1);
    sourceBox.setSelectedId (1, juce::dontSendNotification);
    sourceBox.setTooltip (u ("Bei zwei Gitarren links und rechts nimmst du am besten nur eine Seite. „Nur die Seiten“ blendet aus, was in der Mitte liegt: Gesang, Bass, große Trommel"));
    sourceBox.onChange = [this] { const auto& r = proc.getReference(); proc.setExcerpt (r.start, r.length, (lupe::Source) (sourceBox.getSelectedId() - 1)); };
    addAndMakeVisible (sourceBox);

    waveView.onOpen = [this] { chooseRecording(); };
    gainBar.setTooltip (u ("Wie stark das Vorbild zerrt. Liegt die Schätzung daneben, zieh den Schieber und such noch einmal"));
    for (auto* c : std::initializer_list<juce::Component*> { &waveView, &gainBar, &curveView }) addAndMakeVisible (c);
    addChildComponent (practiceBar);

    list.setRowHeight (38);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15110e));
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, gold.withAlpha (0.7f));
    list.addMouseListener (this, true);
    addAndMakeVisible (list);
    addChildComponent (ratingPopup);
    kompass::Library::ratings().reload(); IrLibrary::ratings().reload();

    addKnob (knobs, "in", "EINGANG");
    addKnob (knobs, "gate", "NOISE GATE");
    addKnob (knobs, "match", "ANGLEICHEN");
    addKnob (knobs, "lowcut", "LOW CUT");
    addKnob (knobs, "highcut", "HIGH CUT");
    addKnob (knobs, "out", "AUSGANG");
    knobs[2]->slider.setTooltip (u ("Rückt den Klang mit einem feinen EQ an das Vorbild heran. 0 % = Amp und Box pur"));
    knobs[2]->slider.onValueChange = [this] { curveView.repaint(); repaint (knobs[2]->slider.getBounds().expanded (10, 40)); };
    for (auto [id, name, tip] : { std::tuple { "echotime", "ECHO", "Abstand der Wiederholungen" }, { "echorep", "WIEDERH.", "Wie viele Wiederholungen das Echo hat" }, { "echomix", "ANTEIL", "Wie laut das Echo ist. Ganz links ist es aus" },
                                  { "halltime", "HALL", "Wie lange der Hall ausklingt" }, { "hallmix", "ANTEIL", "Wie laut der Hall ist. Ganz links ist er aus" } })
    {
        auto& k = addKnob (roomKnobs, id, name);
        k.small = true;
        k.slider.setTooltip (u (tip));
        k.slider.onDragStart = [this] { proc.roomByHand(); updateButtons(); };
    }

    // Zweites Blatt: Chorus, Phaser, Tremolo
    setupButton (roomTab, "ECHO UND HALL", "Echo und Hall einstellen", [this] { setShowFx (false); });
    setupButton (fxTab, "EFFEKT", "Chorus, Phaser oder Tremolo einstellen", [this] { setShowFx (true); });
    const char* fxNames[] = { "AUS", "CHORUS", "PHASER", "TREMOLO" };
    for (int i = 0; i < mod::numKinds; ++i)
        setupButton (fxBtns[(size_t) i], fxNames[i], {}, [this, i]
        {
            proc.roomByHand();
            auto* p = proc.apvts.getParameter ("fx");
            p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) i)); p->endChangeGesture();
            updateButtons();
        });
    for (auto [id, name, tip] : { std::tuple { "fxrate", "TEMPO", "Wie schnell der Effekt schwingt" }, { "fxdepth", "STÄRKE", "Wie deutlich der Effekt zu hören ist" } })
    {
        auto& k = addKnob (fxKnobs, id, u (name));
        k.small = true;
        k.slider.setTooltip (u (tip));
        k.slider.onDragStart = [this] { proc.roomByHand(); updateButtons(); };
    }
    setShowFx (false);

    addAndMakeVisible (vuLeft);
    addAndMakeVisible (vuRight);

    // Dieselben Ordner wie in Kompass und Atlas
    kompass::settings().reload(); IrLibrary::settings().reload();
    if (proc.amps.getRoot() == juce::File())
        if (const juce::File f (kompass::settings().getValue ("ordner")); f.isDirectory()) proc.amps.scan (f);
    if (proc.boxes.getRoot() == juce::File())
        if (const juce::File f (IrLibrary::settings().getValue ("ordner")); f.isDirectory()) proc.boxes.scan (f);

    setSize (1200, 800);
    refresh();
    startTimerHz (30);
}

LupeAudioProcessorEditor::~LupeAudioProcessorEditor()
{
    stopTimer();
    dialog = nullptr;
    list.removeMouseListener (this);
    setLookAndFeel (nullptr);
}

LupeAudioProcessorEditor::Knob& LupeAudioProcessorEditor::addKnob (std::vector<std::unique_ptr<Knob>>& to, const juce::String& id, const juce::String& name)
{
    auto k = std::make_unique<Knob>();
    k->name = name;
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    k->slider.setMouseDragSensitivity (220);
    addAndMakeVisible (k->slider);
    k->attachment = std::make_unique<SliderAttachment> (proc.apvts, id, k->slider);
    if (auto* rp = proc.apvts.getParameter (id)) k->slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
    k->slider.onValueChange = [this, s = &k->slider] { repaint (s->getBounds().expanded (10, 40)); };
    to.push_back (std::move (k));
    return *to.back();
}

void LupeAudioProcessorEditor::setupButton (juce::TextButton& b, const juce::String& text, const juce::String& tip, std::function<void()> f)
{
    b.setButtonText (text); b.setTooltip (tip);
    b.getProperties().set ("noLamp", true);
    b.setColour (juce::TextButton::buttonOnColourId, gold);
    b.onClick = std::move (f);
    addAndMakeVisible (b);
}

void LupeAudioProcessorEditor::say (const juce::String& s) { status = s; statusTicks = 300; repaint (statusArea); }

//==============================================================================
void LupeAudioProcessorEditor::chooseRecording()
{
    const juce::File last (kompass::settings().getValue ("lupeOrdner"));
    chooser = std::make_unique<juce::FileChooser> (u ("Aufnahme mit dem gewünschten Gitarrenklang"), last.isDirectory() ? last : juce::File::getSpecialLocation (juce::File::userMusicDirectory), lupe::readablePatterns());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<LupeAudioProcessorEditor> (this)] (const juce::FileChooser& fc) { if (safe != nullptr && fc.getResult().existsAsFile()) safe->openRecording (fc.getResult()); });
}

void LupeAudioProcessorEditor::openRecording (const juce::File& f)
{
    juce::String error;
    if (! proc.openRecording (f, error)) { say (error); return; }
    kompass::settings().setValue ("lupeOrdner", f.getParentDirectory().getFullPathName());
    kompass::settings().saveIfNeeded();
    refresh();
}

void LupeAudioProcessorEditor::chooseFolder (bool ampFolder)
{
    auto start = ampFolder ? proc.amps.getRoot() : proc.boxes.getRoot();
    if (! start.isDirectory()) start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> (ampFolder ? u ("Ordner mit deinen Amp-Profilen wählen") : u ("Ordner mit deinen Boxen-IRs wählen"), start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [safe = juce::Component::SafePointer<LupeAudioProcessorEditor> (this), ampFolder] (const juce::FileChooser& fc) { if (safe != nullptr && fc.getResult().isDirectory()) safe->setFolder (ampFolder, fc.getResult()); });
}

void LupeAudioProcessorEditor::setFolder (bool ampFolder, const juce::File& f)
{
    auto& s = ampFolder ? kompass::settings() : IrLibrary::settings();
    s.setValue ("ordner", f.getFullPathName());
    s.saveIfNeeded();
    if (ampFolder) proc.amps.scan (f); else proc.boxes.scan (f);
}

void LupeAudioProcessorEditor::search()
{
    if (proc.finder.isRunning()) { proc.finder.stop(); refresh(); return; }
    if (const auto e = proc.startSearch(); e.isNotEmpty()) { say (e); return; }
    refresh();
}

void LupeAudioProcessorEditor::setInstrument (lupe::Instrument i)
{
    const bool other = i != proc.getInstrument();
    proc.setInstrument (i);
    if (other && ! rows.empty()) say (u ("Such noch einmal: Jetzt vergleicht die Lupe mit einer ") + (i == lupe::bass ? "Bassphrase" : "Gitarrenphrase"));
    refresh(); updateButtons();
}

// Ein Knopf für alles: einspielen, anhalten, neu einspielen oder verwerfen
void LupeAudioProcessorEditor::riffButton()
{
    if (proc.take.get() == lupe::Take::waiting) { proc.take.cancel(); updateButtons(); return; }
    if (proc.take.get() == lupe::Take::recording) { proc.take.stop(); return; }
    auto start = [this]
    {
        proc.setLoop (false);
        proc.take.arm (proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0);
        say (u ("Spiel jetzt die Stelle aus dem Vorbild nach. Eine kurze Pause beendet die Aufnahme"));
        updateButtons();
    };
    if (proc.getRiff().dry.empty())
    {
        if (! proc.getReference().print.ok) { say (u ("Erst eine Aufnahme laden, dann ihr Riff nachspielen")); return; }
        start();
        return;
    }
    juce::PopupMenu m; m.setLookAndFeel (&lnf);
    m.addSectionHeader (riffText());
    m.addItem (1, "Neu einspielen");
    m.addItem (2, "Riff verwerfen");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (riffBtn), [safe = juce::Component::SafePointer<LupeAudioProcessorEditor> (this), start] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) start();
        if (r == 2) { safe->proc.dropRiff(); safe->refresh(); }
    });
}

juce::String LupeAudioProcessorEditor::riffText() const
{
    const auto& r = proc.getRiff();
    if (r.dry.empty()) return {};
    const auto len = juce::String ((double) r.dry.size() / lupe::rate, 1).replaceCharacter ('.', ',') + " s";
    return "Riff " + len + (r.fits() ? u (", dieselben Töne wie im Vorbild") : u (", andere Töne als im Vorbild"));
}

void LupeAudioProcessorEditor::pick (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    if (! proc.choose (rows[(size_t) row])) { say (proc.getChoice().error); return; }
    if (proc.isHearingReference()) proc.hearReference (false);
    refresh();
}

void LupeAudioProcessorEditor::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) rowMenu (row); else pick (row);
}

void LupeAudioProcessorEditor::rowMenu (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto s = rows[(size_t) row];
    auto more = proc.finder.otherBoxes (s, 6);
    juce::PopupMenu m, b; m.setLookAndFeel (&lnf); b.setLookAndFeel (&lnf);
    for (int i = 0; i < (int) more.size(); ++i) b.addItem (100 + i, juce::String (more[(size_t) i].percent()) + " %  " + more[(size_t) i].boxName, true, more[(size_t) i].box == s.box);
    if (s.box != juce::File() && ! more.empty()) { m.addSubMenu ("Andere Box zu diesem Amp", b); m.addSeparator(); }
    m.addItem (3, u ("Sterne und Notiz zum Amp …"));
    if (s.box != juce::File()) m.addItem (4, u ("Sterne und Notiz zur Box …"));
    m.addSeparator();
    m.addItem (1, "Amp-Profil im Finder zeigen");
    if (s.box != juce::File()) m.addItem (2, "Box im Finder zeigen");
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<LupeAudioProcessorEditor> (this), s, more, row] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) s.amp.revealToUser();
        if (r == 2) s.box.revealToUser();
        if (r == 3 || r == 4) safe->rate (r == 4, s, row);
        if (r >= 100 && r - 100 < (int) more.size()) { if (safe->proc.choose (more[(size_t) (r - 100)])) safe->say ("Box: " + more[(size_t) (r - 100)].boxName); safe->refresh(); }
    });
}

void LupeAudioProcessorEditor::rate (bool box, const lupe::Suggestion& s, int row)
{
    const auto at = list.getRowPosition (row, true).translated (list.getX(), list.getY());
    ratingPopup.open (box ? IrLibrary::ratings() : kompass::Library::ratings(), box ? s.box : s.amp, box ? s.boxName : s.ampName, { at.getX() + 80, at.getY() - 20 }, [this] { list.repaint(); });
}

void LupeAudioProcessorEditor::askSave()
{
    if (! proc.getChoice().loaded) { say (u ("Erst einen Vorschlag anklicken")); return; }
    dialog = std::make_unique<juce::AlertWindow> ("Klang sichern", u ("Schreibt die Box samt Angleichung als IR und legt Presets für Klangbild Duo und Klangbild Box an.\nIm Kanalzug findest du sie in den Modulen Duo und Box."), juce::MessageBoxIconType::NoIcon, this);
    const auto& r = proc.getReference().recording;
    dialog->addTextEditor ("name", r.isOpen() ? "Lupe " + r.file.getFileNameWithoutExtension() : "Lupe " + proc.getChoice().s.ampName);
    dialog->addButton ("Sichern", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<LupeAudioProcessorEditor> (this)] (int res)
    {
        if (safe == nullptr || safe->dialog == nullptr) return;
        const auto name = safe->dialog->getTextEditorContents ("name");
        safe->dialog->exitModalState (0); safe->dialog->setVisible (false);
        if (res != 1) return;
        juce::String error;
        const auto done = safe->proc.save (name, error);
        safe->say (done.isNotEmpty() ? "Gesichert: " + done + u (". Preset in Duo und in Box wählen") : error);
    }), false);
}

//==============================================================================
void LupeAudioProcessorEditor::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& s = rows[(size_t) row];
    const auto& c = proc.getChoice();
    const bool now = c.loaded && c.s.amp == s.amp && c.s.box == s.box && c.s.direct == s.direct;
    if (now) { g.setColour (lupe::colourWanted.withAlpha (0.17f)); g.fillRect (0, 0, w, h); }
    g.setColour (cream.withAlpha (0.08f)); g.drawHorizontalLine (h - 1, 0.0f, (float) w);

    const int pc = s.percent();
    const auto colour = pc >= 90 ? juce::Colour (0xff9ddc62) : pc >= 78 ? juce::Colour (0xffd8d060) : pc >= 60 ? juce::Colour (0xffe0a050) : juce::Colour (0xffa08070);
    g.setColour (colour); g.setFont (lnf.labelFont (17.0f, 0.0f));
    g.drawText (juce::String (pc) + " %", 6, 0, 52, h, juce::Justification::centred);

    const int x = 64, tw = w - x - 10;
    g.setColour (kompass::gainColour (s.gain)); g.fillEllipse ((float) x, 7.0f, 8.0f, 8.0f);
    // Sterne und Notizen hinter dem Namen von Amp und Box
    auto rated = [&] (const kb::Ratings::Item& r, int at, int y, int bottom)
    {
        if (r.stars > 0) { kb::paintRating (g, lnf, { (float) at + 11.0f, (float) y }, r); at += 26; }
        if (r.note.isEmpty() || tw + x - at < 40) return at;
        g.setColour (gold); g.setFont (lnf.labelFontRegular (12.5f));
        const int nw = juce::jmin (tw + x - at, juce::GlyphArrangement::getStringWidthInt (lnf.labelFontRegular (12.5f), r.note) + 6);
        g.drawText (r.note, at, bottom - 16, nw, 16, juce::Justification::centredLeft, true);
        return at + nw + 6;
    };
    g.setColour (now ? lupe::colourWanted : cream); g.setFont (lnf.labelFontRegular (15.0f));
    const auto info = s.ampInfo;
    const int nameW = juce::jmin (tw - 14, juce::GlyphArrangement::getStringWidthInt (lnf.labelFontRegular (15.0f), s.ampName) + 4);
    g.drawText (s.ampName, x + 14, 1, nameW, 20, juce::Justification::centredLeft, true);
    g.setColour (cream.withAlpha (0.45f)); g.setFont (lnf.labelFontRegular (12.0f));
    const int behind = rated (kompass::Library::ratings().get (s.amp), x + 14 + nameW + 6, 11, 19);
    g.setColour (cream.withAlpha (0.45f)); g.setFont (lnf.labelFontRegular (12.0f));
    if (x + tw - behind > 60) g.drawText (info, behind + 2, 2, x + tw - behind - 2, 20, juce::Justification::centredLeft, true);
    g.setColour (cream.withAlpha (0.65f)); g.setFont (lnf.labelFontRegular (13.0f));
    const auto box = s.box == juce::File() ? s.direct ? u ("Ohne Box, direkt ins Pult") : u ("Box steckt schon im Profil") : "Box: " + s.boxName;
    const int boxW = juce::jmin (tw - 14, juce::GlyphArrangement::getStringWidthInt (lnf.labelFontRegular (13.0f), box) + 4);
    g.drawText (box, x + 14, 19, boxW, 16, juce::Justification::centredLeft, true);
    if (s.box == juce::File()) return;
    const int after = rated (IrLibrary::ratings().get (s.box), x + 14 + boxW + 6, 27, 35);
    g.setColour (cream.withAlpha (0.45f)); g.setFont (lnf.labelFontRegular (12.0f));
    if (s.boxInfo.isNotEmpty() && x + tw - after > 40) g.drawText (s.boxInfo, after + 2, 19, x + tw - after - 2, 16, juce::Justification::centredLeft, true);
}

void LupeAudioProcessorEditor::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent == this || ! list.isParentOf (e.eventComponent)) return;
    const auto p = e.getEventRelativeTo (&list).getPosition();
    const int r = list.getRowContainingPosition (p.x, p.y);
    curveView.setPreview (juce::isPositiveAndBelow (r, (int) rows.size()) ? &rows[(size_t) r] : nullptr);
}

void LupeAudioProcessorEditor::setShowFx (bool on)
{
    showFx = on;
    for (auto& k : roomKnobs) k->slider.setVisible (! on);
    for (auto& k : fxKnobs) k->slider.setVisible (on);
    for (auto& b : fxBtns) b.setVisible (on);
    updateButtons();
    repaint (leftArea);
}

void LupeAudioProcessorEditor::updateButtons()
{
    roomTab.setToggleState (! showFx, juce::dontSendNotification); fxTab.setToggleState (showFx, juce::dontSendNotification);
    seenFx = juce::roundToInt (proc.value ("fx"));
    for (int i = 0; i < mod::numKinds; ++i) fxBtns[(size_t) i].setToggleState (i == seenFx, juce::dontSendNotification);
    refBtn.setButtonText (proc.isHearingReference() ? u ("STOPP VORBILD") : u ("VORBILD HÖREN"));
    refBtn.setToggleState (proc.isHearingReference(), juce::dontSendNotification);
    refBtn.setEnabled (proc.getReference().print.ok);
    practiceBtn.setEnabled (proc.getReference().print.ok);
    practiceBtn.setButtonText (proc.isPractising() ? "STOPP" : u ("ÜBEN"));
    practiceBtn.setToggleState (proc.isPractising(), juce::dontSendNotification);
    practiceBar.setVisible (proc.isPractising()); gainBar.setVisible (! proc.isPractising());
    practiceBar.refresh();
    loopBtn.setButtonText (proc.isLooping() ? "STOPP" : u ("HÖRPROBE"));
    loopBtn.setToggleState (proc.isLooping(), juce::dontSendNotification);
    guitarBtn.setToggleState (proc.getInstrument() == lupe::guitar, juce::dontSendNotification);
    bassBtn.setToggleState (proc.getInstrument() == lupe::bass, juce::dontSendNotification);
    const auto t = proc.take.get();
    const auto& riff = proc.getRiff();
    riffBtn.setButtonText (t == lupe::Take::waiting ? "SPIEL LOS" + u (" …") : t == lupe::Take::recording ? "FERTIG  " + juce::String (proc.take.seconds(), 0) + " s" : riff.dry.empty() ? "RIFF EINSPIELEN" : riff.fits() ? u ("RIFF PASST") : u ("RIFF PASST NICHT"));
    riffBtn.setToggleState (t == lupe::Take::waiting || t == lupe::Take::recording || riff.fits(), juce::dontSendNotification);
    roomBtn.setVisible (proc.getReference().room.ok && ! proc.roomIsFollowing());
    searchBtn.setButtonText (proc.finder.isRunning() ? "ANHALTEN" : "SUCHEN");
    saveBtn.setEnabled (proc.getChoice().loaded);
    sourceBox.setEnabled (proc.getReference().recording.channels > 1);
}

void LupeAudioProcessorEditor::refresh()
{
    const int v = proc.version.load(), f = proc.finder.version.load(), a = proc.amps.version.load(), b = proc.boxes.version.load();
    const bool running = proc.finder.isRunning();
    if (f != seenFinder || running != wasRunning)
    {
        if (wasRunning && ! running && ! proc.finder.results().empty()) say (u ("Fertig. Klick einen Vorschlag an und spiel dazu"));
        seenFinder = f; wasRunning = running;
        rows = proc.finder.results();
        curveView.setPreview (nullptr);
        list.updateContent(); list.repaint();
        repaint (progressArea);
        updateButtons();
    }
    if (v != seenVersion)
    {
        seenVersion = v;
        sourceBox.setSelectedId ((int) proc.getReference().source + 1, juce::dontSendNotification);
        list.repaint(); waveView.repaint(); gainBar.repaint(); curveView.repaint(); repaint (roomLine);
        updateButtons();
    }
    if (a != seenAmps || b != seenBoxes) { seenAmps = a; seenBoxes = b; repaint (ampLine); repaint (boxLine); }
}

void LupeAudioProcessorEditor::timerCallback()
{
    if (proc.isPractising()) { proc.practiceTick(); practiceBar.repaint(); }
    vuLeft.update (proc.vuL.load(), proc.meterL.exchange (0.0f), 1.0f / 30.0f);
    vuRight.update (proc.vuR.load(), proc.meterR.exchange (0.0f), 1.0f / 30.0f);
    refresh();
    if (proc.take.get() == lupe::Take::finished)
    {
        if (! proc.finishRiff()) say (u ("Das war zu kurz. Spiel mindestens zwei Sekunden"));
        else if (proc.getRiff().fits()) say (proc.getChoice().loaded ? u ("Dieselben Töne erkannt, der Klang ist jetzt genau angeglichen. Eine neue Suche hört auch auf dein Riff") : u ("Dieselben Töne erkannt. Jetzt suchen, die Lupe hört dabei auf dein Riff"));
        else say (u ("Das klingt nach anderen Tönen als im Vorbild. Prüf den Ausschnitt oder spiel es noch einmal"));
        refresh(); updateButtons();
    }
    if (const int now = (int) proc.take.get() * 100 + (proc.take.get() == lupe::Take::recording ? (int) proc.take.seconds() : 0); now != seenTake) { seenTake = now; updateButtons(); }
    if (juce::roundToInt (proc.value ("fx")) != seenFx) updateButtons();
    if (statusTicks > 0 && --statusTicks == 0) { status = {}; repaint (statusArea); }
}

bool LupeAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (lupe::formats().findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr) return true;
    return false;
}

void LupeAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    waveView.dropping = false;
    for (auto& f : files) if (lupe::formats().findFormatForFileExtension (juce::File (f).getFileExtension()) != nullptr) { openRecording (juce::File (f)); break; }
    waveView.repaint();
}

//==============================================================================
void LupeAudioProcessorEditor::renderTextures()
{
    tolexImage = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), false);
    {
        juce::Image::BitmapData data (tolexImage, juce::Image::BitmapData::writeOnly);
        juce::Random rnd (7);
        for (int y = 0; y < tolexImage.getHeight(); ++y)
            for (int x = 0; x < tolexImage.getWidth(); ++x)
            {
                const int n = rnd.nextInt (13) - 6 + (((x + y) % 4 == 0 || (x - y + 4096) % 4 == 0) ? -5 : 0);
                data.setPixelColour (x, y, juce::Colour ((juce::uint8) (34 + n), (juce::uint8) (28 + n), (juce::uint8) (24 + n)));
            }
    }
    faceplateImage = juce::Image (juce::Image::ARGB, faceplate.getWidth(), faceplate.getHeight(), true);
    juce::Graphics g (faceplateImage);
    const auto r = faceplateImage.getBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (cream.brighter (0.06f), 0, 0, creamDark, 0, r.getHeight(), false));
    g.fillRoundedRectangle (r, 6.0f);
    juce::Random rnd (3);
    for (int y = 0; y < faceplate.getHeight(); ++y)
    {
        g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colour (0xff6b5534)).withAlpha (0.015f + rnd.nextFloat() * 0.035f));
        g.drawHorizontalLine (y, 0.0f, r.getWidth());
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, r.getCentreX(), r.getCentreY(), juce::Colour (0x30694a1c), 0, 0, true));
    g.fillRoundedRectangle (r, 6.0f);
}

void LupeAudioProcessorEditor::drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, juce::Font f, juce::Justification j)
{
    g.setFont (f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.drawText (text, r.translated (0.0f, 1.0f), j);
    g.setColour (ink);
    g.drawText (text, r, j);
}

void LupeAudioProcessorEditor::drawStep (juce::Graphics& g, int number, const juce::String& t, juce::Rectangle<int> r)
{
    const auto c = juce::Rectangle<float> (24.0f, 24.0f).withPosition ((float) r.getX(), (float) r.getCentreY() - 12.0f);
    g.setColour (ink); g.fillEllipse (c);
    g.setColour (gold.brighter (0.2f)); g.setFont (lnf.labelFont (15.0f, 0.0f)); g.drawText (juce::String (number), c, juce::Justification::centred);
    drawEngraved (g, t, r.toFloat().withTrimmedLeft (34.0f), lnf.labelFont (18.0f, 0.2f), juce::Justification::centredLeft);
}

void LupeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (tolexImage, 0, 0);
    const auto scriptF = lnf.scriptFont (64.0f);
    const juce::Rectangle<float> logoArea (40.0f, 8.0f, 400.0f, 84.0f);
    g.setFont (scriptF);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText ("Klangbild", logoArea.translated (2.0f, 3.0f), juce::Justification::centredLeft);
    g.setColour (logo);
    g.drawText ("Klangbild", logoArea, juce::Justification::centredLeft);
    const float sw = (float) juce::GlyphArrangement::getStringWidthInt (scriptF, "Klangbild");
    g.setColour (gold);
    g.setFont (lnf.labelFont (26.0f, 0.35f));
    g.drawText ("LUPE", juce::Rectangle<float> (logoArea.getX() + sw + 14.0f, 38.0f, 230.0f, 40.0f), juce::Justification::centredLeft);
    g.setColour (logo.withAlpha (0.55f));
    g.setFont (lnf.labelFont (12.0f, 0.3f));
    g.drawText (u ("DEN KLANG EINER AUFNAHME FINDEN"), juce::Rectangle<float> (44.0f, 96.0f, 460.0f, 16.0f), juce::Justification::centredLeft);

    const auto fp = faceplate.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (fp.expanded (4.0f).translated (0, 2.0f), 9.0f);
    g.setGradientFill (juce::ColourGradient (gold.brighter (0.3f), 0, fp.getY(), gold.darker (0.6f), 0, fp.getBottom(), false));
    g.fillRoundedRectangle (fp.expanded (3.0f), 8.0f);
    g.drawImageAt (faceplateImage, faceplate.getX(), faceplate.getY());
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (fp, 6.0f, 1.0f);
    for (auto [x, y, a] : { std::tuple { fp.getX() + 11.0f, fp.getY() + 11.0f, 0.4f }, std::tuple { fp.getRight() - 11.0f, fp.getY() + 11.0f, 1.3f },
                            std::tuple { fp.getX() + 11.0f, fp.getBottom() - 11.0f, 2.2f }, std::tuple { fp.getRight() - 11.0f, fp.getBottom() - 11.0f, 0.9f } })
        VintageLookAndFeel::drawScrew (g, { x, y }, 5.0f, a);

    drawStep (g, 1, "VORBILD", step1);
    drawStep (g, 2, "SAMMLUNG DURCHSUCHEN", step2);
    drawStep (g, 3, u ("VORSCHLÄGE"), step3);
    const float dx = (float) (leftArea.getRight() + rightArea.getX()) * 0.5f;
    g.setColour (ink.withAlpha (0.35f)); g.drawVerticalLine ((int) dx, (float) leftArea.getY(), (float) leftArea.getBottom());
    g.setColour (juce::Colours::white.withAlpha (0.45f)); g.drawVerticalLine ((int) dx + 1, (float) leftArea.getY(), (float) leftArea.getBottom());

    auto line = [&] (juce::Rectangle<int> r, const char* what, auto& lib, const juce::String& unit)
    {
        juce::String t;
        if (lib.getRoot() == juce::File()) t = u ("noch kein Ordner gewählt");
        else if (lib.isScanning() && lib.done.load() < lib.total.load()) t = "lese " + juce::String (lib.done.load()) + " von " + juce::String (lib.total.load()) + u (" …");
        else t = juce::String (lib.total.load()) + " " + unit + u ("  ·  ") + lib.getRoot().getFileName();
        drawEngraved (g, what, r.toFloat().withWidth (62.0f), lnf.labelFont (13.0f, 0.1f), juce::Justification::centredLeft);
        g.setColour (ink); g.setFont (lnf.labelFontRegular (14.0f));
        g.drawText (t, r.withTrimmedLeft (66), juce::Justification::centredLeft, true);
    };
    line (ampLine, "AMPS", proc.amps, "Profile");
    line (boxLine, "BOXEN", proc.boxes, "IRs");
    // Echo und Hall
    g.setColour (ink.withAlpha (0.35f)); g.drawHorizontalLine (roomHead.getY() - 7, (float) leftArea.getX(), (float) leftArea.getRight());
    g.setColour (juce::Colours::white.withAlpha (0.45f)); g.drawHorizontalLine (roomHead.getY() - 6, (float) leftArea.getX(), (float) leftArea.getRight());
    if (const auto& heard = proc.getReference().room; heard.ok)
    {
        const auto& h = heard.settings;
        juce::StringArray t;
        static const char* const kinds[] = { "", "Chorus", "Phaser", "Tremolo" };
        if (const auto& f = proc.getReference().effect; f.kind != mod::none) t.add (kinds[f.kind]);
        if (h.echoMix > 0) t.add ("Echo " + juce::String (juce::roundToInt (h.echoMs)) + " ms");
        if (h.hallMix > 0) t.add ("Hall " + juce::String (h.hallSeconds, 1).replaceCharacter ('.', ',') + " s");
        g.setColour (inkLight.darker (0.2f)); g.setFont (lnf.labelFontRegular (13.5f));
        g.drawText (t.isEmpty() ? u ("Im Vorbild ist fast nichts davon") : u ("Gehört: ") + t.joinIntoString (", "), roomLine, juce::Justification::centredLeft, true);
    }

    // Fortschritt neben dem Suchknopf
    if (proc.finder.isRunning() || proc.finder.done.load() > 0)
    {
        const auto r = progressArea.toFloat();
        const int d = proc.finder.done.load(), t = juce::jmax (1, proc.finder.total.load());
        g.setColour (juce::Colour (0xff1a1511)); g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() - 10.0f), 4.0f);
        g.setColour (proc.finder.isRunning() ? gold : juce::Colour (0xff7fae52));
        g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() - 10.0f).reduced (2.0f).withWidth (juce::jmax (6.0f, (r.getWidth() - 4.0f) * (float) d / (float) t)), 3.0f);
        g.setColour (ink); g.setFont (lnf.labelFontRegular (13.5f));
        const int n = proc.finder.numAmps.load();
        g.drawText (! proc.finder.isRunning() ? juce::String (juce::jmin (d, n)) + " Amps und alle Boxen verglichen" : d < n ? u ("Höre Amp ") + juce::String (d) + " von " + juce::String (n) + u (" …") : u ("Dein Riff durch die besten Amps: ") + juce::String (d - n) + " von " + juce::String (juce::jmax (1, t - n)), r.withTrimmedBottom (12.0f), juce::Justification::centredLeft);
    }

    g.setColour (ink); g.setFont (lnf.labelFontRegular (13.0f));
    const auto& c = proc.getChoice();
    juce::String info = status;
    if (info.isEmpty()) info = c.error.isNotEmpty() ? c.error : c.loaded && rows.empty() ? "Geladen: " + c.s.ampName + (c.s.boxName.isNotEmpty() ? "  +  " + c.s.boxName : juce::String()) : ! rows.empty() ? u ("Klick lädt sofort · Rechtsklick: andere Box zu diesem Amp") : juce::String();
    g.drawFittedText (info, statusArea, juce::Justification::centredRight, 1, 0.8f);

    for (auto* group : { &knobs, showFx ? &fxKnobs : &roomKnobs })
    for (auto& k : *group)
    {
        const auto sb = k->slider.getBounds().toFloat();
        drawEngraved (g, k->name, { sb.getX() - 10.0f, sb.getBottom() - 4.0f, sb.getWidth() + 20.0f, 18.0f }, lnf.labelFont (k->small ? 12.0f : 13.0f, k->small ? 0.05f : 0.1f), juce::Justification::centred);
        g.setColour (inkLight.darker (0.3f));
        g.setFont (lnf.labelFontRegular (12.5f));
        g.drawText (k->slider.getTextFromValue (k->slider.getValue()), juce::Rectangle<float> (sb.getX(), sb.getBottom() + 13.0f, sb.getWidth(), 15.0f), juce::Justification::centred);
    }
}

void LupeAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    if (! rows.empty()) return;
    g.setColour (cream.withAlpha (0.7f)); g.setFont (lnf.labelFontRegular (16.0f));
    g.drawFittedText (proc.finder.isRunning() ? u ("Die ersten Vorschläge kommen gleich …") : u ("Hier erscheinen die Amps und Boxen aus deiner Sammlung,\ndie dem Vorbild am nächsten kommen."), list.getBounds().reduced (20), juce::Justification::centred, 3);
}

void LupeAudioProcessorEditor::resized()
{
    const int W = getWidth();
    vuRight.setBounds (W - 36 - 200, 14, 200, 122);
    vuLeft.setBounds (W - 36 - 416, 14, 200, 122);
    faceplate = { 24, 152, W - 48, getHeight() - 170 };
    auto inner = faceplate.reduced (24, 16);
    leftArea = inner.removeFromLeft (420);
    inner.removeFromLeft (28);
    rightArea = inner;

    auto l = leftArea;
    auto head = l.removeFromTop (34);
    openBtn.setBounds (head.removeFromRight (136)); head.removeFromRight (10);
    bassBtn.setBounds (head.removeFromRight (58).reduced (0, 2)); head.removeFromRight (2);
    guitarBtn.setBounds (head.removeFromRight (76).reduced (0, 2));
    step1 = head;
    l.removeFromTop (8);
    waveView.setBounds (l.removeFromTop (120));
    l.removeFromTop (8);
    auto row = l.removeFromTop (32);
    refBtn.setBounds (row.removeFromRight (136)); row.removeFromRight (8);
    practiceBtn.setBounds (row.removeFromRight (84)); row.removeFromRight (8);
    sourceBox.setBounds (row);
    l.removeFromTop (8);
    gainBar.setBounds (l.removeFromTop (54)); practiceBar.setBounds (gainBar.getBounds());
    l.removeFromTop (8);
    step2 = l.removeFromTop (30);
    l.removeFromTop (4);
    auto a = l.removeFromTop (28); ampBtn.setBounds (a.removeFromRight (84)); a.removeFromRight (8); ampLine = a;
    l.removeFromTop (4);
    auto b = l.removeFromTop (28); boxBtn.setBounds (b.removeFromRight (84)); b.removeFromRight (8); boxLine = b;
    l.removeFromTop (8);
    auto s = l.removeFromTop (38); searchBtn.setBounds (s.removeFromLeft (136)); s.removeFromLeft (14); progressArea = s.reduced (0, 3);
    l.removeFromTop (16);
    auto rh = l.removeFromTop (26);
    roomHead = rh;
    roomTab.setBounds (rh.removeFromLeft (106)); rh.removeFromLeft (3); fxTab.setBounds (rh.removeFromLeft (62)); rh.removeFromLeft (10);
    roomBtn.setBounds (rh.removeFromRight (78)); rh.removeFromRight (6);
    roomLine = rh;
    const int rw = l.getWidth() / juce::jmax (1, (int) roomKnobs.size());
    l.removeFromTop (2);
    {
        auto f = l;
        for (size_t i = 0; i < fxKnobs.size(); ++i) fxKnobs[i]->slider.setBounds (juce::Rectangle<int> (l.getX() + (int) (3 + i) * rw, l.getY(), rw, juce::jmin (rw + 14, l.getHeight() - 26)).reduced (1, 0));
        auto grid = f.withWidth (3 * rw - 20).withTrimmedTop (12).withHeight (76);
        for (int i = 0; i < mod::numKinds; ++i) fxBtns[(size_t) i].setBounds (grid.getX() + (i % 2) * (grid.getWidth() / 2 + 3), grid.getY() + (i / 2) * 40, grid.getWidth() / 2 - 3, 34);
    }
    for (auto& k : roomKnobs) k->slider.setBounds (l.removeFromLeft (rw).withHeight (juce::jmin (rw + 14, l.getHeight() - 26)).reduced (1, 0));

    auto r = rightArea;
    auto top = r.removeFromTop (34);
    step3 = top.removeFromLeft (190);
    statusArea = top.withTrimmedLeft (6);
    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (166);
    auto buttons = bottom.removeFromRight (142).withTrimmedTop (14);
    riffBtn.setBounds (buttons.removeFromTop (38));
    buttons.removeFromTop (12);
    loopBtn.setBounds (buttons.removeFromTop (38));
    buttons.removeFromTop (12);
    saveBtn.setBounds (buttons.removeFromTop (38));
    bottom.removeFromRight (10);
    const int kw = bottom.getWidth() / (int) knobs.size();
    for (auto& k : knobs) k->slider.setBounds (bottom.removeFromLeft (kw).withTrimmedTop (8).withHeight (124));
    curveView.setBounds (r.removeFromBottom (152));
    r.removeFromBottom (8);
    list.setBounds (r);
    renderTextures();
}
