#pragma once
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <numeric>

namespace meter
{
constexpr double kPi = 3.14159265358979323846;

inline double ldb (double e) { return e > 1e-20 ? -0.691 + 10.0 * std::log10 (e) : -200.0; }
inline double toDb (double a) { return a > 1e-10 ? 20.0 * std::log10 (a) : -200.0; }
inline double fromDb (double db) { return db <= -120.0 ? 0.0 : std::pow (10.0, db / 20.0); }

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

// ITU-R BS.1770 K-weighting (pre-filter shelf + RLB high-pass), any sample rate
struct KWeighting
{
    Biquad s1, s2;
    void prepare (double fs)
    {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            s1.b0 = (Vh + Vb * K / Q + K * K) / a0; s1.b1 = 2.0 * (K * K - Vh) / a0; s1.b2 = (Vh - Vb * K / Q + K * K) / a0;
            s1.a1 = 2.0 * (K * K - 1.0) / a0; s1.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
            s2.b0 = 1.0 / a0; s2.b1 = -2.0 / a0; s2.b2 = 1.0 / a0;
            s2.a1 = 2.0 * (K * K - 1.0) / a0; s2.a2 = (1.0 - K / Q + K * K) / a0;
        }
        s1.reset(); s2.reset();
    }
    inline double process (double x) { return s2.process (s1.process (x)); }
    void reset() { s1.reset(); s2.reset(); }
};

// 4x oversampled true-peak detector: 48-tap windowed-sinc, Blackman-Harris
struct TruePeak
{
    std::array<double, 48> h {};
    std::array<double, 12> hist {};
    int pos = 0;
    TruePeak()
    {
        const int N = 48; const double fc = 0.118; double sum = 0;
        for (int n = 0; n < N; ++n)
        {
            const double m = n - (N - 1) / 2.0, x = 2.0 * fc * m;
            const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (kPi * x) / (kPi * x);
            const double t = 2.0 * kPi * n / (N - 1);
            const double w = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t);
            h[(size_t) n] = 2.0 * fc * sinc * w; sum += h[(size_t) n];
        }
        for (auto& v : h) v *= 4.0 / sum;
    }
    void reset() { hist.fill (0); pos = 0; }
    inline double process (double x)
    {
        pos = (pos + 11) % 12; hist[(size_t) pos] = x;
        double m = std::abs (x);
        for (int p = 0; p < 4; ++p)
        {
            double y = 0;
            for (int k = 0; k < 12; ++k) y += h[(size_t) (p + 4 * k)] * hist[(size_t) ((pos + k) % 12)];
            m = std::max (m, std::abs (y));
        }
        return m;
    }
};

// VU: 2nd-order mechanical model, 300 ms to 99 %, ~1 % overshoot.
// Calibration (jpk-lab-core 0.1.21): the needle follows the full-wave rectified average, scaled so that a sine reads its RMS
// (like a real VU: 0 VU = reference level as sine RMS, e.g. -18 dBFS RMS = -15 dBFS peak). One constant: kVuDrive.
// (0.1.20 and earlier used pi/2, i.e. the sine PEAK = 0 VU, which read +3.01 dB high against a hardware VU.)
constexpr double kVuDrive = 1.57079632679 / 1.41421356237;   // (pi/2) / sqrt(2) = 1.1107207
struct VU
{
    double x = 0, v = 0, dt = 1.0 / 48000.0;
    void prepare (double fs) { dt = 1.0 / std::max (8000.0, fs); x = v = 0; }
    void reset() { x = v = 0; }
    inline void process (double in)
    {
        const double W = 13.2, z = 0.8;
        const double drive = std::abs (in) * kVuDrive;
        v += (W * W * (drive - x) - 2.0 * z * W * v) * dt;
        x += v * dt;
    }
    double value() const { return std::max (0.0, x); }
};

