// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#include "PluginEditor.h"
#include "LabTexture.h"

using namespace ui;
static const juce::Colour kWell (0xff0c0f14);
static const juce::Colour kAmber (0xffe8c15a);
// the four bands (low shelf, peak 1, peak 2, high shelf): colours of the nodes and of the knob group titles
static const juce::Colour kBandCol[4] { juce::Colour (0xff6fa0ff), juce::Colour (0xff5fd1c4), juce::Colour (0xffe8c15a), juce::Colour (0xffe5785a) };
static const char* kBandName[4] { "LOW SHELF", "PEAK 1", "PEAK 2", "HIGH SHELF" };

namespace
{
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
juce::String num (double v, int d) { return d <= 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, d); }
juce::String hzText (double f) { return f >= 1000.0 ? juce::String (f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
juce::String hzShort (double f) { return f >= 1000.0 ? juce::String (f / 1000.0, f >= 10000.0 ? 1 : 2) + "k" : juce::String (juce::roundToInt (f)); }

void drawPanelSurface (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill = ui::kPanel, juce::Colour accent = ui::kAccent)
{
    if (r.isEmpty()) return;
    g.setColour (fill); g.fillRoundedRectangle (r, 9.0f);
    ui::paintPanelTexture (g, r, 9.0f);
    g.setColour (ui::kLine.brighter (0.12f)); g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
    g.setColour (accent.withAlpha (0.85f));
    g.fillRoundedRectangle (juce::Rectangle<float> (r.getX() + 1.0f, r.getY() + 10.0f, 3.0f, r.getHeight() - 20.0f), 1.5f);
}

void drawPill (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour colour, const juce::Font& font)
{
    if (r.isEmpty()) return;
    g.setColour (colour.withAlpha (0.14f)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (colour.withAlpha (0.75f)); g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.0f);
    g.setColour (colour); g.setFont (font);
    g.drawFittedText (text, r.toNearestInt().reduced (8, 1), juce::Justification::centred, 1);
}

void drawEyebrow (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text)
{
    g.setColour (ui::kMuted); g.setFont (ui::uiFont (10.5f, true));
    g.drawText (text.toUpperCase(), r, juce::Justification::centredLeft);
}
}

//==============================================================================
// Spectrum: A (the track to keep), B before the EQ, B after the EQ; where A and B overlap; the EQ curve (own ±18 dB scale) with 4 nodes.
void SpectrumView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (ui::kPanel); g.fillRoundedRectangle (r, 8.0f);
    ui::paintPanelTexture (g, r, 8.0f);
    plot = r.reduced (10.0f, 24.0f); plot.removeFromLeft (28.0f); plot.removeFromRight (34.0f); plot.removeFromBottom (6.0f);
    const bool ja = proc.isJapanese();
    g.setColour (ui::kMuted); g.setFont (ui::uiFont (10.0f));
    g.drawText (u8 (ja ? "スペクトラム（1/6オクターブ）  と  EQ カーブ" : "Spectrum (1/6 octave) and EQ curve"), getLocalBounds().removeFromTop (20).reduced (10, 0), juce::Justification::centredLeft);
    g.setColour (kWell); g.fillRoundedRectangle (plot, 4.0f);
    // grid
    for (double hz : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = xOfHz (hz);
        g.setColour (ui::kLine); g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (ui::kMuted); g.setFont (ui::uiFont (9.0f));
        g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + "k" : juce::String ((int) hz), juce::Rectangle<float> (x - 18.0f, plot.getBottom() + 1.0f, 36.0f, 12.0f), juce::Justification::centred);
    }
    for (int db = -18; db <= 18; db += 6)
    {
        const float y = yOfEq ((float) db);
        g.setColour (db == 0 ? ui::kLine.brighter (0.4f) : ui::kLine); g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (ui::kGold.withAlpha (0.75f)); g.setFont (ui::uiFont (9.0f));
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (plot.getRight() + 3.0f, y - 6.0f, 30.0f, 12.0f), juce::Justification::centredLeft);
    }
    g.setColour (ui::kGold.withAlpha (0.75f)); g.setFont (ui::uiFont (8.5f));
    g.drawText ("EQ dB", juce::Rectangle<float> (plot.getRight() + 2.0f, plot.getY() - 20.0f, 36.0f, 12.0f), juce::Justification::centredLeft);

    auto curve = [&] (const std::array<float, UnmaskingProcessor::kPts>& v, bool closed, juce::Path& p)
    {
        for (int i = 0; i < UnmaskingProcessor::kPts; ++i)
        {
            const float x = xOfHz (jpk::SpectrumAnalyzer::pointFreq (i)), y = yOfSpec (v[(size_t) i]);
            if (i == 0) { if (closed) { p.startNewSubPath (x, plot.getBottom()); p.lineTo (x, y); } else p.startNewSubPath (x, y); } else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (xOfHz (jpk::SpectrumAnalyzer::pointFreq (UnmaskingProcessor::kPts - 1)), plot.getBottom()); p.closeSubPath(); }
    };
    {
        juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (plot.toNearestInt());
        const struct { double lo, hi; } sp { reading.lo, reading.hi };
        if (reading.hasA && showOverlap && sp.hi > sp.lo)
        {   // where A and B both sound: the overlap
            g.setColour (ui::kGold.withAlpha (0.10f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOfHz (sp.lo), plot.getY(), xOfHz (sp.hi), plot.getBottom()));
            g.setColour (ui::kGold.withAlpha (0.55f)); g.drawVerticalLine ((int) xOfHz (sp.lo), plot.getY(), plot.getBottom()); g.drawVerticalLine ((int) xOfHz (sp.hi), plot.getY(), plot.getBottom());
            g.setFont (ui::uiFont (9.5f, true));
            g.drawText (u8 (ja ? "かぶり" : "OVERLAP"), juce::Rectangle<float> (xOfHz (sp.lo), plot.getY() + 2.0f, xOfHz (sp.hi) - xOfHz (sp.lo), 14.0f), juce::Justification::centred);
        }
        if (reading.hasA)
        {
            std::array<float, UnmaskingProcessor::kPts> mn {};
            for (int i = 0; i < UnmaskingProcessor::kPts; ++i) mn[(size_t) i] = std::min (reading.a[(size_t) i], reading.bd[(size_t) i]);
            if (showOverlap) { juce::Path ov; curve (mn, true, ov); g.setColour (ui::kDirty.withAlpha (0.30f)); g.fillPath (ov); }
            juce::Path fa; curve (reading.a, true, fa); g.setColour (ui::kClean.withAlpha (0.16f)); g.fillPath (fa);
            juce::Path la; curve (reading.a, false, la); g.setColour (ui::kClean.withAlpha (0.95f)); g.strokePath (la, juce::PathStrokeType (1.5f));
        }
        juce::Path lb; curve (reading.bd, false, lb);
        juce::Path dash; const float pat[] { 4.0f, 3.0f }; juce::PathStrokeType (1.2f).createDashedStroke (dash, lb, pat, 2);
        g.setColour (ui::kText.withAlpha (0.55f)); g.fillPath (dash);
        juce::Path fw; curve (reading.bw, true, fw); g.setColour (ui::kAccent.withAlpha (0.14f)); g.fillPath (fw);
        juce::Path lw; curve (reading.bw, false, lw); g.setColour (ui::kAccent); g.strokePath (lw, juce::PathStrokeType (1.8f));

        // the EQ curve on its own scale
        const auto ep = proc.effectiveParams(); const double fs = proc.sampleRateNow();
        juce::Path eq; bool first = true;
        for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
        {
            const double db = jpk::eq::responseDb (ep, fs, hzOfX (x));
            const float y = yOfEq (juce::jlimit (-kEqRange, kEqRange, (float) db));
            if (first) { eq.startNewSubPath (x, y); first = false; } else eq.lineTo (x, y);
        }
        g.setColour (ui::kGold); g.strokePath (eq, juce::PathStrokeType (2.2f));
    }
    // nodes
    for (int b = 0; b < jpk::eq::kBands; ++b)
    {
        const auto ep = proc.effectiveParams();
        const bool free = proc.toolFree (pid::gain (b)), on = std::abs (ep.b[(size_t) b].gainDb) >= jpk::eq::kSkipDb;
        const float cx = xOfHz (ep.b[(size_t) b].freq), cy = yOfEq (ep.b[(size_t) b].gainDb);
        const float rad = (b == hover || b == dragBand) ? 9.0f : 7.0f;
        const auto col = kBandCol[b].withAlpha (free ? 1.0f : 0.35f);
        g.setColour (juce::Colour (0xff10131a)); g.fillEllipse (cx - rad - 1.5f, cy - rad - 1.5f, 2 * rad + 3.0f, 2 * rad + 3.0f);
        g.setColour (on ? col : col.withAlpha (0.45f)); g.fillEllipse (cx - rad, cy - rad, 2 * rad, 2 * rad);
        g.setColour (juce::Colour (0xff10131a)); g.setFont (ui::uiFont (9.0f, true));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (cx - rad, cy - rad, 2 * rad, 2 * rad), juce::Justification::centred);
        if (b == hover || b == dragBand)
        {
            g.setColour (ui::kText); g.setFont (ui::uiFont (10.0f, true));
            g.drawText (hzText (ep.b[(size_t) b].freq) + "  " + juce::String (ep.b[(size_t) b].gainDb, 1) + " dB  Q " + juce::String (ep.b[(size_t) b].q, 2),
                        juce::Rectangle<float> (cx - 90.0f, cy - rad - 20.0f, 180.0f, 14.0f).withX (juce::jlimit (plot.getX(), plot.getRight() - 180.0f, cx - 90.0f)), juce::Justification::centred);
        }
    }
    // legend
    {
        auto lg = juce::Rectangle<float> (plot.getX() + 8.0f, plot.getBottom() - 20.0f, 760.0f, 14.0f);
        auto item = [&] (juce::Colour c, const juce::String& t, float w) { g.setColour (c); g.fillRoundedRectangle (lg.getX(), lg.getCentreY() - 3.0f, 14.0f, 6.0f, 2.0f); g.setColour (ui::kText.withAlpha (0.85f)); g.setFont (ui::uiFont (9.5f)); g.drawText (t, lg.withTrimmedLeft (18.0f).withWidth (w), juce::Justification::centredLeft); lg.removeFromLeft (w + 24.0f); };
        if (reading.hasA) { const bool lesson = ! proc.isMyMix(); const juce::String t = lesson ? u8 (ja ? "A：残したい音" : "A: keep") : (reading.refKind == 1 ? u8 (ja ? "参照：サイドチェイン" : "Ref: side-chain") : u8 (ja ? "参照：" : "Ref: ") + proc.slotName (juce::jmax (0, reading.refSlot))); item (ui::kClean, t, lesson ? 90.0f : 230.0f); }
        item (ui::kText.withAlpha (0.6f), u8 (ja ? (proc.isMyMix() ? "入力：EQ前" : "B：EQ前") : (proc.isMyMix() ? "Input: before" : "B: before")), 90.0f);
        item (ui::kAccent, u8 (ja ? (proc.isMyMix() ? "出力：EQ後" : "B：EQ後") : (proc.isMyMix() ? "Output: after" : "B: after")), 90.0f);
        item (ui::kGold, u8 (ja ? "EQ カーブ" : "EQ curve"), 80.0f);
    }
}

