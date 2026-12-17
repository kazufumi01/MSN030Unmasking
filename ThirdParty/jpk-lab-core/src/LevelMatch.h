#pragma once
// jpk-lab-core — loudness-matched A/B.
// Measures the K-weighted loudness of a reference (A) and a candidate (B) over a slow window and
// returns the gain that brings B to the loudness of A, so "louder sounds better" can't bias a comparison.
#include "MeterDSP.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

namespace jpk
{
class LevelMatch
{
public:
    void prepare (double sampleRate, double windowSeconds = 3.0)
    {
        fs = sampleRate;
        coef = std::exp (-1.0 / (windowSeconds * fs));
        for (int c = 0; c < 2; ++c) { kwA[c].prepare (fs); kwB[c].prepare (fs); }
        reset();
    }

    void reset()
    {
        eA = eB = 0.0; gainDb = 0.0f; smoothedGain = 1.0f;
        for (int c = 0; c < 2; ++c) { kwA[c].reset(); kwB[c].reset(); }
        published.store (0.0f);
    }

    /** Audio thread: measure both signals (nCh ≤ 2). */
    void measure (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int nCh, int n)
    {
        nCh = juce::jlimit (1, 2, nCh);
        for (int i = 0; i < n; ++i)
        {
            double ea = 0.0, eb = 0.0;
            for (int c = 0; c < nCh; ++c)
            {
                const double ya = kwA[c].process (a.getSample (c, i)), yb = kwB[c].process (b.getSample (c, i));
                ea += ya * ya; eb += yb * yb;
            }
            if (ea > 1.0e-9) // ignore silence (≈ −90 LUFS)
            {
                eA = coef * eA + (1.0 - coef) * ea;
                eB = coef * eB + (1.0 - coef) * eb;
            }
        }
        if (eA > 1.0e-12 && eB > 1.0e-12)
            gainDb = (float) juce::jlimit (-18.0, 18.0, 10.0 * std::log10 (eA / eB));
        published.store (gainDb);
    }

    /** Audio thread: apply the matching gain to a buffer (smoothed, no zipper). */
    void apply (juce::AudioBuffer<float>& buf, int nCh, int n, bool enabled)
    {
        const float target = enabled ? juce::Decibels::decibelsToGain (gainDb) : 1.0f;
        const float step = (target - smoothedGain) / (float) std::max (1, n);
        for (int i = 0; i < n; ++i)
        {
            smoothedGain += step;
            for (int c = 0; c < nCh; ++c) buf.setSample (c, i, buf.getSample (c, i) * smoothedGain);
        }
        smoothedGain = target;
    }

    /** Message thread: the gain currently applied to B (dB). */
    float gainDbForUi() const { return published.load(); }

private:
    double fs = 48000.0, coef = 0.9999, eA = 0.0, eB = 0.0;
    float gainDb = 0.0f, smoothedGain = 1.0f;
    meter::KWeighting kwA[2], kwB[2];
    std::atomic<float> published { 0.0f };
};
} // namespace jpk
