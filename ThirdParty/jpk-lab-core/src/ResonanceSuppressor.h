#pragma once
// jpk-lab-core — resonance suppressor (streaming STFT), C++ port of the Web "reso-lab" DSP core
// (kazufumi01.github.io/reso-lab, RSCore/RSStream) so the web lesson and the plugins behave the same.
//
// STFT → level (dB) → harmonic envelope (max-hold over `hold` Hz) → baseline (log-freq mean, 2 passes)
// → excess = level − baseline → target GR (selectivity / soft knee / depth / range, band-limited lo..hi)
// → GR smoothing across frequency (min-hold then mean) → attack / release per bin → iSTFT.
// Hann analysis + synthesis, hop N/4, overlap-add / 1.5. Latency = N samples (constant, also when off).
// Stereo: the gain curve is detected on the mid signal and applied to both channels (linked).
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <vector>
#include <cmath>

namespace jpk
{
struct ResoParams
{
    bool on = false;
    float width = 1.0f;     // baseline smoothing width (oct)
    float holdHz = 80.0f;   // harmonic envelope max-hold (Hz)
    float thrDb = 3.0f;     // selectivity: how far above the baseline a bin must stick out (dB)
    float depth = 60.0f;    // % of the excess that is removed
    float rangeDb = 9.0f;   // maximum cut per bin (dB)
    float smoothOct = 0.25f;// GR smoothing across frequency (oct, 0 = off)
    float atkMs = 3.0f, relMs = 80.0f;
    float loHz = 150.0f, hiHz = 18000.0f;
    bool operator== (const ResoParams& o) const
    {
        return on == o.on && width == o.width && holdHz == o.holdHz && thrDb == o.thrDb && depth == o.depth && rangeDb == o.rangeDb
            && smoothOct == o.smoothOct && atkMs == o.atkMs && relMs == o.relMs && loHz == o.loHz && hiHz == o.hiHz;
    }
};

class ResonanceSuppressor
{
public:
    static constexpr int kOrder = 11, kN = 1 << kOrder, kH = kN / 4, kK = kN / 2 + 1;
    static constexpr int kDisp = 160;              // published GR curve (log bins, 20 Hz … 20 kHz)
    static int latencySamples() { return kN; }

    ResonanceSuppressor() : fft (kOrder)
    {
        win.resize (kN);
        for (int n = 0; n < kN; ++n) win[(size_t) n] = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * n / kN);
        for (auto* v : { &m, &env, &b1, &mc, &base, &tgt, &tgs, &g, &gl, &bandW }) v->assign ((size_t) kK, 0.0);
        for (int c = 0; c < 2; ++c) { ib[c].assign (kN, 0.0f); oa[c].assign (kN, 0.0f); chunk[c].assign (kH, 0.0f); spec[c].assign (kN * 2, 0.0f); }
        mono.assign (kN * 2, 0.0f);
        for (auto& v : dispGr) v.store (0.0f);
    }

    void prepare (double sampleRate) { sr = sampleRate; dirty = true; reset(); }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill (ib[c].begin(), ib[c].end(), 0.0f); std::fill (oa[c].begin(), oa[c].end(), 0.0f); std::fill (chunk[c].begin(), chunk[c].end(), 0.0f); }
        std::fill (g.begin(), g.end(), 0.0);
        cnt = 0;
    }

    /** Audio thread. In place, nCh ≤ 2. Always delays by kN (also when off) so the plugin latency stays constant. */
    void process (juce::AudioBuffer<float>& buf, int nCh, int n, const ResoParams& p)
    {
        if (! (p == cur) || dirty) { cur = p; updateTables(); dirty = false; }
        nCh = juce::jlimit (1, 2, nCh);
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < nCh; ++c)
            {
                const float x = buf.getSample (c, i);
                ib[c][(size_t) (kN - kH + cnt)] = x;
                buf.setSample (c, i, chunk[c][(size_t) cnt]);
            }
            if (++cnt == kH)
            {
                cnt = 0;
                frame (nCh);
                for (int c = 0; c < nCh; ++c)
                {
                    auto& o = oa[c];
                    for (int k = 0; k < kH; ++k) chunk[c][(size_t) k] = o[(size_t) k] / 1.5f;
                    std::copy (o.begin() + kH, o.end(), o.begin());
                    std::fill (o.end() - kH, o.end(), 0.0f);
                    std::copy (ib[c].begin() + kH, ib[c].end(), ib[c].begin());
                }
            }
        }
    }

    /** Message thread: current gain (dB, ≤ 0) at display bin i (log 20 Hz … 20 kHz). */
    float displayGr (int i) const { return dispGr[(size_t) juce::jlimit (0, kDisp - 1, i)].load(); }
    static double displayFreq (int i) { return 20.0 * std::pow (1000.0, (i + 0.5) / kDisp); }
    float maxGr() const { return maxGrOut.load(); }