int SpectrumView::nodeAt (juce::Point<float> p) const
{
    const auto ep = proc.effectiveParams(); int best = -1; float bd = 14.0f;
    for (int b = 0; b < jpk::eq::kBands; ++b)
    {
        const float d = p.getDistanceFrom ({ xOfHz (ep.b[(size_t) b].freq), yOfEq (ep.b[(size_t) b].gainDb) });
        if (d < bd) { bd = d; best = b; }
    }
    return best;
}

void SpectrumView::setBand (int b, double hz, float gainDb)
{
    if (auto* pf = proc.apvts.getParameter (pid::freq (b))) pf->setValueNotifyingHost (pf->convertTo0to1 ((float) juce::jlimit (20.0, 20000.0, hz)));
    if (auto* pg = proc.apvts.getParameter (pid::gain (b))) pg->setValueNotifyingHost (pg->convertTo0to1 (juce::jlimit (-18.0f, 18.0f, gainDb)));
}

void SpectrumView::mouseMove (const juce::MouseEvent& e)
{
    const int n = nodeAt (e.position);
    if (n != hover) { hover = n; repaint(); }
    setMouseCursor (n >= 0 && proc.toolFree (pid::gain (n)) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void SpectrumView::mouseDown (const juce::MouseEvent& e)
{
    const int n = nodeAt (e.position);
    dragBand = (n >= 0 && proc.toolFree (pid::gain (n))) ? n : -1;
    if (dragBand >= 0) for (auto id : { pid::freq (dragBand), pid::gain (dragBand) }) if (auto* pr = proc.apvts.getParameter (id)) pr->beginChangeGesture();
}

void SpectrumView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragBand < 0 || plot.getWidth() <= 0.0f) return;
    const float gain = -kEqRange * 2.0f * (e.position.y - plot.getCentreY()) / plot.getHeight();
    setBand (dragBand, hzOfX (juce::jlimit (plot.getX(), plot.getRight(), e.position.x)), e.mods.isShiftDown() ? std::round (gain * 2.0f) / 2.0f : gain);
}

void SpectrumView::mouseUp (const juce::MouseEvent&)
{
    if (dragBand >= 0) for (auto id : { pid::freq (dragBand), pid::gain (dragBand) }) if (auto* pr = proc.apvts.getParameter (id)) pr->endChangeGesture();
    dragBand = -1; repaint();
}

void SpectrumView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int n = nodeAt (e.position);
    if (n >= 0 && proc.toolFree (pid::gain (n)))
        if (auto* pg = proc.apvts.getParameter (pid::gain (n))) { pg->beginChangeGesture(); pg->setValueNotifyingHost (pg->convertTo0to1 (0.0f)); pg->endChangeGesture(); }
}

void SpectrumView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int n = nodeAt (e.position);
    if (n < 0 || ! proc.toolFree (pid::gain (n))) return;
    if (auto* pq = proc.apvts.getParameter (pid::q (n)))
    {
        const float v = pq->getValue() + (w.deltaY > 0 ? 0.03f : -0.03f) * (w.isReversed ? -1.0f : 1.0f) * std::min (3.0f, std::abs (w.deltaY) * 10.0f + 0.5f);
        pq->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
    }
}

