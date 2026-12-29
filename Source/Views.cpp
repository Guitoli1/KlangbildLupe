#include "Views.h"

using namespace vintage;

namespace lupe
{
static juce::String u (const char* s) { return juce::String::fromUTF8 (s); }
static void panel (juce::Graphics& g, juce::Rectangle<float> b)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1814), 0, b.getY(), juce::Colour (0xff100d0b), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (juce::Colours::black); g.drawRoundedRectangle (b.reduced (1.0f), 6.0f, 2.0f);
}
static juce::String clock (double s) { const int t = (int) s; return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); }

//==============================================================================
int WaveView::grip (float x) const
{
    const auto& r = proc.getReference();
    if (! r.recording.isOpen()) return 0;
    const float a = xFor (r.start), b = xFor (r.start + r.length);
    if (std::abs (x - a) < 6.0f) return 1;
    if (std::abs (x - b) < 6.0f) return 2;
    return 3;
}

void WaveView::mouseMove (const juce::MouseEvent& e)
{
    const int g = grip (e.position.x);
    setMouseCursor (g == 1 || g == 2 ? juce::MouseCursor::LeftRightResizeCursor : g == 3 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::PointingHandCursor);
}

void WaveView::mouseDown (const juce::MouseEvent& e)
{
    const auto& r = proc.getReference();
    mode = grip (e.position.x);
    if (mode == 0) { if (onOpen) onOpen(); return; }
    start = r.start; length = r.length;
    const double t = (e.position.x - area().getX()) / area().getWidth() * r.recording.seconds;
    if (mode == 3 && (t < start || t > start + length)) start = juce::jlimit (0.0, juce::jmax (0.0, r.recording.seconds - length), t - length * 0.5);
    from = start;
    repaint();
}

void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (mode == 0) return;
    const double all = proc.getReference().recording.seconds, d = (double) e.getDistanceFromDragStartX() / area().getWidth() * all;
    const double end = proc.getReference().start + proc.getReference().length, least = juce::jmin (2.0, all), most = juce::jmin (20.0, all);
    if (mode == 3) start = juce::jlimit (0.0, juce::jmax (0.0, all - length), from + d);
    if (mode == 1) { start = juce::jlimit (juce::jmax (0.0, end - most), end - least, from + d); length = end - start; }
    if (mode == 2) length = juce::jlimit (least, juce::jmin (most, all - start), proc.getReference().length + d);
    repaint();
}

void WaveView::mouseUp (const juce::MouseEvent&)
{
    if (mode == 0) return;
    mode = 0;
    proc.setExcerpt (start, length, proc.getReference().source);
    repaint();
}

void WaveView::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat());
    const auto& r = proc.getReference();
    const auto a = area();
    if (dropping) { g.setColour (gold); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 5.0f, 2.0f); }
    if (! r.recording.isOpen())
    {
        g.setColour (cream.withAlpha (0.75f)); g.setFont (lnf.labelFontRegular (15.5f));
        g.drawFittedText (u ("Zieh eine Aufnahme hierher, deren Gitarrenklang dir gefällt.\nAm besten eine Stelle, an der die Gitarre allein spielt."), a.toNearestInt(), juce::Justification::centred, 4);
        return;
    }
    const double s = mode != 0 ? start : r.start, l = mode != 0 ? length : r.length;
    const float x0 = xFor (s), x1 = xFor (s + l), mid = a.getCentreY(), h = a.getHeight() * 0.48f;
    g.setColour (gold.withAlpha (0.16f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x0, a.getY(), x1, a.getBottom()));
    const auto& p = r.recording.peaks;
    for (int x = 0; x < (int) a.getWidth(); ++x)
    {
        const size_t i0 = (size_t) ((float) x / a.getWidth() * (float) p.size()), i1 = juce::jmin (p.size(), juce::jmax (i0 + 1, (size_t) ((float) (x + 1) / a.getWidth() * (float) p.size())));
        float v = 0;
        for (size_t i = i0; i < i1; ++i) v = juce::jmax (v, p[i]);
        const float px = a.getX() + (float) x;
        g.setColour (px >= x0 && px <= x1 ? colourWanted : cream.withAlpha (0.38f));
        g.fillRect (px, mid - v * h, 1.0f, juce::jmax (1.0f, 2.0f * v * h));
    }
    g.setColour (gold);
    for (float x : { x0, x1 })
    {
        g.fillRect (x - 1.0f, a.getY(), 2.0f, a.getHeight());
        g.fillRoundedRectangle (juce::Rectangle<float> (7.0f, 22.0f).withCentre ({ x, mid }), 2.5f);
    }
    if ((proc.isHearingReference() || proc.isPractising()) && mode == 0)
    {
        g.setColour (juce::Colours::white);
        g.fillRect (x0 + (x1 - x0) * proc.refPosition.load(), a.getY(), 1.5f, a.getHeight());
    }
    g.setColour (cream.withAlpha (0.6f)); g.setFont (lnf.labelFontRegular (12.0f));
    const auto foot = getLocalBounds().toFloat().reduced (10.0f, 4.0f).removeFromBottom (14.0f);
    g.drawText (r.recording.file.getFileName(), foot.withTrimmedRight (120.0f), juce::Justification::centredLeft, true);
    g.drawText (clock (s) + u (" – ") + clock (s + l) + "  von  " + clock (r.recording.seconds), foot, juce::Justification::centredRight);
}

