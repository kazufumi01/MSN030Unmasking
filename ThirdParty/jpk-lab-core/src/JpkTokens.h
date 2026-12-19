// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// JPK "Flat Instrument" design tokens (spec: ~/Developer/_design/jpk-component-spec-v1.md, sections 1 and 2).
// Everything lives in jpk::flat so the older look (LabLookAndFeel.h, namespace ui) is untouched. Products 010-080 keep using the old look.
#include <juce_graphics/juce_graphics.h>

namespace jpk::flat
{
namespace col
{
inline const juce::Colour bg       (0xff0e1115);   // window
inline const juce::Colour panel    (0xff151a21);   // panel
inline const juce::Colour raised   (0xff222a35);   // buttons, inputs
inline const juce::Colour line     (0xff2b3542);   // ticks, rules
inline const juce::Colour ring     (0xff1c242e);   // empty arc, grid, bar track
inline const juce::Colour selected (0xff3b485a);   // selected button ground (+ white dot)
inline const juce::Colour bar      (0xff2b3542);   // top bar ground
inline const juce::Colour barBtn   (0xff1c242e);   // top bar button
inline const juce::Colour barSel   (0xff4b5a6e);   // top bar selected button
inline const juce::Colour text     (0xffe8eaed);   // body and values (about 14:1 on panel)
inline const juce::Colour sub      (0xffa3b1c2);   // labels (about 7.8:1)
inline const juce::Colour data     (0xff8be9ff);   // main graph line / fill (fill alpha .22)
inline const juce::Colour target   (0xffffb84d);   // targets, pass criteria
inline const juce::Colour gr       (0xffff6b5e);   // gain reduction, warning
inline const juce::Colour hotBg    (0xffe8eaed);   // STOP / DEMO only: the brightest element on screen
inline const juce::Colour hotFg    (0xff0e1115);
}

namespace dim
{
constexpr int outerX = 24, outerTop = 16, panelGap = 16, panelPad = 16, grid = 8;   // 1240x700 reference; part sizes are shared by all products
constexpr int barH = 44, btnH = 32, btnGap = 2, groupGap = 12, hotBox = 52, chip = 22;
constexpr int leftW = 272, rightW = 280;
constexpr int knobL = 84, knobM = 68, knobS = 52;            // arc knob outer diameters
constexpr int arcL = 7, arcM = 6, arcS = 5;                   // arc stroke widths
constexpr float valL = 24.0f, valM = 22.0f, valS = 18.0f;     // knob value text
constexpr int meterBarW = 26, meterPitch = 42;               // vertical meters
}

// ---- type -------------------------------------------------------------------------------------------------------------
// Inter / Plex Mono are not bundled yet (unresolved): sans falls back to the system UI face (Hiragino Sans keeps Japanese consistent), mono to Menlo / Consolas.
inline juce::Font sans (float px, bool bold = false)
{
   #if JUCE_MAC
    return juce::Font (juce::FontOptions().withName ("Hiragino Sans").withStyle (bold ? "W6" : "W4").withHeight (px));   // W3 is too thin on a dark ground
   #else
    return juce::Font (juce::FontOptions (px, bold ? juce::Font::bold : juce::Font::plain));
   #endif
}
inline juce::Font mono (float px, bool bold = false)
{
   #if JUCE_MAC
    return juce::Font (juce::FontOptions ("Menlo", px, bold ? juce::Font::bold : juce::Font::plain));
   #elif JUCE_WINDOWS
    return juce::Font (juce::FontOptions ("Consolas", px, bold ? juce::Font::bold : juce::Font::plain));
   #else
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), px, bold ? juce::Font::bold : juce::Font::plain));
   #endif
}
/** Label face: 11 px, bold, tracked .12 em, drawn in capitals. */
inline juce::Font caps (float px = 11.0f, float tracking = 0.12f) { return sans (px, true).withExtraKerningFactor (tracking); }

inline float textWidth (const juce::Font& f, const juce::String& s)
{
    juce::GlyphArrangement ga; ga.addLineOfText (f, s, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}
}
