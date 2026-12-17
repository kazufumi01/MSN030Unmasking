// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
#include "LabMission.h"
#include <array>
#include <vector>

// MSN030 Unmasking: the 4 missions of v0.1 (Study Note beginner 6 "space EQ"). All numbers are PROVISIONAL until calibrated on the demo loops.
// Track A stays as it is (the track that should be heard). The EQ is on track B (the one that is in the way).
// "Overlap" = the 4 neighbouring 1/3-octave bands where both tracks are strongest inside the mission's search range (found from the audio).
// Tolerances are the "advanced" ones; jpk::lab::toleranceScale() widens them for intermediate and beginner.
namespace um
{
using jpk::lab::Text;

enum class Metric { Reduce, OffBand };

struct Goal { Metric m; Text name; const char* unit; float ref, tol; int decimals; };

struct Mission
{
    const char* code;
    Text title, task;
    unsigned stemsA, stemsB;      // bit mask of StemSynth stems (0 kick, 1 bass, 2 snare+shaker, 3 lead)
    double searchLo, searchHi;    // Hz: where the overlap is looked for
    std::array<bool, 4> bandFree; // low shelf, peak 1, peak 2, high shelf
    bool needsBypass;
    std::vector<Goal> goals;
    std::array<Text, 3> hints;
    Text trackA, trackB;
};

inline const std::array<Mission, 4>& missions()
{
    using M = Metric;
    static const std::array<Mission, 4> t { {
        { "3-1", { "低域のかぶり：キックとベース", "Low-end overlap: kick and bass" },
          { "キック（A）とベース（B）が低域でかぶっています。Peak 1 だけで、かぶっている帯域のベースを約4.5 dB下げ、ほかの帯域は変えないようにする。", "Kick (A) and bass (B) overlap in the low end. Use Peak 1 alone to take the bass down by about 4.5 dB where they overlap, and leave the rest alone." },
          1u << 0, 1u << 1, 40.0, 250.0, { false, true, false, false }, false,
          { { M::Reduce, { "かぶり帯域でBが下がった量", "Cut on B where they overlap" }, "dB", 4.5f, 1.5f, 1 }, { M::OffBand, { "ほかの帯域の変化（最大）", "Change elsewhere (max)" }, "dB", 0.75f, 0.75f, 1 } },
          { { { "グラフで A と B が両方とも大きい帯域が「かぶり」です。", "The band where both A and B are strong in the graph is the overlap." },
              { "Peak 1 の Freq をかぶりの中心に、Gain を マイナスにして、Q で幅を合わせる。", "Put Peak 1's Freq on the middle of the overlap, give it a negative Gain, and set the width with Q." },
              { "Gain −4〜−6 dB、Q 0.8〜1.5 あたりから探す。", "Try Gain −4 to −6 dB and Q 0.8 to 1.5." } } },
          { "キック", "Kick" }, { "ベース", "Bass" } },
        { "3-2", { "中高域のかぶり：リードとスネア", "Upper-mid overlap: lead and snare" },
          { "リード（A）とスネア／シェイカー（B）が中高域でかぶっています。Peak 2 だけで、かぶっている帯域のBを約4.5 dB下げる。", "Lead (A) and snare/shaker (B) overlap in the upper mids. Use Peak 2 alone to take B down by about 4.5 dB where they overlap." },
          1u << 3, 1u << 2, 1500.0, 10000.0, { false, false, true, false }, false,
          { { M::Reduce, { "かぶり帯域でBが下がった量", "Cut on B where they overlap" }, "dB", 4.5f, 1.5f, 1 }, { M::OffBand, { "ほかの帯域の変化（最大）", "Change elsewhere (max)" }, "dB", 0.75f, 0.75f, 1 } },
          { { { "リードの声（音）の芯がある帯域を、スネア側が邪魔しています。", "B sits on the band where the core of the lead lives." },
              { "Peak 2 を動かしながら、グラフで B の山とA の山が重なる所を探す。", "Move Peak 2 and look for where the humps of A and B coincide." },
              { "Gain −4〜−6 dB、Q 0.8〜1.5 あたりから探す。", "Try Gain −4 to −6 dB and Q 0.8 to 1.5." } } },
          { "リード", "Lead" }, { "スネア／シェイカー", "Snare / shaker" } },
        { "3-3", { "低中域のにごり：リードとベース", "Low-mid mud: lead and bass" },
          { "リード（A）とベース（B）が低中域でかぶっています。Peak 1 と Peak 2 を使い、かぶっている帯域のBを約4.5 dB下げる。広くかぶる時は2つで受け持ってもよい。", "Lead (A) and bass (B) overlap in the low mids. Use Peak 1 and Peak 2 to take B down by about 4.5 dB where they overlap. Two bands can share a wide overlap." },
          1u << 3, 1u << 1, 150.0, 1000.0, { false, true, true, false }, false,
          { { M::Reduce, { "かぶり帯域でBが下がった量", "Cut on B where they overlap" }, "dB", 4.5f, 1.5f, 1 }, { M::OffBand, { "ほかの帯域の変化（最大）", "Change elsewhere (max)" }, "dB", 0.75f, 0.75f, 1 } },
          { { { "ベースの基音を削りすぎると、細くなります。かぶる所だけを狙う。", "Cutting the bass fundamental too much makes it thin. Aim only at the overlap." },
              { "1つで足りない時は、2つの Peak を隣り合わせに置く。", "If one band is not enough, put the two peaks side by side." },
              { "Gain −4 dB、Q 1.5 前後を2つ並べる。", "Two bands at −4 dB, Q about 1.5." } } },
          { "リード", "Lead" }, { "ベース", "Bass" } },
        { "3-4", { "まとめ：リードの居場所を空ける", "Wrap-up: make room for the lead" },
          { "リード（A）に対して、伴奏すべて（B：キック＋ベース＋スネア）の、かぶっている帯域を約4.5 dB下げる。4つのバンドが使える。Bypass と聴き比べる。", "Make room for the lead (A): take the whole backing (B: kick + bass + snare) down by about 4.5 dB where it overlaps. All 4 bands are free. Compare with Bypass." },
          1u << 3, (1u << 0) | (1u << 1) | (1u << 2), 200.0, 5000.0, { true, true, true, true }, true,
          { { M::Reduce, { "かぶり帯域でBが下がった量", "Cut on B where they overlap" }, "dB", 4.5f, 1.5f, 1 }, { M::OffBand, { "ほかの帯域の変化（最大）", "Change elsewhere (max)" }, "dB", 0.75f, 0.75f, 1 } },
          { { { "かぶりは一か所とは限りません。グラフの全体を見る。", "The overlap is not always in one place. Look at the whole graph." },
              { "シェルフは広い範囲、Peak は狭い範囲に向いています。", "Shelves are for wide ranges, peaks for narrow ones." },
              { "Peak 1つで −4〜−6 dB、Q 1.0 前後。ほかのバンドは0 dBのままでもよい。", "A single peak at −4 to −6 dB, Q about 1, is enough; the other bands may stay at 0 dB." } } },
          { "リード", "Lead" }, { "伴奏（キック＋ベース＋スネア）", "Backing (kick + bass + snare)" } },
    } };
    return t;
}
// "Reveal": a worked answer (measured on the five demo loops; differs a little by style)
inline Text answerAt (int i)
{
    static const Text a[4] {
        { "例：Peak 1 を かぶりの中心、Gain −4〜−6 dB、Q 1 前後。", "Example: Peak 1 on the middle of the overlap, Gain −4 to −6 dB, Q about 1." },
        { "例：Peak 2 を かぶりの中心、Gain −4〜−6 dB、Q 1 前後。", "Example: Peak 2 on the middle of the overlap, Gain −4 to −6 dB, Q about 1." },
        { "例：Peak 1・2 を かぶりの中に並べ、Gain −4 dB、Q 1.5 前後。", "Example: Peaks 1 and 2 side by side inside the overlap, Gain −4 dB, Q about 1.5." },
        { "例：かぶりの中心に Peak −4〜−6 dB、Q 1 前後。", "Example: a Peak of −4 to −6 dB, Q about 1, on the middle of the overlap." } };
    return a[(size_t) juce::jlimit (0, 3, i)];
}
inline const Mission& missionAt (int i) { return missions()[(size_t) juce::jlimit (0, (int) missions().size() - 1, i)]; }
}