//==============================================================================
void GainBar::mouseDrag (const juce::MouseEvent& e)
{
    if (! proc.getReference().print.ok || e.getNumberOfClicks() > 1) return;
    const auto b = bar();
    // Skala wie auf der Karte: fünf gleich breite Zonen
    const float want = juce::jlimit (0.0f, 1.0f, (e.position.x - b.getX()) / b.getWidth());
    float lo = 0, hi = 100;
    for (int i = 0; i < 24; ++i) { const float m = 0.5f * (lo + hi); (kompass::gainPosition (m) < want ? lo : hi) = m; }
    proc.setWantedGain (lo);
    repaint();
}

void GainBar::paint (juce::Graphics& g)
{
    const auto& r = proc.getReference();
    const auto b = bar();
    static const char* const zones[] = { "Clean", "Angezerrt", "Crunch", "Lead", "High-Gain" };
    const float mids[] = { 0.0f, 32.0f, 60.0f, 82.0f, 100.0f };
    const float alpha = r.print.ok ? 1.0f : 0.4f;
    g.setFont (lnf.labelFont (13.0f, 0.12f)); g.setColour (ink.withAlpha (alpha));
    g.drawText ("ZERRE", b.withY (b.getY() - 20.0f).withHeight (16.0f), juce::Justification::centredLeft);
    if (r.print.ok)
    {
        g.setFont (lnf.labelFontRegular (13.0f));
        g.drawText (juce::String (kompass::gainName (r.gain())) + " " + juce::String (juce::roundToInt (r.gain())) + (r.wanted >= 0 ? u (" · von Hand (Doppelklick: Schätzung)") : u (" · geschätzt")),
                    b.withY (b.getY() - 20.0f).withHeight (16.0f), juce::Justification::centredRight);
    }
    for (int i = 0; i < 5; ++i)
    {
        const auto z = juce::Rectangle<float> (b.getX() + b.getWidth() * (float) i / 5.0f, b.getY(), b.getWidth() / 5.0f, b.getHeight());
        g.setColour (kompass::gainColour (mids[i]).withMultipliedAlpha (0.75f * alpha)); g.fillRect (z.reduced (0.5f, 0.0f));
        g.setColour (inkLight.darker (0.3f).withMultipliedAlpha (alpha)); g.setFont (lnf.labelFontRegular (11.5f));
        g.drawText (zones[i], z.withY (b.getBottom() + 3.0f).withHeight (14.0f), juce::Justification::centred);
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRect (b, 1.0f);
    if (! r.print.ok) return;
    auto mark = [&] (float gain) { return b.getX() + b.getWidth() * kompass::gainPosition (gain); };
    if (r.wanted >= 0) { g.setColour (ink.withAlpha (0.55f)); g.fillRect (mark (r.estimated) - 1.0f, b.getY() - 3.0f, 2.0f, b.getHeight() + 6.0f); }
    const float x = mark (r.gain());
    g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (juce::Rectangle<float> (12.0f, 22.0f).withCentre ({ x + 1.0f, b.getCentreY() + 2.0f }), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2ead8), x - 5.0f, b.getY(), juce::Colour (0xff9b9184), x + 5.0f, b.getBottom(), false));
    g.fillRoundedRectangle (juce::Rectangle<float> (12.0f, 22.0f).withCentre ({ x, b.getCentreY() }), 3.0f);
    g.setColour (juce::Colour (0xffa02a1a)); g.fillRect (x - 1.0f, b.getCentreY() - 8.0f, 2.0f, 16.0f);
}

//==============================================================================
PracticeBar::PracticeBar (LupeAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l)
{
    faster.setButtonText ("SCHNELLER WERDEN");
    faster.setTooltip (u ("Nach je zwei Runden 5 % schneller, bis zum Originaltempo"));
    faster.getProperties().set ("noLamp", true);
    faster.setColour (juce::TextButton::buttonOnColourId, gold);
    faster.onClick = [this] { proc.setPracticeFaster (! proc.isPracticeFaster()); refresh(); };
    addAndMakeVisible (faster);
}
void PracticeBar::resized() { faster.setBounds (getWidth() - 146, 0, 136, 28); }
void PracticeBar::refresh() { faster.setToggleState (proc.isPracticeFaster(), juce::dontSendNotification); repaint(); }

