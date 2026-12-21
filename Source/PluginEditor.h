// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
#include "VuHold.h"
// MSN030 Unmasking UI in the JPK "Flat Instrument" design (jpk-lab-core JpkFlat.h / JpkTokens.h, spec jpk-component-spec-v1).
//   top bar | left: mission / source / listen | centre: spectrum + 4-band EQ dials | right: VU, readout, judge.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "JpkFlat.h"
#include "ScalingEditor.h"

class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (UnmaskingProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void update (const UnmaskingProcessor::Reading& r, bool showOverlap_)   // once per GUI frame
    {
        reading = r; showOverlap = showOverlap_;
        if (r.seq != lastSeq) { lastSeq = r.seq; staleTicks = 0; } else ++staleTicks;
        const bool stopped = staleTicks > 8;   // the host no longer calls us: let the curves fall
        auto run = [stopped] (jpk::SpecBallistics& b, std::array<float, UnmaskingProcessor::kPts> v)
        {
            if (stopped) v.fill (-200.0f);
            b.step (v.data(), UnmaskingProcessor::kPts, kSpecLo - 3.0f);
        };
        run (balA, r.a); run (balBd, r.bd); run (balBw, r.bw);
        repaint();
    }
    void setLocked (bool l) { locked = l; repaint(); }
    /** OTHER tab: draw (and let the user drag) the EQ of another instance, in amber. Off: back to this track's EQ only. */
    void setOther (bool on, const UnmaskingProcessor::EqValues& v = {}, int slot = -1, uint32_t gen = 0);
    bool otherShown() const { return otherOn; }
    int otherNodes() const { return otherOn ? 4 : 0; }
    jpk::eq::Params otherParams() const { return paramsShown(); }
    void testDragOther (int band, double hz, float gainDb) { if (otherOn) { remoteBegin (band); applyOther (band, hz, gainDb); remoteEnd (band); } }   // tests
    juce::String legendText() const;   // the reference entry of the legend ("" = none)   // OTHER tab: the nodes belong to THIS track, so they are not draggable
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    static constexpr float kEqRange = 18.0f;   // the EQ curve is drawn on its own +-18 dB scale
private:
    float xOfHz (double hz) const { return plot.getX() + plot.getWidth() * (float) (std::log (hz / 20.0) / std::log (1000.0)); }
    double hzOfX (float x) const { return 20.0 * std::pow (1000.0, (double) ((x - plot.getX()) / plot.getWidth())); }
    float yOfEq (float db) const { return plot.getCentreY() - plot.getHeight() * 0.5f * db / kEqRange; }
    jpk::SpecBallistics balA, balBd, balBw;
    uint32_t lastSeq = 0; int staleTicks = 0;
    float yOfSpec (float db) const { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (db - kSpecLo) / (kSpecHi - kSpecLo)); }
    int nodeAt (juce::Point<float>) const;
    void setBand (int b, double hz, float gainDb);
    jpk::eq::Params paramsShown() const;   // the nodes that can be touched: the other instance's EQ on the OTHER tab, else this one's
    void applyOther (int b, double hz, float gainDb);
    void remoteBegin (int b); void remoteEnd (int b);
    static constexpr float kSpecLo = -90.0f, kSpecHi = -14.0f;
    UnmaskingProcessor& proc;
    UnmaskingProcessor::Reading reading;
    bool showOverlap = true, locked = false, otherOn = false;
    UnmaskingProcessor::EqValues otherV; int otherSlot = -1; uint32_t otherGen = 0;
    juce::Rectangle<float> plot;
    int hover = -1, dragBand = -1;
};

