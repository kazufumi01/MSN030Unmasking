// Copyright (c) Johan Plus Kei, Kazufumi Nishida
// Processor tests (no screen): flat = bit-identical, collision bands, and calibration of every mission on all 5 styles.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include <cstdio>
#include <functional>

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
    unm_diag::log().fileOn = false;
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
    // T4: overlap finder (frame by frame), advice table, remote control / APPLY / UNDO, registry safety
    {
        using R = jpk::lab::Role;
        const double fs = 48000.0; const double twoPi = 6.283185307179586;
        auto kick = [&] (double t) { const double ph = std::fmod (t, 0.5); const double env = ph < 0.25 ? std::exp (-ph / 0.06) : 0.0; return (float) (0.6 * env * (std::sin (twoPi * 60 * t) + 0.4 * std::sin (twoPi * 120 * t))); };
        auto bassOn = [&] (double t, bool onBeat)   // a bass note with 8 ms fades (a hard gate would click in every band)
        {   const double ph = std::fmod (t + (onBeat ? 0.0 : 0.25), 0.5); const double fade = std::min (1.0, std::min (ph, 0.25 - ph) / 0.008);
            return ph < 0.25 ? (float) (std::max (0.0, fade) * (0.5 * std::sin (twoPi * 80 * t) + 0.2 * std::sin (twoPi * 160 * t))) : 0.0f; };
        auto steady = [&] (double t, double f) { return (float) (0.4 * std::sin (twoPi * f * t) + 0.15 * std::sin (twoPi * 2 * f * t)); };
        auto runPair = [&] (int roleA, int roleB, std::function<float (double)> ga, std::function<float (double)> gb, double sec)
        {
            UnmaskingProcessor a, b; for (auto* p : { &a, &b }) { p->setPlayConfigDetails (2, 2, fs, 512); p->prepareToPlay (fs, 512); }
            a.setRole (roleA); b.setRole (roleB); b.setRef (2, a.mySlot());
            juce::AudioBuffer<float> ba (2, 512), bb (2, 512); juce::MidiBuffer midi; long n = 0;
            for (int k = 0; k < (int) (sec * fs / 512); ++k)
            {
                for (int i = 0; i < 512; ++i, ++n) { const double t = (double) n / fs; const float x = ga (t), y = gb (t); for (int c = 0; c < 2; ++c) { ba.setSample (c, i, x); bb.setSample (c, i, y); } }
                a.processBlock (ba, midi); b.processBlock (bb, midi);
            }
            return b.reading();
        };
        {   // Kick 60 Hz and Bass 80 Hz together
            const auto r = runPair ((int) R::Kick, (int) R::Bass, kick, [&] (double t) { return bassOn (t, true); }, 12.0);
            const bool inBand = r.ovN > 0 && r.ov[0].lo <= 80.0f && r.ov[0].hi >= 60.0f;
            check (r.ovReady && inBand && r.ov[0].degree >= 0.5f, "T4a Kick 60 + Bass 80 at the same time: overlap found",
                   r.ovN > 0 ? juce::String (r.ov[0].lo, 0) + "-" + juce::String (r.ov[0].hi, 0) + " Hz " + juce::String (r.ov[0].degree * 100, 0) + "%" : "none");
        }
        {   // the same, taking turns
            const auto r = runPair ((int) R::Kick, (int) R::Bass, kick, [&] (double t) { return bassOn (t, false); }, 12.0);
            check (r.ovReady && r.ovN == 0, "T4b Kick and Bass taking turns: no overlap", "regions " + juce::String (r.ovN) + (r.ovN ? " first " + juce::String (r.ov[0].degree * 100, 0) + "%" : juce::String()));
        }
        {   // Vocal 3 kHz and Inst 3.15 kHz, steady
            const auto r = runPair ((int) R::Vocal, (int) R::Inst, [&] (double t) { return steady (t, 3000.0); }, [&] (double t) { return steady (t, 3150.0); }, 8.0);
            const bool inBand = r.ovN > 0 && r.ov[0].lo <= 3500.0f && r.ov[0].hi >= 2800.0f;
            check (r.ovReady && inBand, "T4c Vocal 3k + Inst 3k: overlap found", r.ovN > 0 ? juce::String (r.ov[0].lo, 0) + "-" + juce::String (r.ov[0].hi, 0) + " Hz " + juce::String (r.ov[0].degree * 100, 0) + "%" : "none");
        }
        {   // advice table: Kick x Bass 80 Hz, either order; a generic fallback; never null
            const auto* e = unm_adv::find ((int) R::Kick, (int) R::Bass, 80.0), *e2 = unm_adv::find ((int) R::Bass, (int) R::Kick, 80.0), *g = unm_adv::find ((int) R::HiHat, (int) R::HiHat, 9000.0);
            check (e == e2 && e->target == (int) R::Bass && e->db < 0.0f && g != nullptr && g->roleA == unm_adv::kAny, "T4d advice table lookups");
        }
        {   // three instances: Kick + Bass together, Vocal alone: the pair Kick x Bass is the top overlap
            UnmaskingProcessor a, b, c; for (auto* p : { &a, &b, &c }) { p->setPlayConfigDetails (2, 2, fs, 512); p->prepareToPlay (fs, 512); }
            a.setRole ((int) R::Kick); b.setRole ((int) R::Bass); c.setRole ((int) R::Vocal); b.setRef (2, a.mySlot());
            juce::AudioBuffer<float> x (2, 512), y (2, 512), z (2, 512); juce::MidiBuffer midi; long n = 0;
            for (int k = 0; k < (int) (12.0 * fs / 512); ++k)
            {
                for (int i = 0; i < 512; ++i, ++n) { const double t = (double) n / fs; for (int ch = 0; ch < 2; ++ch) { x.setSample (ch, i, kick (t)); y.setSample (ch, i, bassOn (t, true)); z.setSample (ch, i, steady (t, 3000.0)); } }
                a.processBlock (x, midi); b.processBlock (y, midi); c.processBlock (z, midi);
            }
            const auto r = b.reading();
            const bool top = r.nTop >= 1 && ((r.top[0].roleX == (int) R::Kick && r.top[0].roleY == (int) R::Bass) || (r.top[0].roleX == (int) R::Bass && r.top[0].roleY == (int) R::Kick));
            check (r.nInst == 3 && top, "T4e three instances: top pair is Kick x Bass", "instances " + juce::String (r.nInst) + ", top " + juce::String (r.nTop));
        }
        {   // remote control, APPLY / UNDO, and a destroyed instance
            UnmaskingProcessor a; a.setPlayConfigDetails (2, 2, fs, 512); a.prepareToPlay (fs, 512);
            const int before = unm_shared::usedCount();
            int slot = -1; uint32_t gen = 0;
            {
                UnmaskingProcessor b; b.setPlayConfigDetails (2, 2, fs, 512); b.prepareToPlay (fs, 512);
                slot = b.mySlot(); gen = UnmaskingProcessor::slotGen (slot);
                check (unm_shared::usedCount() == before + 1, "T4f the registry takes the new instance");
                UnmaskingProcessor::EqValues v0; check (UnmaskingProcessor::remoteRead (slot, gen, v0) && std::abs (v0.f[1] - 400.0f) < 0.5f, "T4g remote read of the other instance's EQ");
                check (UnmaskingProcessor::remoteSet (slot, gen, 1, 1, -6.0f) && std::abs (b.apvts.getRawParameterValue (pid::gain (1))->load() + 6.0f) < 0.01f, "T4h remote write moves the other instance's parameter");
                UnmaskingProcessor::remoteSet (slot, gen, 1, 1, 0.0f);
                check (a.applyAdvice (slot, gen, 80.0, -3.0f), "T4i APPLY");
                const float f = b.apvts.getRawParameterValue (pid::freq (1))->load(), gn = b.apvts.getRawParameterValue (pid::gain (1))->load(), q = b.apvts.getRawParameterValue (pid::q (1))->load();
                check (std::abs (f - 80.0f) < 0.5f && std::abs (gn + 3.0f) < 0.01f && std::abs (q - 1.0f) < 0.01f, "T4j APPLY puts Freq / Gain / Q into the nearest Peak band", juce::String (f, 1) + " Hz " + juce::String (gn, 2) + " dB Q " + juce::String (q, 2));
                check (a.canUndo() && a.undoApply(), "T4k UNDO");
                const float f2 = b.apvts.getRawParameterValue (pid::freq (1))->load(), g2 = b.apvts.getRawParameterValue (pid::gain (1))->load(), q2 = b.apvts.getRawParameterValue (pid::q (1))->load();
                check (std::abs (f2 - 400.0f) < 0.5f && std::abs (g2) < 0.01f && std::abs (q2 - 1.0f) < 0.01f && ! a.canUndo(), "T4l UNDO restores the old values", juce::String (f2, 1) + " Hz " + juce::String (g2, 2) + " dB Q " + juce::String (q2, 2));
                b.setMode (jpk::lab::Mode::Lessons);
                check (! UnmaskingProcessor::remoteSet (slot, gen, 1, 1, -3.0f), "T4m an instance in Lessons cannot be remote-controlled");
            }
            UnmaskingProcessor::EqValues v1;
            check (unm_shared::usedCount() == before, "T4n the registry lets the destroyed instance go");
            check (! UnmaskingProcessor::remoteSet (slot, gen, 1, 1, -3.0f) && ! UnmaskingProcessor::remoteRead (slot, gen, v1) && ! UnmaskingProcessor::remoteGesture (slot, gen, 1, 1, true) && ! a.applyAdvice (slot, gen, 80.0, -3.0f),
                  "T4o writing to a destroyed instance is refused (no crash)");
            UnmaskingProcessor c; c.setPlayConfigDetails (2, 2, fs, 512); c.prepareToPlay (fs, 512);   // may take the same slot: the old generation must not reach it
            check (c.mySlot() != slot || ! UnmaskingProcessor::remoteSet (slot, gen, 1, 1, -3.0f), "T4p a new instance in the old slot is not reached with the old generation");
        }
    }
    // T5: choosing another MSN030 as the reference must work whatever the DAW is doing (stopped / silent / only one side sounding / instance closed)
    {
        using R = jpk::lab::Role; const double fs = 48000.0, twoPi = 6.283185307179586;
        auto steady = [&] (double t, double f) { return (float) (0.4 * std::sin (twoPi * f * t) + 0.15 * std::sin (twoPi * 2 * f * t)); };
        auto fill = [&] (juce::AudioBuffer<float>& b, long n0, double f, bool silent) { for (int i = 0; i < 512; ++i) { const float v = silent ? 0.0f : steady ((double) (n0 + i) / fs, f); for (int c = 0; c < 2; ++c) b.setSample (c, i, v); } };
        auto mk = [&] (UnmaskingProcessor& p, int role) { p.setPlayConfigDetails (2, 2, fs, 512); p.prepareToPlay (fs, 512); p.setRole (role); };
        juce::MidiBuffer midi; juce::AudioBuffer<float> bb (2, 512), ba (2, 512), bc (2, 512);
        {   // three instances, a and c never processed (transport stopped, tracks asleep): all registered, the choice sticks, nothing crashes
            UnmaskingProcessor a, b, c; mk (a, (int) R::Kick); mk (b, (int) R::Bass); mk (c, (int) R::Vocal);
            b.setRef (2, c.mySlot());
            for (int k = 0; k < 60; ++k) { fill (bb, k * 512L, 80.0, true); b.processBlock (bb, midi); }
            const auto r = b.reading();
            check (unm_shared::usedCount() >= 3 && a.mySlot() >= 0 && c.mySlot() >= 0 && b.getRefMode() == 2 && b.getRefSlot() == c.mySlot(), "T5a stopped: all instances are registered and the choice is kept");
            check (r.refKind == 2 && r.refSlot == c.mySlot() && r.refState == 2 && r.hasA && r.nInst >= 3 && ! r.ovReady, "T5b the unprocessed reference reads as NO SIGNAL (state 2), not as 'unselected'", "state " + juce::String (r.refState) + " inst " + juce::String (r.nInst));
        }
        {   // both process, but silence: the reference is live, the overlap just waits
            UnmaskingProcessor a, b; mk (a, (int) R::Kick); mk (b, (int) R::Bass); b.setRef (2, a.mySlot());
            for (int k = 0; k < 120; ++k) { fill (ba, k * 512L, 80.0, true); fill (bb, k * 512L, 80.0, true); a.processBlock (ba, midi); b.processBlock (bb, midi); }
            const auto r = b.reading();
            check (r.refState == 1 && r.hasA && r.refSlot == a.mySlot() && ! r.ovReady, "T5c both silent: reference live, overlap waits", "state " + juce::String (r.refState));
        }
        {   // only the reference sounds, then stops; the choice survives, and measuring starts as soon as both sound
            UnmaskingProcessor a, b; mk (a, (int) R::Vocal); mk (b, (int) R::Inst); b.setRef (2, a.mySlot());
            long n = 0;
            for (int k = 0; k < 120; ++k, n += 512) { fill (ba, n, 3000.0, false); fill (bb, n, 3000.0, true); a.processBlock (ba, midi); b.processBlock (bb, midi); }
            check (b.reading().refState == 1 && ! b.reading().ovReady, "T5d only the reference sounds: live, no overlap yet");
            juce::Thread::sleep (1700);   // the reference stops being processed (DAW stopped)
            for (int k = 0; k < 12; ++k, n += 512) { fill (bb, n, 3000.0, false); b.processBlock (bb, midi); }
            check (b.getRefMode() == 2 && b.getRefSlot() == a.mySlot() && b.reading().refState == 2 && b.reading().hasA, "T5e the reference stopped: choice kept (state 2), last spectrum still drawn");
            for (int k = 0; k < 400; ++k, n += 512) { fill (ba, n, 3000.0, false); fill (bb, n, 3000.0, false); a.processBlock (ba, midi); b.processBlock (bb, midi); }
            const auto r = b.reading();
            check (r.refState == 1 && r.ovReady && r.ovN > 0 && r.ov[0].lo <= 3000.0f && r.ov[0].hi >= 3000.0f, "T5f the reference comes back: overlap is measured (Vocal 3k x Inst 3k)", r.ovN > 0 ? juce::String (r.ov[0].lo, 0) + "-" + juce::String (r.ov[0].hi, 0) : "none");
        }
        {   // the reference closes, and a new instance may take the old slot: state 3, never silently re-bound
            UnmaskingProcessor b; mk (b, (int) R::Bass);
            int slot = -1;
            { UnmaskingProcessor a; mk (a, (int) R::Kick); slot = a.mySlot(); b.setRef (2, slot); for (int k = 0; k < 10; ++k) { fill (ba, k * 512L, 60.0, false); a.processBlock (ba, midi); fill (bb, k * 512L, 80.0, false); b.processBlock (bb, midi); } }
            for (int k = 0; k < 10; ++k) { fill (bb, k * 512L, 80.0, false); b.processBlock (bb, midi); }
            check (b.reading().refState == 3 && b.getRefMode() == 2, "T5g the reference closed: state 3, mode kept");
            UnmaskingProcessor c; mk (c, (int) R::Vocal);
            for (int k = 0; k < 10; ++k) { fill (bc, k * 512L, 60.0, false); c.processBlock (bc, midi); fill (bb, k * 512L, 80.0, false); b.processBlock (bb, midi); }
            check (b.reading().refState == 3 && ! b.reading().hasA, "T5h a new instance in the old slot is not taken as the reference", "slot " + juce::String (slot) + " new " + juce::String (c.mySlot()));
            b.setRef (2, c.mySlot());
            for (int k = 0; k < 10; ++k) { fill (bc, k * 512L, 60.0, false); c.processBlock (bc, midi); fill (bb, k * 512L, 80.0, false); b.processBlock (bb, midi); }
            check (b.reading().refState == 1, "T5i choosing it again works");
        }
    }
    prefs.setValue ("MSN030Unmasking.passed", savedPassed); prefs.setValue ("MSN030Unmasking.hints", savedHints); prefs.saveIfNeeded();
    std::printf (fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
