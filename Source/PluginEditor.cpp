// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#include "PluginEditor.h"

using namespace jpk::flat;

namespace
{
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
juce::String num (double v, int d) { return d <= 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, d); }
const juce::String kMinus = juce::String::fromUTF8 ("\xe2\x88\x92");
juce::String signedNum (double v, int d) { return (v < -0.0001 ? kMinus : juce::String()) + juce::String (std::abs (v), d); }
juce::String hzText (double f) { return f >= 1000.0 ? juce::String (f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
juce::String hzShort (double f) { return f >= 1000.0 ? juce::String (f / 1000.0, f >= 10000.0 ? 1 : 2) + "k" : juce::String (juce::roundToInt (f)); }
const char* levelShort (int l) { static const char* n[3] { "BEG", "INT", "ADV" }; return n[juce::jlimit (0, 2, l)]; }
const char* kBandName[4] { "LOW SHELF", "PEAK 1", "PEAK 2", "HIGH SHELF" };

// One instance in the reference / remote menu: number, role, host track name, a small spectrum and whether it sounds now.
struct InstanceRow : public juce::PopupMenu::CustomComponent
{
    InstanceRow (int slot_, bool selected_, bool ok_, bool remote_) : juce::PopupMenu::CustomComponent (false), selected (selected_), ok (ok_), remote (remote_)
    {
        auto& s = unm_shared::slots()[(size_t) slot_];
        head = "#" + juce::String (slot_ + 1);
        role = juce::String::fromUTF8 (jpk::lab::roleName (s.role.load(), false));
        track = s.name;
        sounding = s.inDb.load() > -60.0f && juce::Time::getMillisecondCounterHiRes() - s.stamp.load() < 1500.0;
        for (int i = 0; i < unm_shared::kPts; ++i) pts[(size_t) i] = s.pts[(size_t) i].load();
    }
    void getIdealSize (int& w, int& h) override { w = 380; h = 58; }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (3, 2);
        if (isItemHighlighted() && ok) { g.setColour (col::selected); g.fillRoundedRectangle (r.toFloat(), 4.0f); }
        const float a = ok ? 1.0f : 0.4f;
        auto dot = r.removeFromLeft (22).withSizeKeepingCentre (10, 10).toFloat();
        g.setColour ((sounding ? col::data : col::line).withAlpha (a)); g.fillEllipse (dot);
        auto thumb = r.removeFromRight (124).reduced (4, 6);
        auto tx = r.reduced (4, 4);
        g.setColour (col::text.withAlpha (a)); g.setFont (mono (15.0f, true));
        g.drawText (head, tx.removeFromLeft (34).removeFromTop (22), juce::Justification::centredLeft, false);
        g.setFont (sans (14.0f, true)); g.drawText (role + (selected ? juce::String::fromUTF8 ("   \xe2\x97\x8f") : juce::String()), tx.removeFromTop (22), juce::Justification::centredLeft, false);
        g.setColour ((track.isEmpty() ? col::sub : col::target).withAlpha (a)); g.setFont (sans (12.0f));
        g.drawText (! ok ? juce::String ("LESSONS: NOT AVAILABLE") : (track.isEmpty() ? juce::String (sounding ? "SIGNAL" : "NO SIGNAL") : track), tx, juce::Justification::centredLeft, true);
        g.setColour (col::ring); g.fillRect (thumb);
        juce::Path p;
        for (int i = 0; i < unm_shared::kPts; ++i)
        {
            const float x = thumb.getX() + thumb.getWidth() * (float) i / (float) (unm_shared::kPts - 1);
            const float y = thumb.getBottom() - thumb.getHeight() * juce::jlimit (0.0f, 1.0f, (pts[(size_t) i] + 90.0f) / 76.0f);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (col::sub.withAlpha (a)); g.strokePath (p, juce::PathStrokeType (1.2f));
        juce::ignoreUnused (remote);
    }
    bool selected, ok, remote, sounding = false; juce::String head, role, track; std::array<float, unm_shared::kPts> pts {};
};

}

//==============================================================================
// Spectrum: A (the track to keep), B before / after the EQ, the overlap, and the EQ curve (own +-18 dB scale) with 4 nodes.
void SpectrumView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::panel); g.fillRect (r);
    plot = r.reduced (16.0f, 0.0f); plot.removeFromTop (44.0f); plot.removeFromLeft (28.0f); plot.removeFromRight (34.0f); plot.removeFromBottom (30.0f);
    const bool ja = proc.isJapanese();
    drawCaps (g, "SPECTRUM (1/6 OCT) / EQ CURVE", { 16, 16, 260, 14 });
    if (proc.isMyMix() && reading.hasA)
    {   // the reference, big: in the DAW, select this track to find it
        const juce::String who = reading.refKind == 1 ? juce::String ("SIDE-CHAIN INPUT") : UnmaskingProcessor::slotName (juce::jmax (0, reading.refSlot), true);
        g.setColour (col::sub); g.setFont (caps (11.0f, 0.08f)); g.drawText ("REF", juce::Rectangle<int> (300, 13, 30, 20), juce::Justification::centredLeft, false);
        g.setColour (col::text); g.setFont (sans (17.0f, true));
        g.drawText (who, juce::Rectangle<int> (334, 10, getWidth() - 334 - 100, 26), juce::Justification::centredLeft, true);
    }
    for (double hz : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = xOfHz (hz);
        g.setColour (col::ring); g.fillRect (x - 0.5f, plot.getY(), 1.0f, plot.getHeight());
        g.setColour (col::sub); g.setFont (sans (11.0f));
        g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + "k" : juce::String ((int) hz), juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 5.0f, 40.0f, 14.0f).toNearestInt(), juce::Justification::centred, false);
    }
    for (int db = -18; db <= 18; db += 6)
    {
        const float y = yOfEq ((float) db);
        g.setColour (db == 0 ? col::line : col::ring); g.fillRect (plot.getX(), y - 0.5f, plot.getWidth(), 1.0f);
        g.setColour (col::sub); g.setFont (mono (11.0f));
        g.drawText ((db > 0 ? "+" : (db < 0 ? kMinus : juce::String())) + juce::String (std::abs (db)), juce::Rectangle<float> (plot.getRight() + 4.0f, y - 7.0f, 30.0f, 14.0f).toNearestInt(), juce::Justification::centredLeft, false);
    }
    g.setColour (col::sub); g.setFont (caps (11.0f, 0.08f));
    g.drawText ("EQ dB", juce::Rectangle<float> (plot.getRight() - 14.0f, plot.getY() - 24.0f, 48.0f, 14.0f).toNearestInt(), juce::Justification::centredLeft, false);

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
        {   // where A and B both sound: the overlap (target colour)
            g.setColour (col::target.withAlpha (0.12f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOfHz (sp.lo), plot.getY(), xOfHz (sp.hi), plot.getBottom()));
            g.setColour (col::target.withAlpha (0.7f));
            g.fillRect (xOfHz (sp.lo), plot.getY(), 1.0f, plot.getHeight()); g.fillRect (xOfHz (sp.hi), plot.getY(), 1.0f, plot.getHeight());
            g.setFont (caps (11.0f, 0.1f));
            g.drawText ("OVERLAP", juce::Rectangle<float> (xOfHz (sp.lo), plot.getY() + 4.0f, xOfHz (sp.hi) - xOfHz (sp.lo), 14.0f).toNearestInt(), juce::Justification::centred, false);
        }
        if (proc.isMyMix() && reading.ovOn)
            for (int i = 0; i < reading.ovN; ++i)
            {   // where the reference and this track sound together (frame by frame), same look as the Lessons overlap
                const auto& o = reading.ov[(size_t) i];
                g.setColour (col::target.withAlpha (0.12f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOfHz (o.lo), plot.getY(), xOfHz (o.hi), plot.getBottom()));
                g.setColour (col::target.withAlpha (0.7f));
                g.fillRect (xOfHz (o.lo), plot.getY(), 1.0f, plot.getHeight()); g.fillRect (xOfHz (o.hi), plot.getY(), 1.0f, plot.getHeight());
                g.setFont (caps (11.0f, 0.1f));
                g.drawText ("OVERLAP " + juce::String (juce::roundToInt (o.degree * 100.0f)) + "%", juce::Rectangle<float> (xOfHz (o.lo), plot.getY() + 4.0f, juce::jmax (96.0f, xOfHz (o.hi) - xOfHz (o.lo)), 14.0f).toNearestInt(), juce::Justification::centred, false);
            }
        if (reading.hasA)
        {
            juce::Path fa; curve (reading.a, true, fa); g.setColour (col::sub.withAlpha (0.18f)); g.fillPath (fa);
            juce::Path la; curve (reading.a, false, la); g.setColour (col::sub); g.strokePath (la, juce::PathStrokeType (1.5f));
        }
        juce::Path lb; curve (reading.bd, false, lb);
        juce::Path dash; const float pat[] { 4.0f, 3.0f }; juce::PathStrokeType (1.2f).createDashedStroke (dash, lb, pat, 2);
        g.setColour (col::text.withAlpha (0.6f)); g.fillPath (dash);
        juce::Path fw; curve (reading.bw, true, fw); g.setColour (col::data.withAlpha (0.22f)); g.fillPath (fw);
        juce::Path lw; curve (reading.bw, false, lw); g.setColour (col::data); g.strokePath (lw, juce::PathStrokeType (1.8f));

        const auto ep = proc.effectiveParams(); const double fs = proc.sampleRateNow();
        juce::Path eq; bool first = true;
        for (float x = plot.getX(); x <= plot.getRight(); x += 2.0f)
        {
            const double db = jpk::eq::responseDb (ep, fs, hzOfX (x));
            const float y = yOfEq (juce::jlimit (-kEqRange, kEqRange, (float) db));
            if (first) { eq.startNewSubPath (x, y); first = false; } else eq.lineTo (x, y);
        }
        g.setColour (juce::Colours::white); g.strokePath (eq, juce::PathStrokeType (2.2f));
    }
    for (int b = 0; b < jpk::eq::kBands; ++b)
    {
        const auto ep = proc.effectiveParams();
        const bool free = proc.toolFree (pid::gain (b));
        const float cx = xOfHz (ep.b[(size_t) b].freq), cy = yOfEq (ep.b[(size_t) b].gainDb);
        const float rad = (b == hover || b == dragBand) ? 10.0f : 8.0f;
        g.setColour ((free && ! locked) ? col::text : col::sub.withAlpha (0.75f)); g.fillEllipse (cx - rad, cy - rad, 2 * rad, 2 * rad);
        g.setColour (col::hotFg); g.setFont (mono (11.0f, true));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (cx - rad, cy - rad, 2 * rad, 2 * rad).toNearestInt(), juce::Justification::centred, false);
        if (b == hover || b == dragBand)
        {
            g.setColour (col::text); g.setFont (mono (11.5f));
            g.drawText (hzText (ep.b[(size_t) b].freq) + "  " + signedNum (ep.b[(size_t) b].gainDb, 1) + " dB  Q " + juce::String (ep.b[(size_t) b].q, 2),
                        juce::Rectangle<float> (cx - 100.0f, cy - rad - 22.0f, 200.0f, 16.0f).withX (juce::jlimit (plot.getX(), plot.getRight() - 200.0f, cx - 100.0f)).toNearestInt(), juce::Justification::centred, false);
        }
    }
    {   // legend
        auto lg = juce::Rectangle<float> (plot.getX() + 10.0f, plot.getBottom() - 22.0f, 900.0f, 14.0f);
        auto item = [&] (juce::Colour c, const juce::String& t, float w) { g.setColour (c); g.fillRect (lg.getX(), lg.getCentreY() - 1.5f, 14.0f, 3.0f); g.setColour (col::sub); g.setFont (sans (11.0f)); g.drawText (t, lg.withTrimmedLeft (20.0f).withWidth (w).toNearestInt(), juce::Justification::centredLeft, false); lg.removeFromLeft (w + 28.0f); };
        const bool lesson = ! proc.isMyMix();
        if (reading.hasA) item (col::sub, lesson ? juce::String ("A: KEEP") : (reading.refKind == 1 ? juce::String ("REF: SIDE-CHAIN") : "REF: " + UnmaskingProcessor::slotName (juce::jmax (0, reading.refSlot))), lesson ? 70.0f : 200.0f);
        item (col::text.withAlpha (0.6f), lesson ? "B: BEFORE EQ" : "INPUT: BEFORE", 100.0f);
        item (col::data, lesson ? "B: AFTER EQ" : "OUTPUT: AFTER", 100.0f);
        item (juce::Colours::white, "EQ CURVE", 70.0f);
    }
    juce::ignoreUnused (ja);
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
    if (locked) { dragBand = -1; return; }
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
    for (auto* b : std::initializer_list<juce::Component*> { &bypassBtn, &matchBtn, &picker, &prevBtn, &nextBtn, &retryBtn, &langBtn, &modeLessonBtn, &modeMyBtn,
                                                              &levelBtn[0], &levelBtn[1], &levelBtn[2], &stopBtn, &demoBtn, &trackBtn, &songBtn, &hintBtn, &compareBtn, &roleBtn, &refBtn,
                                                              &judgeBtn, &revealBtn, &liveBtn, &helpBtn, &vuBtn[0], &vuBtn[1], &zoom, &credit, &thisTabBtn, &refTabBtn, &applyBtn, &undoBtn })
        addAndMakeVisible (b);
    addAndMakeVisible (help);

    helpBtn.setClickingTogglesState (true); helpBtn.setToggleState (true, juce::dontSendNotification);
    helpBtn.onClick = [this] { helpOn = helpBtn.getToggleState(); help.hide(); repaint(); };
    for (int k = 0; k < 2; ++k)
    {
        vuBtn[k].setToggleState (k == vuSrc, juce::dontSendNotification); vuBtn[k].setShowDot (false); vuBtn[k].setTracking (0.06f);
        vuBtn[k].onClick = [this, k] { vuSrc = k; for (int m = 0; m < 2; ++m) vuBtn[m].setToggleState (m == k, juce::dontSendNotification); repaint (vuArea); };
    }
    prevBtn.setIcon (FB::Icon::Prev); nextBtn.setIcon (FB::Icon::Next); retryBtn.setIcon (FB::Icon::Retry);
    picker.onSelect = [this] (int i) { if (i != proc.getMission()) { proc.setMission (i); refreshTexts(); } };
    retryBtn.onClick = [this] { proc.retry(); refreshTexts(); };
    prevBtn.onClick  = [this] { if (proc.getMission() > 0) { proc.setMission (proc.getMission() - 1); refreshTexts(); } };
    nextBtn.onClick  = [this] { proc.setMission ((proc.getMission() + 1) % (int) um::missions().size()); refreshTexts(); };
    langBtn.onClick  = [this] { proc.setJapanese (! proc.isJapanese()); refreshTexts(); };
    for (int i = 0; i < 3; ++i) levelBtn[i].onClick = [this, i] { proc.setLevel (i); refreshTexts(); };
    revealBtn.setClickingTogglesState (true);
    revealBtn.onClick = [this] { proc.revealed = revealBtn.getToggleState(); refreshTexts(); };
    hintBtn.onClick = [this] { proc.openHint(); refreshTexts(); };
    judgeBtn.setToggleState (true, juce::dontSendNotification); judgeBtn.onClick = [this] { judge(); };
    liveBtn.setClickingTogglesState (true);
    liveBtn.onClick = [this] { proc.setLiveScore (liveBtn.getToggleState()); refreshTexts(); };
    modeMyBtn.onClick = [this] { proc.setMode (jpk::lab::Mode::MyMix); applyMode(); };
    modeLessonBtn.onClick = [this] { proc.setMode (jpk::lab::Mode::Lessons); applyMode(); };
    compareBtn.onStateChange = [this] { proc.compareHeld = compareBtn.isDown(); };
    roleBtn.onClick = [this]
    {
        juce::PopupMenu m;
        for (int i = 0; i < jpk::lab::kNumRoles; ++i) m.addItem (i + 1, u8 (jpk::lab::roleName (i, false)), true, i == proc.getRole());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&roleBtn), [this] (int r) { if (r > 0) { proc.setRole (r - 1); refreshTexts(); } });
    };
    refBtn.onClick = [this] { showInstanceMenu (refBtn, false); };
    thisTabBtn.onClick = [this] { setRefView (false); };
    refTabBtn.onClick = [this]
    {
        UnmaskingProcessor::EqValues probe;
        if (refView || rSlot < 0 || ! UnmaskingProcessor::remoteRead (rSlot, rGen, probe)) showInstanceMenu (refTabBtn, true);   // already on REF: click again to choose another
        else setRefView (true);
    };
    applyBtn.onClick = [this] { applyAdvice(); };
    undoBtn.onClick = [this] { proc.undoApply(); updateAdvice(); repaint(); };
    songBtn.onClick = [this]
    {
        juce::PopupMenu m;
        for (int s = 0; s < StemSynth::kNumVariations; ++s) m.addItem (s + 1, StemSynth::variationName (s, false), true, s == proc.getStyle());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&songBtn), [this] (int r) { if (r > 0) { proc.setStyle (r - 1); refreshTexts(); } });
    };
    stopBtn.onClick = [this] { if (! proc.isTrackSource()) proc.setPlaying (! proc.isPlaying()); };
    demoBtn.onClick = [this] { proc.setTrackSource (false); refreshTexts(); };
    trackBtn.onClick = [this] { proc.setTrackSource (true); refreshTexts(); };
    bypassBtn.setClickingTogglesState (true);
    bypassAtt = std::make_unique<BA> (proc.apvts, pid::bypass, bypassBtn);
    matchBtn.setTracking (0.04f); songBtn.setTracking (0.02f); refBtn.setTracking (0.02f);
    matchBtn.onClick = [this] { if (auto* pr = proc.apvts.getParameter (pid::matchLvl)) pr->setValueNotifyingHost (pr->getValue() > 0.5f ? 0.0f : 1.0f); };
    bypassBtn.setTracking (0.05f);
    compareBtn.setTracking (0.05f);

    const char* names[3] { "FREQ", "GAIN", "Q" };
    const char* units[3] { "Hz", "dB", "" };
    const AK::Size sizes[3] { AK::Size::Small, AK::Size::Medium, AK::Size::Small };   // GAIN = medium, FREQ / Q = small
    for (int b = 0; b < 4; ++b)
        for (int k = 0; k < 3; ++k)
        {
            const size_t i = (size_t) (b * 3 + k);
            knobs[i] = std::make_unique<AK> (sizes[k]);
            auto& s = *knobs[i];
            s.setCaption (names[k], units[k]);
            s.setBipolar (k == 1);
            if (k == 0) { s.textFromValueFunction = [] (double v) { return hzShort (v); };
                          s.valueFromTextFunction = [] (const juce::String& t) { const auto x = t.trim(); return x.containsIgnoreCase ("k") ? x.getDoubleValue() * 1000.0 : x.getDoubleValue(); }; }
            if (k == 1) s.setNumDecimalPlacesToDisplay (1);
            if (k == 2) s.setNumDecimalPlacesToDisplay (2);
            s.setDoubleClickReturnValue (true, k == 0 ? (b == 0 ? 100.0 : b == 1 ? 400.0 : b == 2 ? 2500.0 : 8000.0) : k == 1 ? 0.0 : (b == 0 || b == 3 ? 0.71 : 1.0));
            addAndMakeVisible (s);
            knobAtt[i] = std::make_unique<SA> (proc.apvts, k == 0 ? pid::freq (b) : k == 1 ? pid::gain (b) : pid::q (b), s);
            // REF tab: the dial writes to the other instance (the attachment is dropped then, see setRefView)
            s.onDragStart = [this, b, k, i] { if (! refView) return; knobDown[i] = true; UnmaskingProcessor::remoteGesture (rSlot, rGen, b, k, true); };
            s.onValueChange = [this, b, k, i]
            {
                if (! refView) return;
                const bool loose = ! knobDown[i];
                if (loose) UnmaskingProcessor::remoteGesture (rSlot, rGen, b, k, true);
                UnmaskingProcessor::remoteSet (rSlot, rGen, b, k, (float) knobs[(size_t) i]->getValue());
                if (loose) UnmaskingProcessor::remoteGesture (rSlot, rGen, b, k, false);
            };
            s.onDragEnd = [this, b, k, i] { if (! refView) return; knobDown[i] = false; UnmaskingProcessor::remoteGesture (rSlot, rGen, b, k, false); };
        }
    lastHash = toolsHash();
    setupHelp();
    help.toFront (false);
    refreshTexts();
    startTimerHz (30);
}

