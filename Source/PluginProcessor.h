// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "EqCore.h"
#include "SpectrumAnalyzer.h"
#include "LevelMatch.h"
#include "LabMission.h"
#include "MyMix.h"
#include "StemSynth.h"
#include "Missions.h"

namespace pid
{
static const char* bypass   = "bypass";
static const char* matchLvl = "matchLvl";
inline juce::String freq (int b) { return "f" + juce::String (b + 1); }
inline juce::String gain (int b) { return "g" + juce::String (b + 1); }
inline juce::String q    (int b) { return "q" + juce::String (b + 1); }
}

// Spectra shared between MSN030 instances of the same plug-in binary in one process (Reference = "Instance"): each instance publishes its input spectrum (60 points).
namespace unm_shared
{
constexpr int kSlots = 16, kPts = 60;
struct Slot { std::atomic<bool> used { false }; std::atomic<int> role { 0 }; std::atomic<double> stamp { 0.0 }; std::array<std::atomic<float>, kPts> pts; };
inline std::array<Slot, kSlots>& slots() { static std::array<Slot, kSlots> s; return s; }
inline int acquire() { for (int i = 0; i < kSlots; ++i) { bool e = false; if (slots()[(size_t) i].used.compare_exchange_strong (e, true)) { for (auto& p : slots()[(size_t) i].pts) p.store (-140.0f); slots()[(size_t) i].stamp = 0.0; return i; } } return -1; }
inline void release (int i) { if (i >= 0) slots()[(size_t) i].used = false; }
}