//==============================================================================
UnmaskingView::UnmaskingView (UnmaskingProcessor& p) : proc (p), spectrum (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (spectrum);
    helpBtn.setButtonText (tr ("解説", "Help")); helpBtn.setClickingTogglesState (true); helpBtn.setToggleState (true, juce::dontSendNotification); helpBtn.setWantsKeyboardFocus (false);
    helpBtn.onClick = [this] { helpOn = helpBtn.getToggleState(); hoverCell = -1; repaint(); };
    addAndMakeVisible (helpBtn);
    for (int k = 0; k < 2; ++k)
    {
        vuBtn[k].setButtonText (k == 0 ? "IN" : "OUT");
        vuBtn[k].setClickingTogglesState (false); vuBtn[k].setWantsKeyboardFocus (false);
        vuBtn[k].setToggleState (k == vuSrc, juce::dontSendNotification);
        vuBtn[k].onClick = [this, k] { vuSrc = k; for (int m = 0; m < 2; ++m) vuBtn[m].setToggleState (m == k, juce::dontSendNotification); repaint (meterPanelArea); };
        addAndMakeVisible (vuBtn[k]);
    }

    addAndMakeVisible (missionBox);
    missionBox.onChange = [this] { const int i = missionBox.getSelectedId() - 1; if (i >= 0 && i != proc.getMission()) { proc.setMission (i); refreshTexts(); } };
    addAndMakeVisible (levelBox);
    levelBox.onChange = [this] { proc.setLevel (levelBox.getSelectedId() - 1); refreshTexts(); };
    retryBtn.onClick = [this] { proc.retry(); refreshTexts(); };
    prevBtn.onClick  = [this] { if (proc.getMission() > 0) { proc.setMission (proc.getMission() - 1); refreshTexts(); } };
    nextBtn.onClick  = [this] { proc.setMission ((proc.getMission() + 1) % (int) um::missions().size()); refreshTexts(); };
    revealBtn.setClickingTogglesState (true);
    revealBtn.onClick = [this] { proc.revealed = revealBtn.getToggleState(); refreshTexts(); };
    langBtn.onClick  = [this] { proc.setJapanese (! proc.isJapanese()); refreshTexts(); };
    hintBtn.onClick  = [this] { proc.openHint(); refreshTexts(); };
    for (auto* b : { &prevBtn, &retryBtn, &nextBtn, &revealBtn, &langBtn, &hintBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
    judgeBtn.setWantsKeyboardFocus (false); judgeBtn.onClick = [this] { judge(); }; addAndMakeVisible (judgeBtn);
    liveBtn.setWantsKeyboardFocus (false);
    liveBtn.onClick = [this] { proc.setLiveScore (liveBtn.getToggleState()); refreshTexts(); };
    addAndMakeVisible (liveBtn);
    addAndMakeVisible (zoom);
    for (auto* b : { &modeMyBtn, &modeLessonBtn }) { b->setWantsKeyboardFocus (false); b->setClickingTogglesState (false); addAndMakeVisible (b); }
    modeMyBtn.onClick = [this] { proc.setMode (jpk::lab::Mode::MyMix); applyMode(); };
    modeLessonBtn.onClick = [this] { proc.setMode (jpk::lab::Mode::Lessons); applyMode(); };
    compareBtn.setWantsKeyboardFocus (false);
    compareBtn.onStateChange = [this] { proc.compareHeld = compareBtn.isDown(); };
    addAndMakeVisible (compareBtn);
    roleBox.setWantsKeyboardFocus (false); roleBox.onChange = [this] { proc.setRole (roleBox.getSelectedId() - 1); };
    addAndMakeVisible (roleBox);
    refBox.setWantsKeyboardFocus (false);
    refBox.onChange = [this]
    {
        const int id = refBox.getSelectedId();
        if (id == 1) proc.setRef (0, -1); else if (id == 2) proc.setRef (1, -1); else if (id >= 100) proc.setRef (2, id - 100);
    };
    addAndMakeVisible (refBox);
    for (int s = 0; s < StemSynth::kNumVariations; ++s) styleBox.addItem (StemSynth::variationName (s, true), s + 1);
    styleBox.setSelectedId (proc.getStyle() + 1, juce::dontSendNotification);
    styleBox.onChange = [this] { proc.setStyle (styleBox.getSelectedId() - 1); refreshTexts(); };
    addAndMakeVisible (styleBox);
    playBtn.setWantsKeyboardFocus (false); playBtn.onClick = [this] { proc.setPlaying (! proc.isPlaying()); };
    addAndMakeVisible (playBtn);
    matchBtn.setWantsKeyboardFocus (false);
    matchBtn.onClick = [this] { if (auto* pr = proc.apvts.getParameter (pid::matchLvl)) pr->setValueNotifyingHost (pr->getValue() > 0.5f ? 0.0f : 1.0f); };
    addAndMakeVisible (matchBtn);

    const char* sub[3] { "FREQ Hz", "GAIN dB", "Q" };
    for (int b = 0; b < 4; ++b)
        for (int k = 0; k < 3; ++k)
        {
            const size_t i = (size_t) (b * 3 + k);
            auto& s = knobs[i];
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 20);
            s.setWantsKeyboardFocus (false);
            if (k == 0) { s.textFromValueFunction = [] (double v) { return hzShort (v); };
                          s.valueFromTextFunction = [] (const juce::String& t) { const auto x = t.trim(); return x.containsIgnoreCase ("k") ? x.getDoubleValue() * 1000.0 : x.getDoubleValue(); }; }
            if (k == 1) { s.setNumDecimalPlacesToDisplay (1); s.getProperties().set ("bipolar", true); }
            s.setDoubleClickReturnValue (true, k == 0 ? (b == 0 ? 100.0 : b == 1 ? 400.0 : b == 2 ? 2500.0 : 8000.0) : k == 1 ? 0.0 : (b == 0 || b == 3 ? 0.71 : 1.0));
            if (k == 2) s.setNumDecimalPlacesToDisplay (2);
            knobLabels[i].setFont (uiFont (10.0f, true)); knobLabels[i].setJustificationType (juce::Justification::centred);
            knobLabels[i].setColour (juce::Label::textColourId, kMuted); knobLabels[i].setText (sub[k], juce::dontSendNotification);
            addAndMakeVisible (s); addAndMakeVisible (knobLabels[i]);
            for (auto* c : s.getChildren()) if (dynamic_cast<juce::Label*> (c) != nullptr) { c->addMouseListener (this, false); c->setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            knobAtt[i] = std::make_unique<SA> (proc.apvts, k == 0 ? pid::freq (b) : k == 1 ? pid::gain (b) : pid::q (b), s);
        }
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<BA> (proc.apvts, pid::bypass, bypassBtn);

    lastHash = toolsHash();
    refreshTexts();
    startTimerHz (30);
}

UnmaskingView::~UnmaskingView() { proc.compareHeld = false; stopTimer(); setLookAndFeel (nullptr); }

void UnmaskingView::refreshTexts()
{
    const bool j = ja();
    refreshMissionBox();
    levelBox.clear (juce::dontSendNotification);
    for (int i = 0; i < 3; ++i) levelBox.addItem (u8 (jpk::lab::levelName (i, j)), i + 1);
    levelBox.setSelectedId (proc.getLevel() + 1, juce::dontSendNotification);
    retryBtn.setButtonText (tr ("やり直し", "Retry"));
    retryBtn.setTooltip (tr ("同じ素材のまま、EQを最初の値に戻す", "Same material, EQ back to its start values"));
    nextBtn.setButtonText (tr ("次へ ▶", "Next ▶"));
    prevBtn.setButtonText (tr ("◀ 戻る", "◀ Prev"));
    prevBtn.setTooltip (tr ("前のレッスンに戻る", "Back to the previous lesson"));
    prevBtn.setEnabled (proc.getMission() > 0);
    revealBtn.setButtonText (tr ("答え合わせ", "Reveal"));
    revealBtn.setToggleState (proc.revealed, juce::dontSendNotification);
    langBtn.setButtonText (j ? "EN" : u8 ("日本語"));
    helpBtn.setButtonText (tr ("解説", "Help"));
    hintBtn.setButtonText (tr ("ヒントを見る", "Show hint") + " (" + juce::String (proc.hints.opened) + "/3)");
    hintBtn.setEnabled (proc.hints.canOpenMore());
    matchBtn.setButtonText (tr ("音量をそろえる", "Match level"));
    bypassBtn.setButtonText (tr ("Bypass（EQなしと聴き比べ）", "Bypass (compare with no EQ)"));
    liveBtn.setButtonText (tr ("点数を常に表示", "Always show score"));
    liveBtn.setToggleState (proc.isLiveScore(), juce::dontSendNotification);
    judgeBtn.setButtonText (tr ("判定する", "Judge"));
    styleBox.clear (juce::dontSendNotification);
    for (int s = 0; s < StemSynth::kNumVariations; ++s) styleBox.addItem (StemSynth::variationName (s, j), s + 1);
    styleBox.setSelectedId (proc.getStyle() + 1, juce::dontSendNotification);
    modeMyBtn.setButtonText (u8 (jpk::lab::modeName (jpk::lab::Mode::MyMix, j)));
    modeLessonBtn.setButtonText (u8 (jpk::lab::modeName (jpk::lab::Mode::Lessons, j)));
    modeMyBtn.setTooltip (tr ("自分の曲：DAW の入力にそのままかかります。判定・点数はありません", "My Mix: runs on the DAW input as a real processor. No judging, no score"));
    modeLessonBtn.setTooltip (tr ("練習：ミッションと判定。自分の曲の設定は退避され、戻ると元に戻ります", "Lessons: missions and judging. Your settings are kept and come back with My Mix"));
    compareBtn.setButtonText (tr ("押して処理前を聴く", "Hold: hear input"));
    compareBtn.setTooltip (tr ("押している間だけ処理前の音を出します（音量は処理後にそろえます）", "While held you hear the input (level matched to the output)"));
    roleBox.clear (juce::dontSendNotification);
    for (int i = 0; i < jpk::lab::kNumRoles; ++i) roleBox.addItem (u8 (jpk::lab::roleName (i, j)), i + 1);
    roleBox.setSelectedId (proc.getRole() + 1, juce::dontSendNotification);
    roleBox.setTooltip (tr ("このトラックの役割。ガイドのランプに使います", "Role of this track, used by the guide lamps"));
    refreshRefBox (true);
    applyMode();
    resized();
    repaint();
}

void UnmaskingView::refreshRefBox (bool force)
{
    if (refBox.isPopupActive()) return;
    juce::StringArray items; juce::Array<int> ids;
    items.add (tr ("なし", "Off")); ids.add (1);
    items.add (tr ("サイドチェイン入力", "Side-chain input")); ids.add (2);
    for (int i = 0; i < unm_shared::kSlots; ++i)
        if (i != proc.mySlot() && unm_shared::slots()[(size_t) i].used.load()) { items.add (tr ("他のインスタンス：", "Instance: ") + proc.slotName (i)); ids.add (100 + i); }
    int sel = proc.getRefMode() == 0 ? 1 : proc.getRefMode() == 1 ? 2 : 100 + proc.getRefSlot();
    if (! ids.contains (sel)) sel = 1;
    if (! force && items == refItems && refBox.getSelectedId() == sel) return;
    refItems = items; refBox.clear (juce::dontSendNotification);
    for (int i = 0; i < items.size(); ++i) refBox.addItem (items[i], ids[i]);
    refBox.setSelectedId (sel, juce::dontSendNotification);
    refBox.setTooltip (tr ("スペクトラムに重ねる参照（A）。サイドチェイン入力か、同じ DAW 内の別の MSN030 の入力を選びます", "Reference (A) drawn over the spectrum: the side-chain input, or the input of another MSN030 in the same DAW"));
}

// Visibility of everything that belongs to one mode only.
void UnmaskingView::applyMode()
{
    const bool mm = proc.isMyMix();
    lastMode = mm ? 0 : 1;
    modeMyBtn.setToggleState (mm, juce::dontSendNotification);
    modeLessonBtn.setToggleState (! mm, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &prevBtn, &missionBox, &levelBox, &retryBtn, &nextBtn, &revealBtn, &judgeBtn, &liveBtn, &hintBtn, &styleBox, &playBtn })
        c->setVisible (! mm);
    judgeBtn.setVisible (! mm && ! proc.isLiveScore());
    compareBtn.setVisible (mm); roleBox.setVisible (mm); refBox.setVisible (mm);
    for (int b = 0; b < 4; ++b)
    {
        const bool f = proc.toolFree (pid::gain (b));
        for (int k = 0; k < 3; ++k) { knobs[(size_t) (b * 3 + k)].setEnabled (f); knobLabels[(size_t) (b * 3 + k)].setAlpha (f ? 1.0f : 0.4f); }
    }
    resized(); repaint();
}

float UnmaskingView::toolsHash() const
{
    float h = 0.0f, k = 1.0f;
    for (int b = 0; b < 4; ++b) for (auto id : { pid::freq (b), pid::gain (b), pid::q (b) }) { h += k * proc.apvts.getRawParameterValue (id)->load(); k *= 1.37f; }
    h += k * proc.apvts.getRawParameterValue (pid::bypass)->load();
    return h;
}

void UnmaskingView::timerCallback()
{
    if (lastMode != (proc.isMyMix() ? 0 : 1) || proc.getMission() != lastMission) { lastMission = proc.getMission(); refreshTexts(); }
    if (proc.isMyMix()) guide = proc.guideItems();
    reading = proc.reading();
    score = proc.currentScore();
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float h = toolsHash();
    if (h != lastHash) { lastHash = h; proc.lastToolChange = now; if (proc.hasJudged) proc.judgedStale = true; }
    if (proc.judgePendingAt > 0.0 && now >= proc.judgePendingAt) judge();
    if (! proc.isMyMix() && proc.isLiveScore() && score.valid && score.passed && ! proc.getProgress().isPassed (proc.mission().code))
    { proc.getProgress().markPassed (proc.mission().code); refreshMissionBox(); }
    judgeBtn.setEnabled (proc.judgePendingAt <= 0.0);
    matchBtn.setToggleState (proc.apvts.getRawParameterValue (pid::matchLvl)->load() > 0.5f, juce::dontSendNotification);
    playBtn.setButtonText (proc.isPlaying() ? u8 ("■") : u8 ("▶"));
    playBtn.setToggleState (proc.isPlaying(), juce::dontSendNotification);
    playBtn.setTooltip (tr ("再生／停止", "Play / stop"));
    vuShown = (vuSrc == 0 ? proc.vuInDb() : proc.vuDb()) + 18.0f;
    if (proc.isMyMix() && ++refStamp % 30 == 0) refreshRefBox (false);
    spectrum.update (reading, overlapShown());
    repaint (cardArea); repaint (meterArea); repaint (meterPanelArea); repaint (resultArea);
}

//==============================================================================
void UnmaskingView::paint (juce::Graphics& g)
{
    juce::ColourGradient bg (juce::Colour (0xff1a1e24), 0.0f, 0.0f, kBg, 0.0f, (float) getHeight(), false);
    g.setGradientFill (bg); g.fillAll();
    paintHeader (g);
    if (proc.isMyMix()) paintMyMixCard (g, cardArea); else paintCard (g, cardArea);
    paintToolsPanel (g, toolsArea);
    paintMeters (g, meterArea);
    paintMeterPanel (g, meterPanelArea);
    if (proc.isMyMix()) paintGuide (g, resultArea); else paintResult (g, resultArea);
    paintHelpBubble (g);
    ui::paintCornerScrews (g, getLocalBounds().toFloat(), 1.5f, 8.0f);   // four corners of the window only
}

void UnmaskingView::paintHeader (juce::Graphics& g)
{
    drawPanelSurface (g, headerArea.toFloat(), kPanel, kAccent);
    auto h = headerArea.reduced (10, 3);
    auto mark = h.removeFromLeft (28).reduced (3, 7).toFloat();
    g.setColour (kAccent.withAlpha (0.15f)); g.fillRoundedRectangle (mark, 5.0f);
    g.setColour (kAccent);   // EQ bell mark
    juce::Path p; p.startNewSubPath (mark.getX() + 2.0f, mark.getCentreY() + 2.0f);
    p.cubicTo (mark.getCentreX() - 3.0f, mark.getCentreY() + 2.0f, mark.getCentreX() - 3.0f, mark.getY() + 3.0f, mark.getCentreX(), mark.getY() + 3.0f);
    p.cubicTo (mark.getCentreX() + 3.0f, mark.getY() + 3.0f, mark.getCentreX() + 3.0f, mark.getCentreY() + 2.0f, mark.getRight() - 2.0f, mark.getCentreY() + 2.0f);
    g.strokePath (p, juce::PathStrokeType (1.8f));
    auto brand = h.removeFromLeft (kBrandW);
    g.setColour (kText); g.setFont (uiFont (14.0f, true));
    g.drawFittedText ("Mix Study Note 030 Unmasking", brand.removeFromTop (21), juce::Justification::centredLeft, 1, 0.85f);
    g.setColour (kMuted); g.setFont (uiFont (9.5f));
    g.drawText ("Equalizer  /  by Johan Plus Kei   /   v" JucePlugin_VersionString, brand, juce::Justification::centredLeft);
}

juce::String UnmaskingView::criteriaText() const
{
    const auto& m = proc.mission();
    const float s = jpk::lab::toleranceScale (proc.getLevel());
    juce::String t = tr ("合格の基準（", "Pass (") + u8 (jpk::lab::levelName (proc.getLevel(), ja())) + tr ("）：", "): ");
    juce::StringArray a;
    for (const auto& gl : m.goals)
        a.add (gl.name.get (ja()) + " " + num (gl.ref, gl.decimals) + " ± " + num (gl.tol * s, gl.decimals) + (gl.unit[0] ? juce::String (" ") + gl.unit : juce::String()));
    if (m.needsBypass) a.add (tr ("Bypass で聴き比べる", "compare with Bypass"));
    return t + a.joinIntoString (tr ("、", ", "));
}

juce::String UnmaskingView::overlapText() const
{
    const auto sp = proc.collision();
    if (! overlapShown()) return tr ("かぶり：耳とグラフで探す（上級。答え合わせで表示）", "Overlap: find it by ear and in the graph (advanced; shown with Reveal)");
    return tr ("かぶり：", "Overlap: ") + hzText (sp.lo) + " – " + hzText (sp.hi);
}
void UnmaskingView::judge()
{
    const double now = juce::Time::getMillisecondCounterHiRes(), ready = proc.lastToolChange + 6500.0;   // the 6 s measuring window must settle
    if (now < ready) { proc.judgePendingAt = ready; repaint(); return; }
    proc.judge();
    repaint();
}

void UnmaskingView::refreshMissionBox()
{
    missionBox.clear (juce::dontSendNotification);
    for (size_t i = 0; i < um::missions().size(); ++i)
    {
        const auto& m = um::missions()[i];
        missionBox.addItem ((proc.getProgress().isPassed (m.code) ? u8 ("✓ ") : juce::String ("    ")) + m.code + "  " + m.title.get (ja()), (int) i + 1);
    }
    missionBox.setSelectedId (proc.getMission() + 1, juce::dontSendNotification);
}

void UnmaskingView::paintCard (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanelSurface (g, area.toFloat(), kPanel, kGold);
    const auto& m = proc.mission();
    const bool j = ja();
    auto r = area.reduced (14, 12);
    drawEyebrow (g, r.removeFromTop (16), "LEARNING PATH");
    auto titleRow = r.removeFromTop (26);
    drawPill (g, titleRow.removeFromLeft (48).reduced (0, 2).toFloat(), m.code, kGold, uiFont (10.5f, true));
    auto status = titleRow.removeFromRight (76);
    if (scoreVisible() && shownScore().valid) drawPill (g, status.reduced (1, 4).toFloat(), shownScore().passed ? tr ("合格", "PASS") : tr ("もう一度", "RETRY"), shownScore().passed ? kPass : kAccent, uiFont (9.5f, true));
    g.setColour (kText); g.setFont (uiFont (14.0f, true));
    g.drawFittedText (m.title.get (j), r.removeFromTop (42), juce::Justification::topLeft, 2);

    drawEyebrow (g, r.removeFromTop (16), "MISSION OBJECTIVE");
    auto goal = r.removeFromTop (90).reduced (0, 2);
    g.setColour (kAccent.withAlpha (0.10f)); g.fillRoundedRectangle (goal.toFloat(), 6.0f);
    g.setColour (kAccent); g.fillRoundedRectangle (juce::Rectangle<float> ((float) goal.getX(), (float) goal.getY() + 5.0f, 3.0f, (float) goal.getHeight() - 10.0f), 1.5f);
    g.setColour (kText); g.setFont (uiFont (11.0f, true));
    g.drawFittedText (m.task.get (j), goal.reduced (10, 5), juce::Justification::topLeft, 6);

    drawEyebrow (g, r.removeFromTop (16), "PASS CRITERIA");
    auto crit = r.removeFromTop (74).reduced (0, 2);
    g.setColour (kGold.withAlpha (0.10f)); g.fillRoundedRectangle (crit.toFloat(), 6.0f);
    g.setColour (kGold); g.setFont (uiFont (10.5f));
    g.drawFittedText (criteriaText() + "\n" + overlapText(), crit.reduced (9, 5), juce::Justification::topLeft, 6);

    if (proc.hints.opened > 0)
    {
        juce::String h;
        for (int i = 0; i < std::min (proc.hints.opened, 3); ++i) h << tr ("ヒント", "HINT ") << juce::String (i + 1) << "  " << m.hints[(size_t) i].get (j) << "\n";
        auto hint = juce::Rectangle<int> (r.getX(), r.getY() + 4, r.getWidth(), area.getBottom() - 292 - r.getY() - 8);
        g.setColour (kHint.withAlpha (0.10f)); g.fillRoundedRectangle (hint.toFloat(), 5.0f);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (hint);
        juce::AttributedString as; as.append (h.trimEnd(), uiFont (9.5f), kHint); as.setWordWrap (juce::AttributedString::byWord);
        as.draw (g, hint.reduced (8, 4).toFloat());
    }

    const float controlsY = (float) area.getBottom() - 292.0f;
    g.setColour (kLine.brighter (0.25f)); g.drawHorizontalLine ((int) controlsY, (float) area.getX() + 12.0f, (float) area.getRight() - 12.0f);
    drawEyebrow (g, juce::Rectangle<int> (area.getX() + 14, (int) controlsY + 8, 200, 16), "AUDIO SOURCE");
    drawEyebrow (g, juce::Rectangle<int> (area.getX() + 14, (int) controlsY + 92, 200, 16), "LISTEN / A-B");
    g.setColour (kMuted); g.setFont (uiFont (9.5f));
    g.drawFittedText (tr ("A（残したい音）はそのまま。EQ は B にかかります。Bypass で EQ なしと聴き比べます。", "A stays as it is; the EQ sits on B. Switch Bypass to compare with no EQ."),
                      juce::Rectangle<int> (area.getX() + 14, (int) controlsY + 182, area.getWidth() - 28, 40), juce::Justification::topLeft, 3);

    const int total = (int) um::missions().size();
    int passed = 0;
    for (int i = 0; i < total; ++i) if (proc.getProgress().isPassed (um::missions()[(size_t) i].code)) ++passed;
    auto label = juce::Rectangle<int> (area.getX() + 14, area.getBottom() - 34, area.getWidth() - 28, 12);
    g.setColour (kMuted); g.setFont (uiFont (9.5f, true));
    g.drawText ("COURSE PROGRESS", label.removeFromLeft (label.getWidth() - 42), juce::Justification::centredLeft);
    g.drawText (juce::String (passed) + " / " + juce::String (total), label, juce::Justification::centredRight);
    auto bar = juce::Rectangle<float> ((float) area.getX() + 14.0f, (float) area.getBottom() - 18.0f, (float) area.getWidth() - 28.0f, 6.0f);
    g.setColour (kLine); g.fillRoundedRectangle (bar, 2.0f);
    g.setColour (kPass); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) passed / (float) total), 2.0f);
}