UnmaskingView::~UnmaskingView() { proc.compareHeld = false; stopTimer(); setLookAndFeel (nullptr); }

void UnmaskingView::refreshPicker()
{
    std::vector<LessonPicker::Item> items;
    for (size_t i = 0; i < um::missions().size(); ++i)
    {
        const auto& m = um::missions()[i];
        items.push_back ({ m.code, m.title.get (ja()), proc.getProgress().isPassed (m.code) });
    }
    picker.set (std::move (items), proc.getMission());
}

namespace
{
juce::String shortRole (int r) { return r == (int) jpk::lab::Role::DrumBus ? juce::String ("DrumBus") : juce::String::fromUTF8 (jpk::lab::roleName (r, false)); }
}

juce::String UnmaskingView::refTarget() const { return rSlot >= 0 ? UnmaskingProcessor::slotName (rSlot, true) : juce::String(); }

// The reference menu and the REF tab's chooser: one row per MSN030 in this process (number, role, track name, small spectrum, signal).
void UnmaskingView::showInstanceMenu (juce::Component& target, bool forRemote)
{
    juce::PopupMenu m;
    const int sel = forRemote ? (refView ? 100 + rSlot : -1) : (proc.getRefMode() == 0 ? 1 : proc.getRefMode() == 1 ? 2 : 100 + proc.getRefSlot());
    if (! forRemote)
    {
        m.addItem (1, "OFF", true, sel == 1);
        m.addItem (2, "SIDE-CHAIN INPUT", true, sel == 2);
        juce::PopupMenu sub;
        for (int r = 0; r < jpk::lab::kNumRoles; ++r) sub.addItem (200 + r, u8 (jpk::lab::roleName (r, false)), true, r == proc.getScRole());
        m.addSubMenu ("SIDE-CHAIN ROLE", sub);
        m.addSeparator();
    }
    int count = 0;
    for (int i = 0; i < unm_shared::kSlots; ++i)
        if (i != proc.mySlot() && unm_shared::slots()[(size_t) i].used.load())
        {
            UnmaskingProcessor::EqValues tmp;
            const bool ok = ! forRemote || UnmaskingProcessor::remoteRead (i, UnmaskingProcessor::slotGen (i), tmp);
            juce::PopupMenu::Item it; it.itemID = 100 + i; it.isEnabled = ok; it.isTicked = (sel == 100 + i);
            it.customComponent = new InstanceRow (i, sel == 100 + i, ok, forRemote);
            m.addItem (it); ++count;
        }
    if (count == 0) m.addItem (999, "NO OTHER MSN030 IN THIS PROCESS", false, false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [this, forRemote] (int id)
    {
        if (id <= 0 || id == 999) return;
        if (forRemote) { if (id >= 100 && id < 200) { rSlot = id - 100; rGen = UnmaskingProcessor::slotGen (rSlot); setRefView (true); } return; }
        if (id == 1) proc.setRef (0, -1); else if (id == 2) proc.setRef (1, -1); else if (id >= 200 && id < 300) proc.setScRole (id - 200); else if (id >= 100) proc.setRef (2, id - 100);
        refreshRefBtn(); repaint();
    });
}

