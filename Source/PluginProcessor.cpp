// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

namespace
{
const double kDefFreq[4] { 100.0, 400.0, 2500.0, 8000.0 };
const double kDefQ[4] { 0.71, 1.0, 1.0, 0.71 };
// 1/3-octave bands used for the overlap search and the "change elsewhere" measurement
constexpr int kThirds = 30;
double thirdCentre (int k) { return 20.0 * std::pow (2.0, (double) k / 3.0); }
double thirdLo (int k) { return thirdCentre (k) * std::pow (2.0, -1.0 / 6.0); }
double thirdHi (int k) { return thirdCentre (k) * std::pow (2.0, 1.0 / 6.0); }
constexpr int kWindowBands = 4;
}

UnmaskingProcessor::UnmaskingProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    modeA = (int) jpk::lab::ModePrefs::startMode (wrapperType == wrapperType_Standalone);
    uiState.setProperty ("mode", modeA.load(), nullptr);
    pairs.resize ((size_t) unm_shared::kSlots * (size_t) unm_shared::kSlots); pairGen.assign (pairs.size(), 0u);
    slotIdx = unm_shared::acquire (this);
    unm_diag::event (slotIdx, "registered  gen " + juce::String (slotIdx >= 0 ? unm_shared::slots()[(size_t) slotIdx].gen.load() : 0u) + "  format " + formatName()
                              + "  host " + hostName() + "  registry " + juce::String::toHexString ((juce::pointer_sized_int) (void*) &unm_shared::slots())
                              + "  registered now " + juce::String (unm_shared::usedCount()));
}

UnmaskingProcessor::~UnmaskingProcessor()
{
    unm_diag::event (slotIdx, "released (instance destroyed)");
    unm_shared::release (slotIdx);
}

void UnmaskingProcessor::updateTrackProperties (const TrackProperties& p)
{
    if (slotIdx >= 0 && p.name.has_value())
    {
        { const juce::ScopedLock sl (unm_shared::registryLock()); unm_shared::slots()[(size_t) slotIdx].name = *p.name; }
        unm_diag::event (slotIdx, "track name from host: " + *p.name);
    }
}

void UnmaskingProcessor::setRef (int mode, int slot)
{
    refMode = mode; refSlot = slot;
    refGen = (mode == 2 && slot >= 0 && slot < unm_shared::kSlots) ? unm_shared::slots()[(size_t) slot].gen.load() : 0u;
    uiState.setProperty ("refMode", mode == 1 ? 1 : 0, nullptr);
    unm_diag::event (slotIdx, "setRef  mode " + juce::String (mode) + "  slot " + (slot >= 0 ? "#" + juce::String (slot + 1) : juce::String ("-")) + "  gen " + juce::String (refGen.load()));
}

APVTS::ParameterLayout UnmaskingProcessor::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout l;
    auto lab = [] (const char* u) { return AudioParameterFloatAttributes().withLabel (u); };
    const char* nm[4] { "Low Shelf", "Peak 1", "Peak 2", "High Shelf" };
    for (int b = 0; b < 4; ++b)
    {
        NormalisableRange<float> fr (20.0f, 20000.0f, 0.1f); fr.setSkewForCentre (1000.0f);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::freq (b), 1 }, String (nm[b]) + " Freq", fr, (float) kDefFreq[b], lab ("Hz")));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::gain (b), 1 }, String (nm[b]) + " Gain", NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f, lab ("dB")));
        NormalisableRange<float> qr (0.3f, 10.0f, 0.01f); qr.setSkewForCentre (1.0f);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::q (b), 1 }, String (nm[b]) + " Q", qr, (float) kDefQ[b]));
    }
    l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::bypass, 1 }, "Bypass", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { pid::matchLvl, 1 }, "Match Level", true));
    return l;
}

bool UnmaskingProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto sc = l.getChannelSet (true, 1);
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (l.getMainInputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainInputChannelSet() == juce::AudioChannelSet::mono())
        && (sc.isDisabled() || sc == juce::AudioChannelSet::stereo() || sc == juce::AudioChannelSet::mono());
}

bool UnmaskingProcessor::toolFree (const juce::String& id) const
{
    if (isMyMix()) return true;
    const int b = bandOf (id);
    return b < 0 ? true : mission().bandFree[(size_t) b];
}

// the value the audio uses: in Lessons a locked band is flat, whatever the host or the knob says
float UnmaskingProcessor::effective (const juce::String& id) const
{
    const float v = apvts.getRawParameterValue (id)->load();
    if (isMyMix()) return v;
    const int b = bandOf (id);
    if (b >= 0 && id[0] == 'g' && ! mission().bandFree[(size_t) b]) return 0.0f;
    return v;
}

jpk::eq::Params UnmaskingProcessor::effectiveParams() const
{
    jpk::eq::Params p;
    for (int b = 0; b < 4; ++b)
    {
        p.b[(size_t) b].freq = effective (pid::freq (b)); p.b[(size_t) b].gainDb = effective (pid::gain (b)); p.b[(size_t) b].q = effective (pid::q (b));
    }
    return p;
}

void UnmaskingProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (auto* v : { &vuOutL, &vuOutR, &vuInL, &vuInR }) v->prepare (sampleRate);
    sr = sampleRate;
    core = std::make_unique<jpk::eq::Core> (sr);
    core->set (effectiveParams());
    lm.prepare (sr);
    const int n = std::max (16, samplesPerBlock);
    inBuf.setSize (2, n); outBuf.setSize (2, n); aBuf.setSize (2, n); bBuf.setSize (2, n);
    monoA.assign ((size_t) n, 0.0f); monoBd = monoA; monoBw = monoA;
    for (auto* a : { &anA, &anBd, &anBw }) a->prepare (sr, 0.5);
    for (auto* a : { &dsA, &dsBd, &dsBw }) a->prepare (sr, 12);
    anAf.prepare (sr); anBf.prepare (sr);   // not smoothed: a kick and a bass that take turns must not blur into one
    synth.prepare (sr); synth.setVariation (getStyle());
    computeCollisions();
    synth.setVariation (getStyle()); synth.resetPosition();
    msIn = msOut = msInSlow = msOutSlow = 0.0;
    fade = 0.0f; bypassUsed = false; sinceReading = 0;
    unm_diag::event (slotIdx, "prepareToPlay  " + juce::String (sampleRate, 0) + " Hz  block " + juce::String (samplesPerBlock));
}

// Where do A and B overlap? From the loops themselves: the 4 neighbouring 1/3-octave bands (inside the mission's search range)
// where the weaker of the two tracks is strongest.
void UnmaskingProcessor::computeCollisions()
{
    jpk::SpectrumAnalyzer a, b;
    const int total = synth.loopLength() + 8;
    (void) total;
    for (int v = 0; v < StemSynth::kNumVariations; ++v)
    {
        synth.setVariation (v); synth.resetPosition();
        const int len = synth.loopLength();
        const double tau = (double) len / sr;
        for (size_t m = 0; m < um::missions().size(); ++m)
        {
            const auto& ms = um::missions()[m];
            a.prepare (sr, tau); b.prepare (sr, tau);
            std::vector<float> xa ((size_t) len), xb ((size_t) len);
            float l[4], r[4];
            for (int i = 0; i < len; ++i)
            {
                synth.getSampleFrame (i, l, r);
                float sa = 0.0f, sb = 0.0f;
                for (int s = 0; s < 4; ++s) { const float mid = 0.5f * (l[s] + r[s]); if (ms.stemsA & (1u << s)) sa += mid; if (ms.stemsB & (1u << s)) sb += mid; }
                xa[(size_t) i] = sa; xb[(size_t) i] = sb;
            }
            for (int rep = 0; rep < 3; ++rep) { a.push (xa.data(), len); b.push (xb.data(), len); }
            double dbA[kThirds], dbB[kThirds];
            for (int k = 0; k < kThirds; ++k) { dbA[k] = jpk::SpectrumAnalyzer::toDb (a.energy (thirdLo (k), thirdHi (k))); dbB[k] = jpk::SpectrumAnalyzer::toDb (b.energy (thirdLo (k), thirdHi (k))); }
            double best = -1.0e9; int bk = 0;
            for (int k = 0; k + kWindowBands <= kThirds; ++k)
            {
                if (thirdCentre (k) < ms.searchLo || thirdCentre (k + kWindowBands - 1) > ms.searchHi) continue;
                double s = 0.0; for (int j = 0; j < kWindowBands; ++j) s += std::min (dbA[k + j], dbB[k + j]);
                if (s > best) { best = s; bk = k; }
            }
            collisions[(size_t) v][m] = { thirdLo (bk), thirdHi (bk + kWindowBands - 1) };
        }
    }
}

void UnmaskingProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nCh = std::min (2, buffer.getNumChannels());   // main bus only (the side-chain channels come after it)
    if (core == nullptr || n > inBuf.getNumSamples()) return;   // a bigger block than announced: stay safe and pass through

    const bool lessons = ! isMyMix();
    {   // host transport (AUTO): when the DAW starts playing in Lessons, the demo stops and the input becomes TRACK
        bool hp = false;
        if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) hp = pos->getIsPlaying();
        hostPlaying = hp;
        if (hp && ! hostWasPlaying.load() && lessons && autoSrc.load()) { playing = false; trackSrc = true; }
        hostWasPlaying = hp;
    }
    const bool useDemo = lessons && ! trackSrc.load();
    const bool bypass = bypassed();
    if (lessons) bypassUsed = bypassUsed.load() || bypass;
    if (useDemo)
    {
        renderDemo (n);   // A in aBuf, B in bBuf (the demo replaces the input)
        if (! playing.load() && fade <= 0.0f) { buffer.clear(); return; }
    }
    else
    {   // mono in is duplicated to both sides; the whole input is "B" (the track this EQ sits on)
        bBuf.copyFrom (0, 0, buffer, 0, 0, n);
        bBuf.copyFrom (1, 0, buffer, getMainBusNumInputChannels() > 1 ? 1 : 0, 0, n);
        aBuf.clear();
        scActive = false;
        if (refMode.load() == 1 && sideChainConnected())
        {   // side-chain input: only its spectrum is used (display), it is never mixed into the output
            const int c0 = getChannelIndexInProcessBlockBuffer (true, 1, 0), nsc = getBus (true, 1)->getNumberOfChannels();
            if (c0 >= 0 && c0 < buffer.getNumChannels())
            {
                const float* s0 = buffer.getReadPointer (c0); const float* s1 = buffer.getReadPointer (std::min (buffer.getNumChannels() - 1, c0 + (nsc > 1 ? 1 : 0)));
                for (int i = 0; i < n; ++i) monoA[(size_t) i] = 0.5f * (s0[i] + s1[i]);
                anA.push (monoA.data(), n); dsA.push (monoA.data(), n); anAf.push (monoA.data(), n); scActive = true;
            }
        }
    }
    // in = A + B, out = A + EQ(B)
    for (int c = 0; c < 2; ++c) { inBuf.copyFrom (c, 0, aBuf, c, 0, n); inBuf.addFrom (c, 0, bBuf, c, 0, n); }
    auto* bl = bBuf.getReadPointer (0); auto* br = bBuf.getReadPointer (1);
    for (int i = 0; i < n; ++i) { monoBd[(size_t) i] = 0.5f * (bl[i] + br[i]); }
    juce::AudioBuffer<float>& wet = outBuf;   // out is built from A + wet B
    for (int c = 0; c < 2; ++c) wet.copyFrom (c, 0, bBuf, c, 0, n);
    if (! bypass) { core->set (effectiveParams()); core->process (wet.getWritePointer (0), wet.getWritePointer (1), n); }
    auto* wl = wet.getReadPointer (0); auto* wr = wet.getReadPointer (1);
    for (int i = 0; i < n; ++i) monoBw[(size_t) i] = 0.5f * (wl[i] + wr[i]);
    if (lessons) { auto* al = aBuf.getReadPointer (0); auto* ar = aBuf.getReadPointer (1); for (int i = 0; i < n; ++i) monoA[(size_t) i] = 0.5f * (al[i] + ar[i]); anA.push (monoA.data(), n); dsA.push (monoA.data(), n); }
    anBd.push (monoBd.data(), n); anBw.push (monoBw.data(), n);
    dsBd.push (monoBd.data(), n); dsBw.push (monoBw.data(), n);
    if (! lessons) anBf.push (monoBd.data(), n);
    for (int c = 0; c < 2; ++c) outBuf.addFrom (c, 0, aBuf, c, 0, n);

    pushLevels (n);
    sinceReading += n;
    if (sinceReading >= (int) (sr * 0.05)) { publishDt = (double) sinceReading / sr; sinceReading = 0; publish(); }

    if (compareHeld.load() && ! bypass && ! lessons)   // the input, brought to the loudness of the output so that "louder" does not win
    {
        lm.measure (outBuf, inBuf, 2, n);
        lm.apply (inBuf, 2, n, apvts.getRawParameterValue (pid::matchLvl)->load() > 0.5f);
        for (int c = 0; c < nCh; ++c) buffer.copyFrom (c, 0, inBuf, std::min (c, 1), 0, n);
    }
    else
        for (int c = 0; c < nCh; ++c) buffer.copyFrom (c, 0, outBuf, std::min (c, 1), 0, n);
}

void UnmaskingProcessor::pushLevels (int n)
{
    auto* il = inBuf.getReadPointer (0); auto* ir = inBuf.getReadPointer (1); auto* ol = outBuf.getReadPointer (0); auto* orr = outBuf.getReadPointer (1);
    const double kSlow = 1.0 - std::exp (-1.0 / (0.300 * sr)), kAvg = 1.0 - std::exp (-1.0 / (2.0 * sr));
    for (int i = 0; i < n; ++i)
    {
        const double pi = 0.5 * ((double) il[i] * il[i] + (double) ir[i] * ir[i]), po = 0.5 * ((double) ol[i] * ol[i] + (double) orr[i] * orr[i]);
        msIn += (pi - msIn) * kSlow; msOut += (po - msOut) * kSlow;
        vuInL.process (il[i]); vuInR.process (ir[i]); vuOutL.process (ol[i]); vuOutR.process (orr[i]);
        msInSlow += (pi - msInSlow) * kAvg; msOutSlow += (po - msOutSlow) * kAvg;
    }
    auto toDb = [] (double ms) { return ms > 1.0e-9 ? (float) (10.0 * std::log10 (ms)) : -90.0f; };
    inRms.store (toDb (msIn)); outRms.store (toDb (msOut)); 
    auto vuDbOf = [] (const meter::VU& l, const meter::VU& r)
    {
        const double a = std::sqrt (0.5 * (l.value() * l.value() + r.value() * r.value()));
        return a > 3.2e-5 ? (float) (20.0 * std::log10 (a)) : -90.0f;
    };
    vuLevel.store (vuDbOf (vuOutL, vuOutR)); vuInLevel.store (vuDbOf (vuInL, vuInR));
}