void UnmaskingView::paintHelpBubble (juce::Graphics& g)
{
    if (! helpOn || hoverCell < 0 || hoverCell >= (int) helpCells.size()) return;
    const auto& hc = helpCells[(size_t) hoverCell];
    const auto txt = helpTextFor (hc.second);
    if (txt.isEmpty()) return;
    const int w = 250;
    juce::AttributedString as; as.append (hc.second + "\n", uiFont (11.0f, true), kAccent); as.append (txt, uiFont (11.0f), kText);
    as.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout tl; tl.createLayout (as, (float) w - 20.0f);
    const int h = (int) tl.getHeight() + 18;
    auto b = juce::Rectangle<int> (hc.first.getX() - 20, hc.first.getBottom() + 6, w, h).constrainedWithin (getLocalBounds().reduced (6));
    g.setColour (juce::Colour (0xf0141820)); g.fillRoundedRectangle (b.toFloat(), 6.0f);
    g.setColour (kAccent.withAlpha (0.8f)); g.drawRoundedRectangle (b.toFloat().reduced (0.5f), 6.0f, 1.0f);
    tl.draw (g, b.toFloat().reduced (10.0f, 9.0f));
}

void UnmaskingView::paintMeterPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    // brushed-metal bezel: a light vertical gradient with a bright top edge
    const auto f = area.toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c323b), f.getX(), f.getY(), juce::Colour (0xff1f242b), f.getX(), f.getBottom(), false));
    g.fillRoundedRectangle (f, 9.0f);
    ui::paintPanelTexture (g, f, 9.0f);
    g.setColour (kLine.brighter (0.12f)); g.drawRoundedRectangle (f.reduced (0.5f), 9.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawLine (f.getX() + 10.0f, f.getY() + 1.5f, f.getRight() - 10.0f, f.getY() + 1.5f, 1.0f);
    g.setColour (kAccent.withAlpha (0.85f)); g.fillRoundedRectangle (juce::Rectangle<float> (f.getX() + 1.0f, f.getY() + 10.0f, 3.0f, f.getHeight() - 20.0f), 1.5f);
    auto r = area.reduced (14, 8);
    g.setColour (kAccent); g.setFont (uiFont (12.0f, true));
    auto head = r.removeFromTop (22);
    g.drawText (tr ("VU メーター", "VU METER"), head.removeFromLeft (110), juce::Justification::centredLeft);
    const int vw = std::min (r.getHeight() * 17 / 10, r.getWidth());
    paintVU (g, r.withSizeKeepingCentre (vw, r.getHeight()));
}

