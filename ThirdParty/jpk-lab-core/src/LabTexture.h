// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// Panel texture for the Lab series (decided 12/17): dark powder coat (matte fine grain) with an extremely faint horizontal hairline.
//   - One 256x256 tile, generated once from a fixed seed (no image files, so the same look on every platform).
//   - It is laid over PANEL GROUND ONLY (never over buttons, text, meters or the VU face).
//   - Strength: lightness change stays inside about +-4 % of the full range at kTextureStrength = 1.
//   - Screws: four corners of the window only. No wood, no other parts.
#include <juce_graphics/juce_graphics.h>

namespace ui
{
/** 0 = off, 1 = the agreed strength. Change here to tune every product at once. */
constexpr float kTextureStrength = 1.0f;

inline juce::Image makePanelTile()
{
    constexpr int N = 256;
    juce::Image img (juce::Image::ARGB, N, N, true);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    uint32_t s = 0x1d2026a5u;                                   // fixed seed
    auto rnd = [&s] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s & 0xffffff) / (float) 0xffffff; };
    for (int y = 0; y < N; ++y)
    {
        // hairline: 4 px period, 1-2 px features, much fainter than the grain (white 6, black 16, white 4 of 255, scaled down)
        const int m = y % 4;
        const float hair = m == 0 ? 0.0235f : m == 1 ? -0.063f : m == 2 ? 0.0157f : 0.0f;
        for (int x = 0; x < N; ++x)
        {
            const float n = (rnd() + rnd()) - 1.0f;             // -1..1, bell shaped: mostly small, few strong grains
            float v = 0.040f * n + 0.45f * hair;                // signed: + lightens, - darkens
            v *= kTextureStrength;
            const juce::Colour c = v >= 0.0f ? juce::Colours::white.withAlpha (juce::jlimit (0.0f, 0.05f, v))
                                             : juce::Colours::black.withAlpha (juce::jlimit (0.0f, 0.25f, -v * 4.5f));   // black needs more alpha for the same step on a dark ground
            bd.setPixelColour (x, y, c);
        }
    }
    return img;
}

inline const juce::Image& panelTile() { static const juce::Image t = makePanelTile(); return t; }

/** Draws the texture over a panel ground. Call right after filling the panel colour, before borders, accents and content. */
inline void paintPanelTexture (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    if (kTextureStrength <= 0.0f || r.isEmpty()) return;
    juce::Graphics::ScopedSaveState ss (g);
    g.setTiledImageFill (panelTile(), 0, 0, 1.0f);
    g.fillRoundedRectangle (r, corner);
}

/** Four screws, one per corner of `bounds` (the whole window). */
inline void paintCornerScrews (juce::Graphics& g, juce::Rectangle<float> bounds, float inset = 7.0f, float d = 9.0f)
{
    const juce::Point<float> pts[] { { bounds.getX() + inset, bounds.getY() + inset }, { bounds.getRight() - inset - d, bounds.getY() + inset },
                                     { bounds.getX() + inset, bounds.getBottom() - inset - d }, { bounds.getRight() - inset - d, bounds.getBottom() - inset - d } };
    for (int i = 0; i < 4; ++i)
    {
        const juce::Rectangle<float> c (pts[i].x, pts[i].y, d, d);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9bec5), c.getX() + d * 0.35f, c.getY() + d * 0.3f, juce::Colour (0xff4b5058), c.getRight(), c.getBottom(), true));
        g.fillEllipse (c);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        const float a = 0.6f + 0.9f * (float) i;                 // each screw's slot at its own angle
        const auto mid = c.getCentre();
        g.drawLine (mid.x - std::cos (a) * d * 0.36f, mid.y - std::sin (a) * d * 0.36f, mid.x + std::cos (a) * d * 0.36f, mid.y + std::sin (a) * d * 0.36f, 1.1f);
    }
}
}