private:
    void updateTables()
    {
        const double df = sr / kN;
        makeLogSmoother (baseLo, baseHi, cur.width, 2);
        if (cur.smoothOct > 0.001f) { makeLogSmoother (smLo, smHi, cur.smoothOct / 2.0, 1); makeMinRange (minLo, minHi, cur.smoothOct / 4.0); }
        holdBins = cur.holdHz > 0.0f ? std::max (1, (int) std::round (cur.holdHz / df)) : 0;
        for (int k = 0; k < kK; ++k)
        {
            const double f = std::max (k * df, 1.0);
            const double wl = juce::jlimit (0.0, 1.0, std::log2 (f / std::max (1.0f, cur.loHz)) * 3.0 + 0.5);
            const double wh = juce::jlimit (0.0, 1.0, std::log2 (std::max (1.0f, cur.hiHz) / f) * 3.0 + 0.5);
            bandW[(size_t) k] = wl * wh;
        }
        const double fsH = (double) kH / sr;
        aA = cur.atkMs > 0.0f ? std::exp (-fsH / (cur.atkMs / 1000.0)) : 0.0;
        aR = cur.relMs > 0.0f ? std::exp (-fsH / (cur.relMs / 1000.0)) : 0.0;
    }

    void makeLogSmoother (std::vector<int>& lo, std::vector<int>& hi, double oct, int minHalf)
    {
        lo.assign (kK, 0); hi.assign (kK, 0);
        const double r = std::pow (2.0, oct / 2.0);
        for (int k = 0; k < kK; ++k)
        {
            int a = (int) std::floor (k / r), b = (int) std::ceil (k * r);
            if (a > k - minHalf) a = k - minHalf;
            if (b < k + minHalf) b = k + minHalf;
            a = std::max (a, 1); b = std::min (b, kK - 1);
            lo[(size_t) k] = a; hi[(size_t) k] = b;
        }
    }
    void makeMinRange (std::vector<int>& lo, std::vector<int>& hi, double oct)
    {
        lo.assign (kK, 0); hi.assign (kK, 0);
        const double r = std::pow (2.0, oct / 2.0);
        for (int k = 0; k < kK; ++k)
        {
            lo[(size_t) k] = std::max (0, std::min (k - 1, (int) std::floor (k / r)));
            hi[(size_t) k] = std::min (kK - 1, std::max (k + 1, (int) std::ceil (k * r)));
        }
    }
    void smooth (const std::vector<double>& in, std::vector<double>& out, const std::vector<int>& lo, const std::vector<int>& hi)
    {
        pre.resize ((size_t) kK + 1);
        pre[0] = 0.0;
        for (int k = 0; k < kK; ++k) pre[(size_t) k + 1] = pre[(size_t) k] + in[(size_t) k];
        out[0] = in[0];
        for (int k = 1; k < kK; ++k) out[(size_t) k] = (pre[(size_t) hi[(size_t) k] + 1] - pre[(size_t) lo[(size_t) k]]) / (hi[(size_t) k] - lo[(size_t) k] + 1);
    }
    void rangeMin (const std::vector<double>& in, std::vector<double>& out, const std::vector<int>& lo, const std::vector<int>& hi)
    {
        // windows are short (≤ 1/4 oct), a direct scan is cheap enough at N = 2048
        for (int k = 0; k < kK; ++k)
        {
            double v = in[(size_t) lo[(size_t) k]];
            for (int j = lo[(size_t) k] + 1; j <= hi[(size_t) k]; ++j) v = std::min (v, in[(size_t) j]);
            out[(size_t) k] = v;
        }
    }

    void frame (int nCh)
    {
        // forward FFTs (JUCE real FFT: interleaved complex, kN/2+1 bins)
        for (int c = 0; c < nCh; ++c)
        {
            auto& s = spec[c];
            std::fill (s.begin(), s.end(), 0.0f);
            for (int n = 0; n < kN; ++n) s[(size_t) n] = (float) (ib[c][(size_t) n] * win[(size_t) n]);
            fft.performRealOnlyForwardTransform (s.data(), true);
        }
        // detection on the mid signal
        const double an = 16.0 / ((double) kN * kN);
        double mx = -200.0;
        for (int k = 0; k < kK; ++k)
        {
            double re = 0.0, im = 0.0;
            for (int c = 0; c < nCh; ++c) { re += spec[c][(size_t) (2 * k)]; im += spec[c][(size_t) (2 * k + 1)]; }
            re /= nCh; im /= nCh;
            const double v = 10.0 * std::log10 ((re * re + im * im) * an + 1.0e-20);
            m[(size_t) k] = v; mx = std::max (mx, v);
        }
        if (holdBins > 0)
            for (int k = 0; k < kK; ++k)
            {
                double v = -200.0;
                for (int j = std::max (0, k - holdBins); j <= std::min (kK - 1, k + holdBins); ++j) v = std::max (v, m[(size_t) j]);
                env[(size_t) k] = v;
            }
        else env = m;
        smooth (env, b1, baseLo, baseHi);
        for (int k = 0; k < kK; ++k) mc[(size_t) k] = std::min (env[(size_t) k], b1[(size_t) k] + 2.0);
        smooth (mc, base, baseLo, baseHi);

        const double gate = std::max (mx - 60.0, -100.0), knee = 3.0, depth = cur.on ? cur.depth / 100.0 : 0.0;
        for (int k = 0; k < kK; ++k)
        {
            double gr = 0.0;
            if (m[(size_t) k] > gate && bandW[(size_t) k] > 0.0)
            {
                const double over = m[(size_t) k] - base[(size_t) k] - cur.thrDb;
                const double o = over <= -knee / 2 ? 0.0 : over < knee / 2 ? (over + knee / 2) * (over + knee / 2) / (2 * knee) : over;
                gr = -std::min ((double) cur.rangeDb, depth * o) * bandW[(size_t) k];
            }
            tgt[(size_t) k] = gr;
        }
        if (cur.smoothOct > 0.001f) { rangeMin (tgt, mc, minLo, minHi); smooth (mc, tgs, smLo, smHi); }
        else tgs = tgt;
        const double LN = std::log (10.0) / 20.0;
        double worst = 0.0;
        for (int k = 0; k < kK; ++k)
        {
            const double tv = tgs[(size_t) k], a = tv < g[(size_t) k] ? aA : aR;
            g[(size_t) k] = tv + (g[(size_t) k] - tv) * a;
            gl[(size_t) k] = std::exp (g[(size_t) k] * LN);
            worst = std::min (worst, g[(size_t) k]);
        }
        maxGrOut.store ((float) -worst);
        // apply, inverse, overlap-add
        for (int c = 0; c < nCh; ++c)
        {
            auto& s = spec[c];
            for (int k = 0; k < kK; ++k) { s[(size_t) (2 * k)] *= (float) gl[(size_t) k]; s[(size_t) (2 * k + 1)] *= (float) gl[(size_t) k]; }
            fft.performRealOnlyInverseTransform (s.data());
            auto& o = oa[c];
            for (int n = 0; n < kN; ++n) o[(size_t) n] += (float) (s[(size_t) n] * win[(size_t) n]);
        }
        // publish a log-frequency GR curve for the UI
        const double df = sr / kN;
        for (int i = 0; i < kDisp; ++i)
        {
            const int k = juce::jlimit (1, kK - 1, (int) std::round (displayFreq (i) / df));
            dispGr[(size_t) i].store ((float) g[(size_t) k]);
        }
    }

    juce::dsp::FFT fft;
    double sr = 48000.0, aA = 0.0, aR = 0.0;
    ResoParams cur;
    bool dirty = true;
    int cnt = 0, holdBins = 0;
    std::vector<double> win, m, env, b1, mc, base, tgt, tgs, g, gl, bandW, pre;
    std::vector<int> baseLo, baseHi, smLo, smHi, minLo, minHi;
    std::vector<float> ib[2], oa[2], chunk[2], spec[2], mono;
    std::array<std::atomic<float>, kDisp> dispGr {};
    std::atomic<float> maxGrOut { 0.0f };
};
} // namespace jpk