void UnmaskingView::paintVU (juce::Graphics& g, juce::Rectangle<int> r)
{
    auto face = r.toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0xff111418)); g.fillRoundedRectangle (r.toFloat(), 6.0f);                 // bezel
    g.setColour (juce::Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
    face = face.reduced (4.0f);
    g.setColour (juce::Colour (0xffefe6cf)); g.fillRoundedRectangle (face, 3.0f);
    const float R = (face.getWidth() * 0.5f - 12.0f) / std::sin (0.83f), R2 = R - 18.0f;
    const juce::Point<float> pivot (face.getCentreX(), face.getY() + 14.0f + R);
    auto pct = [] (double db) { return 100.0 * std::pow (10.0, db / 20.0); };
    auto angOf = [] (double p) { return (float) juce::jmap (juce::jlimit (0.0, 145.0, p), 0.0, 141.25, -0.83, 0.83); };
    auto pt = [&] (float a, float rad) { return juce::Point<float> (pivot.x + rad * std::sin (a), pivot.y - rad * std::cos (a)); };
    const juce::Colour ink (0xff2a2a2a), red (0xffc8473c);
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (face.toNearestInt());
    const bool grMode = false;
    juce::Path hot; hot.addCentredArc (pivot.x, pivot.y, R - 4, R - 4, 0, angOf (pct (0)), angOf (pct (3)), true);
    if (! grMode) { g.setColour (red); g.strokePath (hot, juce::PathStrokeType (4.0f)); }
    juce::Path cool; cool.addCentredArc (pivot.x, pivot.y, R - 4, R - 4, 0, angOf (pct (-20)), angOf (pct (0)), true);
    if (! grMode) { g.setColour (ink); g.strokePath (cool, juce::PathStrokeType (1.1f)); }
    g.setFont (uiFont (8.5f, true));
    auto grAng = [] (float d) { return juce::jmap (juce::jlimit (0.0f, 20.0f, d), 0.0f, 20.0f, 0.83f, -0.83f); };   // GR: needle rests at the right, swings left
    if (grMode)
    {
        for (int d : { 0, 2, 4, 6, 8, 10, 12, 16, 20 })
        {
            const float a = grAng ((float) d);
            g.setColour (ink); g.drawLine ({ pt (a, R - 8), pt (a, R) }, 1.3f);
            const auto c = pt (a, R2 - 2);
            g.drawText (juce::String (d), juce::Rectangle<float> (c.x - 12, c.y - 6, 24, 12), juce::Justification::centred);
        }
    }
    else for (int d : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
    {
        const float a = angOf (pct (d));
        g.setColour (d > 0 ? red : ink);
        g.drawLine ({ pt (a, R - 8), pt (a, R) }, 1.3f);
        if (d == -2 || d == -1) continue;
        const auto c = pt (a, R2 - 2);
        g.drawText (d > 0 ? "+" + juce::String (d) : juce::String (std::abs (d)), juce::Rectangle<float> (c.x - 12, c.y - 6, 24, 12), juce::Justification::centred);
    }
    g.setColour (ink.withAlpha (0.8f)); g.setFont (uiFont (11.0f, true));
    g.drawText (grMode ? "GR dB" : "VU", juce::Rectangle<float> (face.getX(), pivot.y - R * 0.5f, face.getWidth(), 18), juce::Justification::centred);
    g.setColour (ink.withAlpha (0.55f)); g.setFont (uiFont (8.0f));
    g.drawText (grMode ? "GAIN REDUCTION" : (vuSrc == 0 ? "IN  0 VU = -18 dBFS" : "OUT  0 VU = -18 dBFS"), face.reduced (6, 4), juce::Justification::topRight);
    const float a = angOf (pct ((double) vuShown));
    g.setColour (juce::Colour (0xff1b1b1b)); g.drawLine ({ pivot, pt (a, R + 2) }, 1.6f);
    g.setColour (ink.withAlpha (0.7f)); g.setFont (uiFont (9.0f));
    g.drawText (grMode ? juce::String() : (vuShown > -40.0f ? (vuShown >= 0 ? "+" : "") + juce::String (vuShown, 1) + " VU" : u8 ("—")), face.reduced (6, 4), juce::Justification::bottomRight);
    // glass: a soft highlight over the upper half
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f), face.getX(), face.getY(), juce::Colours::white.withAlpha (0.0f), face.getX(), face.getCentreY(), false));
    g.fillRoundedRectangle (face, 3.0f);
}

