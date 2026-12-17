#pragma once
// jpk-lab-core — shared mission framework for the MIX practice Labs:
//   Text (ja/en), levels, result-based scoring ("input = answer": compare results, not parameters),
//   a 3-step hint ladder and progress (passed missions + hints used) kept in the session and in the
//   shared JPK settings file. Product-specific content (missions, hidden problems, criteria) stays in the product.
#include "ScalingEditor.h"   // ZoomPrefs::file() — the shared JPK settings file
#include <vector>
#include <cmath>
#include <algorithm>

namespace jpk::lab
{
struct Text
{
    const char* ja = ""; const char* en = "";
    juce::String get (bool japanese) const { return juce::String::fromUTF8 (japanese ? ja : en); }
};

//==============================================================================
// Levels: 0 beginner, 1 intermediate, 2 advanced. Mission tables hold the "advanced" tolerances.
constexpr int kNumLevels = 3;
inline int clampLevel (int l) { return std::clamp (l, 0, kNumLevels - 1); }
inline const char* levelName (int level, bool ja)
{
    static const char* j[kNumLevels] { "初級", "中級", "上級" };
    static const char* e[kNumLevels] { "Beginner", "Intermediate", "Advanced" };
    return (ja ? j : e)[clampLevel (level)];
}
/** Tolerance multiplier per level (default 2.5 / 1.6 / 1.0). */
inline float toleranceScale (int level, float beginner = 2.5f, float intermediate = 1.6f)
{
    const float s[kNumLevels] { beginner, intermediate, 1.0f };
    return s[clampLevel (level)];
}
/** "Ear first": from this level on, meters that would give the answer away stay hidden until the reveal. */
inline bool hideMetersUntilReveal (int level) { return clampLevel (level) >= 2; }

//==============================================================================
// Result-based scoring. Each criterion compares a measured result of the user's signal with the same
// measurement of the reference: any method that reaches the result passes (several right answers).
struct Criterion
{
    Text name;
    juce::String unit;
    float reference = 0.0f, yours = 0.0f, tolerance = 1.0f;

    float error() const { return yours - reference; }
    bool ok() const { return std::abs (error()) <= tolerance; }
    /** 100 at zero error, 60 at the tolerance, 0 at 2.5 × tolerance. */
    float subScore() const { return std::clamp (100.0f - 40.0f * std::abs (error()) / std::max (1.0e-6f, tolerance), 0.0f, 100.0f); }
};

struct ScoreResult
{
    std::vector<Criterion> items;
    float score = 0.0f;
    bool passed = false;
    bool valid = false;   // false while there is not enough signal to judge

    static constexpr float kPassLine = 60.0f;

    static ScoreResult from (std::vector<Criterion> c, bool valid = true)
    {
        ScoreResult r; r.items = std::move (c); r.valid = valid && ! r.items.empty();
        if (! r.valid) return r;
        float sum = 0.0f; bool all = true;
        for (const auto& i : r.items) { sum += i.subScore(); all = all && i.ok(); }
        r.passed = all;
        r.score = sum / (float) r.items.size();
        if (! all) r.score = std::min (r.score, kPassLine - 1.0f);   // a failed criterion can't be averaged away
        return r;
    }
};

//==============================================================================
// Hint ladder: 1 = how (method), 2 = where to look (range), 3 = values close to the answer.
struct HintLadder
{
    static constexpr int kSteps = 3;
    int opened = 0;   // 0 … kSteps
    bool canOpenMore() const { return opened < kSteps; }
    int openNext() { opened = std::min (kSteps, opened + 1); return opened; }
    void reset() { opened = 0; }
};

//==============================================================================
// Progress: passed missions and the most hints opened per mission (for class statistics).
// Kept in the session (uiState properties) and in the shared settings file under "<productKey>.passed" / ".hints".
class Progress
{
public:
    Progress (juce::ValueTree& sessionState, juce::String productKey) : ui (sessionState), key (std::move (productKey)) {}

    bool isPassed (const juce::String& code) const
    {
        return split (ui.getProperty ("passed").toString()).contains (code)
            || split (ZoomPrefs::file().getValue (key + ".passed")).contains (code);
    }

    void markPassed (const juce::String& code)
    {
        auto local = split (ui.getProperty ("passed").toString()); local.addIfNotAlreadyThere (code);
        ui.setProperty ("passed", local.joinIntoString (","), nullptr);
        auto global = split (ZoomPrefs::file().getValue (key + ".passed")); global.addIfNotAlreadyThere (code);
        ZoomPrefs::file().setValue (key + ".passed", global.joinIntoString (","));
        ZoomPrefs::file().saveIfNeeded();
    }

    /** Hints: stored as "code:n,code:n". Keeps the maximum seen. */
    int hintsUsed (const juce::String& code) const { return hintFrom (ZoomPrefs::file().getValue (key + ".hints"), code); }

    void noteHints (const juce::String& code, int n)
    {
        const juce::String all = ZoomPrefs::file().getValue (key + ".hints");
        if (hintFrom (all, code) >= n) return;
        juce::StringArray items = split (all), out;
        for (auto& s : items) if (! s.startsWith (code + ":")) out.add (s);
        out.add (code + ":" + juce::String (n));
        ZoomPrefs::file().setValue (key + ".hints", out.joinIntoString (","));
        ZoomPrefs::file().saveIfNeeded();
    }

private:
    static juce::StringArray split (const juce::String& s) { return juce::StringArray::fromTokens (s, ",", ""); }
    static int hintFrom (const juce::String& all, const juce::String& code)
    {
        for (auto& s : split (all)) if (s.startsWith (code + ":")) return s.fromFirstOccurrenceOf (":", false, false).getIntValue();
        return 0;
    }
    juce::ValueTree& ui;
    juce::String key;
};
} // namespace jpk::lab
