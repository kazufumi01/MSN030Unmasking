// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// Overlap finder (My Mix): where do two tracks sound at the SAME TIME in the same 1/3-octave band?
// The measure is frame by frame: every frame (about 50 ms) takes min(A, B) per band, and that is averaged over a few seconds.
// A plain time-average of each track would make a kick and a bass that take turns look like an overlap; min(A, B) per frame does not.
// No JUCE here, so the unit test can feed it plain numbers.
#include <array>
#include <cmath>
#include <algorithm>
#include <complex>
#include <vector>

namespace unm_ov
{
constexpr int kBands = 30;                         // 1/3 octave, centre 20 * 2^(k/3) Hz (20 Hz ... 16 kHz)
inline double bandCentre (int k) { return 20.0 * std::pow (2.0, (double) k / 3.0); }
inline double bandLo (int k) { return bandCentre (k) * std::pow (2.0, -1.0 / 6.0); }
inline double bandHi (int k) { return bandCentre (k) * std::pow (2.0, 1.0 / 6.0); }

// ---- tuning (a rule of thumb, not a measurement of masking) ----
constexpr double kAverageSec   = 4.0;      // how long "at the same time" is averaged
constexpr double kWarmUpSec    = 1.5;      // both tracks must have sounded this long before anything is reported
constexpr double kSignificantDb = 20.0;    // a band counts only if it is within this of the track's own loudest band
constexpr double kFloor        = 1.0e-9;   // below this (about -90 dBFS) a band is silence
constexpr double kPeakSec = 6.0;         // the "recent peak" of a band (release time)
constexpr double kActiveDb = 6.0, kRampDb = 12.0;   // within 6 dB of the peak = sounding; 18 dB below = silent
constexpr double kMinActive = 0.05;      // the quieter track must be sounding in a band at least 5 % of the time
constexpr float  kMinDegree    = 0.5f;     // coincidence (0..1) from which a band is "overlapping"
constexpr float  kBigDegree    = 0.75f;    // from here the overlap is called large
constexpr int    kMaxRegions   = 3;


// Band energies of the last 85 ms, NOT smoothed over time (the display analyser averages over 0.5 s, which would blur a kick and a bass that take turns).
class FastBands
{
public:
    static constexpr int kN = 4096, kHop = 2048, kBins = kN / 2 + 1;
    FastBands()
    {
        win.resize (kN); double sum = 0.0;
        for (int i = 0; i < kN; ++i) { win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * (double) i / (double) kN); sum += win[(size_t) i]; }
        norm = 4.0 / (sum * sum);
        tw.resize (kN / 2); for (int i = 0; i < kN / 2; ++i) tw[(size_t) i] = std::polar (1.0, -2.0 * 3.14159265358979323846 * (double) i / (double) kN);
        rev.resize (kN); for (int i = 0; i < kN; ++i) { int r = 0; for (int b = 0; b < 12; ++b) if (i & (1 << b)) r |= 1 << (11 - b); rev[(size_t) i] = r; }
        ring.assign ((size_t) kN, 0.0f); pw.assign ((size_t) kBins, 0.0); buf.resize (kN);
    }
    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { std::fill (ring.begin(), ring.end(), 0.0f); std::fill (pw.begin(), pw.end(), 0.0); fill = 0; }
    void push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i) { ring[(size_t) wr] = x[i]; wr = (wr + 1) % kN; if (++fill >= kHop) { fill = 0; transform(); } }
    }
    double binHz() const { return fs / kN; }
    /** Energy (sum of bin power, a full-scale sine = 1.0) between two frequencies. */
    double energy (double fLo, double fHi) const
    {
        const int b0 = std::max (1, (int) std::ceil (fLo / binHz())), b1 = std::min (kBins - 1, (int) std::floor (fHi / binHz()));
        if (b1 < b0)
        {
            const double x = 0.5 * (fLo + fHi) / binHz(); const int k = std::clamp ((int) std::floor (x), 0, kBins - 2); const double t = x - k;
            return (pw[(size_t) k] * (1 - t) + pw[(size_t) k + 1] * t) * (fHi - fLo) / binHz();
        }
        double s = 0.0; for (int b = b0; b <= b1; ++b) s += pw[(size_t) b];
        return s;
    }
private:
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
        for (int b = 0; b < kBins; ++b) pw[(size_t) b] = std::norm (buf[(size_t) b]) * norm;
    }
    double fs = 48000.0, norm = 1.0; int wr = 0, fill = 0;
    std::vector<float> ring; std::vector<double> win, pw; std::vector<std::complex<double>> tw, buf; std::vector<int> rev;
};

struct Region
{
    double lo = 0.0, hi = 0.0;   // Hz (edges of the first / last band)
    float degree = 0.0f;         // 0..1: the share of the quieter track's energy that sounds together with the other
    float score = 0.0f;          // for ranking: degree, a little more for wider regions
    int k0 = 0, k1 = 0;
};

