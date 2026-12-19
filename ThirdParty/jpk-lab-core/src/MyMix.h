#pragma once
// jpk-lab-core — "My Mix" mode shared by the Mix Study Note plugins (MSN010 ... MSN065).
//   Two modes per plugin instance: My Mix (the plugin as a real processor on your own track: no problem, no judging,
//   only meters and guide lamps) and Lessons (missions and judging). My Mix is the default in a DAW.
//   Product-specific content (which tools, which guide lamps) stays in the product.
#include "ScalingEditor.h"   // ZoomPrefs::file() — the shared JPK settings file
#include "LabMission.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <initializer_list>

namespace jpk::lab
{
enum class Mode { MyMix = 0, Lessons = 1 };

inline const char* modeName (Mode m, bool ja) { return m == Mode::MyMix ? (ja ? "自分の曲" : "My Mix") : (ja ? "練習" : "Lessons"); }

/** Which mode a plugin starts in. DAW: My Mix (also when a saved session is reopened), Standalone: Lessons.
    Setting "MSN.openInLessons" (shared JPK settings file) makes a DAW open in Lessons as well (for teaching). */
struct ModePrefs
{
    static bool openInLessons() { return ZoomPrefs::file().getBoolValue ("MSN.openInLessons", false); }
    static void setOpenInLessons (bool b) { ZoomPrefs::file().setValue ("MSN.openInLessons", b); ZoomPrefs::file().saveIfNeeded(); }
    static Mode startMode (bool standalone) { return (standalone || openInLessons()) ? Mode::Lessons : Mode::MyMix; }
};

//==============================================================================
// Guide lamps (My Mix): a hint, never a score. Each lamp carries a one-line reason.
enum class Lamp { Off, Green, Yellow, Red };

inline juce::Colour lampColour (Lamp l)
{
    switch (l)
    {
        case Lamp::Green:  return juce::Colour (0xff7bd88f);
        case Lamp::Yellow: return juce::Colour (0xffe8c15a);
        case Lamp::Red:    return juce::Colour (0xffe5785a);
        default:           return juce::Colour (0xff4a505b);
    }
}

struct GuideItem
{
    Text name;
    juce::String value;      // formatted number with unit ("" = none)
    Lamp lamp = Lamp::Off;
    Text reason;             // one line, shown when the lamp is yellow or red
};

//==============================================================================
// Track role (chosen per instance; "not set" = guide lamps that need a role are not shown).
enum class Role { None = 0, Kick, Snare, HiHat, Bass, Vocal, Inst, Bus, Mix, DrumBus };   // append only: indices are saved in DAW sessions
constexpr int kNumRoles = 10;
inline const char* roleName (int r, bool ja)
{
    static const char* j[kNumRoles] { "未設定", "Kick", "Snare", "Hi-Hat", "Bass", "Vocal", "Inst", "Bus", "Mix", "ドラムバス（ループ）" };
    static const char* e[kNumRoles] { "Not set", "Kick", "Snare", "Hi-Hat", "Bass", "Vocal", "Inst", "Bus", "Mix", "Drum Bus (Loop)" };
    return (ja ? j : e)[std::clamp (r, 0, kNumRoles - 1)];
}
/** Kick, Snare, Bass and Vocal sit in the centre by convention. */
inline bool isCentreRole (int r) { return r == (int) Role::Kick || r == (int) Role::Snare || r == (int) Role::Bass || r == (int) Role::Vocal; }

//==============================================================================
// My Mix snapshot: while Lessons borrows the tool parameters, your values are kept in the session state
// (a string property of the UI tree) and written back when you return to My Mix. A session saved in Lessons
// therefore keeps your mix, and reopens in My Mix with it.
struct MyMixSnapshot
{
    static constexpr const char* kProp = "mySnapshot";

    static bool has (const juce::ValueTree& ui) { return ui.hasProperty (kProp); }

    static void save (juce::AudioProcessorValueTreeState& apvts, juce::ValueTree& ui, const juce::StringArray& ids)
    {
        juce::StringArray parts;
        for (auto& id : ids)
            if (auto* p = apvts.getParameter (id)) parts.add (id + "=" + juce::String (p->getValue(), 6));
        ui.setProperty (kProp, parts.joinIntoString (";"), nullptr);
    }
    static void save (juce::AudioProcessorValueTreeState& apvts, juce::ValueTree& ui, std::initializer_list<const char*> ids)
    {
        juce::StringArray a;
        for (auto* id : ids) a.add (id);
        save (apvts, ui, a);
    }

    /** Writes the saved values back and forgets the snapshot. Returns false when there was none. */
    static bool restore (juce::AudioProcessorValueTreeState& apvts, juce::ValueTree& ui)
    {
        if (! has (ui)) return false;
        const auto text = ui.getProperty (kProp).toString();
        ui.removeProperty (kProp, nullptr);
        for (const auto& item : juce::StringArray::fromTokens (text, ";", ""))
        {
            const int eq = item.indexOfChar ('=');
            if (eq <= 0) continue;
            if (auto* p = apvts.getParameter (item.substring (0, eq).trim()))
                p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, item.substring (eq + 1).getFloatValue()));
        }
        return true;
    }
};
} // namespace jpk::lab
