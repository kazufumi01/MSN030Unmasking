#pragma once
#include <algorithm>

// Peak-hold for the number under the VU needle (0.1.11).
// Rises at once; holds the maximum for holdMs; then falls at fallDbPerSec. The text is redrawn at most every refreshMs while falling
// (a rise is shown immediately, so the number is never below the needle). Time is passed in (ms) so it can be tested.
struct VuPeakHold
{
    static constexpr double holdMs = 1500.0, fallDbPerSec = 10.0, refreshMs = 100.0;

    void reset() { have = false; }
    // needle: the value the needle points at (same unit as the displayed number). Returns the number to draw.
    float update (float needle, double nowMs)
    {
        if (! have) { have = true; held = needle; heldAt = nowMs; lastNow = nowMs; shownAt = nowMs; shownV = needle; return shownV; }
        const double dt = std::max (0.0, nowMs - lastNow); lastNow = nowMs;
        if (needle >= held) { held = needle; heldAt = nowMs; }
        else if (nowMs - heldAt > holdMs)
        {
            held = std::max ((double) needle, held - fallDbPerSec * dt * 0.001);   // never below the needle
        }
        if (held >= shownV || nowMs - shownAt >= refreshMs) { shownV = (float) held; shownAt = nowMs; }
        return shownV;
    }
    float value() const { return shownV; }
private:
    bool have = false; double held = 0.0, heldAt = 0.0, lastNow = 0.0, shownAt = 0.0; float shownV = -90.0f;
};
