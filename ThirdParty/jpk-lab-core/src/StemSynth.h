#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include "MeterDSP.h"

// =============================================================================
//  Internal 4-Stem Musical Loop Generator (5 Style & Timbre Variations)
//    0: Pop Groove   ( 96 BPM) — Studio punch kick, warm synth bass, crisp snare+8th shaker, formant vocal lead
//    1: Dance/K-Pop  (116 BPM) — Tight club kick, octave-pumping saw/sub bass, snappy clap+16th hats, bright synth lead
//    2: R&B/Neo-Soul ( 84 BPM) — Deep 808 sub kick, round fingered bass, rimshot+brushed snare, warm Rhodes/pad lead
//    3: Rock/Indie   (124 BPM) — Acoustic-style kick, picked overdrive bass, crackly live snare+hats, organ/guitar lead
//    4: Hip-Hop/Trap ( 92 BPM) — Long-tail 808 kick, dark sparse sub bass, sharp trap snare+hat rolls, bell/pluck lead
//
//  All 5 variations are pre-rendered in prepare() so switching is lock-free and
//  every stem is calibrated to -16.0 LUFS at 0.0 dB gain.
// =============================================================================
class StemSynth
{
public:
    static constexpr int kNumVariations = 5;

    static const char* variationName (int idx, bool ja)
    {
        static const char* namesJa[kNumVariations] = {
            "1. Pop Groove (96 BPM)",
            "2. Dance / K-Pop (116 BPM)",
            "3. R&B / Neo-Soul (84 BPM)",
            "4. Rock / Indie (124 BPM)",
            "5. Hip-Hop / Trap (92 BPM)"
        };
        static const char* namesEn[kNumVariations] = {
            "1. Pop Groove (96 BPM)",
            "2. Dance / K-Pop (116 BPM)",
            "3. R&B / Neo-Soul (84 BPM)",
            "4. Rock / Indie (124 BPM)",
            "5. Hip-Hop / Trap (92 BPM)"
        };
        const int i = juce::jlimit (0, kNumVariations - 1, idx);
        return ja ? namesJa[i] : namesEn[i];
    }

    static const char* variationShort (int idx)
    {
        static const char* s[kNumVariations] = { "Pop 96", "Dance 116", "R&B 84", "Rock 124", "Trap 92" };
        return s[juce::jlimit (0, kNumVariations - 1, idx)];
    }

    void prepare (double sampleRate)
    {
        fs = std::max (8000.0, sampleRate);
        pos = 0;

        const double targetE = std::pow (10.0, (-16.0 + 0.691) / 10.0);

        for (int v = 0; v < kNumVariations; ++v)
        {
            const double beatS = 60.0 / kBpms[v];
            const int len = std::max (1024, (int) std::round (fs * beatS * 8.0)); // 2 bars of 4/4 (3.87 - 5.71 s)
            loopLens[(size_t) v] = len;

            for (int s = 0; s < 4; ++s)
            {
                bank[(size_t) v][(size_t) s].setSize (2, len);
                bank[(size_t) v][(size_t) s].clear();
            }

            renderVariation (v, beatS, len);

            // Calibrate each stem's loop K-weighted loudness to -16.0 LUFS
            for (int s = 0; s < 4; ++s)
            {
                auto& buf = bank[(size_t) v][(size_t) s];
                meter::KWeighting kwL, kwR;
                kwL.prepare (fs); kwR.prepare (fs);
                auto* dL = buf.getWritePointer (0);
                auto* dR = buf.getWritePointer (1);
                const int warm = std::min (len, (int) (fs * 0.4));
                for (int i = len - warm; i < len; ++i)
                {
                    (void) kwL.process (dL[i]);
                    (void) kwR.process (dR[i]);
                }
                double sumE = 0.0;
                for (int i = 0; i < len; ++i)
                {
                    const double yl = kwL.process (dL[i]);
                    const double yr = kwR.process (dR[i]);
                    sumE += yl * yl + yr * yr;
                }
                const double meanE = sumE / (double) len;
                if (meanE > 1e-12)
                {
                    const float g = (float) std::sqrt (targetE / meanE);
                    buf.applyGain (g);
                }
            }
        }
    }

