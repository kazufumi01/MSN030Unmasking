// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "MeterDSP.h"
#include "EqCore.h"
#include "SpectrumAnalyzer.h"
#include "SpectrumDisplay.h"
#include "LevelMatch.h"
#include "LabMission.h"
#include "MyMix.h"
#include "StemSynth.h"
#include "Missions.h"
#include "Overlap.h"
#include "Advice.h"
#include "Diag.h"

namespace pid
{
static const char* bypass   = "bypass";
static const char* matchLvl = "matchLvl";
inline juce::String freq (int b) { return "f" + juce::String (b + 1); }
inline juce::String gain (int b) { return "g" + juce::String (b + 1); }
inline juce::String q    (int b) { return "q" + juce::String (b + 1); }
}

class UnmaskingProcessor;

// Registry of the MSN030 instances of the same plug-in binary in one process. Each instance publishes its input spectrum (60 points) and its 1/3-octave band
// energies (for the overlap finder), and can be reached by the others (Reference, remote control). Entering / leaving is done in the constructor / destructor
// under registryLock(); every access to another instance's processor goes through that lock, so a destroyed one is never touched.
namespace unm_shared
{
constexpr int kSlots = 16, kPts = 60;
struct Slot
{
    std::atomic<bool> used { false }; std::atomic<int> role { 0 }; std::atomic<double> stamp { 0.0 };
    std::array<std::atomic<float>, kPts> pts;
    std::array<std::atomic<float>, unm_ov::kBands> eb;   // band energy (linear), fast analyser
    std::atomic<float> inDb { -90.0f };
    std::atomic<uint32_t> gen { 0 };                      // changes every time the slot is taken, so a stale (slot, gen) is recognised
    juce::String name;                                    // the host's track name, message thread only
    UnmaskingProcessor* proc = nullptr;                   // guarded by registryLock()
};
inline std::array<Slot, kSlots>& slots() { static std::array<Slot, kSlots> s; return s; }
inline juce::CriticalSection& registryLock() { static juce::CriticalSection c; return c; }
inline int acquire (UnmaskingProcessor* p)
{
    const juce::ScopedLock sl (registryLock());
    for (int i = 0; i < kSlots; ++i)
    {
        auto& s = slots()[(size_t) i];
        if (! s.used.load())
        {
            for (auto& x : s.pts) x.store (-140.0f);
            for (auto& x : s.eb) x.store (0.0f);
            s.stamp = 0.0; s.inDb = -90.0f; s.role = 0; s.name = {}; s.proc = p; s.gen.fetch_add (1); s.used = true;
            return i;
        }
    }
    return -1;
}
inline void release (int i)
{
    if (i < 0) return;
    const juce::ScopedLock sl (registryLock());
    auto& s = slots()[(size_t) i]; s.proc = nullptr; s.used = false; s.name = {};
}
// Registered = listed and selectable at any time. Sounding = it has published within the last 1.5 s (display only: never a condition for choosing it).
inline bool sounding (int j) { return j >= 0 && j < kSlots && slots()[(size_t) j].used.load() && juce::Time::getMillisecondCounterHiRes() - slots()[(size_t) j].stamp.load() < 1500.0; }
inline int usedCount() { int n = 0; for (auto& s : slots()) if (s.used.load()) ++n; return n; }
}

class UnmaskingProcessor : public juce::AudioProcessor
{
public:
    UnmaskingProcessor();
    ~UnmaskingProcessor() override;
    void updateTrackProperties (const TrackProperties& p) override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { unm_diag::event (slotIdx, "releaseResources"); }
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
    int getRole() const { return juce::jlimit (0, jpk::lab::kNumRoles - 1, (int) uiState.getProperty ("role", 0)); }
    int getScRole() const { return juce::jlimit (0, jpk::lab::kNumRoles - 1, (int) uiState.getProperty ("scRole", 0)); }   // role of the side-chain track (for the advice)
    void setScRole (int r) { uiState.setProperty ("scRole", juce::jlimit (0, jpk::lab::kNumRoles - 1, r), nullptr); }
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
    bool isTrackSource() const { return trackSrc.load(); }
    void setTrackSource (bool t) { if (t) playing = false; trackSrc = t; hasJudged = false; }
    bool isAutoSource() const { return autoSrc.load(); }
    void setAutoSource (bool a) { autoSrc = a; uiState.setProperty ("autoSrc", a, nullptr); }
    bool isHostPlaying() const { return hostPlaying.load(); }
    void setPlaying (bool p) { if (p) trackSrc = false; if (p && ! playing.load()) restartDemo = true; playing = p; }   // pressing PLAY means DEMO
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
        uint32_t seq = 0;            // grows with every published reading; stands still when the host stops calling us
        bool hasA = false;
        int refKind = 0;               // My Mix: 0 none, 1 side-chain, 2 another instance
        int refState = 0;              // another instance: 0 not chosen, 1 live, 2 chosen but silent / not processing (last spectrum is kept), 3 gone (closed or replaced)
        int refSlot = -1;
        // ---- My Mix overlap (frame-by-frame coincidence of the reference and this track) ----
        struct OvRegion { float lo = 0.0f, hi = 0.0f, degree = 0.0f; };
        struct OvPair { int slotX = -1, slotY = -1, roleX = 0, roleY = 0; uint32_t genX = 0, genY = 0; OvRegion reg; };   // slot -2 = the side-chain input
        bool ovOn = false, ovReady = false;
        int ovN = 0; std::array<OvRegion, 3> ov {};          // between this track and the reference, strongest first
        int ovRoleRef = 0;
        int nInst = 0;                                        // instances heard, this one included
        int nTop = 0; std::array<OvPair, 3> top {};           // 3 or more instances: the biggest overlaps of all pairs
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
    void setRef (int mode, int slot);
    uint32_t getRefGen() const { return refGen.load(); }
    /** Diagnostics (v0.1.9): plug-in format and host, as JUCE reports them. */
    juce::String formatName() const { return juce::AudioProcessor::getWrapperTypeDescription (wrapperType); }
    static juce::String hostName() { return juce::PluginHostType().getHostDescription(); }
    bool wasPrepared() const { return core != nullptr; }
    bool sideChainConnected() const { auto* b = getBus (true, 1); return b != nullptr && b->isEnabled(); }
    int mySlot() const { return slotIdx; }
    /** "#2 Vocal" (+ the host's track name when the host gives it). Always English: it is a name on a button. */
    static juce::String slotName (int i, bool withTrack = false)
    {
        auto& s = unm_shared::slots()[(size_t) i];
        juce::String t = "#" + juce::String (i + 1) + " " + juce::String::fromUTF8 (jpk::lab::roleName (s.role.load(), false));
        if (withTrack && s.name.isNotEmpty()) t << "  " << s.name;
        return t;
    }