class UnmaskingView : public juce::Component, private juce::Timer
{
public:
    explicit UnmaskingView (UnmaskingProcessor&);
    ~UnmaskingView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tickForSnapshot() { timerCallback(); }
    void previewRef (int slot) { rSlot = slot; rGen = UnmaskingProcessor::slotGen (slot); setRefView (true); }   // screenshots / tests
    void previewApply() { applyAdvice(); }
    void previewHelp (int i) { juce::Component* t[] { &stopBtn, knobs[1].get(), &judgeBtn, &bypassBtn }; help.previewFor (*t[juce::jlimit (0, 3, i)]); }   // screenshots
    // ---- tests: the menu callback with an item ID (exactly what the PopupMenu calls), and what the screen shows
    void menuResult (int id, bool forRemote) { onInstanceMenuResult (id, forRemote); }
    juce::String legendText() const { return spectrum.legendText(); }
    bool otherShown() const { return spectrum.otherShown(); }
    int otherNodes() const { return spectrum.otherNodes(); }
    jpk::eq::Params otherParams() const { return spectrum.otherParams(); }
    void dragOtherNode (int band, double hz, float gainDb) { spectrum.testDragOther (band, hz, gainDb); }
    juce::String readoutWhy() const;
    void showDiag (bool on) { setDiag (on); }
    juce::String diagText() const;

    ZoomButton zoom;
    std::function<void (int, int)> onBaseSizeChanged;
    static constexpr int kW = 1560, kH = 840;

private:
    void timerCallback() override;
    void refreshTexts();
    void refreshPicker();
    void refreshRefBtn();
    // ---- reference menu, remote control (REF tab), overlap advice ----
    void showInstanceMenu (juce::Component& target, bool forRemote);
    void onInstanceMenuResult (int id, bool forRemote);
    // ---- diagnostics panel (v0.1.9): Shift + click on the version text in the top bar
    void setDiag (bool on);
    void logResolution();
    bool diagOn = false; juce::Rectangle<int> versionR; int lastResolved = -999;
    struct DiagPanel : public juce::Component
    {
        std::function<juce::String()> text;
        void paint (juce::Graphics&) override;
    } diagPanel;
    jpk::flat::FlatButton diagCopyBtn { "COPY" }, diagLogBtn { "SHOW LOG FILE" }, diagCloseBtn { "CLOSE" };
    void setRefView (bool on);
    void pollRemote();
    void updateAdvice();
    void applyAdvice();
    void pickRemoteFromPair (int row);
    juce::String refTarget() const;
    void applyMode();
    void judge();
    float toolsHash() const;
    bool ja() const { return proc.isJapanese(); }
    bool overlapShown() const { return proc.isMyMix() || (jpk::lab::clampLevel (proc.getLevel()) < 2 || proc.revealed); }
    juce::String tr (const char* j, const char* e) const { return juce::String::fromUTF8 (ja() ? j : e); }
    void paintLeftLesson (juce::Graphics&);
    void paintLeftMyMix (juce::Graphics&);
    void paintVU (juce::Graphics&);
    void paintReadout (juce::Graphics&);
    void paintJudge (juce::Graphics&);
    void paintGuide (juce::Graphics&);
    void paintDialsPanel (juce::Graphics&);
    juce::String helpTextFor (const juce::String&) const;
    void setupHelp();
    juce::String criteriaName (const juce::String&) const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    const jpk::lab::ScoreResult& shownScore() const { return proc.isLiveScore() ? score : proc.judged; }
    bool scoreVisible() const { return proc.isLiveScore() || proc.hasJudged; }

    UnmaskingProcessor& proc;
    jpk::flat::FlatLookAndFeel lnf;   // before the child components so it outlives them
    SpectrumView spectrum;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using FB = jpk::flat::FlatButton;
    using AK = jpk::flat::ArcKnob;
    std::array<std::unique_ptr<AK>, 12> knobs;          // band b: [3b] freq, [3b+1] gain, [3b+2] Q
    std::array<std::unique_ptr<SA>, 12> knobAtt;
    FB bypassBtn { "BYPASS" }, matchBtn { "LEVEL MATCH" };
    std::unique_ptr<BA> bypassAtt;