// every 50 ms (audio thread): spectra for the display and the two numbers the judging needs
void UnmaskingProcessor::publish()
{
    Reading r;
    r.seq = ++readingSeq;
    {   // display points: same 1/6-octave band energy scale as before, from the fast display analysers
        const double half = std::pow (2.0, 1.0 / 12.0);
        auto points = [half] (const jpk::DisplaySpectrum& d, std::array<float, kPts>& out)
        {
            for (int i = 0; i < kPts; ++i)
            {
                const double f = jpk::SpectrumAnalyzer::pointFreq (i);
                out[(size_t) i] = (float) jpk::SpectrumAnalyzer::toDb (d.meanPower (f, half) * f * (half - 1.0 / half) / d.binHz());
            }
        };
        points (dsA, r.a); points (dsBd, r.bd); points (dsBw, r.bw);
    }
    const bool lessons = ! isMyMix();
    r.hasA = lessons;
    r.levelDiffDb = (msInSlow > 1.0e-9 && msOutSlow > 1.0e-9) ? (float) (10.0 * std::log10 (msOutSlow / msInSlow)) : 0.0f;
    if (lessons)
    {
        const auto sp = collision(); r.lo = sp.lo; r.hi = sp.hi;
        const double ed = anBd.energy (sp.lo, sp.hi), ew = anBw.energy (sp.lo, sp.hi), ea = anA.energy (sp.lo, sp.hi);
        // A must be heard too, or there is nothing to make room for
        r.valid = ed > 1.0e-12 && ea > 1.0e-12;
        r.reduceDb = (float) (10.0 * std::log10 (std::max (1.0e-14, ed) / std::max (1.0e-14, ew)));
        // largest change of B outside the overlap (and one 1/3-octave band of margin), where B has sound at all
        double top = -1.0e9; for (int k = 0; k < kThirds; ++k) top = std::max (top, jpk::SpectrumAnalyzer::toDb (anBd.energy (thirdLo (k), thirdHi (k))));
        const double mlo = sp.lo * std::pow (2.0, -1.0 / 3.0), mhi = sp.hi * std::pow (2.0, 1.0 / 3.0);
        float worst = 0.0f;
        for (int k = 0; k < kThirds; ++k)
        {
            if (thirdCentre (k) < 30.0 || thirdCentre (k) > 16000.0) continue;
            if (thirdHi (k) > mlo && thirdLo (k) < mhi) continue;
            const double d = jpk::SpectrumAnalyzer::toDb (anBd.energy (thirdLo (k), thirdHi (k))), w = jpk::SpectrumAnalyzer::toDb (anBw.energy (thirdLo (k), thirdHi (k)));
            if (d < top - 50.0) continue;
            worst = std::max (worst, (float) std::abs (w - d));
        }
        r.offBandDb = worst;
    }
    else
    {
        r.valid = signalPresent();
        const int mode = refMode.load();
        if (mode == 1 && scActive) { r.hasA = true; r.refKind = 1; }
        else if (mode == 2)
        {
            // The choice is kept whether or not the other instance sounds; only a closed / replaced instance (generation changed) ends it.
            const int j = refSlot.load();
            if (j >= 0 && j < unm_shared::kSlots && j != slotIdx)
            {
                auto& sj = unm_shared::slots()[(size_t) j];
                if (sj.used.load() && sj.gen.load() == refGen.load())
                {
                    for (int i = 0; i < kPts; ++i) r.a[(size_t) i] = sj.pts[(size_t) i].load();
                    r.hasA = true; r.refKind = 2; r.refSlot = j; r.refState = unm_shared::sounding (j) ? 1 : 2;
                }
                else { r.refKind = 2; r.refSlot = j; r.refState = 3; }
            }
        }
    }
    if (slotIdx >= 0)
    {
        auto& sl = unm_shared::slots()[(size_t) slotIdx];
        for (int i = 0; i < kPts; ++i) sl.pts[(size_t) i].store (r.bd[(size_t) i]);
        sl.role.store (getRole()); sl.inDb.store (inRms.load());
        for (int k = 0; k < unm_ov::kBands; ++k) sl.eb[(size_t) k].store ((float) anBf.energy (unm_ov::bandLo (k), unm_ov::bandHi (k)));
        sl.stamp.store (juce::Time::getMillisecondCounterHiRes());
    }
    if (! lessons) updateOverlap (r);
    const juce::SpinLock::ScopedTryLockType tl (readLock);
    if (tl.isLocked()) lastReading = r;
}