struct Pair
{
    // a, b: average energy of each track per band (for "is this band significant"). xa, xb: average ACTIVITY (0..1: how near the band is to its own
    // recent peak). m: average of min(activity A, activity B), frame by frame = the time both are really sounding.
    std::array<double, kBands> a {}, b {}, xa {}, xb {}, m {}, pa {}, pb {};   // pa, pb: running peak per band
    double heard = 0.0;                                                          // seconds in which both tracks were present

    void reset() { a.fill (0.0); b.fill (0.0); xa.fill (0.0); xb.fill (0.0); m.fill (0.0); pa.fill (0.0); pb.fill (0.0); heard = 0.0; }

    /** Activity of a band: 1 within kActiveDb of its recent peak, falling to 0 at kActiveDb + kRampDb below it (a decaying tail does not count as sounding). */
    static double activity (double e, double peak)
    {
        if (e <= kFloor || peak <= 0.0) return 0.0;
        const double db = 10.0 * std::log10 (e / peak);
        return std::clamp ((db + kActiveDb + kRampDb) / kRampDb, 0.0, 1.0);
    }

    /** One frame: band energies (linear) of both tracks, dt seconds since the last frame. */
    void push (const float* ea, const float* eb, double dt)
    {
        const double d = std::exp (-dt / kAverageSec), w = 1.0 - d, pd = std::exp (-dt / kPeakSec);
        std::array<double, kBands> sa {}, sb {};
        auto spread = [] (const float* e, std::array<double, kBands>& s)   // masking reaches the neighbouring bands
        {
            for (int k = 0; k < kBands; ++k)
            {
                const double l = e[std::max (0, k - 1)], r = e[std::min (kBands - 1, k + 1)];
                s[(size_t) k] = 0.5 * e[k] + 0.25 * (l + r);
            }
        };
        spread (ea, sa); spread (eb, sb);
        double ta = 0.0, tb = 0.0;
        for (int k = 0; k < kBands; ++k) { ta = std::max (ta, sa[(size_t) k]); tb = std::max (tb, sb[(size_t) k]); }
        if (ta > kFloor && tb > kFloor) heard += dt;
        for (size_t k = 0; k < (size_t) kBands; ++k)
        {
            pa[k] = std::max (sa[k], pa[k] * pd); pb[k] = std::max (sb[k], pb[k] * pd);
            const double ya = activity (sa[k], pa[k]), yb = activity (sb[k], pb[k]);
            a[k] = a[k] * d + sa[k] * w; b[k] = b[k] * d + sb[k] * w;
            xa[k] = xa[k] * d + ya * w; xb[k] = xb[k] * d + yb * w; m[k] = m[k] * d + std::min (ya, yb) * w;
        }
    }

    bool ready() const { return heard >= kWarmUpSec; }

    /** Overlapping regions, strongest first (at most maxOut). Empty = no large overlap. */
    int regions (Region* out, int maxOut) const
    {
        if (! ready()) return 0;
        double ta = 0.0, tb = 0.0;
        for (size_t k = 0; k < (size_t) kBands; ++k) { ta = std::max (ta, a[k]); tb = std::max (tb, b[k]); }
        const double gate = std::pow (10.0, -kSignificantDb / 10.0);
        std::array<float, kBands> c {}; std::array<double, kBands> wgt {};
        std::array<bool, kBands> on {};
        for (size_t k = 0; k < (size_t) kBands; ++k)
        {
            const double less = std::min (xa[k], xb[k]);
            wgt[k] = std::min (a[k], b[k]);
            c[k] = less >= kMinActive ? (float) std::min (1.0, m[k] / less) : 0.0f;
            on[k] = a[k] > kFloor && b[k] > kFloor && a[k] >= ta * gate && b[k] >= tb * gate && c[k] >= kMinDegree;
        }
        std::array<Region, (size_t) kBands> all; int n = 0;
        for (int k = 0; k < kBands;)
        {
            if (! on[(size_t) k]) { ++k; continue; }
            int e = k; double sw = 0.0, sc = 0.0;
            while (e < kBands && on[(size_t) e]) { sw += wgt[(size_t) e]; sc += wgt[(size_t) e] * c[(size_t) e]; ++e; }
            Region r; r.k0 = k; r.k1 = e - 1; r.lo = bandLo (k); r.hi = bandHi (e - 1);
            r.degree = sw > 0.0 ? (float) (sc / sw) : 0.0f;
            r.score = r.degree * std::sqrt (std::min (4, e - k) / 4.0f);
            all[(size_t) n++] = r; k = e;
        }
        std::sort (all.begin(), all.begin() + n, [] (const Region& x, const Region& y) { return x.score > y.score; });
        const int cnt = std::min (n, maxOut);
        for (int i = 0; i < cnt; ++i) out[i] = all[(size_t) i];
        return cnt;
    }
};
} // namespace unm_ov
