#pragma once
// jpk-lab-core — dynamics measurements for the MSN040 Dynamics lessons and My Mix guide lamps.
// Copyright (c) Johan Plus Kei, Kazufumi Nishida
//   Measures the last `windowSec` seconds of a compressor: gain reduction (GR), level range, time spent compressing,
//   and — when the positions of the beats are known (built-in demo only) — how much of each hit gets through
//   and how far the GR has recovered before the next hit.
//   Definitions follow Dyn.h of CompAnatomyLab2 so both show the same numbers:
//     RANGE   = 95th − 10th percentile of 50 ms RMS blocks (blocks at or below −70 dBFS are left out)
//     active  = share of samples whose GR is above 0.5 dB
//   Everything is kept in 1 ms bins. No JUCE dependency; push() and result() are allocation-free (call prepare() first).
//   Not thread-safe: one thread pushes and reads; hand the Result to other threads yourself.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace jpk::dyn
{
class DynMeter
{
public:
    struct Result
    {
        bool valid = false;        // false until 0.2 s of signal has been seen
        float grPk = 0;            // dB. 95th percentile of the 10 ms GR peaks (frames above −70 dBFS RMS)
        float grAvg = 0;           // dB. mean GR over the window
        float activePct = 0;       // 0..100. share of the window with GR above 0.5 dB
        float rangeIn = 0, rangeOut = 0;   // dB
        float rangeShrink() const { return rangeIn - rangeOut; }
    };

    struct OnsetResult
    {
        bool valid = false;        // false when fewer than 2 hits with GR ≥ 0.5 dB are in the window
        float headThrough = 0;     // GR 5 ms after the hit ÷ the hit's largest GR (small = the head passes)
        float recoveryDb = 0;      // GR at 85 % of the way to the next hit, dB (small = recovered)
        int hits = 0;
    };

    void prepare (double sampleRate, double windowSec = 6.0)
    {
        fs = sampleRate;
        winBins = std::max (300, (int) std::lround (windowSec * 1000.0));
        bins.assign ((size_t) winBins + 64, Bin {});
        scratchFrames.reserve ((size_t) winBins / 10 + 2); scratchIn.reserve ((size_t) winBins / 50 + 2); scratchOut.reserve ((size_t) winBins / 50 + 2);
        reset();
    }

    void reset()
    {
        for (auto& b : bins) b = Bin {};
        pos = 0; cur = Bin {}; curIndex = 0; peakSeen = 0.0f;
    }

    uint64_t position() const { return pos; }

    /** Audio thread. in/out are the channel pairs before and after the compressor, gr the GR in dB per sample. */
    void push (const float* inL, const float* inR, const float* outL, const float* outR, const float* gr, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double ai = std::max (std::abs ((double) inL[i]), std::abs ((double) inR[i]));
            const double ao = std::max (std::abs ((double) outL[i]), std::abs ((double) outR[i]));
            cur.inE += ai * ai; cur.outE += ao * ao; cur.n += 1;
            cur.grSum += gr[i]; cur.grMax = std::max (cur.grMax, gr[i]); cur.grLast = gr[i];
            if (gr[i] > 0.5f) cur.active += 1;
            peakSeen = std::max (peakSeen, (float) ai);
            ++pos;
            if ((double) pos * 1000.0 >= (double) (curIndex + 1) * fs)      // the bin's last sample was just added
            {
                cur.index = (int64_t) curIndex;
                bins[(size_t) (curIndex % bins.size())] = cur;
                cur = Bin {}; ++curIndex;
            }
        }
    }

    /** Safe on the audio thread after prepare(): uses scratch space reserved there, never allocates. */
    Result result() const
    {
        Result r;
        const int64_t last = (int64_t) curIndex;                     // bins [last − winBins, last) are complete
        const int64_t first = std::max<int64_t> (0, last - winBins);
        const int64_t count = last - first;
        r.valid = count >= 200 && peakSeen > 1.0e-5f;
        if (! r.valid) return r;

        double grSum = 0, active = 0, samples = 0;
        auto& frames = scratchFrames; frames.clear();
        for (int64_t k = first; k < last; ++k)
        {
            const Bin& b = bin (k);
            grSum += b.grSum; active += b.active; samples += b.n;
        }
        for (int64_t k0 = first; k0 + 10 <= last; k0 += 10)          // 10 ms frames
        {
            double e = 0, n = 0; float m = 0;
            for (int64_t k = k0; k < k0 + 10; ++k) { const Bin& b = bin (k); e += b.inE; n += b.n; m = std::max (m, b.grMax); }
            if (n > 0 && db (std::sqrt (e / n)) > -70.0f) frames.push_back (m);
        }
        r.grPk = percentile (frames, 0.95);
        r.grAvg = samples > 0 ? (float) (grSum / samples) : 0.0f;
        r.activePct = samples > 0 ? (float) (100.0 * active / samples) : 0.0f;

        auto& bi = scratchIn; auto& bo = scratchOut; bi.clear(); bo.clear();
        for (int64_t k0 = first; k0 + 50 <= last; k0 += 50)          // 50 ms RMS blocks
        {
            double a = 0, o = 0, n = 0;
            for (int64_t k = k0; k < k0 + 50; ++k) { const Bin& b = bin (k); a += b.inE; o += b.outE; n += b.n; }
            if (n <= 0) continue;
            const float da = db (std::sqrt (a / n)), dOut = db (std::sqrt (o / n));
            if (da > -70.0f) bi.push_back (da);
            if (dOut > -70.0f) bo.push_back (dOut);
        }
        r.rangeIn = spread (bi); r.rangeOut = spread (bo);
        return r;
    }

    /** `hits`: absolute sample numbers of the beats (ascending, same counting as position()). */
    OnsetResult onsets (const std::vector<uint64_t>& hits) const
    {
        OnsetResult r;
        const int64_t last = (int64_t) curIndex, first = std::max<int64_t> (0, last - winBins);
        double sumHead = 0, sumRec = 0; int n = 0;
        for (size_t i = 0; i + 1 < hits.size(); ++i)
        {
            const double o = (double) hits[i], o2 = (double) hits[i + 1];
            const int64_t k0 = binOf (o), k1 = binOf (o2);
            if (k0 < first || k1 >= last) continue;
            float peak = 0;
            for (int64_t k = k0; k < k1; ++k) peak = std::max (peak, bin (k).grMax);
            if (peak < 0.5f) continue;                               // nothing compressed: no statement about the head
            const float att = bin (binOf (o + 0.005 * fs)).grLast;
            const float rec = bin (binOf (o + 0.85 * (o2 - o))).grLast;
            sumHead += att / peak; sumRec += rec; ++n;
        }
        r.hits = n; r.valid = n >= 2;
        if (n > 0) { r.headThrough = (float) (sumHead / n); r.recoveryDb = (float) (sumRec / n); }
        return r;
    }

private:
    struct Bin { int64_t index = -1; double inE = 0, outE = 0, grSum = 0; float grMax = 0, grLast = 0; int n = 0, active = 0; };

    const Bin& bin (int64_t k) const { return bins[(size_t) (k % (int64_t) bins.size())]; }
    int64_t binOf (double sample) const { return (int64_t) std::floor (sample * 1000.0 / fs); }
    static float db (double x) { return x > 1.0e-9 ? (float) (20.0 * std::log10 (x)) : -180.0f; }
    static float percentile (std::vector<float>& v, double p)
    {
        if (v.empty()) return 0.0f;
        std::sort (v.begin(), v.end());
        return v[(size_t) (p * (double) (v.size() - 1))];
    }
    static float spread (std::vector<float>& v)
    {
        if (v.size() < 4) return 0.0f;
        std::sort (v.begin(), v.end());
        return v[(size_t) (0.95 * (double) (v.size() - 1))] - v[(size_t) (0.10 * (double) (v.size() - 1))];
    }

    double fs = 48000; int winBins = 6000;
    std::vector<Bin> bins;
    mutable std::vector<float> scratchFrames, scratchIn, scratchOut;
    uint64_t pos = 0, curIndex = 0; Bin cur; float peakSeen = 0;
};
} // namespace jpk::dyn
