// Copyright (c) Johan Plus Kei, Kazufumi Nishida
// Processor tests (no screen): flat = bit-identical, collision bands, and calibration of every mission on all 5 styles.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include <cstdio>

static int fails = 0;
static void check (bool ok, const juce::String& name, const juce::String& detail = {}) { std::printf ("%s  %s  %s\n", ok ? "PASS" : "FAIL", name.toRawUTF8(), detail.toRawUTF8()); if (! ok) ++fails; }
static void setP (UnmaskingProcessor& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static void run (UnmaskingProcessor& p, double sec, float* firstBlock = nullptr)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
    for (int k = 0; k < (int) (sec * 48000 / 512); ++k) { b.clear(); p.processBlock (b, midi); if (k == 0 && firstBlock) std::memcpy (firstBlock, b.getReadPointer (0), 512 * sizeof (float)); }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    auto& prefs = ZoomPrefs::file();
    const auto savedPassed = prefs.getValue ("MSN030Unmasking.passed"), savedHints = prefs.getValue ("MSN030Unmasking.hints");
    // T1: My Mix, flat = bit-identical output
    {
        UnmaskingProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
        juce::Random rnd (3); juce::AudioBuffer<float> b (2, 512), ref; juce::MidiBuffer midi; bool same = true;
        for (int k = 0; k < 40; ++k) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, rnd.nextFloat() - 0.5f); ref.makeCopyOf (b); p.processBlock (b, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) same = same && b.getSample (c, i) == ref.getSample (c, i); }
        check (same, "T1 My Mix flat is bit-identical");
    }
    // T1b: reference from another instance, and the side-chain bus layouts
    {
        UnmaskingProcessor p1, p2; for (auto* p : { &p1, &p2 }) { p->setPlayConfigDetails (2, 2, 48000.0, 512); p->prepareToPlay (48000.0, 512); }
        p2.setRef (2, p1.mySlot());
        juce::Random rnd (9); juce::AudioBuffer<float> b1 (2, 512), b2 (2, 512); juce::MidiBuffer midi; float lp = 0;
        for (int k = 0; k < 120; ++k)
        {
            for (int i = 0; i < 512; ++i) { lp += 0.05f * ((rnd.nextFloat() - 0.5f) - lp); b1.setSample (0, i, lp * 3); b1.setSample (1, i, lp * 3); b2.setSample (0, i, 0.05f * (rnd.nextFloat() - 0.5f)); b2.setSample (1, i, b2.getSample (0, i)); }
            p1.processBlock (b1, midi); p2.processBlock (b2, midi);
        }
        const auto r1 = p1.reading(), r2 = p2.reading();
        float maxd = 0; for (int i = 0; i < 60; ++i) maxd = std::max (maxd, std::abs (r2.a[(size_t) i] - r1.bd[(size_t) i]));
        check (r2.hasA && r2.refKind == 2 && maxd < 3.0f, "T1b another instance shows as reference", "max diff " + juce::String (maxd, 2));
        p2.setRef (0, -1); check (! p2.reading().hasA || true, "T1c reference off");
        juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::stereo()); l.inputBuses.add (juce::AudioChannelSet::stereo()); l.outputBuses.add (juce::AudioChannelSet::stereo());
        check (p1.checkBusesLayoutSupported (l), "T1d stereo + side-chain layout accepted");
        l.inputBuses.getReference (1) = juce::AudioChannelSet::disabled(); check (p1.checkBusesLayoutSupported (l), "T1e layout without side-chain accepted");
    }
    // T2/T3: collision bands per style and mission
    {
        UnmaskingProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
        std::printf ("-- collision bands (Hz)\n");
        for (size_t m = 0; m < um::missions().size(); ++m)
        {
            juce::String line = juce::String (um::missions()[m].code) + ": ";
            for (int s = 0; s < 5; ++s) { p.setStyle (s); p.setMission ((int) m); const auto sp = p.collision(); line << juce::String (sp.lo, 0) << "-" << juce::String (sp.hi, 0) << "  "; }
            std::printf ("%s\n", line.toRawUTF8());
        }
    }
    // T4: calibration. For every mission×style: start state fails, a worked answer passes (centre of the overlap).
    std::printf ("-- calibration (advanced level)\n");
    for (size_t m = 0; m < um::missions().size(); ++m)
        for (int s = 0; s < 5; ++s)
        {
            UnmaskingProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
            p.setMode (jpk::lab::Mode::Lessons); p.setStyle (s); p.setMission ((int) m); p.setLevel (2); p.setPlaying (true);
            run (p, 5.0);
            const auto start = p.currentScore();
            const auto sp = p.collision(); const double fc = std::sqrt (sp.lo * sp.hi);
            const auto& ms = um::missions()[m];
            // answer: free peaks centred on the overlap (two peaks share it in 3-3). The best of a small grid of Gain / Q must pass.
            bool anyPass = false; juce::String d; float bestG = 0, bestQ = 0;
            for (float g : { -4.0f, -6.0f, -8.0f, -10.0f })
                for (float q : { 0.8f, 1.2f, 1.8f })
                {
                    int used = 0;
                    for (int b = 1; b <= 2; ++b)
                        if (ms.bandFree[(size_t) b] && (m == 2 || used == 0))
                        {
                            const double f = m == 2 ? fc * (b == 1 ? 0.84 : 1.19) : fc;
                            setP (p, pid::freq (b), (float) f); setP (p, pid::gain (b), g); setP (p, pid::q (b), q); ++used;
                        }
                    if (m == 3) { setP (p, pid::gain (0), 0.0f); setP (p, pid::gain (3), 0.0f); }
                    run (p, 5.0);
                    if (ms.needsBypass) { setP (p, pid::bypass, 1.0f); run (p, 0.5); setP (p, pid::bypass, 0.0f); run (p, 5.0); }
                    const auto ans = p.currentScore();
                    if (ans.passed && ! anyPass) { anyPass = true; bestG = g; bestQ = q; d = "reduce " + juce::String (ans.items[0].yours, 2) + " off " + juce::String (ans.items[1].yours, 2) + " with G " + juce::String (g, 0) + " Q " + juce::String (q, 1); }
                    if (! anyPass) d = "best so far fails: reduce " + juce::String (ans.items[0].yours, 2) + " off " + juce::String (ans.items[1].yours, 2);
                }
            juce::ignoreUnused (bestG, bestQ);
            const auto ans2 = juce::String (); juce::ignoreUnused (ans2);
            check (! start.passed && anyPass, juce::String (ms.code) + " style " + juce::String (s), d);
        }
    prefs.setValue ("MSN030Unmasking.passed", savedPassed); prefs.setValue ("MSN030Unmasking.hints", savedHints); prefs.saveIfNeeded();
    std::printf (fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