void PracticeBar::mouseDrag (const juce::MouseEvent& e)
{
    if (grabbed == 1)
    {
        const auto b = tempo();
        const float x = juce::jlimit (0.0f, 1.0f, (e.position.x - b.getX()) / b.getWidth());
        proc.setPracticeSpeed (Practice::step * juce::roundToInt (((float) Practice::slowest + x * (float) (Practice::fastest - Practice::slowest)) / (float) Practice::step));
    }
    if (grabbed == 2) { const auto b = level(); proc.setPracticeLevel ((e.position.x - b.getX()) / b.getWidth()); }
    repaint();
}

void PracticeBar::paint (juce::Graphics& g)
{
    const auto b = tempo();
    const int speed = proc.getPracticeSpeed();
    g.setFont (lnf.labelFont (13.0f, 0.12f)); g.setColour (ink);
    g.drawText ("TEMPO", b.withY (b.getY() - 20.0f).withHeight (16.0f), juce::Justification::centredLeft);
    g.setFont (lnf.labelFontRegular (13.0f));
    g.drawText (juce::String (speed) + " %" + (proc.isPreparingPractice() ? u (" · rechnet …") : juce::String()), b.withY (b.getY() - 20.0f).withHeight (16.0f), juce::Justification::centredRight);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff7fb6d8), b.getX(), 0, juce::Colour (0xffe0a050), b.getRight(), 0, false)); g.fillRect (b);
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRect (b, 1.0f);
    auto at = [&] (int percent) { return b.getX() + b.getWidth() * (float) (percent - Practice::slowest) / (float) (Practice::fastest - Practice::slowest); };
    g.setFont (lnf.labelFontRegular (11.5f));
    for (int p = Practice::slowest; p <= Practice::fastest; p += 20)
    {
        g.setColour (ink.withAlpha (0.5f)); g.fillRect (at (p) - 0.5f, b.getY(), 1.0f, b.getHeight());
        g.setColour (inkLight.darker (0.3f)); g.drawText (juce::String (p) + " %", juce::Rectangle<float> (40.0f, 14.0f).withCentre ({ juce::jlimit (b.getX() + 12.0f, b.getRight() - 14.0f, at (p)), b.getBottom() + 10.0f }), juce::Justification::centred);
    }
    const float x = at (speed);
    g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (juce::Rectangle<float> (12.0f, 22.0f).withCentre ({ x + 1.0f, b.getCentreY() + 2.0f }), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2ead8), x - 5.0f, b.getY(), juce::Colour (0xff9b9184), x + 5.0f, b.getBottom(), false));
    g.fillRoundedRectangle (juce::Rectangle<float> (12.0f, 22.0f).withCentre ({ x, b.getCentreY() }), 3.0f);
    g.setColour (juce::Colour (0xffa02a1a)); g.fillRect (x - 1.0f, b.getCentreY() - 8.0f, 2.0f, 16.0f);

    const auto v = level();
    g.setColour (ink); g.setFont (lnf.labelFont (11.5f, 0.08f));
    g.drawText ("VORBILD", juce::Rectangle<float> (v.getX() - 58.0f, v.getY() - 5.0f, 54.0f, 16.0f), juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff1a1511)); g.fillRoundedRectangle (v, 3.0f);
    g.setColour (gold); g.fillRoundedRectangle (v.withWidth (juce::jmax (6.0f, v.getWidth() * proc.getPracticeLevel())), 3.0f);
    g.setColour (juce::Colour (0xfff2ead8)); g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ v.getX() + v.getWidth() * proc.getPracticeLevel(), v.getCentreY() }));
}