class UnmaskingProcessor : public juce::AudioProcessor
{
public:
    UnmaskingProcessor();
    ~UnmaskingProcessor() override { unm_shared::release (slotIdx); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::ValueTree uiState { "UI" };

    jpk::lab::Mode getMode() const { return modeA.load() == 0 ? jpk::lab::Mode::MyMix : jpk::lab::Mode::Lessons; }
    bool isMyMix() const { return modeA.load() == 0; }
    void setMode (jpk::lab::Mode m);
    int getRole() const { return (int) uiState.getProperty ("role", 0); }
    void setRole (int r) { uiState.setProperty ("role", juce::jlimit (0, jpk::lab::kNumRoles - 1, r), nullptr); }
    std::vector<jpk::lab::GuideItem> guideItems() const;
    std::atomic<bool> compareHeld { false };

    bool isJapanese() const { return (bool) uiState.getProperty ("ja", true); }
    void setJapanese (bool ja) { uiState.setProperty ("ja", ja, nullptr); }

    // ---- Lessons ----
    int getMission() const { return missionA.load(); }
    void setMission (int idx);
    int getStyle() const { return styleA.load(); }
    void setStyle (int s);
    void retry();
    int getLevel() const { return jpk::lab::clampLevel ((int) uiState.getProperty ("level", 0)); }
    void setLevel (int l) { uiState.setProperty ("level", jpk::lab::clampLevel (l), nullptr); hasJudged = false; }
    bool isPlaying() const { return playing.load(); }
    void setPlaying (bool p) { if (p && ! playing.load()) restartDemo = true; playing = p; }
    const um::Mission& mission() const { return um::missionAt (getMission()); }
    bool toolFree (const juce::String& id) const;   // false = locked by the mission (Lessons only)
    int bandOf (const juce::String& id) const { return id.length() == 2 && id[1] >= '1' && id[1] <= '4' ? id[1] - '1' : -1; }
    jpk::lab::ScoreResult currentScore() const;
    void judge();
    jpk::lab::ScoreResult judged; bool hasJudged = false;
    bool judgedStale = false, revealed = false;
    double judgePendingAt = 0.0, lastToolChange = 0.0;
    bool isLiveScore() const { return (bool) uiState.getProperty ("liveScore", false); }
    void setLiveScore (bool b) { uiState.setProperty ("liveScore", b, nullptr); }
    jpk::lab::HintLadder hints;
    void openHint();
    jpk::lab::Progress& getProgress() { return progress; }
    bool bypassWasUsed() const { return bypassUsed.load(); }

    /** The EQ as the audio uses it (Lessons: locked bands are flat). */
    jpk::eq::Params effectiveParams() const;
    bool bypassed() const { return apvts.getRawParameterValue (pid::bypass)->load() > 0.5f; }
    double sampleRateNow() const { return sr; }

    // ---- readings (message thread) ----
    static constexpr int kPts = jpk::SpectrumAnalyzer::kPoints;
    struct Reading
    {
        bool valid = false;            // enough signal on both tracks
        double lo = 0.0, hi = 0.0;     // the overlap (Hz), Lessons only
        float reduceDb = 0.0f;         // how much B went down inside the overlap (dry − wet)
        float offBandDb = 0.0f;        // largest change of B outside the overlap
        float levelDiffDb = 0.0f;      // out − in (RMS, slow)
        std::array<float, kPts> a {}, bd {}, bw {};
        bool hasA = false;
        int refKind = 0;               // My Mix: 0 none, 1 side-chain, 2 another instance
        int refSlot = -1;
    };
    Reading reading() const { const juce::SpinLock::ScopedLockType sl (readLock); auto r = lastReading; if (! signalPresent()) { r.valid = false; } return r; }
    bool signalPresent() const { return inRms.load() > -70.0f; }
    float inRmsDb() const { return inRms.load(); }
    float outRmsDb() const { return outRms.load(); }
    float vuDb() const { return vuLevel.load(); }
    float vuInDb() const { return vuInLevel.load(); }
    // ---- My Mix reference (the "A" spectrum): off / side-chain input / another instance ----
    int getRefMode() const { return refMode.load(); }
    int getRefSlot() const { return refSlot.load(); }
    void setRef (int mode, int slot) { refMode = mode; refSlot = slot; uiState.setProperty ("refMode", mode == 1 ? 1 : 0, nullptr); }
    bool sideChainConnected() const { auto* b = getBus (true, 1); return b != nullptr && b->isEnabled(); }
    int mySlot() const { return slotIdx; }
    juce::String slotName (int i) const { return "MSN030 #" + juce::String (i + 1) + " (" + juce::String::fromUTF8 (jpk::lab::roleName (unm_shared::slots()[(size_t) i].role.load(), isJapanese())) + ")"; }
    /** Where the overlap of the current mission and style is (found from the demo loops when the plug-in was prepared). */
    struct Span { double lo = 0.0, hi = 0.0; };
    Span collision() const { return collisions[(size_t) styleA.load()][(size_t) missionA.load()]; }
    /** Measure B's energy between lo and hi (the same measurement as the judging) — for tests. */
    double bandEnergyDb (bool wet, double lo, double hi) const { return jpk::SpectrumAnalyzer::toDb ((wet ? anBw : anBd).energy (lo, hi)); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float effective (const juce::String& id) const;
    void resetTools();
    void renderDemo (int n);
    void computeCollisions();
    void publish();
    void pushLevels (int n);

    std::atomic<int> modeA { 0 }, missionA { 0 }, styleA { 0 }, refMode { 0 }, refSlot { -1 };
    int slotIdx = -1; bool scActive = false;
    double sr = 48000.0;
    std::unique_ptr<jpk::eq::Core> core;
    jpk::LevelMatch lm;
    juce::AudioBuffer<float> inBuf, outBuf, aBuf, bBuf;
    int sinceReading = 0;
    mutable juce::SpinLock readLock;
    Reading lastReading;
    std::atomic<float> inRms { -90.0f }, outRms { -90.0f }, vuLevel { -90.0f }, vuInLevel { -90.0f };
    double msIn = 0.0, msOut = 0.0, msVu = 0.0, msVuIn = 0.0, msInSlow = 0.0, msOutSlow = 0.0;
    jpk::SpectrumAnalyzer anA, anBd, anBw;
    std::vector<float> monoA, monoBd, monoBw;
    StemSynth synth;
    std::array<std::array<Span, 4>, StemSynth::kNumVariations> collisions {};
    std::atomic<bool> playing { false }, restartDemo { false }, bypassUsed { false }, resetPending { false };
    float fade = 0.0f;
    jpk::lab::Progress progress { uiState, "MSN030Unmasking" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnmaskingProcessor)
};
