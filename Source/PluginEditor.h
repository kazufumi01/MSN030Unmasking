// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// MSN030 Unmasking UI in the Lab series layout (same places as MSN020 Cleanup / MSN040 Dynamics):
//   header (mode, prev / lesson / level / retry / next) | left: mission card + controls | centre: spectrum with 4 EQ bands + knobs | right: VU + readings + result.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "LabLookAndFeel.h"
#include "ScalingEditor.h"

class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (UnmaskingProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void update (const UnmaskingProcessor::Reading& r, bool showOverlap_) { reading = r; showOverlap = showOverlap_; repaint(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    static constexpr float kEqRange = 18.0f;   // the EQ curve is drawn on its own ±18 dB scale
private:
    float xOfHz (double hz) const { return plot.getX() + plot.getWidth() * (float) (std::log (hz / 20.0) / std::log (1000.0)); }
    double hzOfX (float x) const { return 20.0 * std::pow (1000.0, (double) ((x - plot.getX()) / plot.getWidth())); }
    float yOfEq (float db) const { return plot.getCentreY() - plot.getHeight() * 0.5f * db / kEqRange; }
    float yOfSpec (float db) const { return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (db - kSpecLo) / (kSpecHi - kSpecLo)); }
    int nodeAt (juce::Point<float>) const;
    void setBand (int b, double hz, float gainDb);
    static constexpr float kSpecLo = -90.0f, kSpecHi = -14.0f;
    UnmaskingProcessor& proc;
    UnmaskingProcessor::Reading reading;
    bool showOverlap = true;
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

    ZoomButton zoom;
    std::function<void (int, int)> onBaseSizeChanged;
    static constexpr int kW = 1400, kH = 740;

private:
    void timerCallback() override;
    void refreshTexts();
    void refreshMissionBox();
    void applyMode();
    void judge();
    float toolsHash() const;
    bool ja() const { return proc.isJapanese(); }
    bool overlapShown() const { return proc.isMyMix() || (jpk::lab::clampLevel (proc.getLevel()) < 2 || proc.revealed); }
    juce::String tr (const char* j, const char* e) const { return juce::String::fromUTF8 (ja() ? j : e); }
    void paintHeader (juce::Graphics&);
    void paintCard (juce::Graphics&, juce::Rectangle<int>);
    void paintMyMixCard (juce::Graphics&, juce::Rectangle<int>);
    void paintMeters (juce::Graphics&, juce::Rectangle<int>);
    void paintVU (juce::Graphics&, juce::Rectangle<int>);
    void paintMeterPanel (juce::Graphics&, juce::Rectangle<int>);
    void paintResult (juce::Graphics&, juce::Rectangle<int>);
    void paintGuide (juce::Graphics&, juce::Rectangle<int>);
    void paintToolsPanel (juce::Graphics&, juce::Rectangle<int>);
    void paintHelpBubble (juce::Graphics&);
    juce::String helpTextFor (const juce::String&) const;
    juce::String criteriaText() const;
    juce::String overlapText() const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    /** Drag up/down on a knob's number to change it (Shift = fine); a plain click still opens the text editor. Series rule (12/17). */
    void mouseDown (const juce::MouseEvent& e) override { if (auto* sl = sliderOf (e)) dragStart = sl->getValue(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* sl = sliderOf (e);
        if (sl == nullptr || ! sl->isEnabled() || e.getDistanceFromDragStartY() == 0) return;
        const double per = e.mods.isShiftDown() ? 1000.0 : 200.0;   // pixels for the whole range
        const double p0 = sl->valueToProportionOfLength (dragStart);
        sl->setValue (sl->proportionOfLengthToValue (juce::jlimit (0.0, 1.0, p0 - (double) e.getDistanceFromDragStartY() / per)), juce::sendNotificationSync);
    }
    juce::Slider* sliderOf (const juce::MouseEvent& e) { return dynamic_cast<juce::Slider*> (e.eventComponent != nullptr ? e.eventComponent->getParentComponent() : nullptr); }
    const jpk::lab::ScoreResult& shownScore() const { return proc.isLiveScore() ? score : proc.judged; }
    bool scoreVisible() const { return proc.isLiveScore() || proc.hasJudged; }

    UnmaskingProcessor& proc;
    LabLookAndFeel lnf;   // before the child components so it outlives them
    SpectrumView spectrum;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::array<juce::Slider, 12> knobs;          // band b: [3b] freq, [3b+1] gain, [3b+2] Q
    std::array<juce::Label, 12> knobLabels;
    std::array<std::unique_ptr<SA>, 12> knobAtt;
    juce::ToggleButton bypassBtn;
    std::unique_ptr<BA> bypassAtt;

    juce::TextButton helpBtn;
    bool helpOn = true;
    int hoverCell = -1;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> helpCells;
    double dragStart = 0.0;
    float vuShown = -72.0f;
    int vuSrc = 1;                                  // 0 IN, 1 OUT
    juce::TextButton vuBtn[2];

    juce::ComboBox missionBox, levelBox, styleBox, roleBox, refBox;
    juce::StringArray refItems; int refStamp = 0;
    void refreshRefBox (bool force);
    juce::TextButton prevBtn, retryBtn, nextBtn, revealBtn, langBtn, hintBtn, playBtn, matchBtn, judgeBtn;
    juce::ToggleButton liveBtn;
    juce::TextButton modeMyBtn, modeLessonBtn, compareBtn;
    std::vector<jpk::lab::GuideItem> guide;
    int lastMode = -1, lastMission = -1;
    juce::Rectangle<int> headerArea, cardArea, fieldArea, toolsArea, meterArea, resultArea, meterPanelArea;
    UnmaskingProcessor::Reading reading;
    jpk::lab::ScoreResult score;
    float lastHash = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnmaskingView)
};

class UnmaskingEditor : public ScalingEditor<UnmaskingView, UnmaskingProcessor>
{
public:
    explicit UnmaskingEditor (UnmaskingProcessor& p) : ScalingEditor (p, UnmaskingView::kW, UnmaskingView::kH, "MSN030Unmasking") {}
    void tickForSnapshot() { getView().tickForSnapshot(); }
};