void UnmaskingProcessor::resetTools()
{
    auto put = [this] (const juce::String& id, float plain) { if (auto* q = apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (plain)); };
    for (int b = 0; b < 4; ++b) { put (pid::freq (b), (float) kDefFreq[b]); put (pid::gain (b), 0.0f); put (pid::q (b), (float) kDefQ[b]); }
    if (auto* q = apvts.getParameter (pid::bypass)) q->setValueNotifyingHost (0.0f);
    hints.reset(); hasJudged = judgedStale = revealed = false; judgePendingAt = 0.0; bypassUsed = false; resetPending = true;
}

static const juce::StringArray& toolIds()
{
    static juce::StringArray ids;
    if (ids.isEmpty()) { for (int b = 0; b < 4; ++b) { ids.add (pid::freq (b)); ids.add (pid::gain (b)); ids.add (pid::q (b)); } ids.add (pid::bypass); }
    return ids;
}

void UnmaskingProcessor::setMode (jpk::lab::Mode m)
{
    if (m == getMode()) return;
    compareHeld = false;
    if (m == jpk::lab::Mode::Lessons)
    {
        jpk::lab::MyMixSnapshot::save (apvts, uiState, toolIds());
        modeA = 1; uiState.setProperty ("mode", 1, nullptr);
        resetTools();
    }
    else
    {
        modeA = 0; uiState.setProperty ("mode", 0, nullptr);
        playing = false; hasJudged = false; resetPending = true;
        jpk::lab::MyMixSnapshot::restore (apvts, uiState);
    }
}

void UnmaskingProcessor::setMission (int idx)
{
    idx = juce::jlimit (0, (int) um::missions().size() - 1, idx);
    uiState.setProperty ("mission", idx, nullptr); missionA = idx;
    resetTools();
}

void UnmaskingProcessor::setStyle (int s)
{
    s = juce::jlimit (0, StemSynth::kNumVariations - 1, s);
    uiState.setProperty ("style", s, nullptr); styleA = s;
    resetTools();
}

void UnmaskingProcessor::retry() { resetTools(); }

void UnmaskingProcessor::openHint()
{
    if (! hints.canOpenMore()) return;
    progress.noteHints (mission().code, hints.openNext());
}

// ---- demo source (audio thread): track A and track B of the mission, each at about −6 dB
void UnmaskingProcessor::renderDemo (int n)
{
    if (restartDemo.exchange (false) || resetPending.exchange (false) || synth.currentVariation() != styleA.load())
    {
        synth.setVariation (styleA.load()); synth.resetPosition(); fade = 0.0f;
        for (auto* a : { &anA, &anBd, &anBw }) a->reset();
        for (auto* a : { &dsA, &dsBd, &dsBw }) a->reset();
        anAf.reset(); anBf.reset();
        msIn = msOut = msInSlow = msOutSlow = 0.0; lm.reset();
    }
    const auto& ms = mission();
    int na = 0, nb = 0; for (int s = 0; s < 4; ++s) { na += (ms.stemsA >> s) & 1u; nb += (ms.stemsB >> s) & 1u; }
    const float ga = 0.5f / std::sqrt ((float) std::max (1, na)), gb = 0.5f / std::sqrt ((float) std::max (1, nb));
    const float step = 1.0f / (float) (0.020 * sr), tgt = playing.load() ? 1.0f : 0.0f;
    float l[4], r[4];
    auto* al = aBuf.getWritePointer (0); auto* ar = aBuf.getWritePointer (1); auto* bl = bBuf.getWritePointer (0); auto* br = bBuf.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        fade += juce::jlimit (-step, step, tgt - fade);
        synth.getSampleFrame (i, l, r);
        float sal = 0, sar = 0, sbl = 0, sbr = 0;
        for (int s = 0; s < 4; ++s) { if (ms.stemsA & (1u << s)) { sal += l[s]; sar += r[s]; } if (ms.stemsB & (1u << s)) { sbl += l[s]; sbr += r[s]; } }
        al[i] = sal * ga * fade; ar[i] = sar * ga * fade; bl[i] = sbl * gb * fade; br[i] = sbr * gb * fade;
    }
    if (playing.load() || fade > 0.0f) synth.advance (n);
}

jpk::lab::ScoreResult UnmaskingProcessor::currentScore() const
{
    using namespace jpk::lab;
    const auto r = reading(); const auto& m = mission();
    const float s = toleranceScale (getLevel());
    std::vector<Criterion> c; bool valid = r.valid;
    for (const auto& g : m.goals)
    {
        Criterion k; k.name = g.name; k.unit = g.unit; k.reference = g.ref; k.tolerance = g.tol * s;
        k.yours = g.m == um::Metric::Reduce ? r.reduceDb : r.offBandDb;
        c.push_back (k);
    }
    valid = valid && ! bypassed();   // with Bypass on nothing is being tested
    if (m.needsBypass)
    {
        Criterion k; k.name = { "Bypassで聴き比べた", "Compared with Bypass" }; k.unit = ""; k.reference = 1.0f; k.tolerance = 0.5f;
        k.yours = bypassUsed.load() ? 1.0f : 0.0f; c.push_back (k);
    }
    return ScoreResult::from (c, valid);
}

