// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// jpk-lab-core — spectrum DISPLAY only (never used for judging): short-window analyser updated every 1024 samples,
// attack / release per GUI frame, and a smooth (monotone cubic, no overshoot) curve through the display points.
#include <vector>
#include <complex>
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace jpk
{
class DisplaySpectrum
{
public:
    DisplaySpectrum() { prepare (48000.0, 12); }
    /** order: FFT size = 2^order. Allocates; call outside the audio thread. */
    void prepare (double sampleRate, int order, int hopSize = 1024, double tauSeconds = 0.06)
    {
        fs = sampleRate; n = 1 << order; hop = hopSize;
        alpha = 1.0 - std::exp (-(double) hop / (tauSeconds * fs));
        win.resize ((size_t) n); double s = 0.0;
        for (int i = 0; i < n; ++i) { win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / n); s += win[(size_t) i]; }
        norm = 4.0 / (s * s);   // a full-scale sine → 1.0 in its bin
        tw.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * kPi * i / n);
        rev.resize ((size_t) n);
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < order; ++b) if (i & (1 << b)) r |= 1 << (order - 1 - b); rev[(size_t) i] = r; }
        ring.assign ((size_t) n, 0.0f); pw.assign ((size_t) n / 2 + 1, 0.0); buf.assign ((size_t) n, {});
        reset();
    }
    void reset() { std::fill (ring.begin(), ring.end(), 0.0f); std::fill (pw.begin(), pw.end(), 0.0); wr = fill = 0; }
    void push (const float* x, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            ring[(size_t) wr] = x[i]; wr = (wr + 1) % n;
            if (++fill >= hop) { fill = 0; transform(); }
        }
    }
    double binHz() const { return fs / n; }
    /** Mean bin power over [fc / half, fc * half], at least one bin wide. The bins are joined by straight lines, so the result
        moves continuously with fc (no steps where a band gains or loses a whole bin). */
    double meanPower (double fc, double half) const
    {
        const double c = fc / binHz(), w = std::max (1.0, c * (half - 1.0 / half));
        const double top = (double) (n / 2), a = std::clamp (c - 0.5 * w, 0.0, top), b = std::clamp (c + 0.5 * w, 0.0, top);
        if (b - a < 1.0e-9) return pw[(size_t) a];
        double sum = 0.0;
        for (int k = (int) a; k < n / 2 && k < b; ++k)
        {
            const double lo = std::max (a, (double) k), hi = std::min (b, (double) k + 1.0), t = 0.5 * (lo + hi) - k;
            sum += (hi - lo) * (pw[(size_t) k] * (1.0 - t) + pw[(size_t) k + 1] * t);
        }
        return sum / (b - a);
    }
    double meanDb (double fc, double half) const { return 10.0 * std::log10 (std::max (1.0e-14, meanPower (fc, half))); }

private:
    static constexpr double kPi = 3.14159265358979323846;
    void transform()
    {
        for (int i = 0; i < n; ++i) buf[(size_t) rev[(size_t) i]] = std::complex<double> ((double) ring[(size_t) ((wr + i) % n)] * win[(size_t) i], 0.0);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int s = 0; s < n; s += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto t = tw[(size_t) (k * step)] * buf[(size_t) (s + k + half)], u = buf[(size_t) (s + k)];
                    buf[(size_t) (s + k)] = u + t; buf[(size_t) (s + k + half)] = u - t;
                }
        }
        for (int b = 0; b <= n / 2; ++b) pw[(size_t) b] += (std::norm (buf[(size_t) b]) * norm - pw[(size_t) b]) * alpha;
    }
    double fs = 48000.0, alpha = 0.3, norm = 1.0;
    int n = 4096, hop = 1024, wr = 0, fill = 0;
    std::vector<float> ring; std::vector<double> win, pw; std::vector<std::complex<double>> tw, buf; std::vector<int> rev;
};

/** Attack / release in dB, one step per GUI frame. Values below the floor are held at the floor, so silence is a still line. */
class SpecBallistics
{
public:
    void step (const float* target, int count, float floorDb, float dt = 1.0f / 30.0f)
    {
        const float up = 1.0f - std::exp (-dt / 0.035f), down = 1.0f - std::exp (-dt / 0.22f);
        if ((int) v.size() != count) { v.resize ((size_t) count); for (int i = 0; i < count; ++i) v[(size_t) i] = std::max (floorDb, target[i]); return; }
        for (int i = 0; i < count; ++i)
        {
            const float t = std::max (floorDb, target[i]);
            float& y = v[(size_t) i];
            y += (t - y) * (t > y ? up : down);
        }
    }
    const float* data() const { return v.data(); }
    float operator[] (int i) const { return v[(size_t) i]; }
    int size() const { return (int) v.size(); }
private:
    std::vector<float> v;
};

/** Adds a smooth curve through (x[i], y[i]) (x ascending) to a path that already stands at the first point. Monotone cubic: no overshoot. */
template <class PathType>
void smoothCurveTo (PathType& p, const float* x, const float* y, int count)
{
    auto slope = [&] (int i) { return (y[i + 1] - y[i]) / std::max (1.0e-6f, x[i + 1] - x[i]); };
    auto tangent = [&] (int i)
    {
        if (i == 0) return slope (0);
        if (i == count - 1) return slope (count - 2);
        const float a = slope (i - 1), b = slope (i);
        return a * b <= 0.0f ? 0.0f : 2.0f * a * b / (a + b);
    };
    for (int i = 0; i + 1 < count; ++i)
    {
        const float h = (x[i + 1] - x[i]) / 3.0f;
        p.cubicTo (x[i] + h, y[i] + tangent (i) * h, x[i + 1] - h, y[i + 1] - tangent (i + 1) * h, x[i + 1], y[i + 1]);
    }
}
} // namespace jpk