// REF tab on: the dials stop following this plug-in's parameters and show / move the other instance's EQ. Off: they are attached again.
void UnmaskingView::setRefView (bool on)
{
    if (on)
    {
        UnmaskingProcessor::EqValues v;
        if (! proc.isMyMix() || rSlot < 0 || ! UnmaskingProcessor::remoteRead (rSlot, rGen, v)) on = false;
    }
    if (on != refView)
    {
        refView = on;
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < 3; ++k)
            {
                const size_t i = (size_t) (b * 3 + k);
                if (on) knobAtt[i].reset();
                else knobAtt[i] = std::make_unique<SA> (proc.apvts, k == 0 ? pid::freq (b) : k == 1 ? pid::gain (b) : pid::q (b), *knobs[i]);
                knobDown[i] = false;
            }
        spectrum.setLocked (on);
    }
    thisTabBtn.setToggleState (! refView, juce::dontSendNotification); refTabBtn.setToggleState (refView, juce::dontSendNotification);
    refTabBtn.setButtonText (rSlot >= 0 ? "REF " + UnmaskingProcessor::slotName (rSlot) : juce::String ("REF"));
    if (refView) pollRemote();
    help.hide(); repaint (toolsArea);
}

void UnmaskingView::pollRemote()
{
    if (! refView) return;
    UnmaskingProcessor::EqValues v;
    if (! UnmaskingProcessor::remoteRead (rSlot, rGen, v)) { setRefView (false); return; }   // closed (or left My Mix): back to THIS
    for (int b = 0; b < 4; ++b)
        for (int k = 0; k < 3; ++k)
        {
            const size_t i = (size_t) (b * 3 + k);
            if (knobDown[i] || knobs[i]->isMouseButtonDown()) continue;
            const double val = k == 0 ? v.f[(size_t) b] : k == 1 ? v.g[(size_t) b] : v.q[(size_t) b];
            if (std::abs (knobs[i]->getValue() - val) > 1.0e-4) knobs[i]->setValue (val, juce::dontSendNotification);
        }
}

// The advice for the biggest overlap between THIS and the reference, and which track / band APPLY would change.
void UnmaskingView::updateAdvice()
{
    adv = {};
    if (! proc.isMyMix() || ! reading.ovOn || ! reading.ovReady) return;
    if (reading.ovN == 0) { adv.none = true; return; }
    const auto& o = reading.ov[0];
    const double centre = std::sqrt ((double) o.lo * (double) o.hi);
    const auto* e = unm_adv::find (proc.getRole(), reading.ovRoleRef, centre);
    adv.text = u8 (ja() ? e->ja : e->en).replace ("{F}", hzText (centre));
    adv.hz = centre; adv.db = e->db;
    if (e->target == unm_adv::kAny || e->target == proc.getRole()) { adv.slot = proc.mySlot(); }
    else if (reading.refKind == 2 && reading.ovRoleRef == e->target) adv.slot = reading.refSlot;
    if (adv.slot >= 0) { adv.gen = UnmaskingProcessor::slotGen (adv.slot); adv.canApply = true; }
    else adv.why = tr ("適用先がありません（サイドチェインは操作できません）", "No target: a side-chain input cannot be changed");
}

void UnmaskingView::applyAdvice()
{
    if (! adv.canApply) return;
    if (! proc.applyAdvice (adv.slot, adv.gen, adv.hz, adv.db)) adv.why = tr ("適用できませんでした（相手が閉じたか、Lessons です）", "Could not apply (the instance closed or is in Lessons)");
    updateAdvice(); repaint (judgeArea);
}

void UnmaskingView::pickRemoteFromPair (int row)
{
    if (row < 0 || row >= reading.nTop) return;
    const auto& p = reading.top[(size_t) row];
    juce::PopupMenu m;
    m.addItem (1, "REMOTE " + UnmaskingProcessor::slotName (p.slotX) + (p.slotX == proc.mySlot() ? "  (THIS)" : ""), p.slotX != proc.mySlot());
    m.addItem (2, "REMOTE " + UnmaskingProcessor::slotName (p.slotY) + (p.slotY == proc.mySlot() ? "  (THIS)" : ""), p.slotY != proc.mySlot());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&refTabBtn), [this, p] (int id)
    {
        if (id != 1 && id != 2) return;
        rSlot = id == 1 ? p.slotX : p.slotY; rGen = UnmaskingProcessor::slotGen (rSlot); setRefView (true);
    });
}

void UnmaskingView::refreshRefBtn()
{
    juce::String t = "OFF";
    if (proc.getRefMode() == 1) t = "SIDE-CHAIN INPUT";
    else if (proc.getRefMode() == 2) t = "INSTANCE " + UnmaskingProcessor::slotName (juce::jmax (0, proc.getRefSlot()));
    refBtn.setButtonText (t);
}