void UnmaskingProcessor::judge()
{
    const auto sc = currentScore();
    judgePendingAt = 0.0;
    if (! sc.valid) { hasJudged = false; return; }
    judged = sc; hasJudged = true; judgedStale = false;
    if (judged.valid && judged.passed) progress.markPassed (mission().code);
}

std::vector<jpk::lab::GuideItem> UnmaskingProcessor::guideItems() const
{
    using jpk::lab::GuideItem; using jpk::lab::Lamp; using T = jpk::lab::Text;
    std::vector<GuideItem> g;
    const auto r = reading(); const bool ok = r.valid;
    auto num = [] (float v, int d, const char* u) { return juce::String (v, d) + (u[0] ? juce::String (" ") + u : juce::String()); };
    float maxBoost = 0.0f, maxCut = 0.0f, narrowBoost = 0.0f;
    for (int b = 0; b < 4; ++b)
    {
        const float gn = apvts.getRawParameterValue (pid::gain (b))->load(), q = apvts.getRawParameterValue (pid::q (b))->load();
        maxBoost = std::max (maxBoost, gn); maxCut = std::min (maxCut, gn);
        if (gn > 3.0f && q > 4.0f && b != 0 && b != 3) narrowBoost = std::max (narrowBoost, gn);
    }
    {   // boosts: making room is mostly cutting
        GuideItem it { T { "最大ブースト", "Largest boost" }, num (maxBoost, 1, "dB"), Lamp::Green, {} };
        if (maxBoost > 9.0f)      { it.lamp = Lamp::Red;    it.reason = T { "9 dBを超えるブースト。ほかの音をさらに隠しがち", "Over 9 dB of boost: it tends to mask other tracks more" }; }
        else if (maxBoost > 6.0f) { it.lamp = Lamp::Yellow; it.reason = T { "6 dBを超えるブースト。まず削る方で解決できないか", "Over 6 dB of boost: can a cut elsewhere solve it?" }; }
        else if (maxBoost <= 0.05f && maxCut >= -0.05f) it.lamp = Lamp::Off;
        g.push_back (it);
    }
    {
        GuideItem it { T { "最大カット", "Largest cut" }, num (maxCut, 1, "dB"), Lamp::Green, {} };
        if (maxCut < -12.0f)     { it.lamp = Lamp::Red;    it.reason = T { "12 dBを超えるカット。音が痩せるかも", "Over 12 dB of cut: the sound may become thin" }; }
        else if (maxCut < -8.0f) { it.lamp = Lamp::Yellow; it.reason = T { "8 dBを超えるカット。Qを広げて浅くできないか", "Over 8 dB of cut: try a wider Q and a shallower cut" }; }
        else if (maxCut >= -0.05f && maxBoost <= 0.05f) it.lamp = Lamp::Off;
        g.push_back (it);
    }
    if (narrowBoost > 0.0f)
        g.push_back ({ T { "細いブースト", "Narrow boost" }, num (narrowBoost, 1, "dB"), Lamp::Yellow, T { "Q が高いブーストは、響きが乗って聞こえます", "A narrow boost can ring" } });
    if (ok)
    {
        GuideItem it { T { "音量差（出力−入力）", "Level (out − in)" }, num (r.levelDiffDb, 1, "dB"), Lamp::Green, {} };
        if (std::abs (r.levelDiffDb) > 3.0f)      { it.lamp = Lamp::Red;    it.reason = T { "3 dBを超えて音量が変わっています。聴き比べは音量をそろえて", "Level changed by over 3 dB: compare at matched level" }; }
        else if (std::abs (r.levelDiffDb) > 1.5f) { it.lamp = Lamp::Yellow; it.reason = T { "1.5 dBを超えて音量が変わっています", "Level changed by over 1.5 dB" }; }
        g.push_back (it);
    }
    return g;
}

void UnmaskingProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("MSN030Unmasking");
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (uiState.createCopy(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void UnmaskingProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto root = juce::ValueTree::fromXml (*xml);
    auto p = root.getChildWithName (apvts.state.getType());
    if (p.isValid()) apvts.replaceState (p);
    auto ui = root.getChildWithName ("UI");
    if (ui.isValid()) uiState.copyPropertiesFrom (ui, nullptr);
    const auto startMode = jpk::lab::ModePrefs::startMode (wrapperType == wrapperType_Standalone);
    modeA = (int) startMode; uiState.setProperty ("mode", (int) startMode, nullptr);
    compareHeld = false; playing = false; trackSrc = false;
    autoSrc = (bool) uiState.getProperty ("autoSrc", true);
    missionA = juce::jlimit (0, (int) um::missions().size() - 1, (int) uiState.getProperty ("mission", 0));
    styleA = juce::jlimit (0, StemSynth::kNumVariations - 1, (int) uiState.getProperty ("style", 0));
    const int oldMode = refMode.load(), oldSlot = refSlot.load();
    refMode = (int) uiState.getProperty ("refMode", 0) == 1 ? 1 : 0; refSlot = -1;
    unm_diag::event (slotIdx, "setStateInformation (host restored the state)  ref before: mode " + juce::String (oldMode) + " slot " + juce::String (oldSlot)
                              + "  after: mode " + juce::String (refMode.load()) + " slot -1");
    if (startMode == jpk::lab::Mode::MyMix) jpk::lab::MyMixSnapshot::restore (apvts, uiState);
    else if (! jpk::lab::MyMixSnapshot::has (uiState)) jpk::lab::MyMixSnapshot::save (apvts, uiState, toolIds());
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new UnmaskingProcessor(); }

// ---- overlap (My Mix): this track against the reference, and every pair of instances --------------------------------------------------------
void UnmaskingProcessor::updateOverlap (Reading& r)
{
    using namespace unm_shared;
    const int mode = refMode.load();
    if (mode == 0 || slotIdx < 0) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    auto fresh = [&] (int j) { return j >= 0 && j < kSlots && slots()[(size_t) j].used.load() && now - slots()[(size_t) j].stamp.load() < 1500.0; };   // sounding now (measuring only)
    float mine[unm_ov::kBands]; for (int k = 0; k < unm_ov::kBands; ++k) mine[k] = (float) anBf.energy (unm_ov::bandLo (k), unm_ov::bandHi (k));
    auto toRegion = [] (const unm_ov::Region& g) { Reading::OvRegion o; o.lo = (float) g.lo; o.hi = (float) g.hi; o.degree = g.degree; return o; };
    unm_ov::Region rg[unm_ov::kMaxRegions];
    r.ovOn = true; r.nInst = 1;
    if (mode == 1)
    {
        if (! scActive) { scPair.reset(); return; }
        float other[unm_ov::kBands]; for (int k = 0; k < unm_ov::kBands; ++k) other[k] = (float) anAf.energy (unm_ov::bandLo (k), unm_ov::bandHi (k));
        scPair.push (other, mine, publishDt);
        r.ovReady = scPair.ready(); r.ovRoleRef = getScRole(); r.nInst = 2;
        r.ovN = scPair.regions (rg, 3); for (int i = 0; i < r.ovN; ++i) r.ov[(size_t) i] = toRegion (rg[i]);
        return;
    }
    // another instance: all pairs among the instances that are sounding now
    int ids[kSlots], n = 0;
    for (int j = 0; j < kSlots; ++j) if (j == slotIdx || fresh (j)) ids[n++] = j;
    r.nInst = std::max (1, usedCount());   // every registered instance, sounding or not
    auto eOf = [&] (int j, float* out) { if (j == slotIdx) { for (int k = 0; k < unm_ov::kBands; ++k) out[k] = mine[k]; } else for (int k = 0; k < unm_ov::kBands; ++k) out[k] = slots()[(size_t) j].eb[(size_t) k].load(); };
    float ea[unm_ov::kBands], eb[unm_ov::kBands];
    for (int x = 0; x < n; ++x)
        for (int y = x + 1; y < n; ++y)
        {
            const int i = std::min (ids[x], ids[y]), j = std::max (ids[x], ids[y]);
            auto& p = pairs[(size_t) (i * kSlots + j)];
            const uint32_t g = slots()[(size_t) i].gen.load() * 131u + slots()[(size_t) j].gen.load();
            if (pairGen[(size_t) (i * kSlots + j)] != g) { pairGen[(size_t) (i * kSlots + j)] = g; p.reset(); }   // either side was replaced: start again
            eOf (i, ea); eOf (j, eb); p.push (ea, eb, publishDt);
        }
    const int ref = refSlot.load();
    if (ref >= 0 && ref != slotIdx && ref < kSlots && slots()[(size_t) ref].used.load() && slots()[(size_t) ref].gen.load() == refGen.load())
    {
        auto& p = pairs[(size_t) (std::min (ref, slotIdx) * kSlots + std::max (ref, slotIdx))];
        r.ovReady = p.ready() && fresh (ref);   // the other one is silent / not processing: wait (the choice stays)
        r.ovRoleRef = slots()[(size_t) ref].role.load();
        r.ovN = p.regions (rg, 3); for (int i = 0; i < r.ovN; ++i) r.ov[(size_t) i] = toRegion (rg[i]);
    }
    if (n >= 3)
    {
        Reading::OvPair best[3]; float sc[3] { 0, 0, 0 }; int nb = 0;
        for (int x = 0; x < n; ++x)
            for (int y = x + 1; y < n; ++y)
            {
                const int i = std::min (ids[x], ids[y]), j = std::max (ids[x], ids[y]);
                unm_ov::Region one;
                if (pairs[(size_t) (i * kSlots + j)].regions (&one, 1) < 1) continue;
                Reading::OvPair o; o.slotX = i; o.slotY = j; o.roleX = slots()[(size_t) i].role.load(); o.roleY = slots()[(size_t) j].role.load();
                o.genX = slots()[(size_t) i].gen.load(); o.genY = slots()[(size_t) j].gen.load(); o.reg = toRegion (one);
                int at = nb < 3 ? nb : 3;   // insert sorted by score
                for (int q = 0; q < std::min (nb, 3); ++q) if (one.score > sc[q]) { at = q; break; }
                if (at >= 3) continue;
                for (int q = 2; q > at; --q) { best[q] = best[q - 1]; sc[q] = sc[q - 1]; }
                best[at] = o; sc[at] = one.score; nb = std::min (3, nb + 1);
            }
        r.nTop = nb; for (int i = 0; i < nb; ++i) r.top[(size_t) i] = best[i];
    }
}

// ---- remote control -------------------------------------------------------------------------------------------------------------------------
namespace
{
juce::String eqId (int band, int kind) { return kind == 0 ? pid::freq (band) : kind == 1 ? pid::gain (band) : pid::q (band); }
UnmaskingProcessor* targetOf (int slot, uint32_t gen)   // call with registryLock() held
{
    if (slot < 0 || slot >= unm_shared::kSlots) return nullptr;
    auto& s = unm_shared::slots()[(size_t) slot];
    if (! s.used.load() || s.gen.load() != gen || s.proc == nullptr || ! s.proc->isMyMix()) return nullptr;
    return s.proc;
}
}

bool UnmaskingProcessor::remoteRead (int slot, uint32_t gen, EqValues& out)
{
    const juce::ScopedLock sl (unm_shared::registryLock());
    auto* p = targetOf (slot, gen); if (p == nullptr) return false;
    for (int b = 0; b < 4; ++b)
    {
        out.f[(size_t) b] = p->apvts.getRawParameterValue (pid::freq (b))->load();
        out.g[(size_t) b] = p->apvts.getRawParameterValue (pid::gain (b))->load();
        out.q[(size_t) b] = p->apvts.getRawParameterValue (pid::q (b))->load();
    }
    return true;
}

bool UnmaskingProcessor::remoteGesture (int slot, uint32_t gen, int band, int kind, bool begin)
{
    const juce::ScopedLock sl (unm_shared::registryLock());
    auto* p = targetOf (slot, gen); if (p == nullptr || band < 0 || band > 3 || kind < 0 || kind > 2) return false;
    if (auto* pr = p->apvts.getParameter (eqId (band, kind))) { if (begin) pr->beginChangeGesture(); else pr->endChangeGesture(); return true; }
    return false;
}

bool UnmaskingProcessor::remoteSet (int slot, uint32_t gen, int band, int kind, float plain)
{
    const juce::ScopedLock sl (unm_shared::registryLock());
    auto* p = targetOf (slot, gen); if (p == nullptr || band < 0 || band > 3 || kind < 0 || kind > 2) return false;
    if (auto* pr = p->apvts.getParameter (eqId (band, kind))) { pr->setValueNotifyingHost (pr->convertTo0to1 (plain)); return true; }
    return false;
}

bool UnmaskingProcessor::applyAdvice (int slot, uint32_t gen, double centreHz, float gainDb)
{
    EqValues v;
    if (! remoteRead (slot, gen, v)) return false;
    // the Peak band (2 or 3 on screen: index 1 or 2) whose centre is nearest to the overlap
    int band = 1;
    if (std::abs (std::log2 (v.f[2] / centreHz)) < std::abs (std::log2 (v.f[1] / centreHz))) band = 2;
    undo = { true, slot, gen, band, v.f[(size_t) band], v.g[(size_t) band], v.q[(size_t) band],
             "#" + juce::String (slot + 1) + " PEAK " + juce::String (band) };
    const float vals[3] { (float) juce::jlimit (20.0, 20000.0, centreHz), juce::jlimit (-18.0f, 18.0f, gainDb), (float) kDefQ[band] };
    bool ok = true;
    for (int k = 0; k < 3; ++k) { ok = remoteGesture (slot, gen, band, k, true) && ok; ok = remoteSet (slot, gen, band, k, vals[k]) && ok; ok = remoteGesture (slot, gen, band, k, false) && ok; }
    if (! ok) undo.valid = false;
    return ok;
}

bool UnmaskingProcessor::undoApply()
{
    if (! undo.valid) return false;
    const float vals[3] { undo.f, undo.g, undo.q };
    bool ok = true;
    for (int k = 0; k < 3; ++k) { ok = remoteGesture (undo.slot, undo.gen, undo.band, k, true) && ok; ok = remoteSet (undo.slot, undo.gen, undo.band, k, vals[k]) && ok; ok = remoteGesture (undo.slot, undo.gen, undo.band, k, false) && ok; }
    undo.valid = false;
    return ok;
}