void UnmaskingView::paintGuide (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanelSurface (g, area.toFloat(), kPanel, kGold);
    auto r = area.reduced (14, 10);
    g.setColour (kGold); g.setFont (uiFont (12.0f, true));
    g.drawText (tr ("ガイド", "GUIDE"), r.removeFromTop (24), juce::Justification::centredLeft);
    g.setColour (kMuted); g.setFont (uiFont (9.5f));
    g.drawFittedText (tr ("目安です。点数ではありません。", "A rule of thumb, not a score."), r.removeFromTop (18), juce::Justification::topLeft, 1);
    r.removeFromTop (6);
    bool any = false;
    for (const auto& it : guide)
    {
        if (it.lamp != jpk::lab::Lamp::Yellow && it.lamp != jpk::lab::Lamp::Red) continue;
        any = true;
        auto row = r.removeFromTop (58);
        auto dot = row.removeFromLeft (22).removeFromTop (22).withSizeKeepingCentre (12, 12).toFloat();
        g.setColour (jpk::lab::lampColour (it.lamp)); g.fillEllipse (dot);
        g.setColour (kText); g.setFont (uiFont (10.5f, true));
        g.drawText (it.name.get (ja()) + "  " + it.value, row.removeFromTop (20), juce::Justification::centredLeft);
        g.setColour (kText.withAlpha (0.88f)); g.setFont (uiFont (10.0f));
        g.drawFittedText (it.reason.get (ja()), row, juce::Justification::topLeft, 2);
    }
    if (! any)
    {
        g.setColour (reading.valid ? kPass : kMuted); g.setFont (uiFont (11.0f));
        g.drawFittedText (reading.valid ? tr ("気になる点はありません。", "Nothing stands out.") : tr ("再生すると表示されます（約0.2秒〜）。", "Play to see the guide."), r.removeFromTop (40), juce::Justification::topLeft, 2);
    }
}

void UnmaskingView::paintResult (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanelSurface (g, area.toFloat(), kPanel, kGold);
    auto r = area.reduced (14, 10);
    auto head = r.removeFromTop (24);
    g.setColour (kGold); g.setFont (uiFont (12.0f, true));
    g.drawText (tr ("判定", "RESULT"), head, juce::Justification::centredLeft);
    const bool live = proc.isLiveScore();
    r.removeFromTop (44);   // the Judge / Reveal buttons
    if (! live && proc.judgePendingAt > 0.0)
    {
        g.setColour (kGold); g.setFont (uiFont (11.0f, true));
        g.drawFittedText (tr ("判定中…（数字が落ち着くまで数秒お待ちください）", "Judging… (a few seconds while the numbers settle)"), r.removeFromTop (40), juce::Justification::topLeft, 2);
        return;
    }
    if (! score.valid)
    {
        g.setColour (kMuted); g.setFont (uiFont (11.0f));
        g.drawFittedText (proc.isPlaying() ? tr ("数字が出るまで少しお待ちください（最大 6 秒）。Bypass を入れている間は音量差は測れません。", "Wait for the numbers (up to 6 s). The level difference is not measured while Bypass is on.")
                                           : tr ("▶ で再生すると判定できます。", "Press ▶: judging needs sound."), r, juce::Justification::topLeft, 4);
        return;
    }
    if (! live && ! proc.hasJudged)
    {
        g.setColour (kText.withAlpha (0.9f)); g.setFont (uiFont (11.0f));
        g.drawFittedText (tr ("耳とメーターで設定できたら［判定する］を押してください。合格かどうかと点数は、判定のあとに表示されます。\n\n（いつも点数を見ながら練習したいときは「点数を常に表示」をオンに）",
                              "When you have set it, press Judge. Pass or fail and the score appear after judging.\n\n(To practise with the score always visible, switch on \"Always show score\".)"),
                          r, juce::Justification::topLeft, 8);
        return;
    }
    const auto& sc = shownScore();
    if (! live && proc.judgedStale)
    {
        g.setColour (kGold); g.setFont (uiFont (10.5f, true));
        g.drawFittedText (tr ("設定を変えました。もう一度［判定する］を押してください（下は前回の判定）。", "Settings changed. Press Judge again (below: the last judgement)."), r.removeFromTop (34), juce::Justification::topLeft, 2);
    }
    g.setColour (sc.passed ? kPass : kAccent); g.setFont (uiFont (13.0f, true));
    g.drawText ((sc.passed ? tr ("合格 ✓  ", "PASS ✓  ") : (live ? tr ("まだ  ", "Not yet  ") : tr ("不合格  ", "Fail  "))) + juce::String (juce::roundToInt (sc.score)) + tr (" 点", " pts"),
                head.withTrimmedRight (158), juce::Justification::centredRight);
    for (const auto& it : sc.items)
    {
        auto row = r.removeFromTop (44);
        g.setColour (kText); g.setFont (uiFont (10.0f));
        g.drawText (it.name.get (ja()), row.removeFromTop (18), juce::Justification::centredLeft);
        auto bar = row.removeFromTop (14).reduced (0, 3).toFloat();   // centre = target, marks = tolerance
        g.setColour (kLine); g.fillRoundedRectangle (bar, 2.0f);
        const float cx = bar.getCentreX(), half = bar.getWidth() * 0.5f;
        const float e = juce::jlimit (-2.5f, 2.5f, it.error() / it.tolerance);
        g.setColour (it.ok() ? kPass : kWarn);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::min (cx, cx + e / 2.5f * half), bar.getY(), std::max (cx, cx + e / 2.5f * half) + 1.0f, bar.getBottom()));
        g.setColour (kGold);
        g.drawVerticalLine ((int) (cx - half / 2.5f), bar.getY() - 2.0f, bar.getBottom() + 2.0f);
        g.drawVerticalLine ((int) (cx + half / 2.5f), bar.getY() - 2.0f, bar.getBottom() + 2.0f);
        g.setColour (kText); g.drawVerticalLine ((int) cx, bar.getY() - 3.0f, bar.getBottom() + 3.0f);
        g.setColour (kMuted); g.setFont (uiFont (9.5f));
        const int dec = it.unit.isEmpty() ? 1 : 2;
        g.drawText (tr ("目標 ", "Target ") + juce::String (it.reference, dec) + tr ("  あなた ", "  Yours ") + juce::String (it.yours, dec) + (it.unit.isEmpty() ? juce::String() : " " + it.unit)
                    + tr ("  許容 ±", "  Tol ±") + juce::String (it.tolerance, dec), row, juce::Justification::centredLeft);
    }
    r.removeFromTop (8);
    if (sc.passed) { g.setColour (kPass); g.setFont (uiFont (10.5f)); g.drawFittedText (tr ("合格！ 次のレッスンへ進めます。", "Passed! You can go on to the next lesson."), r.removeFromTop (40), juce::Justification::topLeft, 2); }
    if (proc.revealed)
    {
        auto box = r.removeFromTop (70).reduced (0, 4);
        g.setColour (kHint.withAlpha (0.10f)); g.fillRoundedRectangle (box.toFloat(), 5.0f);
        g.setColour (kHint); g.setFont (uiFont (10.5f));
        g.drawFittedText (um::answerAt (proc.getMission()).get (ja()) + tr ("\n結果が合えば、別の設定でも正解です。", "\nAny other setting that reaches the result also passes."), box.reduced (8, 5), juce::Justification::topLeft, 4);
    }
}