void UnmaskingView::refreshTexts()
{
    const bool j = ja();
    {   // MISSION: up to 4 numbered steps (the task sentences + a closing JUDGE step), control names in bold
        const juce::StringArray terms { "Peak 1", "Peak 2", "Bypass", "Freq", "Gain", "JUDGE", "LOW SHELF", "HIGH SHELF" };
        std::vector<juce::String> v;
        for (auto& s : jpk::flat::splitSteps (proc.mission().task.get (j), 3)) v.push_back (jpk::flat::boldTerms (s, terms));
        if (v.size() < 4) v.push_back (j ? juce::String::fromUTF8 ("**JUDGE** を押す") : juce::String ("Press **JUDGE**"));
        stepList.setSteps (v);
    }
    refreshPicker();
    for (int i = 0; i < 3; ++i) levelBtn[i].setToggleState (i == proc.getLevel(), juce::dontSendNotification);
    prevBtn.setEnabled (proc.getMission() > 0);
    revealBtn.setToggleState (proc.revealed, juce::dontSendNotification);
    langBtn.setButtonText (j ? "JA" : "EN");
    hintBtn.setButtonText ("HINT " + juce::String (proc.hints.opened) + " / 3");
    hintBtn.setEnabled (proc.hints.canOpenMore());
    liveBtn.setToggleState (proc.isLiveScore(), juce::dontSendNotification);
    roleBtn.setButtonText (u8 (jpk::lab::roleName (proc.getRole(), false)));
    refreshRefBtn();
    applyMode();
    resized();
    repaint();
}

void UnmaskingView::applyMode()
{
    const bool mm = proc.isMyMix();
    lastMode = mm ? 0 : 1;
    modeMyBtn.setToggleState (mm, juce::dontSendNotification);
    modeLessonBtn.setToggleState (! mm, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &prevBtn, &picker, &nextBtn, &levelBtn[0], &levelBtn[1], &levelBtn[2], &retryBtn, &revealBtn, &judgeBtn, &liveBtn, &hintBtn, &stopBtn, &demoBtn, &trackBtn, &songBtn })
        c->setVisible (! mm);
    judgeBtn.setVisible (! mm && ! proc.isLiveScore());
    compareBtn.setVisible (mm); roleBtn.setVisible (mm); refBtn.setVisible (mm);
    for (auto* c : { &thisTabBtn, &refTabBtn, &applyBtn, &undoBtn }) c->setVisible (mm);
    if (! mm && refView) setRefView (false);
    for (int b = 0; b < 4; ++b)
    {
        const bool f = proc.toolFree (pid::gain (b));
        for (int k = 0; k < 3; ++k) knobs[(size_t) (b * 3 + k)]->setEnabled (f);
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

void UnmaskingView::judge()
{
    const double now = juce::Time::getMillisecondCounterHiRes(), ready = proc.lastToolChange + 6500.0;   // the 6 s measuring window must settle
    if (now < ready) { proc.judgePendingAt = ready; repaint(); return; }
    proc.judge();
    repaint();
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
    { proc.getProgress().markPassed (proc.mission().code); refreshPicker(); }
    judgeBtn.setEnabled (proc.judgePendingAt <= 0.0);
    matchBtn.setToggleState (proc.apvts.getRawParameterValue (pid::matchLvl)->load() > 0.5f, juce::dontSendNotification);
    const bool tr_ = proc.isTrackSource(), pl = proc.isPlaying();
    demoBtn.setSkin (tr_ ? FB::Skin::Panel : FB::Skin::Hot); trackBtn.setSkin (tr_ ? FB::Skin::Hot : FB::Skin::Panel);
    demoBtn.setToggleState (! tr_, juce::dontSendNotification); trackBtn.setToggleState (tr_, juce::dontSendNotification);
    stopBtn.setIcon (pl ? FB::Icon::Stop : FB::Icon::Play); stopBtn.setSmallCaption (pl ? "STOP" : "PLAY"); stopBtn.setEnabled (! tr_);
    {
        auto nm = juce::String (StemSynth::variationName (proc.getStyle(), false)).fromFirstOccurrenceOf (". ", false, false).replace (" (", u8 (" \xc2\xb7 ")).replace (")", "");
        songBtn.setButtonText (tr_ ? juce::String ("DAW TRACK INPUT") : (pl ? u8 ("\xe2\x96\xb6 ") : juce::String()) + nm);
        songBtn.setEnabled (! tr_);
    }
    vuShown = (vuSrc == 0 ? proc.vuInDb() : proc.vuDb()) + 18.0f;
    if (proc.isMyMix() && ++refStamp % 30 == 0) refreshRefBtn();
    if (proc.isMyMix()) { updateAdvice(); pollRemote(); } else if (refView) setRefView (false);
    if ((reading.nTop > 0 && proc.isMyMix()) != lastRank) { lastRank = ! lastRank; resized(); }
    undoBtn.setEnabled (proc.canUndo()); applyBtn.setEnabled (adv.canApply);
    spectrum.update (reading, overlapShown());
    repaint (cardArea); repaint (vuArea); repaint (readoutArea); repaint (judgeArea); if (proc.isMyMix()) repaint (toolsArea);
}

//==============================================================================
void UnmaskingView::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    drawTopBar (g, barArea);
    {   // brand
        auto b = barArea.reduced (12, 0).withWidth (224);
        g.setColour (col::text); g.setFont (caps (14.0f, 0.08f));
        g.drawText ("MSN030 UNMASKING", b.removeFromTop (barArea.getHeight() / 2 + 4).withTrimmedTop (4), juce::Justification::bottomLeft, false);
        g.setColour (col::sub); g.setFont (sans (11.0f));
        g.drawText (u8 ("Mix Study Note \xc2\xb7 EQ \xc2\xb7 v" JucePlugin_VersionString), b, juce::Justification::topLeft, false);
    }
    for (int i = 0; i < 4; ++i) if (sepX[i] > 0) drawBarSeparator (g, sepX[i], barArea);
    drawPanel (g, cardArea);
    if (proc.isMyMix()) paintLeftMyMix (g); else paintLeftLesson (g);
    paintVU (g); paintReadout (g);
    if (proc.isMyMix()) paintGuide (g); else paintJudge (g);
    paintDialsPanel (g);
}

juce::String UnmaskingView::criteriaName (const juce::String& s) const
{
    juce::String out; int depth = 0;
    for (auto it = s.getCharPointer(); ! it.isEmpty(); ++it)
    {
        const auto c = *it;
        if (c == 0xFF08 || c == '(') { ++depth; continue; }
        if (c == 0xFF09 || c == ')') { depth = juce::jmax (0, depth - 1); continue; }
        if (depth == 0) out += juce::String::charToString (c);
    }
    return out.trim();
}

