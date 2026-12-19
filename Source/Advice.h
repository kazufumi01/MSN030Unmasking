// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// Overlap advice table (My Mix). One short sentence per pair of roles and frequency range, in Japanese and English.
// EDIT THE WORDING HERE: the first entry whose roles (either order) and range match the overlap is used; the generic ones at the end catch the rest.
// "{F}" is replaced with the centre of the overlap (e.g. "80 Hz"). Every text says it is a rule of thumb and leaves the choice (which track to cut) to the user.
#include "MyMix.h"
#include <cmath>

namespace unm_adv
{
using R = jpk::lab::Role;
constexpr int kAny = -1;

struct Entry { int roleA, roleB; double lo, hi; int target; float db; const char* ja; const char* en; };   // target: the role the APPLY button changes (kAny = this track); db: the cut it applies

inline const Entry* table (int& n)
{
    static const Entry t[] {
        // ---- Kick / Snare / Hi-Hat / Drum Bus (Loop) with Bass ----
        { (int) R::Kick, (int) R::Bass, 35, 160, (int) R::Bass, -3.0f,
          "目安：Bass の 80 Hz 付近を Peak で −2〜−4 dB（Q 1.0）、または Kick の 60 Hz 付近を +2 dB。どちらを削るかは曲次第です。",
          "Rule of thumb: Peak on Bass near 80 Hz, -2 to -4 dB (Q 1.0), or lift Kick near 60 Hz by +2 dB. Which one gives way depends on the song." },
        { (int) R::DrumBus, (int) R::Bass, 35, 200, (int) R::DrumBus, -2.0f,
          "目安：Drum Bus (Loop) の 60〜100 Hz を −2〜−3 dB（Low Shelf か広い Peak）、または Bass の {F} 付近を −2 dB。キックの低音がループに入っている場合の候補です。",
          "Rule of thumb: Low Shelf or wide Peak on Drum Bus (Loop) at 60-100 Hz, -2 to -3 dB, or Bass near {F} -2 dB. Likely when the loop carries the kick's low end." },
        { (int) R::Snare, (int) R::Bass, 100, 300, (int) R::Bass, -2.0f,
          "目安：Bass の 200 Hz 付近を −2〜−3 dB（Q 1.2）。Snare の胴鳴り（約 200 Hz）を残したいときの候補です。",
          "Rule of thumb: Bass near 200 Hz, -2 to -3 dB (Q 1.2), to keep the snare's body (about 200 Hz)." },
        { (int) R::Kick, (int) R::Snare, 80, 350, (int) R::Kick, -2.0f,
          "目安：Snare の 100〜150 Hz を High Pass か Low Shelf で −3 dB、または Kick の 250 Hz 付近を −2 dB。",
          "Rule of thumb: High Pass or Low Shelf on Snare at 100-150 Hz, -3 dB, or Kick near 250 Hz, -2 dB." },
        // ---- Vocal ----
        { (int) R::Vocal, (int) R::Inst, 150, 600, (int) R::Inst, -2.0f,
          "目安：Inst の {F} 付近を −2〜−3 dB（Q 1.0）。こもりの帯域です。Vocal 側を削る前に Inst を試す候補です。",
          "Rule of thumb: Inst near {F}, -2 to -3 dB (Q 1.0). This is the muddy range; try Inst before Vocal." },
        { (int) R::Vocal, (int) R::Inst, 1000, 6000, (int) R::Inst, -2.0f,
          "目安：Inst の 2〜4 kHz を −2〜−3 dB（Q 0.8）で Vocal の抜けを作る。逆に Vocal の {F} を +1〜2 dB でも可。",
          "Rule of thumb: Inst at 2-4 kHz, -2 to -3 dB (Q 0.8) to let Vocal through; or Vocal near {F}, +1 to +2 dB." },
        { (int) R::Vocal, (int) R::DrumBus, 1000, 6000, (int) R::DrumBus, -1.5f,
          "目安：Drum Bus (Loop) の 2〜4 kHz を −1〜−2 dB（Q 0.8）。Vocal の子音が埋もれるときの候補です。",
          "Rule of thumb: Drum Bus (Loop) at 2-4 kHz, -1 to -2 dB (Q 0.8) when Vocal consonants get buried." },
        { (int) R::Vocal, (int) R::Snare, 1000, 6000, (int) R::Snare, -2.0f,
          "目安：Snare の 3 kHz 付近を −2 dB、または Vocal の 3 kHz 付近を +1〜2 dB。",
          "Rule of thumb: Snare near 3 kHz, -2 dB, or Vocal near 3 kHz, +1 to +2 dB." },
        { (int) R::Vocal, (int) R::Bass, 80, 400, (int) R::Bass, -2.0f,
          "目安：Bass の 200 Hz 付近を −2〜−3 dB（Q 1.2）、または Vocal の 100 Hz 以下を High Pass。",
          "Rule of thumb: Bass near 200 Hz, -2 to -3 dB (Q 1.2), or High Pass Vocal below 100 Hz." },
        { (int) R::Vocal, (int) R::HiHat, 3000, 14000, (int) R::HiHat, -2.0f,
          "目安：Hi-Hat の 5〜8 kHz を −2 dB（High Shelf でも可）。Vocal の歯擦音と重なる帯域です。",
          "Rule of thumb: Hi-Hat at 5-8 kHz, -2 dB (a High Shelf also works). It collides with Vocal sibilance." },
        // ---- Bass / Inst / Hi-Hat ----
        { (int) R::Bass, (int) R::Inst, 60, 400, (int) R::Inst, -2.0f,
          "目安：Inst の 100 Hz 以下を High Pass、または Inst の {F} 付近を −2〜−3 dB。Bass の土台を残す方向です。",
          "Rule of thumb: High Pass Inst below 100 Hz, or Inst near {F}, -2 to -3 dB. This keeps Bass as the foundation." },
        { (int) R::DrumBus, (int) R::Inst, 150, 800, (int) R::Inst, -2.0f,
          "目安：Inst の {F} 付近を −2 dB（Q 1.0）、または Drum Bus (Loop) の 300 Hz 付近を −2 dB。",
          "Rule of thumb: Inst near {F}, -2 dB (Q 1.0), or Drum Bus (Loop) near 300 Hz, -2 dB." },
        { (int) R::DrumBus, (int) R::Inst, 2000, 8000, (int) R::Inst, -1.5f,
          "目安：Inst の 3〜5 kHz を −1〜−2 dB、または Drum Bus (Loop) の High Shelf（8 kHz〜）で −1 dB。",
          "Rule of thumb: Inst at 3-5 kHz, -1 to -2 dB, or a High Shelf on Drum Bus (Loop) from 8 kHz, -1 dB." },
        { (int) R::HiHat, (int) R::Inst, 4000, 16000, (int) R::Inst, -1.5f,
          "目安：Inst の 8 kHz 以上を High Shelf で −1〜−2 dB、または Hi-Hat の {F} 付近を −2 dB。",
          "Rule of thumb: High Shelf on Inst from 8 kHz, -1 to -2 dB, or Hi-Hat near {F}, -2 dB." },
        { (int) R::HiHat, (int) R::Snare, 2000, 12000, (int) R::HiHat, -2.0f,
          "目安：Hi-Hat の 3〜5 kHz を −2 dB、または Snare の 5 kHz 付近を −1〜−2 dB。",
          "Rule of thumb: Hi-Hat at 3-5 kHz, -2 dB, or Snare near 5 kHz, -1 to -2 dB." },
        // ---- Bus / Mix: the whole, so adjust the single track against it ----
        { (int) R::Mix, kAny, 20, 20000, kAny, -2.0f,
          "目安：Mix は全体の音です。{F} 付近で重なっている個別トラックの側を −1〜−3 dB（Q 1.0）で調整してください。Mix 側の EQ は最後の手段です。",
          "Rule of thumb: Mix is the whole sound. Adjust the single track that sits near {F}, -1 to -3 dB (Q 1.0); EQ on Mix is the last resort." },
        { (int) R::Bus, kAny, 20, 20000, kAny, -2.0f,
          "目安：Bus の中で {F} 付近が重なっています。中のトラックの片方を −1〜−3 dB（Q 1.0）で調整する候補です。",
          "Rule of thumb: inside the Bus, two parts overlap near {F}. Try -1 to -3 dB (Q 1.0) on one of them." },
        // ---- generic, by range ----
        { kAny, kAny, 20, 150, kAny, -3.0f,
          "目安：低域（{F}）の重なり。片方を Low Shelf か Peak で −2〜−4 dB、または片方の 40〜60 Hz 以下を High Pass。",
          "Rule of thumb: low-end overlap ({F}). -2 to -4 dB on one of them (Low Shelf or Peak), or High Pass one below 40-60 Hz." },
        { kAny, kAny, 150, 600, kAny, -2.0f,
          "目安：低中域（{F}）の重なり。片方を −2〜−3 dB（Q 1.0）。こもりの原因になりやすい帯域です。",
          "Rule of thumb: low-mid overlap ({F}). -2 to -3 dB (Q 1.0) on one of them; this range tends to get muddy." },
        { kAny, kAny, 600, 2500, kAny, -2.0f,
          "目安：中域（{F}）の重なり。片方を −2〜−3 dB（Q 1.2）、もう片方を +1 dB で役割を分けます。",
          "Rule of thumb: midrange overlap ({F}). -2 to -3 dB (Q 1.2) on one and +1 dB on the other to split their roles." },
        { kAny, kAny, 2500, 7000, kAny, -2.0f,
          "目安：高中域（{F}）の重なり。片方を −2 dB（Q 0.8）。聴こえやすい帯域なので浅く広くかけます。",
          "Rule of thumb: upper-mid overlap ({F}). -2 dB (Q 0.8) on one; keep it shallow and wide, the ear is sensitive here." },
        { kAny, kAny, 7000, 20000, kAny, -1.5f,
          "目安：高域（{F}）の重なり。片方を High Shelf で −1〜−2 dB。",
          "Rule of thumb: high-end overlap ({F}). High Shelf on one of them, -1 to -2 dB." },
    };
    n = (int) (sizeof (t) / sizeof (t[0]));
    return t;
}

/** The advice entry for two roles and the centre of an overlap (Hz), or the generic one. Never null. */
inline const Entry* find (int roleA, int roleB, double centreHz)
{
    int n = 0; const Entry* t = table (n);
    auto has = [] (const Entry& e, int a, int b)
    {
        auto ok = [] (int want, int have) { return want == kAny || want == have; };
        return (ok (e.roleA, a) && ok (e.roleB, b)) || (ok (e.roleA, b) && ok (e.roleB, a));
    };
    for (int i = 0; i < n; ++i)
        if (centreHz >= t[i].lo && centreHz <= t[i].hi && has (t[i], roleA, roleB) && (t[i].roleA != kAny || t[i].roleB != kAny)) return &t[i];
    for (int i = 0; i < n; ++i)
        if (t[i].roleA == kAny && t[i].roleB == kAny && centreHz >= t[i].lo && centreHz <= t[i].hi) return &t[i];
    return &t[n - 1];
}
}