    // ---- remote control (My Mix): another instance's EQ, reached through the registry. All on the message thread. ----
    struct EqValues { std::array<float, 4> f {}, g {}, q {}; };
    static uint32_t slotGen (int i) { return i >= 0 ? unm_shared::slots()[(size_t) i].gen.load() : 0; }
    /** false = the instance is gone (or not in My Mix). */
    static bool remoteRead (int slot, uint32_t gen, EqValues& out);
    static bool remoteGesture (int slot, uint32_t gen, int band, int kind, bool begin);   // kind 0 FREQ, 1 GAIN, 2 Q
    static bool remoteSet (int slot, uint32_t gen, int band, int kind, float plain);
    /** APPLY: a Peak band of the target (slot, or this one) gets Freq = centreHz, Gain = gainDb, Q = default. The old values are kept for undoApply(). */
    bool applyAdvice (int slot, uint32_t gen, double centreHz, float gainDb);
    bool canUndo() const { return undo.valid; }
    bool undoApply();
    juce::String undoLabel() const { return undo.label; }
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

    std::atomic<int> modeA { 0 }, missionA { 0 }, styleA { 0 }, refMode { 0 }, refSlot { -1 }; std::atomic<uint32_t> refGen { 0 };
    int slotIdx = -1; bool scActive = false;
    struct Undo { bool valid = false; int slot = -1; uint32_t gen = 0; int band = 0; float f = 0, g = 0, q = 0; juce::String label; } undo;
    unm_ov::FastBands anAf, anBf;                    // unsmoothed band energies for the overlap finder
    std::vector<unm_ov::Pair> pairs;                   // [i * kSlots + j], i < j
    unm_ov::Pair scPair;
    std::vector<uint32_t> pairGen;
    double publishDt = 0.05;
    void updateOverlap (Reading&);
    double sr = 48000.0;
    std::unique_ptr<jpk::eq::Core> core;
    jpk::LevelMatch lm;
    juce::AudioBuffer<float> inBuf, outBuf, aBuf, bBuf;
    int sinceReading = 0;
    mutable juce::SpinLock readLock;
    Reading lastReading;
    std::atomic<float> inRms { -90.0f }, outRms { -90.0f }, vuLevel { -90.0f }, vuInLevel { -90.0f };
    double msIn = 0.0, msOut = 0.0, msInSlow = 0.0, msOutSlow = 0.0;
    meter::VU vuOutL, vuOutR, vuInL, vuInR;   // needle: 300 ms mechanical VU model (MeterDSP)
    jpk::SpectrumAnalyzer anA, anBd, anBw;
    jpk::DisplaySpectrum dsA, dsBd, dsBw;   // drawing only; judging reads anA / anBd / anBw
    uint32_t readingSeq = 0;
    std::vector<float> monoA, monoBd, monoBw;
    StemSynth synth;
    std::array<std::array<Span, 4>, StemSynth::kNumVariations> collisions {};
    std::atomic<bool> trackSrc { false }, autoSrc { true }, hostPlaying { false }, hostWasPlaying { false };
    std::atomic<bool> playing { false }, restartDemo { false }, bypassUsed { false }, resetPending { false };
    float fade = 0.0f;
    jpk::lab::Progress progress { uiState, "MSN030Unmasking" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnmaskingProcessor)
};