    // Timing of the built-in loops (additive getters for products that need the beat positions, e.g. MSN040 Dynamics).
    static constexpr double kBpms[kNumVariations] = { 96.0, 116.0, 84.0, 124.0, 92.0 };
    /** Kick positions in beats within the 2-bar loop (8 beats × … ; −1 = unused slot). Same table the kick stem is rendered from. */
    static constexpr double kKickBeats[kNumVariations][8] = {
        { 0.0, 1.0, 2.0, 2.75, 3.0, 4.0, 5.0, 6.5 },         // 0: Pop 96
        { 0.0, 1.0, 2.0, 3.0,  4.0, 5.0, 6.0, 7.0 },         // 1: Dance 4-on-floor
        { 0.0, 1.5, 2.0, 3.75, 4.0, 5.5, 6.0, 7.5 },         // 2: R&B pocket
        { 0.0, 1.5, 2.0, 2.5,  4.0, 5.5, 6.0, 7.25 },        // 3: Rock syncopated
        { 0.0, 1.75, 2.5, 4.0, 5.25, 6.0, 7.5, -1.0 }        // 4: Trap 808
    };
    int loopLength (int v) const { return loopLens[(size_t) juce::jlimit (0, kNumVariations - 1, v)]; }
    int loopLength() const { return loopLens[(size_t) curVar]; }
    int currentVariation() const { return curVar; }
    /** Position inside the loop of the next sample that getSampleFrame (0, …) returns. */
    long long position() const { return pos; }
    double sampleRate() const { return fs; }

    void resetPosition() { pos = 0; }
    void setVariation (int v) { curVar = juce::jlimit (0, kNumVariations - 1, v); }

    inline void getSampleFrame (int sampleOffset, float outL[4], float outR[4]) const
    {
        const int v = curVar;
        const int len = loopLens[(size_t) v];
        const int idx = (int) ((pos + sampleOffset) % len);
        for (int s = 0; s < 4; ++s)
        {
            outL[s] = bank[(size_t) v][(size_t) s].getSample (0, idx);
            outR[s] = bank[(size_t) v][(size_t) s].getSample (1, idx);
        }
    }

    void advance (int numSamples)
    {
        const int len = loopLens[(size_t) curVar];
        pos = (pos + numSamples) % len;
    }

private:
    void addStereo (int v, int stemIdx, int start, int i, int len, float l, float r)
    {
        const int idx = (start + i) % len;
        if (idx >= 0)
        {
            bank[(size_t) v][(size_t) stemIdx].addSample (0, idx, l);
            bank[(size_t) v][(size_t) stemIdx].addSample (1, idx, r);
        }
    }

    void renderVariation (int v, double beatS, int len)
    {
        renderKick (v, beatS, len);
        renderBass (v, beatS, len);
        renderSnare (v, beatS, len);
        renderLead (v, beatS, len);
    }

    void renderKick (int v, double beatS, int len)
    {
        const double fBase[kNumVariations]  = { 50.0, 54.0, 44.0, 58.0, 42.0 };
        const double fSweep[kNumVariations] = { 110.0, 130.0, 85.0, 95.0, 90.0 };
        const double decay[kNumVariations]  = { 0.14, 0.11, 0.22, 0.09, 0.28 };
        const double clickLvl[kNumVariations] = { 0.25, 0.35, 0.12, 0.42, 0.18 };

        const int dur = (int) (0.45 * fs);
        for (double b : kKickBeats[v])
        {
            if (b < 0.0) continue;
            const int s0 = (int) std::round (b * beatS * fs);
            double ph = 0.0;
            for (int i = 0; i < dur; ++i)
            {
                const double t = i / fs;
                const double f = fBase[v] + fSweep[v] * std::exp (-t / 0.022);
                ph += 2.0 * meter::kPi * f / fs;
                const double click = clickLvl[v] * std::sin (2.0 * meter::kPi * 2200.0 * t) * std::exp (-t / 0.003);
                const double env = std::min (1.0, t / 0.0012) * std::exp (-t / decay[v]);
                const float val = (float) (std::tanh (1.25 * (0.90 * std::sin (ph) + click)) * env);
                addStereo (v, 0, s0, i, len, val, val);
            }
        }
    }