// 300 ms sliding RMS
struct SlidingRMS
{
    std::vector<double> buf; size_t pos = 0; double sum = 0;
    void prepare (double fs) { buf.assign ((size_t) std::max (1.0, fs * 0.3), 0.0); pos = 0; sum = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; sum = 0; }
    inline void process (double x)
    {
        if (buf.empty()) return;
        const double s = x * x;
        sum += s - buf[pos];
        buf[pos] = s;
        pos = (pos + 1) % buf.size();
        if (pos == 0) sum = std::accumulate (buf.begin(), buf.end(), 0.0);
    }
    double meanSquare() const { return buf.empty() ? 0.0 : std::max (0.0, sum / (double) buf.size()); }
};

// Sliding K-weighted Loudness (tracks both 400 ms Momentary and 2.5 s 1-bar Short-Term for steady stem matching)
struct MomentaryLoudness
{
    std::vector<double> ring; // 250 blocks of 10 ms each = 2.5 s (1 full bar + pickup @ 96 BPM)
    size_t pos = 0;
    size_t filled = 0;
    double accum = 0;
    int sampCount = 0;
    int hopSamples = 480;

    void prepare (double fs)
    {
        hopSamples = std::max (1, (int) std::round (fs * 0.01)); // 10 ms sub-blocks
        ring.assign (250, 0.0);
        reset();
    }
    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.0);
        pos = 0; filled = 0; accum = 0; sampCount = 0;
    }
    inline void pushSampleEnergy (double e)
    {
        accum += e;
        if (++sampCount >= hopSamples)
        {
            ring[pos] = accum / (double) sampCount;
            pos = (pos + 1) % ring.size();
            if (filled < ring.size()) ++filled;
            accum = 0.0;
            sampCount = 0;
        }
    }
    double meanEnergy() const
    {
        if (filled == 0) return 0.0;
        double s = 0.0;
        for (size_t i = 0; i < filled; ++i) s += ring[i];
        return s / (double) filled;
    }
    double lufsM() const { return ldb (meanEnergy()); }
};

// Complete stereo channel meter probe (used for Pre-Fader and Post-Fader taps)
struct ChannelProbe
{
    KWeighting kw[2];
    TruePeak tp[2];
    VU vu[2];
    SlidingRMS rms[2];
    MomentaryLoudness mom;
    double peakHold = 0.0, tpHold = 0.0;

    void prepare (double fs)
    {
        for (int c = 0; c < 2; ++c)
        {
            kw[c].prepare (fs);
            tp[c].reset();
            vu[c].prepare (fs);
            rms[c].prepare (fs);
        }
        mom.prepare (fs);
        peakHold = tpHold = 0.0;
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            kw[c].reset();
            tp[c].reset();
            vu[c].reset();
            rms[c].reset();
        }
        mom.reset();
        peakHold = tpHold = 0.0;
    }
    inline void processStereo (double l, double r)
    {
        const double in[2] = { l, r };
        double e = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            const double x = in[c];
            peakHold = std::max (peakHold, std::abs (x));
            tpHold   = std::max (tpHold, tp[c].process (x));
            vu[c].process (x);
            rms[c].process (x);
            const double y = kw[c].process (x);
            e += y * y;
        }
        mom.pushSampleEnergy (e);
    }
    double takePeakDb() { const double v = peakHold; peakHold = 0.0; return toDb (v); }
    double takeTpDb()   { const double v = tpHold;   tpHold   = 0.0; return toDb (v); }
    double rmsDb() const
    {
        const double ms = std::max (rms[0].meanSquare(), rms[1].meanSquare());
        return ms > 1e-20 ? 10.0 * std::log10 (ms) : -200.0;
    }
    double vuDb (double refDb = -18.0) const
    {
        const double v = std::max (vu[0].value(), vu[1].value()) / std::pow (10.0, refDb / 20.0);
        return v > 1e-6 ? 20.0 * std::log10 (v) : -200.0;
    }
    double lufsM() const { return mom.lufsM(); }
    double energyK() const { return mom.meanEnergy(); }
};
} // namespace meter