    jpk::flat::LessonPicker picker;
    FB prevBtn { "", FB::Skin::Bar }, nextBtn { "", FB::Skin::Bar }, retryBtn { "RETRY", FB::Skin::Bar }, langBtn { "EN", FB::Skin::Bar };
    FB modeLessonBtn { "LESSON", FB::Skin::Bar }, modeMyBtn { "MY MIX", FB::Skin::Bar };
    FB levelBtn[3] { { "BEG", FB::Skin::Bar }, { "INT", FB::Skin::Bar }, { "ADV", FB::Skin::Bar } };
    FB stopBtn { "", FB::Skin::Hot }, demoBtn { "DEMO", FB::Skin::Hot }, trackBtn { "TRACK" }, songBtn { "" };
    FB hintBtn { "HINT" }, compareBtn { "HOLD: HEAR INPUT" }, roleBtn { "" }, refBtn { "" };
    FB thisTabBtn { "THIS", FB::Skin::Bar }, refTabBtn { "OTHER", FB::Skin::Bar }, applyBtn { "APPLY" }, undoBtn { "UNDO" };
    FB judgeBtn { "JUDGE" }, revealBtn { "ANSWER", FB::Skin::Outline }, liveBtn { "LIVE SCORE" };
    FB helpBtn { "HELP" }, vuBtn[2] { { "IN" }, { "OUT" } };
    jpk::flat::CreditLabel credit;
    jpk::flat::HelpBubble help;

    bool helpOn = true;
    int vuSrc = 1;   // 0 IN, 1 OUT
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> helpCells;
    float vuShown = -72.0f;
    VuPeakHold vuHold; float vuNumShown = -90.0f; int vuNumSrc = -1;   // the number under the VU: peak hold (rises at once, 1.5 s hold, then 10 dB/s), redrawn about 10 times a second
    int refStamp = 0;
    // OTHER tab: the dials show and move another instance's EQ (same process only)
    bool refView = false; int rSlot = -1; uint32_t rGen = 0; bool knobDown[12] {};
    struct Advice { bool none = false, canApply = false; juce::String text, why; int slot = -1; uint32_t gen = 0; double hz = 0.0; float db = 0.0f; } adv;
    juce::Rectangle<int> adviceR, rankR[3], rankHeadR;
    bool lastRank = false;

    std::vector<jpk::lab::GuideItem> guide;
    int lastMode = -1, lastMission = -1;
    int sepX[4] {};
    juce::Rectangle<int> barArea, cardArea, toolsArea, vuArea, readoutArea, judgeArea;
    juce::Rectangle<int> codeR, titleR, missionLabelR, stepsR, critR, sourceLabelR, autoR, listenLabelR, hintTextR, progLabelR, progBarR, roleLabelR, refLabelR, noteR, checkR, descR;
    jpk::flat::StepList stepList;
    UnmaskingProcessor::Reading reading;
    jpk::lab::ScoreResult score;
    float lastHash = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnmaskingView)
};

#define UNM_HAS_MENU_HOOK 1
class UnmaskingEditor : public ScalingEditor<UnmaskingView, UnmaskingProcessor>
{
public:
    explicit UnmaskingEditor (UnmaskingProcessor& p) : ScalingEditor (p, UnmaskingView::kW, UnmaskingView::kH, "MSN030Unmasking") {}
    void tickForSnapshot() { getView().tickForSnapshot(); }
    void previewRef (int slot) { getView().previewRef (slot); }
    void previewApply() { getView().previewApply(); }
    void previewHelp (int i) { getView().previewHelp (i); }
    void menuResult (int id, bool forRemote) { getView().menuResult (id, forRemote); }
    juce::String legendText() { return getView().legendText(); }
    bool otherShown() { return getView().otherShown(); }
    int otherNodes() { return getView().otherNodes(); }
    jpk::eq::Params otherParams() { return getView().otherParams(); }
    void dragOtherNode (int band, double hz, float gainDb) { getView().dragOtherNode (band, hz, gainDb); }
    juce::String readoutWhy() { return getView().readoutWhy(); }
    void showDiag (bool on) { getView().showDiag (on); }
    juce::String diagText() { return getView().diagText(); }
};