    void renderBass (int v, double beatS, int len)
    {
        static const double roots[2] = { 55.0, 43.6535 }; // Am -> F (2 bars)
        static const double trapRoots[2] = { 48.9994, 43.6535 }; // Gm -> F

        for (int bar = 0; bar < 2; ++bar)
        {
            const double f0 = (v == 4 ? trapRoots[bar] : roots[bar]);
            const int steps = (v == 1) ? 8 : 4; // Dance uses driving 8th-note octave bass
            for (int st = 0; st < steps; ++st)
            {
                const double stepBeat = (v == 1) ? (st * 0.5) : (st == 1 ? 1.5 : (st == 2 ? 2.0 : (st == 3 ? 3.0 : 0.0)));
                const double stepDurB = (v == 1) ? 0.44 : (st == 0 ? 1.42 : (st == 1 ? 0.48 : 0.94));
                const double mult = (v == 1 && (st % 2 == 1)) ? 2.0 : ((st == 3 && v != 4) ? 1.5 : 1.0);
                const int s0 = (int) std::round ((bar * 4.0 + stepBeat) * beatS * fs);
                const int dur = (int) std::round (stepDurB * beatS * fs);
                const double f = f0 * mult;
                double ph = 0.0;
                for (int i = 0; i < dur; ++i)
                {
                    const double t = i / fs;
                    const double att = std::min (1.0, t / (v == 2 ? 0.015 : 0.006));
                    const double rel = std::min (1.0, (dur - i) / (0.015 * fs));
                    ph += 2.0 * meter::kPi * f / fs;
                    double sig = 0.0;
                    if (v == 3) // Rock picked overdrive bass (more 2nd/3rd harmonics)
                        sig = std::tanh (1.9 * (0.65 * std::sin (ph) + 0.40 * std::sin (2.0 * ph) + 0.22 * std::sin (3.0 * ph)));
                    else if (v == 2 || v == 4) // Deep R&B / Trap sub-warm bass
                        sig = std::tanh (1.1 * (0.88 * std::sin (ph) + 0.16 * std::sin (2.0 * ph)));
                    else // Pop / Dance punchy synth bass
                        sig = std::tanh (1.4 * (0.75 * std::sin (ph) + 0.30 * std::sin (2.0 * ph) + 0.12 * std::sin (3.0 * ph)));
                    const float val = (float) (0.55 * att * rel * sig);
                    addStereo (v, 1, s0, i, len, val, val);
                }
            }
        }
    }

    void renderSnare (int v, double beatS, int len)
    {
        juce::Random rnd (404 + v * 37);
        const double lpA = 1.0 - std::exp (-2.0 * meter::kPi * (v == 3 ? 5800.0 : 5000.0) / fs);
        const double hpA = 1.0 - std::exp (-2.0 * meter::kPi * 620.0 / fs);

        for (int bar = 0; bar < 2; ++bar)
        {
            // Hats / Shaker groove (16ths for Trap/Dance, 8ths for Pop/R&B/Rock)
            const int div = (v == 1 || v == 4) ? 16 : 8;
            for (int e = 0; e < div; ++e)
            {
                const int s0 = (int) std::round ((bar * 4.0 + e * (4.0 / div)) * beatS * fs);
                const int dur = (int) ((v == 4 ? 0.10 : 0.20) * fs);
                const double acc = (e % 2 == 0) ? 0.22 : 0.13;
                double low = 0.0, top = 0.0;
                for (int i = 0; i < dur; ++i)
                {
                    const double t = i / fs;
                    const double nz = rnd.nextDouble() * 2.0 - 1.0;
                    low += hpA * (nz - low);
                    top += lpA * ((nz - low) - top);
                    const double env = std::min (1.0, t / 0.002) * std::exp (-t / (v == 4 ? 0.032 : 0.080));
                    const float val = (float) (acc * top * env);
                    addStereo (v, 2, s0, i, len, val * 0.94f, val * 1.06f);
                }
            }

            // Backbeat Snare / Clap / Rim on beats 2 & 4
            for (double beat : { 1.0, 3.0 })
            {
                const int s0 = (int) std::round ((bar * 4.0 + beat) * beatS * fs);
                const int dur = (int) (0.40 * fs);
                double low = 0.0, band = 0.0;
                for (int i = 0; i < dur; ++i)
                {
                    const double t = i / fs;
                    const double nz = rnd.nextDouble() * 2.0 - 1.0;
                    low  += hpA * (nz - low);
                    band += lpA * ((nz - low) - band);
                    const double bodyFreq = (v == 2) ? 310.0 : (v == 4 ? 225.0 : 192.0); // Rimshot vs Trap vs Studio snare
                    const double bodyDec  = (v == 2) ? 0.025 : 0.072;
                    const double wireDec  = (v == 1) ? 0.085 : (v == 3 ? 0.14 : 0.10);
                    const double wires = band * (0.75 * std::exp (-t / wireDec) + 0.25 * std::exp (-t / 0.22));
                    const double body  = 0.68 * std::sin (2.0 * meter::kPi * (bodyFreq + 45.0 * std::exp (-t / 0.012)) * t) * std::exp (-t / bodyDec);
                    const double env   = std::min (1.0, t / 0.001);
                    const float l = (float) (0.55 * env * std::tanh (1.6 * (body + wires * 0.96)));
                    const float r = (float) (0.55 * env * std::tanh (1.6 * (body + wires * 1.04)));
                    addStereo (v, 2, s0, i, len, l, r);
                }
            }
        }
    }

