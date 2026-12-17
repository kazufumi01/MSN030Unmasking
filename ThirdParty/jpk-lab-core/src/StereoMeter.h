#pragma once
// jpk-lab-core — stereo image meter: correlation, L/R balance, width (S/M) and level drop when folded to mono.
// One-pole exponential averages of L², R², L·R (raw) plus M², L², R² after K-weighting for the mono-fold drop.
// Audio thread: process(); message thread: read() (atomics, lock-free).
#include "MeterDSP.h"
#include <atomic>
#include <cmath>
#include <algorithm>

namespace jpk
{
struct StereoReading
{
    float correlation = 1.0f;   // −1 … +1 (1 = mono, 0 = uncorrelated, −1 = out of phase)
    float balanceDb   = 0.0f;   // 10·log10(E_RR / E_LL): + = right
    float widthDb     = -60.0f; // 10·log10(<S²> / <M²>): −60 = mono, 0 = uncorrelated equal level
    float monoDropDb  = 0.0f;   // K-weighted level change when folded to mono: 0 = mono, −3 = uncorrelated, ≤ −60 = cancels
    float position    = 0.0f;   // inverse of the −3 dB constant-power pan law: −1 = left, +1 = right
    bool  valid       = false;  // false until there has been signal
};

class StereoMeter
{
public:
    void prepare (double sampleRate, double tauSeconds = 0.3)
    {
        fs = sampleRate;
        a = std::exp (-1.0 / (std::max (0.01, tauSeconds) * fs));
        kL.prepare (fs); kR.prepare (fs);
        reset();
    }

    void reset()
    {
        ll = rr = lr = mm = ss = kll = krr = kmm = 0.0;
        kL.reset(); kR.reset();
        everValid = false;
        publish();
    }

    /** Audio thread. l / r may be the same pointer for a mono signal. */
    void process (const float* l, const float* r, int n)
    {
        const double b = 1.0 - a;
        for (int i = 0; i < n; ++i)
        {
            const double x = l[i], y = r[i];
            const double kx = kL.process (x), ky = kR.process (y);
            if (x * x + y * y < 1.0e-12) continue;   // ignore digital silence (≈ −120 dBFS)
            const double m = 0.5 * (x + y), s = 0.5 * (x - y), km = 0.5 * (kx + ky);
            ll = a * ll + b * x * x;  rr = a * rr + b * y * y;  lr = a * lr + b * x * y;
            mm = a * mm + b * m * m;  ss = a * ss + b * s * s;
            kll = a * kll + b * kx * kx; krr = a * krr + b * ky * ky; kmm = a * kmm + b * km * km;
            everValid = true;
        }
        publish();
    }

    StereoReading read() const
    {
        StereoReading s;
        s.correlation = pCorr.load(); s.balanceDb = pBal.load(); s.widthDb = pWidth.load();
        s.monoDropDb = pDrop.load(); s.position = pPos.load(); s.valid = pValid.load();
        return s;
    }

    /** Pure functions, also used by tests and by products that measure offline. */
    static float correlationOf (double ell, double err, double elr)
    {
        const double d = std::sqrt (ell * err);
        return d > 1.0e-20 ? (float) std::clamp (elr / d, -1.0, 1.0) : 1.0f;
    }
    static float ratioDb (double num, double den, float floorDb = -60.0f)
    {
        if (den < 1.0e-20) return num < 1.0e-20 ? 0.0f : -floorDb;
        if (num < 1.0e-20) return floorDb;
        return (float) std::clamp (10.0 * std::log10 (num / den), (double) floorDb, (double) -floorDb);
    }
    static float positionOf (double ell, double err)
    {
        if (ell + err < 1.0e-20) return 0.0f;
        return (float) (4.0 / meter::kPi * std::atan2 (std::sqrt (err), std::sqrt (ell)) - 1.0);
    }

private:
    void publish()
    {
        pCorr.store (correlationOf (ll, rr, lr));
        pBal.store (ratioDb (rr, ll));
        pWidth.store (ratioDb (ss, mm));
        pDrop.store (ratioDb (kmm, 0.5 * (kll + krr)));   // ≤ 0 dB by Cauchy–Schwarz
        pPos.store (positionOf (ll, rr));
        pValid.store (everValid);
    }

    double fs = 48000.0, a = 0.999;
    double ll = 0, rr = 0, lr = 0, mm = 0, ss = 0, kll = 0, krr = 0, kmm = 0;
    meter::KWeighting kL, kR;
    bool everValid = false;
    std::atomic<float> pCorr { 1.0f }, pBal { 0.0f }, pWidth { -60.0f }, pDrop { 0.0f }, pPos { 0.0f };
    std::atomic<bool> pValid { false };
};
} // namespace jpk