void UnmaskingView::paintDialsPanel (juce::Graphics& g)
{
    drawPanel (g, toolsArea);
    drawCaps (g, "EQUALIZER", { toolsArea.getX() + 16, toolsArea.getY() + 16, 200, 14 });
    if (! proc.isMyMix())
        drawCaps (g, "LOCKED BANDS ARE DIMMED", { toolsArea.getRight() - 316, toolsArea.getY() + 16, 300, 14 }, col::sub, juce::Justification::centredRight, 11.0f);
    else
    {   // THIS / REF: while REF is on the dials move another track, so it is named big and the panel gets an amber edge
        auto head = juce::Rectangle<int> (toolsArea.getX() + 150, toolsArea.getY() + 8, toolsArea.getWidth() - 150 - 16 - 190 - 66 - 12, 30);
        if (refView)
        {
            g.setColour (col::target); g.drawRoundedRectangle (toolsArea.toFloat().reduced (1.0f), 6.0f, 2.0f);
            g.setFont (caps (11.0f, 0.1f)); g.drawText ("REMOTE", head.removeFromLeft (64), juce::Justification::centredLeft, false);
            g.setColour (col::text); g.setFont (sans (18.0f, true)); g.drawText (refTarget(), head, juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour (col::sub); g.setFont (caps (11.0f, 0.1f)); g.drawText ("THIS TRACK", head.removeFromLeft (110), juce::Justification::centredLeft, false);
            g.setColour (col::text); g.setFont (sans (15.0f, true)); g.drawText (UnmaskingProcessor::slotName (proc.mySlot(), true), head, juce::Justification::centredLeft, true);
        }
    }
    const int gw = (toolsArea.getWidth() - 32) / 4;
    for (int b = 0; b < 4; ++b)
    {
        const bool f = proc.toolFree (pid::gain (b));
        const int x = toolsArea.getX() + 16 + b * gw;
        drawDot (g, (float) x + 8.0f, (float) toolsArea.getY() + 51.0f, 14.0f, f ? col::text : col::sub.withAlpha (0.75f));
        g.setColour (col::hotFg); g.setFont (mono (11.0f, true)); g.drawText (juce::String (b + 1), x + 1, toolsArea.getY() + 44, 14, 14, juce::Justification::centred, false);
        drawCaps (g, kBandName[b], { x + 22, toolsArea.getY() + 44, gw - 30, 14 }, f ? col::text : col::sub.withAlpha (0.75f));
        if (b < 3) { g.setColour (col::selected.withAlpha (0.6f)); g.fillRect (x + gw - 1, toolsArea.getY() + 44, 1, toolsArea.getHeight() - 60); }
    }
}

void UnmaskingView::paintVU (juce::Graphics& g)
{
    drawPanel (g, vuArea);
    drawCaps (g, "VU METER", { vuArea.getX() + 16, vuArea.getY() + 16, 100, 14 });
    VUSpec s;
    auto frac = [] (double db) { return (float) (100.0 * std::pow (10.0, db / 20.0) / 141.25); };
    for (int d : { -20, -10, -5, 0, 3 }) s.ticks.push_back ({ frac (d), d > 0 ? "+" + juce::String (d) : (d == 0 ? juce::String ("0") : kMinus + juce::String (-d)), d >= 0 });
    s.hotFrom = frac (0.0); s.hotTo = 1.0f;
    s.needle = juce::jlimit (0.0f, 1.0f, frac ((double) vuShown));
    s.valueText = vuShown > -40.0f ? signedNum (vuShown, 1) + " VU" : u8 ("\xe2\x80\x94");
    drawFlatVU (g, juce::Rectangle<int> (vuArea.getX() + 16, vuArea.getY() + 48, vuArea.getWidth() - 32, vuArea.getHeight() - 56), s);
}

void UnmaskingView::paintReadout (juce::Graphics& g)
{
    drawPanel (g, readoutArea);
    drawCaps (g, "READOUT", { readoutArea.getX() + 16, readoutArea.getY() + 16, 100, 14 });
    helpCells.clear();
    const bool ok = reading.valid;
    const auto dash = u8 ("\xe2\x80\x94");
    auto cell = [&] (int col_, int row, const juce::String& label, const juce::String& value)
    {
        juce::Rectangle<int> c (readoutArea.getX() + 16 + col_ * 124, readoutArea.getY() + 48 + row * 44, 124, 40);
        helpCells.push_back ({ c, label });
        g.setColour (col::sub); g.setFont (sans (11.0f)); g.drawText (label, c.removeFromTop (15), juce::Justification::centredLeft, false);
        g.setColour (col::text); g.setFont (mono (value.length() > 9 ? 17.0f : 22.0f)); g.drawText (value, c, juce::Justification::centredLeft, false);
    };
    if (! proc.isMyMix())
    {
        const bool shown = overlapShown();
        const auto sp = proc.collision();
        cell (0, 0, "Overlap", shown ? hzShort (sp.lo) + u8 ("\xe2\x80\x93") + hzShort (sp.hi) : dash);
        cell (1, 0, "B reduced", ok ? juce::String (reading.reduceDb, 1) + " dB" : dash);
        cell (0, 1, "Elsewhere", ok ? juce::String (reading.offBandDb, 1) + " dB" : dash);
        cell (1, 1, "Level diff", ok ? signedNum (reading.levelDiffDb, 1) + " dB" : dash);
    }
    else
    {
        const auto ep = proc.effectiveParams(); float cut = 0.0f, boost = 0.0f;
        for (const auto& b : ep.b) { cut = std::min (cut, (float) b.gainDb); boost = std::max (boost, (float) b.gainDb); }
        cell (0, 0, "Biggest cut", signedNum (cut, 1) + " dB");
        cell (1, 0, "Biggest boost", signedNum (boost, 1) + " dB");
        cell (0, 1, "Level diff", ok ? signedNum (reading.levelDiffDb, 1) + " dB" : dash);
        cell (1, 1, "Instances", juce::String (juce::jmax (1, unm_shared::usedCount())));
        juce::String ovHz = dash, ovPct = dash;
        if (reading.ovOn) { if (! reading.ovReady) ovHz = ovPct = u8 ("\xe2\x80\xa6"); else if (reading.ovN == 0) { ovHz = "None"; ovPct = "0 %"; }
                            else { ovHz = hzShort (reading.ov[0].lo) + u8 ("\xe2\x80\x93") + hzShort (reading.ov[0].hi); ovPct = juce::String (juce::roundToInt (reading.ov[0].degree * 100.0f)) + " %"; } }
        cell (0, 2, "Overlap", ovHz);
        cell (1, 2, "Overlap amount", ovPct);
        if (unm_shared::usedCount() <= 1)
        {
            g.setColour (col::sub); g.setFont (sans (11.0f));
            g.drawText ("No other MSN030 in this process", juce::Rectangle<int> (readoutArea.getX() + 16, readoutArea.getBottom() - 24, readoutArea.getWidth() - 32, 14), juce::Justification::centredLeft, false);
        }
    }
}

juce::String UnmaskingView::helpTextFor (const juce::String& k) const
{
    if (proc.isMyMix())
    {
        if (k == "Overlap")        return tr ("リファレンスとこのトラックが「同時に」鳴っている帯域（1/3オクターブ単位）。約4秒の平均で、交互に鳴る音はかぶりと数えません。", "Bands where the reference and this track sound at the same time (1/3 octave), averaged over about 4 s. Sounds that take turns do not count.");
        if (k == "Overlap amount") return tr ("かぶっている帯域で、小さい方の音のうち、相手と同時に鳴っている割合。50%以上で「かぶり」として表示します。目安です。", "In the overlapping bands, the share of the quieter track's energy that sounds together with the other. From 50% it is shown as an overlap. A rule of thumb.");
        if (k == "Instances")      return tr ("この DAW（同じプロセス）で動いている MSN030 の数。2つ以上あると、リファレンスや REF タブで別のトラックを選べます。別プロセスのホストでは見えません。", "How many MSN030 are running in this DAW (same process). With two or more you can pick another track as reference or in the REF tab. A host that runs plug-ins in separate processes hides them.");
    }
    if (k == "Overlap")       return tr ("A と B が両方ともよく鳴っていて、居場所がぶつかっている帯域。上級では答え合わせまで表示しません。", "The band where A and B both sound strongly and fight for the same place. In advanced it stays hidden until ANSWER.");
    if (k == "B reduced")     return tr ("かぶっている帯域で、B の音量（エネルギー）がEQで何 dB 下がったか。大きいほど居場所が空きます。", "How many dB the EQ took B down (energy) inside the overlap. More = more room for A.");
    if (k == "Elsewhere")     return tr ("かぶり以外の帯域で、B が最大で何 dB 変わったか。小さいほど、余計な所を触っていません。", "The largest change of B outside the overlap (dB). Smaller = you left the rest of B alone.");
    if (k == "Level diff")    return tr ("EQ後−EQ前の平均音量差（dB）。ズレると「大きい方が良く聞こえる」錯覚が出ます。", "Average output minus input level (dB). A mismatch makes the louder one sound better.");
    if (k == "Biggest cut")   return tr ("4つのバンドのうち一番深いカット（dB）。", "The deepest cut of the four bands (dB).");
    if (k == "Biggest boost") return tr ("4つのバンドのうち一番大きいブースト（dB）。", "The largest boost of the four bands (dB).");
    return {};
}

void UnmaskingView::mouseMove (const juce::MouseEvent& e)
{
    const auto p = e.getEventRelativeTo (this).getPosition();
    if (! proc.isMyMix() && autoR.contains (p))
    {
        help.showAt (autoR, "AUTO", tr ("オンにすると、DAW が再生を始めたときデモを自動で止めて TRACK に切り替えます。", "On: when the DAW starts playing, the demo stops and the input switches to TRACK."));
        return;
    }
    if (proc.isMyMix() && lastRank)
        for (int i = 0; i < 3; ++i)
            if (rankR[i].contains (p) && i < reading.nTop) { help.showAt (rankR[i], "TOP OVERLAPS", tr ("全トラックの組み合わせで、かぶりの大きい順。クリックで、そのトラックの EQ を REF タブで遠隔操作できます。", "The biggest overlaps over every pair of tracks. Click to control that track's EQ remotely in the REF tab.")); return; }
    for (const auto& hc : helpCells)
        if (hc.first.contains (p)) { help.showAt (hc.first, hc.second, helpTextFor (hc.second)); return; }
    help.hide();
}
void UnmaskingView::mouseExit (const juce::MouseEvent&) { help.hide(); }
void UnmaskingView::mouseDown (const juce::MouseEvent& e)
{
    if (! proc.isMyMix() && autoR.contains (e.getPosition())) { proc.setAutoSource (! proc.isAutoSource()); repaint (autoR); }
    if (proc.isMyMix() && lastRank) for (int i = 0; i < 3; ++i) if (rankR[i].contains (e.getPosition())) pickRemoteFromPair (i);
}

void UnmaskingView::setupHelp()
{
    help.isOn = [this] { return helpOn; };
    help.isJa = [this] { return ja(); };
    CommonControls c;
    c.help = &helpBtn; c.live = &liveBtn; c.stop = &stopBtn; c.demo = &demoBtn; c.track = &trackBtn; c.bypass = &bypassBtn; c.match = &matchBtn;
    c.judge = &judgeBtn; c.answer = &revealBtn; c.retry = &retryBtn; c.lang = &langBtn; c.lesson = &modeLessonBtn; c.myMix = &modeMyBtn; c.prev = &prevBtn; c.next = &nextBtn;
    c.vuIn = &vuBtn[0]; c.vuOut = &vuBtn[1]; c.hint = &hintBtn; c.compare = &compareBtn; c.role = &roleBtn; c.song = &songBtn; c.picker = &picker; c.zoom = &zoom;
    for (int i = 0; i < 3; ++i) c.level[i] = &levelBtn[i];
    c.stopTitle = [this] { return proc.isPlaying() ? juce::String ("STOP") : juce::String ("PLAY"); };
    c.hintTitle = [this] { return "HINT " + juce::String (proc.hints.opened) + " / 3"; };
    c.langTitle = [this] { return ja() ? juce::String ("JA") : juce::String ("EN"); };
    attachCommonHelp (help, c);
    help.attach (refBtn, "REFERENCE", u8 ("スペクトラムに重ねる参照（A）。サイドチェイン入力か、同じ DAW 内の別の MSN030 を一覧（番号・Role・トラック名・小さなスペクトラム）から1クリックで選びます。選ぶと、かぶっている帯域の自動判定が始まります。"), u8 ("Reference (A) drawn over the spectrum: the side-chain input, or another MSN030 in the same DAW picked from a list (number, role, track name, small spectrum) in one click. Picking one starts the automatic overlap finder."));
    help.attach (thisTabBtn, "THIS", u8 ("このプラグインを挿したトラックの EQ を操作します。"), u8 ("Edit the EQ of the track this plug-in sits on."));
    help.attach (refTabBtn, "REF", u8 ("別のトラックの MSN030 の EQ を、ここから遠隔操作します（同じ DAW の同じプロセス内のみ）。操作は相手のトラックのオートメーションとして記録され、相手の画面にも反映されます。もう一度押すと相手を選び直せます。"), u8 ("Control the EQ of another track's MSN030 from here (same DAW, same process only). Moves are recorded as that track's automation and show on its screen. Press again to pick another track."));
    help.attach (applyBtn, "APPLY", u8 ("アドバイスの候補を、該当トラックの Peak バンドに入れます（Freq=かぶりの中心、Gain=提案値、Q=既定）。1回に1バンドだけ。UNDO で戻せます。"), u8 ("Puts the advised cut into a Peak band of the track it names (Freq = overlap centre, Gain = the suggestion, Q = default). One band per press. UNDO takes it back."));
    help.attach (undoBtn, "UNDO", u8 ("直前の APPLY の前の値（Freq・Gain・Q）に戻します。"), u8 ("Restores the Freq, Gain and Q the band had before the last APPLY."));
    const char* bn[4] { "LOW SHELF", "PEAK 1", "PEAK 2", "HIGH SHELF" };
    const char* fj = "このバンドが効く中心の周波数。", *gj = "このバンドで上げる／下げる量（dB）。", *qj = "効く幅。大きいほど狭くなります。";
    const char* fe = "Centre frequency of this band.", *ge = "How much this band boosts or cuts (dB).", *qe = "Width of the band. Higher = narrower.";
    for (int b = 0; b < 4; ++b)
    {
        help.attach (*knobs[(size_t) (b * 3)], juce::String (bn[b]) + " FREQ", u8 (fj), u8 (fe));
        help.attach (*knobs[(size_t) (b * 3 + 1)], juce::String (bn[b]) + " GAIN", u8 (gj), u8 (ge));
        help.attach (*knobs[(size_t) (b * 3 + 2)], juce::String (bn[b]) + " Q", u8 (qj), u8 (qe));
    }
}

//==============================================================================
void UnmaskingView::paintLeftLesson (juce::Graphics& g)
{
    const auto& m = proc.mission();
    const bool j = ja();
    g.setColour (col::target); g.setFont (mono (13.0f, true));
    g.drawText (juce::String (m.code) + u8 (" \xc2\xb7 ") + levelShort (proc.getLevel()), codeR, juce::Justification::centredLeft, false);
    drawLines (g, m.title.get (j), titleR, sans (18.0f, true), col::text, 2, 1.4f);
    drawCaps (g, "MISSION", missionLabelR);
    stepList.paint (g, stepsR);
    {   // PASS CRITERIA: amber rule at the left, name over mono numbers
        g.setColour (col::target); g.fillRect (critR.getX(), critR.getY(), 3, critR.getHeight());
        auto c = critR.withTrimmedLeft (13);
        drawCaps (g, "PASS CRITERIA", c.removeFromTop (18), col::target);
        const float s = jpk::lab::toleranceScale (proc.getLevel());
        for (const auto& gl : m.goals)
        {
            auto row = c.removeFromTop (34);
            g.setColour (col::target); g.setFont (sans (13.0f));
            g.drawFittedText (criteriaName (gl.name.get (j)), row.removeFromTop (17), juce::Justification::centredLeft, 1, 0.9f);
            g.setColour (col::text); g.setFont (mono (13.0f));
            g.drawText (num (gl.ref, gl.decimals) + u8 (" \xc2\xb1 ") + num (gl.tol * s, gl.decimals) + (gl.unit[0] ? juce::String (" ") + gl.unit : juce::String()), row, juce::Justification::centredLeft, false);
        }
    }
    drawCaps (g, "SOURCE", sourceLabelR);
    {   // AUTO checkbox
        auto a = autoR; auto box = a.removeFromLeft (14).withSizeKeepingCentre (11, 11).toFloat();
        if (proc.isAutoSource()) { g.setColour (col::text); g.fillRect (box); } else { g.setColour (col::sub); g.drawRect (box, 1.0f); }
        g.setColour (col::sub); g.setFont (sans (11.0f));
        g.drawText (u8 ("AUTO \xc2\xb7 DAW PLAY \xe2\x86\x92 TRACK"), a.withTrimmedLeft (6), juce::Justification::centredLeft, false);
    }
    drawCaps (g, "LISTEN", listenLabelR);
    if (proc.isTrackSource())
    {
        g.setColour (col::sub); g.setFont (sans (11.0f));
        g.drawFittedText (tr ("TRACK：DAW の音にEQをかけます。A がないので判定はできません（DEMO に戻すと判定できます）。", "TRACK: the EQ runs on the DAW audio. There is no A, so judging is off (switch to DEMO to judge)."), noteR, juce::Justification::topLeft, 3, 0.95f);
    }
    if (proc.hints.opened > 0)
    {
        const int n = juce::jmin (proc.hints.opened, 3);
        auto r = hintTextR;
        drawCaps (g, "HINT " + juce::String (n), r.removeFromTop (14), col::target);
        drawLines (g, m.hints[(size_t) (n - 1)].get (j), r, sans (12.0f), col::text, 4, 1.3f);
    }
    {
        const int total = (int) um::missions().size();
        int passed = 0;
        for (int i = 0; i < total; ++i) if (proc.getProgress().isPassed (um::missions()[(size_t) i].code)) ++passed;
        g.setColour (col::ring); g.fillRect (progBarR);
        g.setColour (col::sub); g.fillRect (progBarR.withWidth (progBarR.getWidth() * passed / juce::jmax (1, total)));
        g.setFont (sans (11.0f)); g.drawText ("COURSE " + juce::String (passed) + " / " + juce::String (total), progLabelR, juce::Justification::centredLeft, false);
    }
}

void UnmaskingView::paintLeftMyMix (juce::Graphics& g)
{
    const bool j = ja();
    g.setColour (col::target); g.setFont (mono (13.0f, true)); g.drawText ("MY MIX", codeR, juce::Justification::centredLeft, false);
    drawLines (g, tr ("自分の曲のEQ", "EQ on your track"), titleR, sans (18.0f, true), col::text, 2, 1.4f);
    drawLines (g, tr ("DAW の入力にそのままかかります。点数や判定はありません。初期値は全バンド 0 dB で、何もしません。グラフで他のトラックとかぶる帯域を探し、削って居場所を分けます。",
                      "Runs on the DAW input as a real EQ. No score, no judging. All bands start at 0 dB and do nothing. Find where tracks overlap in the graph, and cut to give each its place."),
               descR, sans (13.0f), col::sub, 8, 1.3f);
    drawCaps (g, "TRACK ROLE", roleLabelR);
    drawCaps (g, "REFERENCE", refLabelR);
    if (proc.getRefMode() == 1 && ! proc.sideChainConnected())
    {
        g.setColour (col::target); g.setFont (sans (11.0f));
        g.drawFittedText (tr ("DAW でこのプラグインのサイドチェインに信号を送ってください", "Route a signal to this plug-in's side-chain in the DAW"), noteR, juce::Justification::topLeft, 2, 0.95f);
    }
    drawCaps (g, "CHECKPOINTS", checkR.withHeight (14));
    auto r = checkR.withTrimmedTop (22);
    for (const auto& it : guide)
    {
        auto row = r.removeFromTop (28);
        if (row.getHeight() < 28) break;
        const auto dot = row.removeFromLeft (20).toFloat();
        drawDot (g, dot.getCentreX(), dot.getCentreY(), 10.0f, jpk::lab::lampColour (it.lamp));
        auto vr = row.removeFromRight (84);
        g.setColour (col::text); g.setFont (sans (13.0f)); g.drawText (it.name.get (j), row, juce::Justification::centredLeft, false);
        g.setColour (col::sub); g.setFont (mono (12.0f)); g.drawText (it.value.isEmpty() ? u8 ("\xe2\x80\x94") : it.value, vr, juce::Justification::centredRight, false);
    }
    drawCaps (g, "LISTEN", listenLabelR);
}

void UnmaskingView::paintGuide (juce::Graphics& g)
{
    drawPanel (g, judgeArea);
    drawCaps (g, "GUIDE", { judgeArea.getX() + 16, judgeArea.getY() + 16, 100, 14 });
    auto r = judgeArea.reduced (16, 0).withTrimmedTop (40);
    g.setColour (col::sub); g.setFont (sans (12.0f));
    g.drawFittedText (tr ("目安です。点数ではありません。", "A rule of thumb, not a score."), r.removeFromTop (16), juce::Justification::topLeft, 1);
    r.removeFromTop (4);
    int shown = 0; const int maxItems = lastRank ? 1 : 2;
    for (const auto& it : guide)
    {
        if (it.lamp != jpk::lab::Lamp::Yellow && it.lamp != jpk::lab::Lamp::Red) continue;
        if (shown++ >= maxItems) break;
        auto row = r.removeFromTop (46);
        const auto dot = row.removeFromLeft (22).removeFromTop (22).toFloat();
        drawDot (g, dot.getCentreX(), dot.getCentreY(), 10.0f, jpk::lab::lampColour (it.lamp));
        g.setColour (col::text); g.setFont (sans (13.0f, true));
        g.drawText (it.name.get (ja()) + "  " + it.value, row.removeFromTop (18), juce::Justification::centredLeft, false);
        g.setColour (col::sub); g.setFont (sans (11.0f));
        g.drawFittedText (it.reason.get (ja()), row, juce::Justification::topLeft, 2, 1.0f);
    }
    if (shown == 0)
    {
        g.setColour (reading.valid ? col::text : col::sub); g.setFont (sans (13.0f));
        g.drawFittedText (reading.valid ? tr ("EQ に気になる点はありません。", "Nothing stands out in the EQ.") : tr ("再生すると表示されます（約0.2秒〜）。", "Play to see the guide."), r.removeFromTop (20), juce::Justification::topLeft, 1);
    }
    r.removeFromTop (6);
    g.setColour (col::line); g.fillRect (r.getX(), r.getY(), r.getWidth(), 1); r.removeFromTop (10);

    // ---- overlap: the biggest overlap with the reference, the advice, APPLY / UNDO
    auto head = r.removeFromTop (14);
    drawCaps (g, "OVERLAP", head.removeFromLeft (80));
    if (reading.ovOn && reading.ovReady && reading.ovN > 0)
    {
        g.setColour (col::target); g.setFont (mono (12.0f, true));
        g.drawText (hzShort (reading.ov[0].lo) + u8 ("\xe2\x80\x93") + hzShort (reading.ov[0].hi) + " Hz   " + juce::String (juce::roundToInt (reading.ov[0].degree * 100.0f)) + " %", head, juce::Justification::centredRight, false);
    }
    r.removeFromTop (6);
    auto textR = r.withBottom (adviceR.getBottom() - 16);
    auto noteR_ = juce::Rectangle<int> (adviceR.getX(), adviceR.getBottom() - 14, adviceR.getWidth(), 14);
    juce::String t; juce::Colour tc = col::text;
    if (! reading.ovOn) { t = tr ("REFERENCE を選ぶと、かぶっている帯域を自動で探します（目安）。サイドチェイン、または同じ DAW の別の MSN030 を選べます。", "Pick a REFERENCE and the overlapping bands are found automatically (a rule of thumb): the side-chain, or another MSN030 in the same DAW."); tc = col::sub; }
    else if (! reading.ovReady) { t = tr ("測定中です。両方のトラックが約1.5秒鳴ると表示します。", "Measuring. Both tracks need to sound for about 1.5 s."); tc = col::sub; }
    else if (adv.none) { t = tr ("大きな被りはありません（目安）。交互に鳴る音は、かぶりに数えません。", "No large overlap (a rule of thumb). Sounds that take turns do not count as overlap."); }
    else t = adv.text;
    g.setColour (tc); g.setFont (sans (12.0f)); g.drawFittedText (t, textR, juce::Justification::topLeft, 7, 1.0f);
    if (adv.canApply || adv.why.isNotEmpty())
    {
        g.setColour (adv.canApply ? col::sub : col::target); g.setFont (mono (11.0f));
        const juce::String where = adv.slot == proc.mySlot() ? juce::String ("THIS") : UnmaskingProcessor::slotName (juce::jmax (0, adv.slot));
        g.drawText (adv.canApply ? "APPLY: " + where + "  " + hzShort (adv.hz) + " Hz  " + signedNum (adv.db, 1) + " dB" : adv.why, noteR_, juce::Justification::centredLeft, true);
    }
    else if (proc.canUndo()) { g.setColour (col::sub); g.setFont (mono (11.0f)); g.drawText ("UNDO: " + proc.undoLabel(), noteR_, juce::Justification::centredLeft, true); }
    if (lastRank)
    {
        drawCaps (g, "TOP OVERLAPS", rankHeadR);
        for (int i = 0; i < 3 && i < reading.nTop; ++i)
        {
            const auto& p = reading.top[(size_t) i];
            g.setColour (col::text); g.setFont (mono (11.0f));
            g.drawText ("#" + juce::String (p.slotX + 1) + " " + shortRole (p.roleX) + u8 (" \xc3\x97 #") + juce::String (p.slotY + 1) + " " + shortRole (p.roleY), rankR[i].withTrimmedRight (112), juce::Justification::centredLeft, true);
            g.setColour (col::target);
            g.drawText (hzShort (p.reg.lo) + u8 ("\xe2\x80\x93") + hzShort (p.reg.hi) + "  " + juce::String (juce::roundToInt (p.reg.degree * 100.0f)) + "%", rankR[i].removeFromRight (112), juce::Justification::centredRight, false);
        }
    }
}

void UnmaskingView::paintJudge (juce::Graphics& g)
{
    drawPanel (g, judgeArea);
    drawCaps (g, "JUDGE", { judgeArea.getX() + 16, judgeArea.getY() + 16, 100, 14 });
    auto r = judgeArea.reduced (16, 0).withTrimmedTop (48).withTrimmedBottom (16 + dim::btnH + 12);
    const bool live = proc.isLiveScore();
    auto note = [&] (const juce::String& t, juce::Colour c = col::text) { g.setColour (c); g.setFont (sans (15.0f)); g.drawFittedText (t, r, juce::Justification::topLeft, 6, 0.95f); };
    if (proc.isTrackSource())
    {   // TRACK has no A: say so plainly (amber rule + 15 px), also right after AUTO switched to the DAW audio
        auto box = r.removeFromTop (92);
        g.setColour (col::target); g.fillRect (box.getX(), box.getY(), 3, box.getHeight());
        box.removeFromLeft (13);
        g.setFont (sans (15.0f, true));
        g.drawFittedText (tr ("TRACK では判定できません。DEMO に戻してください。", "Judging is off on TRACK. Switch back to DEMO."), box.removeFromTop (46), juce::Justification::topLeft, 2, 0.95f);
        g.setColour (col::sub); g.setFont (sans (13.0f));
        g.drawFittedText (tr ("TRACK は DAW の音に EQ をかけるだけで、比べる A がありません。", "TRACK only runs the EQ on the DAW audio: there is no A to compare."), box, juce::Justification::topLeft, 2, 0.95f);
        return;
    }
    if (! live && proc.judgePendingAt > 0.0) { note (tr ("判定中…（数字が落ち着くまで数秒お待ちください）", "Judging... (a few seconds while the numbers settle)"), col::target); return; }
    if (! score.valid)
    {
        note (proc.isTrackSource() ? tr ("TRACK には A がないので判定できません。DEMO に戻してください。", "TRACK has no A, so it cannot be judged. Switch back to DEMO.")
              : (proc.isPlaying() ? tr ("数字が出るまで少しお待ちください（最大 6 秒）。Bypass 中は音量差は測れません。", "Wait for the numbers (up to 6 s). The level difference is not measured while Bypass is on.")
                                  : tr ("PLAY を押すと判定できます。", "Press PLAY: judging needs sound.")), col::sub);
        return;
    }
    if (! live && ! proc.hasJudged) { note (tr ("耳とメーターで設定できたら［JUDGE］を押します。", "Set it by ear and meter, then press [JUDGE].")); return; }
    const auto& sc = shownScore();
    if (! live && proc.judgedStale)
    {
        g.setColour (col::target); g.setFont (sans (12.0f));
        g.drawFittedText (tr ("設定を変えました。もう一度［JUDGE］を押してください（下は前回）。", "Settings changed. Press JUDGE again (below: the last one)."), r.removeFromTop (34), juce::Justification::topLeft, 2);
    }
    g.setColour (sc.passed ? col::text : col::target); g.setFont (mono (26.0f, true));
    g.drawText ((sc.passed ? u8 ("\xe2\x9c\x93 PASS ") : juce::String ("RETRY ")) + juce::String (juce::roundToInt (sc.score)) + " / 100", r.removeFromTop (34), juce::Justification::centredLeft, false);
    const int rowH = proc.revealed ? 34 : 44;
    for (const auto& it : sc.items)
    {
        auto row = r.removeFromTop (rowH);
        g.setColour (col::text); g.setFont (sans (12.0f));
        g.drawFittedText (criteriaName (it.name.get (ja())), row.removeFromTop (16), juce::Justification::centredLeft, 1, 0.9f);
        auto bar = row.removeFromTop (8).toFloat();
        g.setColour (col::ring); g.fillRect (bar);
        const float cx = bar.getCentreX(), half = bar.getWidth() * 0.5f;
        const float e = juce::jlimit (-2.5f, 2.5f, it.error() / it.tolerance);
        g.setColour (it.ok() ? col::data : col::target);
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::min (cx, cx + e / 2.5f * half), bar.getY(), std::max (cx, cx + e / 2.5f * half) + 1.0f, bar.getBottom()));
        g.setColour (col::target);
        g.fillRect (cx - half / 2.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f); g.fillRect (cx + half / 2.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);
        g.setColour (col::text); g.fillRect (cx - 0.5f, bar.getY() - 3.0f, 1.0f, bar.getHeight() + 6.0f);
        if (! proc.revealed)
        {
            const int dec = it.unit.isEmpty() ? 1 : 2;
            g.setColour (col::sub); g.setFont (mono (11.0f));
            g.drawText (juce::String ("TARGET ") + juce::String (it.reference, dec) + "  YOURS " + juce::String (it.yours, dec) + u8 ("  TOL \xc2\xb1") + juce::String (it.tolerance, dec), row, juce::Justification::centredLeft, false);
        }
    }
    r.removeFromTop (6);
    if (proc.revealed)
    {
        g.setColour (col::sub); g.setFont (sans (12.0f));
        g.drawFittedText (um::answerAt (proc.getMission()).get (ja()) + tr ("\n結果が合えば、別の設定でも正解です。", "\nAny other setting that reaches the result also passes."), r, juce::Justification::topLeft, 4, 0.95f);
    }
    else if (sc.passed) { g.setColour (col::text); g.setFont (sans (12.0f)); g.drawFittedText (tr ("合格！ 次のレッスンへ進めます。", "Passed! You can go on to the next lesson."), r, juce::Justification::topLeft, 2); }
}