void UnmaskingView::mouseMove (const juce::MouseEvent& e)
{
    if (! helpOn) return;
    const auto p = e.getEventRelativeTo (this).getPosition();
    int h = -1;
    for (size_t i = 0; i < helpCells.size(); ++i) if (helpCells[i].first.contains (p)) { h = (int) i; break; }
    if (h != hoverCell) { hoverCell = h; repaint(); }
}
void UnmaskingView::mouseExit (const juce::MouseEvent&) { if (hoverCell >= 0) { hoverCell = -1; repaint(); } }

void UnmaskingView::paintMyMixCard (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanelSurface (g, area.toFloat(), kPanel, kAccent);
    const bool j = ja();
    auto r = area.reduced (14, 12);
    drawEyebrow (g, r.removeFromTop (16), "MY MIX");
    auto titleRow = r.removeFromTop (26);
    drawPill (g, titleRow.removeFromLeft (56).reduced (0, 2).toFloat(), "MSN030", kAccent, uiFont (10.5f, true));
    g.setColour (kText); g.setFont (uiFont (14.0f, true));
    g.drawText (tr ("自分の曲のEQ", "EQ on your track"), titleRow.withTrimmedLeft (6), juce::Justification::centredLeft);
    g.setColour (kText.withAlpha (0.88f)); g.setFont (uiFont (10.5f));
    g.drawFittedText (tr ("DAW の入力にそのままかかります。点数や判定はありません。初期値は全バンド 0 dB で、何もしません。グラフで他のトラックとかぶる帯域を探し、削って居場所を分けます。",
                          "Runs on the DAW input as a real EQ. No score, no judging. All bands start at 0 dB and do nothing. Find where tracks overlap in the graph, and cut to give each its place."),
                      r.removeFromTop (70), juce::Justification::topLeft, 5);
    drawEyebrow (g, r.removeFromTop (16), "TRACK ROLE");
    r.removeFromTop (28 + 8);   // roleBox
    drawEyebrow (g, r.removeFromTop (16), tr ("REFERENCE（スペアナに重ねる）", "REFERENCE (over the spectrum)"));
    r.removeFromTop (28 + 4);   // refBox
    if (proc.getRefMode() == 1 && ! proc.sideChainConnected())
    {
        g.setColour (kGold); g.setFont (uiFont (9.0f));
        g.drawFittedText (tr ("DAW でこのプラグインのサイドチェインに信号を送ってください", "Route a signal to this plug-in's side-chain in the DAW"), r.removeFromTop (28), juce::Justification::topLeft, 2);
    }
    else r.removeFromTop (4);
    drawEyebrow (g, r.removeFromTop (16), "CHECKPOINTS");
    for (const auto& it : guide)
    {
        auto row = r.removeFromTop (30);
        auto dot = row.removeFromLeft (22).withSizeKeepingCentre (12, 12).toFloat();
        g.setColour (jpk::lab::lampColour (it.lamp)); g.fillEllipse (dot);
        g.setColour (kText); g.setFont (uiFont (10.5f));
        auto vr = row.removeFromRight (80);
        g.drawText (it.name.get (j), row, juce::Justification::centredLeft);
        g.setColour (kMuted); g.drawText (it.value.isEmpty() ? u8 ("—") : it.value, vr, juce::Justification::centredRight);
    }
    const float controlsY = (float) area.getBottom() - 292.0f;
    g.setColour (kLine.brighter (0.25f)); g.drawHorizontalLine ((int) controlsY, (float) area.getX() + 12.0f, (float) area.getRight() - 12.0f);
    drawEyebrow (g, juce::Rectangle<int> (area.getX() + 14, (int) controlsY + 8, 200, 16), "LISTEN");
    g.setColour (kMuted); g.setFont (uiFont (9.5f));
    g.drawFittedText (tr ("入力は DAW のトラックに固定です。上の［押して処理前を聴く］で処理前と比べられます（音量は処理後にそろえます）。",
                          "The input is the DAW track. Hold \"Hold: hear input\" in the header to compare with the unprocessed sound (level matched)."),
                      juce::Rectangle<int> (area.getX() + 14, (int) controlsY + 100, area.getWidth() - 28, 90), juce::Justification::topLeft, 6);
}

void UnmaskingView::paintToolsPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanelSurface (g, area.toFloat(), kPanel, kAccent);
    auto r = area.reduced (16, 10);
    drawEyebrow (g, r.removeFromTop (16), tr ("EQUALIZER / ツール", "EQUALIZER"));
    if (! proc.isMyMix())
    {
        g.setColour (kMuted); g.setFont (uiFont (9.5f));
        g.drawText (tr ("薄いバンドは固定（このレッスンでは使いません）", "Dimmed bands are locked (not used in this lesson)"), area.reduced (16, 10).removeFromTop (16), juce::Justification::centredRight);
    }
    auto t = area.reduced (16, 10); t.removeFromTop (26);
    const int w = t.getWidth() / 4;
    for (int b = 0; b < 4; ++b)
    {
        auto col = t.removeFromLeft (w);
        const bool f = proc.toolFree (pid::gain (b));
        g.setColour (kBandCol[b].withAlpha (f ? 0.95f : 0.35f)); g.setFont (uiFont (10.5f, true));
        auto head = col.removeFromTop (18).reduced (4, 0);
        g.fillEllipse (head.getX() + 0.0f, head.getY() + 3.0f, 12.0f, 12.0f);
        g.setColour (juce::Colour (0xff10131a)); g.setFont (uiFont (8.5f, true)); g.drawText (juce::String (b + 1), juce::Rectangle<float> ((float) head.getX(), head.getY() + 3.0f, 12.0f, 12.0f), juce::Justification::centred);
        g.setColour (kText.withAlpha (f ? 0.95f : 0.4f)); g.setFont (uiFont (10.5f, true));
        g.drawText (kBandName[b], head.withTrimmedLeft (18), juce::Justification::centredLeft);
        if (b < 3) { g.setColour (kLine); g.drawVerticalLine (col.getRight() - 1, (float) col.getY() + 4.0f, (float) col.getBottom() - 6.0f); }
    }
}