    void renderLead (int v, double beatS, int len)
    {
        static const double melodies[kNumVariations][8] = {
            { 440.0, 493.88, 523.25, 493.88, 349.23, 392.00, 440.00, 523.25 }, // 0: Pop
            { 523.25, 587.33, 659.25, 523.25, 440.00, 523.25, 587.33, 493.88 }, // 1: Dance / K-Pop
            { 392.00, 440.00, 493.88, 440.00, 349.23, 392.00, 440.00, 329.63 }, // 2: R&B
            { 440.00, 440.00, 523.25, 587.33, 349.23, 392.00, 440.00, 392.00 }, // 3: Rock / Indie
            { 392.00, 466.16, 587.33, 466.16, 349.23, 440.00, 523.25, 440.00 }  // 4: Trap
        };

        meter::Biquad form1L, form1R, form2L, form2R;
        auto setupBand = [&] (meter::Biquad& b, double f0, double q)
        {
            const double w0 = 2.0 * meter::kPi * f0 / fs;
            const double alpha = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b.b0 = alpha / a0; b.b1 = 0.0; b.b2 = -alpha / a0;
            b.a1 = (-2.0 * std::cos (w0)) / a0; b.a2 = (1.0 - alpha) / a0;
            b.reset();
        };
        const double f1 = (v == 2) ? 620.0 : (v == 3 ? 1150.0 : 780.0);
        const double f2 = (v == 1) ? 2450.0 : (v == 4 ? 1950.0 : 2150.0);
        setupBand (form1L, f1, 2.2); setupBand (form1R, f1 + 10.0, 2.2);
        setupBand (form2L, f2, 2.6); setupBand (form2R, f2 - 20.0, 2.6);

        double phL = 0.0, phR = 0.0;
        for (int step = 0; step < 8; ++step)
        {
            const int s0 = (int) std::round (step * beatS * fs);
            const int dur = (int) std::round ((v == 4 ? 0.72 : 0.94) * beatS * fs);
            const double baseF = melodies[v][step];
            for (int i = 0; i < dur; ++i)
            {
                const double t = i / fs;
                const double vib = 1.0 + 0.004 * std::sin (2.0 * meter::kPi * 5.2 * t) * std::min (1.0, t / 0.14);
                const double f = baseF * vib;
                phL += 2.0 * meter::kPi * f * 0.999 / fs;
                phR += 2.0 * meter::kPi * f * 1.001 / fs;
                double rawL = 0.0, rawR = 0.0;
                const int maxH = (v == 2) ? 4 : (v == 3 ? 9 : 7);
                for (int h = 1; h <= maxH; ++h)
                {
                    const double amp = (v == 3 && h % 2 == 1) ? (1.3 / h) : (1.0 / h);
                    rawL += amp * std::sin (h * phL);
                    rawR += amp * std::sin (h * phR);
                }
                const double vL = 0.45 * rawL + 1.15 * form1L.process (rawL) + 0.55 * form2L.process (rawL);
                const double vR = 0.45 * rawR + 1.15 * form1R.process (rawR) + 0.55 * form2R.process (rawR);
                const double decayEnv = (v == 4) ? std::exp (-t / 0.24) : (0.85 + 0.15 * std::exp (-t / 0.25));
                const double env = std::min (1.0, t / 0.020) * std::min (1.0, (dur - i) / (0.035 * fs)) * decayEnv;
                addStereo (v, 3, s0, i, len, (float) (0.35 * env * vL), (float) (0.35 * env * vR));
            }
        }
    }

    double fs = 48000.0;
    int curVar = 0;
    long long pos = 0;
    std::array<int, kNumVariations> loopLens { 480000, 480000, 480000, 480000, 480000 };
    std::array<std::array<juce::AudioBuffer<float>, 4>, kNumVariations> bank;
};