//==============================================================================
void UnmaskingView::resized()
{
    const int W = getWidth(), H = getHeight();
    barArea = { dim::outerX, dim::outerTop, W - 2 * dim::outerX, dim::barH };
    const int top = barArea.getBottom() + dim::panelGap, bottom = H - 24;
    cardArea = { dim::outerX, top, dim::leftW, bottom - top };
    const int rx = W - dim::outerX - dim::rightW;
    const bool mmv = proc.isMyMix();
    vuArea = { rx, top, dim::rightW, mmv ? 176 : 220 };
    readoutArea = { rx, vuArea.getBottom() + dim::panelGap, dim::rightW, mmv ? 196 : 150 };
    judgeArea = { rx, readoutArea.getBottom() + dim::panelGap, dim::rightW, bottom - (readoutArea.getBottom() + dim::panelGap) };
    const int cx = cardArea.getRight() + dim::panelGap, cw = rx - dim::panelGap - cx;
    toolsArea = { cx, bottom - 240, cw, 240 };
    spectrum.setBounds (cx, top, cw, toolsArea.getY() - dim::panelGap - top);
    credit.setBounds (W - dim::outerX - 240, H - 22, 240, 16);
    help.setBounds (getLocalBounds()); help.toFront (false);

    for (auto& s : sepX) s = 0;
    {
        const bool mm = proc.isMyMix();
        auto h = barArea.reduced (12, 6);
        h.removeFromLeft (224); sepX[0] = h.getX(); h.removeFromLeft (13);
        modeLessonBtn.setBounds (h.removeFromLeft (84)); h.removeFromLeft (dim::btnGap); modeMyBtn.setBounds (h.removeFromLeft (84));
        langBtn.setBounds (h.removeFromRight (44)); h.removeFromRight (dim::btnGap);
        zoom.setBounds (h.removeFromRight (62)); h.removeFromRight (dim::btnGap);
        helpBtn.setBounds (h.removeFromRight (62)); h.removeFromRight (dim::groupGap);
        if (! mm) { retryBtn.setBounds (h.removeFromRight (96)); h.removeFromRight (dim::groupGap); }
        else { compareBtn.setBounds (h.removeFromRight (200)); h.removeFromRight (dim::groupGap); }
        sepX[3] = h.getRight() + 6;
        if (! mm)
        {
            h.removeFromLeft (dim::groupGap); sepX[1] = h.getX(); h.removeFromLeft (13);
            prevBtn.setBounds (h.removeFromLeft (32)); h.removeFromLeft (dim::btnGap);
            picker.setBounds (h.removeFromLeft (440)); h.removeFromLeft (dim::btnGap);
            nextBtn.setBounds (h.removeFromLeft (32));
            h.removeFromLeft (dim::groupGap); sepX[2] = h.getX(); h.removeFromLeft (13);
            for (int i = 0; i < 3; ++i) { levelBtn[i].setBounds (h.removeFromLeft (52)); h.removeFromLeft (dim::btnGap); }
        }
    }

    // ---- dials: 4 bands, each FREQ (M) / GAIN (L) / Q (S)
    {
        const int gw = (toolsArea.getWidth() - 32) / 4;
        const int slot[3] { 76, 80, 76 };
        for (int b = 0; b < 4; ++b)
        {
            int x = toolsArea.getX() + 16 + b * gw + (gw - (slot[0] + slot[1] + slot[2])) / 2;
            for (int k = 0; k < 3; ++k) { knobs[(size_t) (b * 3 + k)]->setBounds (x, toolsArea.getY() + 66, slot[k], AK::kHeight); x += slot[k]; }
        }
    }
    for (int k = 0; k < 2; ++k) vuBtn[k].setBounds (vuArea.getRight() - 16 - 2 * 46 + k * 46, vuArea.getY() + 11, 44, 24);
    liveBtn.setBounds (judgeArea.getRight() - 16 - 120, judgeArea.getY() + 11, 120, 24);
    refTabBtn.setBounds (toolsArea.getRight() - 16 - 190, toolsArea.getY() + 11, 190, 24); thisTabBtn.setBounds (refTabBtn.getX() - 2 - 64, toolsArea.getY() + 11, 64, 24);
    {   // GUIDE panel (My Mix), from the bottom: top overlaps (3 or more instances), APPLY / UNDO, the advice text above them
        const int x = judgeArea.getX() + 16, w = judgeArea.getWidth() - 32; int y = judgeArea.getBottom() - 14;
        rankHeadR = {}; for (auto& q : rankR) q = {};
        if (mmv && lastRank) { for (int i = 2; i >= 0; --i) { rankR[i] = { x, y - 20, w, 20 }; y -= 20; } rankHeadR = { x, y - 18, w, 14 }; y -= 24; }
        applyBtn.setBounds (x, y - 28, 100, 28); undoBtn.setBounds (x + 102, y - 28, 80, 28);
        adviceR = { x, 0, w, y - 28 - 6 };
    }
    {
        auto row = juce::Rectangle<int> (judgeArea.getX() + 16, judgeArea.getBottom() - 16 - dim::btnH, judgeArea.getWidth() - 32, dim::btnH);
        const int hw = (row.getWidth() - dim::btnGap) / 2;
        judgeBtn.setBounds (row.removeFromLeft (hw)); row.removeFromLeft (dim::btnGap); revealBtn.setBounds (row);
    }

    // ---- left card
    auto r = cardArea.reduced (dim::panelPad);
    for (auto* rr : { &codeR, &titleR, &missionLabelR, &critR, &sourceLabelR, &autoR, &listenLabelR, &hintTextR, &progLabelR, &progBarR, &roleLabelR, &refLabelR, &noteR, &checkR, &descR }) *rr = {};
    stepsR = {};
    if (proc.isMyMix())
    {
        matchBtn.setBounds (r.removeFromBottom (dim::btnH)); r.removeFromBottom (dim::btnGap);
        bypassBtn.setBounds (r.removeFromBottom (dim::btnH)); r.removeFromBottom (8);
        listenLabelR = r.removeFromBottom (14); r.removeFromBottom (12);
        codeR = r.removeFromTop (16); r.removeFromTop (4); titleR = r.removeFromTop (52); r.removeFromTop (4);
        descR = r.removeFromTop (150); r.removeFromTop (12);
        roleLabelR = r.removeFromTop (14); r.removeFromTop (8); roleBtn.setBounds (r.removeFromTop (dim::btnH)); r.removeFromTop (14);
        refLabelR = r.removeFromTop (14); r.removeFromTop (8); refBtn.setBounds (r.removeFromTop (dim::btnH)); r.removeFromTop (6);
        noteR = r.removeFromTop (30); r.removeFromTop (8);
        checkR = r;
    }
    else
    {
        codeR = r.removeFromTop (16); r.removeFromTop (4);
        titleR = r.removeFromTop (52); r.removeFromTop (10);
        missionLabelR = r.removeFromTop (14); r.removeFromTop (6);
        stepsR = r.removeFromTop (stepList.height (r.getWidth())); r.removeFromTop (14);
        critR = r.removeFromTop (18 + 34 * (int) proc.mission().goals.size() + 6); r.removeFromTop (14);
        sourceLabelR = r.removeFromTop (14); r.removeFromTop (8);
        {
            auto src = r.removeFromTop (dim::hotBox);
            stopBtn.setBounds (src.removeFromLeft (dim::hotBox)); src.removeFromLeft (8);
            auto seg = src.removeFromTop (28);
            const int hw = (seg.getWidth() - dim::btnGap) / 2;
            demoBtn.setBounds (seg.removeFromLeft (hw)); seg.removeFromLeft (dim::btnGap); trackBtn.setBounds (seg);
            src.removeFromTop (dim::btnGap); songBtn.setBounds (src.removeFromTop (22));
        }
        r.removeFromTop (6); autoR = r.removeFromTop (16); r.removeFromTop (12);
        listenLabelR = r.removeFromTop (14); r.removeFromTop (8);
        {
            auto lm = r.removeFromTop (dim::btnH);
            const int hw = (lm.getWidth() - dim::btnGap) / 2;
            bypassBtn.setBounds (lm.removeFromLeft (hw)); lm.removeFromLeft (dim::btnGap); matchBtn.setBounds (lm);
        }
        progLabelR = r.removeFromBottom (14); r.removeFromBottom (6);
        progBarR = r.removeFromBottom (3); r.removeFromBottom (10);
        hintBtn.setBounds (r.removeFromBottom (dim::btnH)); r.removeFromBottom (6);
        r.removeFromTop (6); noteR = r.removeFromTop (44); hintTextR = r;
        if (! proc.isTrackSource()) { hintTextR = noteR.withHeight (noteR.getHeight() + r.getHeight()).withBottom (r.getBottom()); noteR = {}; }
    }
}

juce::AudioProcessorEditor* UnmaskingProcessor::createEditor() { return new UnmaskingEditor (*this); }