// Right column: the numbers (series position). The VU meter sits above.
void UnmaskingView::paintMeters (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanelSurface (g, area.toFloat(), kPanel, kAccent);
    auto r = area.reduced (14, 8);
    g.setColour (kAccent); g.setFont (uiFont (12.0f, true));
    g.drawText (tr ("読み取り", "READINGS"), r.removeFromTop (22), juce::Justification::centredLeft);
    if (helpOn) { g.setColour (kMuted); g.setFont (uiFont (9.0f)); g.drawText (tr ("項目にポインターを合わせると解説", "Point at a label for help"), area.reduced (14, 8).removeFromTop (22).withTrimmedRight (74), juce::Justification::centredRight); }
    const bool ok = reading.valid;
    helpCells.clear();
    auto cell = [&] (juce::Rectangle<int> c, const juce::String& label, const juce::String& value)
    {
        if (label.isNotEmpty()) helpCells.push_back ({ c, label });
        g.setColour (kMuted); g.setFont (uiFont (9.0f));
        g.drawText (label, c.removeFromTop (15), juce::Justification::centredLeft);
        g.setColour (kText); g.setFont (uiFont (14.0f, true));
        g.drawText (value, c, juce::Justification::centredLeft);
    };
    auto grid = [&] (juce::Rectangle<int> row, const juce::String& l1, const juce::String& v1, const juce::String& l2, const juce::String& v2, const juce::String& l3, const juce::String& v3)
    {
        const int w = row.getWidth() / 3;
        cell (row.removeFromLeft (w), l1, v1); cell (row.removeFromLeft (w), l2, v2); cell (row, l3, v3);
    };
    const auto dash = u8 ("—");
    if (! proc.isMyMix())
    {
        const bool shown = overlapShown();
        const auto sp = proc.collision();
        grid (r.removeFromTop (46), "Overlap", shown ? hzShort (sp.lo) + "–" + hzShort (sp.hi) + " Hz" : dash,
              "B reduced", ok ? juce::String (reading.reduceDb, 1) + " dB" : dash,
              "Elsewhere", ok ? juce::String (reading.offBandDb, 1) + " dB" : dash);
        grid (r.removeFromTop (46), "Level diff", ok ? juce::String (reading.levelDiffDb, 1) + " dB" : dash, {}, {}, {}, {});
    }
    else
    {
        const auto ep = proc.effectiveParams(); float cut = 0.0f, boost = 0.0f;
        for (const auto& b : ep.b) { cut = std::min (cut, (float) b.gainDb); boost = std::max (boost, (float) b.gainDb); }
        grid (r.removeFromTop (46), "Biggest cut", juce::String (cut, 1) + " dB", "Biggest boost", juce::String (boost, 1) + " dB", "Level diff", ok ? juce::String (reading.levelDiffDb, 1) + " dB" : dash);
    }
}

juce::String UnmaskingView::helpTextFor (const juce::String& k) const
{
    if (k == "Overlap")       return tr ("A と B が両方ともよく鳴っていて、居場所がぶつかっている帯域。上級では答え合わせまで表示しません。", "The band where A and B both sound strongly and fight for the same place. In advanced it stays hidden until Reveal.");
    if (k == "B reduced")     return tr ("かぶっている帯域で、B の音量（エネルギー）がEQで何 dB 下がったか。大きいほど居場所が空きます。", "How many dB the EQ took B down (energy) inside the overlap. More = more room for A.");
    if (k == "Elsewhere")     return tr ("かぶり以外の帯域で、B が最大で何 dB 変わったか。小さいほど、余計な所を触っていません。", "The largest change of B outside the overlap (dB). Smaller = you left the rest of B alone.");
    if (k == "Level diff")    return tr ("EQ後−EQ前の平均音量差（dB）。ズレると「大きい方が良く聞こえる」錯覚が出ます。", "Average output minus input level (dB). A mismatch makes the louder one sound better.");
    if (k == "Biggest cut")   return tr ("4つのバンドのうち一番深いカット（dB）。", "The deepest cut of the four bands (dB).");
    if (k == "Biggest boost") return tr ("4つのバンドのうち一番大きいブースト（dB）。", "The largest boost of the four bands (dB).");
    return {};
}

//==============================================================================
void UnmaskingView::resized()
{
    auto all = getLocalBounds().reduced (12, 10);
    headerArea = all.removeFromTop (50);
    {
        auto h = headerArea.reduced (10, 9);
        h.removeFromLeft (28 + kBrandW + 10);   // mark + title / byline + version
        modeMyBtn.setBounds (h.removeFromLeft (70)); modeLessonBtn.setBounds (h.removeFromLeft (70)); h.removeFromLeft (12);   // My Mix | Lessons
        langBtn.setBounds (h.removeFromRight (44));
        h.removeFromRight (6);
        zoom.setBounds (h.removeFromRight (62));
        h.removeFromRight (12);
        if (proc.isMyMix()) compareBtn.setBounds (h.removeFromRight (170));
        nextBtn.setBounds (h.removeFromRight (82)); h.removeFromRight (6);
        retryBtn.setBounds (h.removeFromRight (90)); h.removeFromRight (6);
        levelBox.setBounds (h.removeFromRight (96)); h.removeFromRight (6);
        prevBtn.setBounds (h.removeFromLeft (78)); h.removeFromLeft (6);   // left of the lesson selector (same as Cleanup)
        missionBox.setBounds (h.removeFromLeft (std::min (h.getWidth(), 420)));
    }
    all.removeFromTop (10);
    cardArea = all.removeFromLeft (270);
    all.removeFromLeft (12);
    auto right = all.removeFromRight (330);
    all.removeFromRight (12);
    meterPanelArea = right.removeFromTop (196);          // VU (top right)
    right.removeFromTop (10);
    meterArea = right.removeFromTop (150);               // readings
    right.removeFromTop (10);
    resultArea = right;
    {
        auto rr = resultArea.reduced (14, 10);
        auto head = rr.removeFromTop (24);
        liveBtn.setBounds (head.removeFromRight (150));
        auto row = rr.removeFromTop (40).reduced (0, 4);   // [判定する] [答え合わせ] side by side
        judgeBtn.setBounds (row.removeFromLeft ((row.getWidth() - 8) / 2));
        row.removeFromLeft (8);
        revealBtn.setBounds (row);
    }
    toolsArea = all.removeFromBottom (210);
    all.removeFromBottom (12);
    fieldArea = all;
    spectrum.setBounds (fieldArea);
    helpBtn.setBounds (meterArea.getRight() - 14 - 64, meterArea.getY() + 8, 64, 18);
    for (int k = 0; k < 2; ++k) vuBtn[k].setBounds (meterPanelArea.getRight() - 14 - 2 * 46 + k * 46, meterPanelArea.getY() + 10, 42, 18);

    // left card controls (same places as Cleanup / Pan & Width)
    {
        const int y0 = cardArea.getBottom() - 292, x = cardArea.getX() + 14, w = cardArea.getWidth() - 28;
        if (proc.isMyMix())
        {
            roleBox.setBounds (x, cardArea.getY() + 12 + 16 + 26 + 70 + 16, w, 28);
            refBox.setBounds (x, cardArea.getY() + 12 + 16 + 26 + 70 + 16 + 28 + 8 + 16, w, 28);
            matchBtn.setBounds (x, y0 + 30, w, 28);
            bypassBtn.setBounds (x, y0 + 62, w, 28);
        }
        else
        {
            auto srcRow = juce::Rectangle<int> (x, y0 + 26, w, 28);
            playBtn.setBounds (srcRow.removeFromRight (60).reduced (1));
            srcRow.removeFromRight (4);
            styleBox.setBounds (srcRow);
            bypassBtn.setBounds (x, y0 + 114, w, 28);
            matchBtn.setBounds (x, y0 + 146, w, 28);
            hintBtn.setBounds (x, cardArea.getBottom() - 78, w, 28);
        }
    }

    auto t = toolsArea.reduced (16, 10);
    t.removeFromTop (26 + 20);
    const int w = t.getWidth() / 4;
    for (int b = 0; b < 4; ++b)
    {
        auto col = t.removeFromLeft (w).reduced (4, 0);
        const int kw = col.getWidth() / 3;
        for (int k = 0; k < 3; ++k)
        {
            auto c = col.removeFromLeft (kw);
            knobLabels[(size_t) (b * 3 + k)].setBounds (c.removeFromTop (16).reduced (0, 0));
            knobs[(size_t) (b * 3 + k)].setBounds (c.removeFromTop (118));
        }
    }
}

juce::AudioProcessorEditor* UnmaskingProcessor::createEditor() { return new UnmaskingEditor (*this); }