//==============================================================================
void CurveView::paint (juce::Graphics& g)
{
    panel (g, getLocalBounds().toFloat());
    const auto r = getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedBottom (14.0f).withTrimmedLeft (24.0f);
    const double low = proc.getInstrument() == bass ? 35.0 : 60.0;
    auto xFor = [&] (double f) { return r.getX() + r.getWidth() * (float) (std::log (f / low) / std::log (12000.0 / low)); };
    auto yFor = [&] (float db) { return r.getY() + r.getHeight() * (15.0f - db) / 45.0f; };
    g.setFont (lnf.labelFontRegular (12.0f));
    for (auto [f, t] : { std::pair { 50.0, "50" }, { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1k" }, { 2000.0, "2k" }, { 5000.0, "5k" }, { 10000.0, "10k" } })
    {
        if (f < low) continue;
        g.setColour (cream.withAlpha (0.10f)); g.drawVerticalLine ((int) xFor (f), r.getY(), r.getBottom());
        g.setColour (cream.withAlpha (0.5f)); g.drawText (t, juce::Rectangle<float> (40, 14).withCentre ({ xFor (f), r.getBottom() + 9.0f }), juce::Justification::centred);
    }
    for (int db = 12; db >= -24; db -= 12)
    {
        g.setColour (cream.withAlpha (db == 0 ? 0.25f : 0.09f)); g.drawHorizontalLine ((int) yFor ((float) db), r.getX(), r.getRight());
        g.setColour (cream.withAlpha (0.5f)); g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (28, 14).withPosition (r.getX() - 33.0f, yFor ((float) db) - 7.0f), juce::Justification::centredRight);
    }
    const auto& ref = proc.getReference(); const auto& ch = proc.getChoice();
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.toNearestInt());
    auto path = [&] (const irtools::Curve& c)
    {
        juce::Path p; bool first = true;
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i);
            if (f < low * 0.95 || f > 12600) continue;
            if (std::exchange (first, false)) p.startNewSubPath (xFor (f), yFor (c[(size_t) i])); else p.lineTo (xFor (f), yFor (c[(size_t) i]));
        }
        return p;
    };
    float drop = 0;                                                  // Bass ragt unten weit heraus: alle Kurven gleich weit nach unten
    auto level = [&drop] (irtools::Curve c) { c = smoothed (c, 2); const float m = irtools::bandMean (c, 100, 5000) + drop; for (float& v : c) v -= m; return c; };
    if (proc.getInstrument() == bass && (ref.print.ok || ch.loaded))
    {
        const auto c = level (ref.print.ok ? ref.print.shape() : ch.shape());
        drop = juce::jmax (0.0f, *std::max_element (c.begin(), c.end()) - 11.0f);
    }
    if (ref.print.ok)
    {
        // Mit Vorschlag: um den Einfluss der gespielten Noten bereinigt, so wie auch verglichen wird
        const auto p = path (level (ch.loaded ? Finder::comparable (ref.print.shape(), ch.shape(), proc.getInstrument(), ch.exact) : ref.print.shape()));
        auto fill = p; fill.lineTo (r.getRight() + 20.0f, r.getBottom() + 20.0f); fill.lineTo (r.getX() - 20.0f, r.getBottom() + 20.0f); fill.closeSubPath();
        g.setColour (colourWanted.withAlpha (0.10f)); g.fillPath (fill);
        g.setColour (colourWanted); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
    }
    if (ch.loaded)
    {
        auto c = ch.shape();
        const float m = proc.value ("match") * 0.01f;
        if (m > 0.02f)
        {
            juce::Path q; const float d[] = { 3.0f, 4.0f };
            juce::PathStrokeType (1.3f).createDashedStroke (q, path (level (c)), d, 2);
            g.setColour (colourFound.withAlpha (0.5f)); g.fillPath (q);
        }
        for (size_t i = 0; i < c.size(); ++i) c[i] += m * ch.eq[i];
        g.setColour (colourFound); g.strokePath (path (level (c)), juce::PathStrokeType (2.6f, juce::PathStrokeType::curved));
    }
    if (hasPreview) { g.setColour (juce::Colour (0xff8fc7e8)); g.strokePath (path (level (preview.shape())), juce::PathStrokeType (1.6f, juce::PathStrokeType::curved)); }

    g.setFont (lnf.labelFont (12.0f, 0.08f));
    float x = r.getX() + 8.0f;
    auto legend = [&] (const char* t, juce::Colour c, bool on)
    {
        if (! on) return;
        g.setColour (c); g.fillRoundedRectangle (x, r.getBottom() - 15.0f, 14.0f, 3.0f, 1.5f);
        g.drawText (u (t), juce::Rectangle<float> (x + 19.0f, r.getBottom() - 21.0f, 150.0f, 14.0f), juce::Justification::centredLeft);
        x += 34.0f + (float) juce::GlyphArrangement::getStringWidthInt (lnf.labelFont (12.0f, 0.08f), u (t));
    };
    legend ("VORBILD", colourWanted, ref.print.ok);
    legend ("DEIN KLANG", colourFound, ch.loaded);
    legend ("OHNE ANGLEICHUNG", colourFound.withAlpha (0.5f), ch.loaded && proc.value ("match") > 2.0f);
    if (ch.exact)
    {
        g.setColour (juce::Colour (0xff9ddc62)); g.setFont (lnf.labelFont (12.0f, 0.08f));
        g.drawText (u ("TON FÜR TON MIT DEINEM RIFF VERGLICHEN"), r.withHeight (14.0f).translated (-8.0f, 4.0f), juce::Justification::centredRight);
    }
}
} // namespace lupe
