// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// jpk-lab-core — spectrum analyser for the MSN Labs (MSN030 Unmasking): FFT 4096, Hann window, 50 % overlap,
// power averaged over time (exponential), read as 1/6-octave points (20 Hz to 20 kHz, 1/6-octave smoothing) or as band energy.
#include <vector>
#include <array>
#include <cmath>
#include <complex>
#include <algorithm>

namespace jpk
{
class SpectrumAnalyzer
{
public:
    static constexpr int kN = 4096, kHop = 2048, kBins = kN / 2 + 1;
    static constexpr int kPoints = 60;                 // 1/6 octave from 20 Hz: 20 * 2^(i/6) … ≈ 20 kHz
    static double pointFreq (int i) { return 20.0 * std::pow (2.0, (double) i / 6.0); }

    SpectrumAnalyzer() { init(); }
    void prepare (double sampleRate, double tauSeconds)
    {
        fs = sampleRate; alpha = 1.0 - std::exp (-(double) kHop / (std::max (0.05, tauSeconds) * fs)); reset();
    }
    void reset() { std::fill (ring.begin(), ring.end(), 0.0f); std::fill (pw.begin(), pw.end(), 0.0); fill = 0; seeded = false; }
    void push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            ring[(size_t) wr] = x[i]; wr = (wr + 1) % kN;
            if (++fill >= kHop) { fill = 0; transform(); }
        }
    }
    /** Average power per FFT bin (normalised so that a full-scale sine reads about 1.0 in its bin). */
    const std::vector<double>& power() const { return pw; }
    double binHz() const { return fs / kN; }
    double sampleRate() const { return fs; }

    /** Energy (dB) of the 1/6-octave band around each of the 60 display points. */
    void points (std::array<float, kPoints>& out) const
    {
        for (int i = 0; i < kPoints; ++i)
        {
            const double fc = pointFreq (i), lo = fc * std::pow (2.0, -1.0 / 12.0), hi = fc * std::pow (2.0, 1.0 / 12.0);
            int b0 = (int) std::ceil (lo / binHz()), b1 = (int) std::floor (hi / binHz());
            double p;
            if (b1 >= b0 && b0 >= 1) { p = 0.0; for (int b = b0; b <= std::min (b1, kBins - 1); ++b) p += pw[(size_t) b]; p /= (double) (std::min (b1, kBins - 1) - b0 + 1); }
            else { const double x = fc / binHz(); const int k = (int) std::floor (x); const double t = x - k; p = pw[(size_t) std::clamp (k, 0, kBins - 1)] * (1 - t) + pw[(size_t) std::clamp (k + 1, 0, kBins - 1)] * t; }
            out[(size_t) i] = (float) (10.0 * std::log10 (std::max (1e-14, p * (hi - lo) / binHz())));   // energy of the 1/6-octave band
        }
    }
    /** Energy (sum of bin power) between two frequencies, linear. */
    double energy (double fLo, double fHi) const
    {
        const int b0 = std::max (1, (int) std::ceil (fLo / binHz())), b1 = std::min (kBins - 1, (int) std::floor (fHi / binHz()));
        if (b1 < b0)   // narrower than one bin (low bands): power at the centre × width in bins
        {
            const double x = 0.5 * (fLo + fHi) / binHz(); const int k = std::clamp ((int) std::floor (x), 0, kBins - 2); const double t = x - k;
            return (pw[(size_t) k] * (1 - t) + pw[(size_t) k + 1] * t) * (fHi - fLo) / binHz();
        }
        double s = 0.0; for (int b = b0; b <= b1; ++b) s += pw[(size_t) b];
        return s;
    }
    static double toDb (double e) { return 10.0 * std::log10 (std::max (1e-14, e)); }

private:
    void init()
    {
        win.resize (kN); double s = 0.0;
        for (int i = 0; i < kN; ++i) { win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * (double) i / (double) kN); s += win[(size_t) i]; }
        norm = 4.0 / (s * s);   // |X|² · 4 / (Σw)² : a full-scale sine → 1.0
        tw.resize (kN / 2);
        for (int i = 0; i < kN / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * 3.14159265358979323846 * (double) i / (double) kN);
        rev.resize (kN); const int bits = 12;
        for (int i = 0; i < kN; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
        ring.assign ((size_t) kN, 0.0f); pw.assign ((size_t) kBins, 0.0); buf.resize (kN);
    }
    void transform()
    {
        for (int i = 0; i < kN; ++i) buf[(size_t) rev[(size_t) i]] = std::complex<double> ((double) ring[(size_t) ((wr + i) % kN)] * win[(size_t) i], 0.0);
        for (int len = 2; len <= kN; len <<= 1)
        {
            const int half = len / 2, step = kN / len;
            for (int s = 0; s < kN; s += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto t = tw[(size_t) (k * step)] * buf[(size_t) (s + k + half)], u = buf[(size_t) (s + k)];
                    buf[(size_t) (s + k)] = u + t; buf[(size_t) (s + k + half)] = u - t;
                }
        }
        const double a = seeded ? alpha : 1.0;
        for (int b = 0; b < kBins; ++b) pw[(size_t) b] += (std::norm (buf[(size_t) b]) * norm - pw[(size_t) b]) * a;
        seeded = true;
    }
    double fs = 48000.0, alpha = 0.1, norm = 1.0;
    int wr = 0, fill = 0; bool seeded = false;
    std::vector<float> ring; std::vector<double> win, pw; std::vector<std::complex<double>> tw, buf; std::vector<int> rev;
};
} // namespace jpk
