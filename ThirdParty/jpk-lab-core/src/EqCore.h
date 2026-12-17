// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// jpk-lab-core — EQ Core (for MSN030 Unmasking): 4 bands (low shelf, peak, peak, high shelf), RBJ biquads in double,
// stereo, parameter smoothing. A band whose gain is below 0.01 dB (target and smoothed) is skipped, so a flat EQ is bit-identical.
#include <array>
#include <cmath>
#include <algorithm>

namespace jpk::eq
{
constexpr int kBands = 4;
enum class Type { LowShelf, Peak, HighShelf };
constexpr double kSkipDb = 0.01;

struct BandParams { double freq = 1000.0, gainDb = 0.0, q = 1.0; };
struct Params { std::array<BandParams, kBands> b; };
inline Type typeOf (int band) { return band == 0 ? Type::LowShelf : band == kBands - 1 ? Type::HighShelf : Type::Peak; }

struct Coef
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // normalised (a0 = 1)

    static Coef make (Type t, double fs, double f, double gainDb, double q)
    {
        constexpr double pi = 3.14159265358979323846;
        f = std::clamp (f, 10.0, 0.49 * fs); q = std::clamp (q, 0.1, 20.0);
        const double A = std::pow (10.0, gainDb / 40.0), w0 = 2.0 * pi * f / fs, cs = std::cos (w0), sn = std::sin (w0), al = sn / (2.0 * q);
        double b0, b1, b2, a0, a1, a2;
        if (t == Type::Peak)
        { b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A; }
        else
        {
            const double s = 2.0 * std::sqrt (A) * al;
            if (t == Type::LowShelf)
            { b0 = A * ((A + 1) - (A - 1) * cs + s); b1 = 2 * A * ((A - 1) - (A + 1) * cs); b2 = A * ((A + 1) - (A - 1) * cs - s);
              a0 = (A + 1) + (A - 1) * cs + s; a1 = -2 * ((A - 1) + (A + 1) * cs); a2 = (A + 1) + (A - 1) * cs - s; }
            else
            { b0 = A * ((A + 1) + (A - 1) * cs + s); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - s);
              a0 = (A + 1) - (A - 1) * cs + s; a1 = 2 * ((A - 1) - (A + 1) * cs); a2 = (A + 1) - (A - 1) * cs - s; }
        }
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
    /** Magnitude in dB at frequency f. */
    double magnitudeDb (double fs, double f) const
    {
        constexpr double pi = 3.14159265358979323846;
        const double w = 2.0 * pi * f / fs, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2), dr = 1 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
        return 10.0 * std::log10 (std::max (1e-30, (nr * nr + ni * ni) / std::max (1e-30, dr * dr + di * di)));
    }
};

/** Response of the whole EQ (dB) for the display. Bands below the skip threshold count as flat, like in the audio. */
inline double responseDb (const Params& p, double fs, double f)
{
    double s = 0.0;
    for (int i = 0; i < kBands; ++i)
        if (std::abs (p.b[(size_t) i].gainDb) >= kSkipDb) s += Coef::make (typeOf (i), fs, p.b[(size_t) i].freq, p.b[(size_t) i].gainDb, p.b[(size_t) i].q).magnitudeDb (fs, f);
    return s;
}

class Core
{
public:
    explicit Core (double sampleRate) : fs (sampleRate) { reset(); }
    void reset() { for (auto& s : st) s = {}; }
    void set (const Params& p)
    {
        target = p;
        if (! primed) { cur = p; primed = true; for (auto& b : cur.b) if (std::abs (b.gainDb) < kSkipDb) b.gainDb = 0.0; }
    }
    /** In place on one stereo pair. */
    void process (float* l, float* r, int n)
    {
        const double k = 1.0 - std::exp (-32.0 / (0.020 * fs));   // 20 ms smoothing, updated every 32 samples
        for (int pos = 0; pos < n; pos += 32)
        {
            const int m = std::min (32, n - pos);
            for (int i = 0; i < kBands; ++i)
            {
                auto& c = cur.b[(size_t) i]; const auto& t = target.b[(size_t) i];
                c.freq += (t.freq - c.freq) * k; c.q += (t.q - c.q) * k; c.gainDb += (t.gainDb - c.gainDb) * k;
                if (std::abs (t.freq - c.freq) < 1e-3 * t.freq) c.freq = t.freq;
                if (std::abs (t.q - c.q) < 1e-4) c.q = t.q;
                if (std::abs (t.gainDb - c.gainDb) < 1e-4) c.gainDb = t.gainDb;
                const bool off = std::abs (t.gainDb) < kSkipDb && std::abs (c.gainDb) < kSkipDb;
                if (off) { c.gainDb = 0.0; st[(size_t) i] = {}; active[(size_t) i] = false; continue; }
                active[(size_t) i] = true;
                co[(size_t) i] = Coef::make (typeOf (i), fs, c.freq, c.gainDb, c.q);
            }
            for (int i = 0; i < kBands; ++i)
            {
                if (! active[(size_t) i]) continue;
                const auto& c = co[(size_t) i]; auto& s = st[(size_t) i];
                for (int j = pos; j < pos + m; ++j)
                {
                    const double xl = l[j], xr = r[j];
                    const double yl = c.b0 * xl + s.l1; s.l1 = c.b1 * xl - c.a1 * yl + s.l2; s.l2 = c.b2 * xl - c.a2 * yl;
                    const double yr = c.b0 * xr + s.r1; s.r1 = c.b1 * xr - c.a1 * yr + s.r2; s.r2 = c.b2 * xr - c.a2 * yr;
                    l[j] = (float) yl; r[j] = (float) yr;
                }
            }
        }
    }
    bool isFlat() const { for (const auto& b : target.b) if (std::abs (b.gainDb) >= kSkipDb) return false; return true; }
private:
    struct State { double l1 = 0, l2 = 0, r1 = 0, r2 = 0; };
    double fs; Params target, cur; bool primed = false;
    std::array<State, kBands> st {}; std::array<Coef, kBands> co {}; std::array<bool, kBands> active {};
};
} // namespace jpk::eq
