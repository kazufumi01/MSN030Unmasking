// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// JPK "Flat Instrument" shared parts (spec v1.1). New look only: nothing here changes LabLookAndFeel.h or the ui:: namespace.
//   FlatButton (segment / hot / outline), ArcKnob (L/M/S), LessonPicker, vertical meters, flat needle VU, CreditLabel, FlatLookAndFeel, small paint helpers.
#include <juce_audio_utils/juce_audio_utils.h>
#include "JpkTokens.h"

namespace jpk::flat
{
// ---- paint helpers ------------------------------------------------------------------------------------------------------
inline void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour c = col::panel) { g.setColour (c); g.fillRect (r); }

inline void drawCaps (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Colour c = col::sub,
                      juce::Justification j = juce::Justification::centredLeft, float px = 11.0f)
{
    g.setColour (c); g.setFont (caps (px)); g.drawText (s.toUpperCase(), r, j, false);
}

inline void drawDot (juce::Graphics& g, float cx, float cy, float d, juce::Colour c) { g.setColour (c); g.fillEllipse (cx - d * 0.5f, cy - d * 0.5f, d, d); }

/** Text with **bold** runs, word-wrapped. */
inline void drawRich (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float px, juce::Colour c, juce::Colour boldC, int maxLines = 2)
{
    juce::AttributedString as; as.setWordWrap (juce::AttributedString::byWord); as.setLineSpacing (0.15f);
    bool bold = false;
    juce::String rest = s;
    while (true)
    {
        const int i = rest.indexOf ("**");
        const auto seg = i < 0 ? rest : rest.substring (0, i);
        if (seg.isNotEmpty()) as.append (seg, sans (px, bold), bold ? boldC : c);
        if (i < 0) break;
        rest = rest.substring (i + 2); bold = ! bold;
    }
    juce::TextLayout tl; tl.createLayout (as, r.getWidth(), r.getHeight());
    juce::ignoreUnused (maxLines);
    tl.draw (g, r.withTrimmedTop (juce::jmax (0.0f, (r.getHeight() - tl.getHeight()) * 0.5f)));
}

// ---- Mission step list ------------------------------------------------------------------------------------------------------
/** Splits a mission text into short steps (max `maxSteps`): "1)" / circled-digit markers first, otherwise sentences. */
inline std::vector<juce::String> splitSteps (const juce::String& text, int maxSteps = 4)
{
    std::vector<juce::String> parts;
    auto isCircled = [] (juce::juce_wchar c) { return c >= 0x2460 && c <= 0x2468; };
    juce::String cur; int marks = 0;
    const int n = text.length();
    for (int i = 0; i < n; ++i)
    {
        const auto c = text[i];
        const bool circled = isCircled (c);
        const bool digitParen = juce::CharacterFunctions::isDigit (c) && i + 1 < n && text[i + 1] == ')' && (i == 0 || text[i - 1] == ' ' || text[i - 1] == 0x3000);
        if (circled || digitParen)
        {
            if (marks > 0 && cur.trim().isNotEmpty()) parts.push_back (cur.trim());
            cur = {}; ++marks;
            if (digitParen) ++i;
            continue;
        }
        cur += juce::String::charToString (c);
    }
    if (cur.trim().isNotEmpty() && marks > 0) parts.push_back (cur.trim());
    if (marks < 2)
    {
        parts.clear(); cur = {};
        for (int i = 0; i < n; ++i)
        {
            const auto c = text[i];
            cur += juce::String::charToString (c);
            const bool end = c == 0x3002 || c == 0xFF01 || c == 0xFF1F || (c == '.' && (i + 1 >= n || text[i + 1] == ' ')) || c == '!';
            if (end) { if (cur.trim().isNotEmpty()) parts.push_back (cur.trim()); cur = {}; }
        }
        if (cur.trim().isNotEmpty()) parts.push_back (cur.trim());
    }
    for (auto& p : parts) p = p.trimCharactersAtEnd (juce::String::charToString (0x3002) + ".;").trim();
    while ((int) parts.size() > maxSteps) { parts[parts.size() - 2] += " " + parts.back(); parts.pop_back(); }
    return parts;
}

/** Wraps every occurrence of the given control names in ** (longest names first, no nesting). */
inline juce::String boldTerms (const juce::String& s, juce::StringArray terms)
{
    terms.sort (false);
    std::vector<juce::String> t (terms.begin(), terms.end());
    std::sort (t.begin(), t.end(), [] (const juce::String& a, const juce::String& b) { return a.length() > b.length(); });
    std::vector<char> mark ((size_t) s.length(), 0);
    for (const auto& term : t)
    {
        if (term.isEmpty()) continue;
        const int tl = term.length();
        for (int from = 0;;)
        {
            const int at = s.indexOf (from, term);
            if (at < 0 || at + tl > s.length()) break;           // indexOf can report a truncated match at the very end of s
            if (s.substring (at, at + tl) != term) { from = at + 1; continue; }
            from = at + tl;
            bool free = true;
            for (int k = at; k < at + tl; ++k) free = free && ! mark[(size_t) k];
            if (free) for (int k = at; k < at + tl; ++k) mark[(size_t) k] = 1;
        }
    }
    juce::String out; bool in = false;
    for (int i = 0; i < s.length(); ++i)
    {
        if (mark[(size_t) i] && ! in) { out += "**"; in = true; }
        if (! mark[(size_t) i] && in) { out += "**"; in = false; }
        out += juce::String::charToString (s[i]);
    }
    if (in) out += "**";
    return out;
}

/** Numbered step list (spec: 15 px text, 22 px square number chips, control names bold, max 4 steps, each at most 4 lines). */
class StepList
{
public:
    static constexpr float kPx = 15.0f;
    static constexpr int kGap = 8, kMaxLines = 4, kLineH = 22;
    void set (const juce::String& text, const juce::StringArray& terms = {}, int maxSteps = 4)
    {
        items.clear();
        for (auto& s : splitSteps (text, maxSteps)) items.push_back (boldTerms (s, terms));
    }
    void setSteps (const std::vector<juce::String>& v) { items = v; }
    bool empty() const { return items.empty(); }
    int size() const { return (int) items.size(); }
    int height (int width) const
    {
        int h = 0;
        for (int i = 0; i < size(); ++i) h += rowH (i, width) + (i > 0 ? kGap : 0);
        return h;
    }
    void paint (juce::Graphics& g, juce::Rectangle<int> r) const
    {
        for (int i = 0; i < size(); ++i)
        {
            const int h = rowH (i, r.getWidth());
            auto row = r.removeFromTop (h); r.removeFromTop (kGap);
            auto chip = row.removeFromLeft (dim::chip).removeFromTop (dim::chip);
            g.setColour (col::hotBg); g.fillRect (chip);
            g.setColour (col::hotFg); g.setFont (mono (12.0f, true)); g.drawText (juce::String (i + 1), chip, juce::Justification::centred, false);
            row.removeFromLeft (10);
            const auto lines = wrap (items[(size_t) i], (float) row.getWidth());
            const int top = row.getY() + juce::jmax (0, (dim::chip - (int) lines.size() * kLineH) / 2);
            for (size_t k = 0; k < lines.size(); ++k)
            {
                juce::AttributedString as; as.setWordWrap (juce::AttributedString::none);
                for (const auto& run : lines[k]) as.append (run.t, sans (kPx, run.bold), col::text);
                juce::TextLayout tl; tl.createLayout (as, 2000.0f);
                tl.draw (g, juce::Rectangle<float> ((float) row.getX(), (float) (top + (int) k * kLineH), (float) row.getWidth() + 40.0f, (float) kLineH));
            }
        }
    }
private:
    struct Run { juce::String t; bool bold; };
    std::vector<juce::String> items;
    static float cw (juce::juce_wchar c, bool bold)
    {
        juce::GlyphArrangement ga; ga.addLineOfText (sans (kPx, bold), juce::String::charToString (c), 0.0f, 0.0f);
        return ga.getBoundingBox (0, -1, true).getWidth() + (c == ' ' ? kPx * 0.28f : 0.0f);
    }
    /** Greedy wrap into runs per line: breaks after spaces (Latin) or between any characters (Japanese). Cut with an ellipsis after kMaxLines. */
    static std::vector<std::vector<Run>> wrap (const juce::String& s, float width)
    {
        struct Ch { juce::juce_wchar c; bool bold; float w; };
        std::vector<Ch> all; bool bold = false;
        for (int i = 0; i < s.length(); ++i)
        {
            if (s[i] == '*' && i + 1 < s.length() && s[i + 1] == '*') { bold = ! bold; ++i; continue; }
            all.push_back ({ s[i], bold, cw (s[i], bold) });
        }
        std::vector<std::vector<Ch>> lines (1); float x = 0.0f;
        auto noStart = [] (juce::juce_wchar c) { return c == 0x3001 || c == 0x3002 || c == 0xFF09 || c == 0xFF0C || c == ')' || c == ',' || c == '.' || c == 0x300D; };
        for (const auto& ch : all)
        {
            if (x + ch.w > width && ! lines.back().empty() && ! noStart (ch.c))
            {
                auto& cur = lines.back(); std::vector<Ch> carry;
                if (ch.c != ' ' && ch.c < 0x2E80)   // Latin word: move it to the next line
                {
                    int k = (int) cur.size();
                    while (k > 0 && cur[(size_t) k - 1].c != ' ' && cur[(size_t) k - 1].c < 0x2E80) --k;
                    if (k > 0) { carry.assign (cur.begin() + k, cur.end()); cur.erase (cur.begin() + k, cur.end()); }
                }
                lines.emplace_back (carry); x = 0.0f; for (const auto& c2 : carry) x += c2.w;
            }
            if (ch.c == ' ' && lines.back().empty()) continue;
            lines.back().push_back (ch); x += ch.w;
        }
        if ((int) lines.size() > kMaxLines)
        {
            lines.resize ((size_t) kMaxLines);
            auto& l = lines.back(); const float ew = cw (0x2026, false);
            float tw = 0.0f; for (const auto& c : l) tw += c.w;
            while (! l.empty() && tw + ew > width) { tw -= l.back().w; l.pop_back(); }
            l.push_back ({ 0x2026, false, ew });
        }
        std::vector<std::vector<Run>> out;
        for (auto& l : lines)
        {
            std::vector<Run> runs;
            for (const auto& c : l)
            {
                if (runs.empty() || runs.back().bold != c.bold) runs.push_back ({ {}, c.bold });
                runs.back().t += juce::String::charToString (c.c);
            }
            out.push_back (std::move (runs));
        }
        return out;
    }
    int rowH (int i, int width) const
    {
        const auto lines = wrap (items[(size_t) i], (float) (width - dim::chip - 10));
        return juce::jmax (dim::chip, (int) lines.size() * kLineH);
    }
};

// ---- FlatButton -----------------------------------------------------------------------------------------------------------
/** Segment / button. Panel skin: raised, selected = #3B485A + white dot. Bar skin: #1C242E, selected #4B5A6E. Hot: white ground (STOP / DEMO). Outline: 1 px line. Corners are square. */
class FlatButton : public juce::Button
{
public:
    enum class Skin { Panel, Bar, Hot, Outline };
    enum class Icon { None, Stop, Play, Retry, Prev, Next };
    FlatButton (const juce::String& label = {}, Skin s = Skin::Panel) : juce::Button (label), skin (s) { setButtonText (label); setWantsKeyboardFocus (false); }
    void setSkin (Skin s) { skin = s; repaint(); }
    void setIcon (Icon i) { icon = i; repaint(); }
    void setShowDot (bool b) { showDot = b; repaint(); }
    void setTracking (float em) { tracking = em; repaint(); }
    void setSmallCaption (const juce::String& s) { smallCaption = s; repaint(); }   // Hot square: the word under the icon (STOP / PLAY)

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat();
        const bool on = getToggleState(), en = isEnabled();
        juce::Colour bg, fg = col::text;
        switch (skin)
        {
            case Skin::Panel:   bg = on ? col::selected : col::raised; break;
            case Skin::Bar:     bg = on ? col::barSel : col::barBtn; break;
            case Skin::Hot:     bg = col::hotBg; fg = col::hotFg; break;
            case Skin::Outline: bg = juce::Colours::transparentBlack; break;
        }
        if (en && over && skin != Skin::Outline) bg = bg.brighter (0.08f);
        if (en && down) bg = skin == Skin::Hot ? bg.darker (0.12f) : (skin == Skin::Bar ? col::barSel : col::selected);
        if (bg.getAlpha() > 0) { g.setColour (bg); g.fillRect (r); }
        if (skin == Skin::Outline) { g.setColour ((on || down) ? col::selected : col::selected.brighter (0.1f)); g.drawRect (r, 1.0f); if (over && en) { g.setColour (col::text.withAlpha (0.06f)); g.fillRect (r.reduced (1.0f)); } }
        const float a = en ? 1.0f : 0.4f;

        if (icon != Icon::None)
        {
            const auto c = r.getCentre();
            g.setColour (fg.withMultipliedAlpha (a));
            if (skin == Skin::Hot && smallCaption.isNotEmpty())
            {
                const float s = 16.0f, cy = r.getCentreY() - 8.0f;
                if (icon == Icon::Stop) g.fillRect (c.x - s * 0.5f, cy - s * 0.5f, s, s);
                else { juce::Path p; p.addTriangle (c.x - s * 0.4f, cy - s * 0.55f, c.x - s * 0.4f, cy + s * 0.55f, c.x + s * 0.6f, cy); g.fillPath (p); }
                g.setFont (caps (11.0f, 0.08f)); g.drawText (smallCaption.toUpperCase(), r.withTop (r.getCentreY() + 6.0f).toNearestInt(), juce::Justification::centred, false);
            }
            else if (icon == Icon::Retry)   // arrow around: used inside the top bar before the word
            {
                const float rr = 5.0f; const float tw = textWidth (caps (11.0f, tracking), getButtonText().toUpperCase());
                const float x0 = c.x - (tw + 16.0f) * 0.5f;
                juce::Path p; p.addCentredArc (x0 + rr, c.y, rr, rr, 0.0f, 0.6f, 5.6f, true);
                g.strokePath (p, juce::PathStrokeType (1.5f));
                juce::Path t; const float ax = x0 + rr + std::sin (0.6f) * rr, ay = c.y - std::cos (0.6f) * rr;
                t.addTriangle (ax - 3.0f, ay - 1.0f, ax + 3.5f, ay - 2.5f, ax + 1.5f, ay + 3.0f); g.fillPath (t);
                g.setFont (caps (11.0f, tracking)); g.drawText (getButtonText().toUpperCase(), r.withTrimmedLeft (16.0f).toNearestInt(), juce::Justification::centred, false);
            }
            else   // prev / next: a small triangle
            {
                juce::Path p; const float s = 5.0f;
                if (icon == Icon::Prev) p.addTriangle (c.x + s * 0.6f, c.y - s, c.x + s * 0.6f, c.y + s, c.x - s * 0.8f, c.y);
                else                     p.addTriangle (c.x - s * 0.6f, c.y - s, c.x - s * 0.6f, c.y + s, c.x + s * 0.8f, c.y);
                g.fillPath (p);
            }
            return;
        }

        const auto font = caps (11.0f, tracking);
        const auto txt = getButtonText().toUpperCase();
        const float tw = textWidth (font, txt);
        const bool dot = on && showDot && skin != Skin::Hot;
        const float dotD = 7.0f, gap = 7.0f;
        const float gw = tw + (dot ? dotD + gap : 0.0f);
        float x = r.getCentreX() - gw * 0.5f;
        x = juce::jmax (x, 6.0f);   // the dot never leaves the button
        if (dot) { drawDot (g, x + dotD * 0.5f, r.getCentreY(), dotD, col::text.withMultipliedAlpha (a)); x += dotD + gap; }
        g.setColour (fg.withMultipliedAlpha (a)); g.setFont (font);
        g.drawText (txt, juce::Rectangle<float> (x, r.getY(), juce::jmax (0.0f, r.getRight() - 4.0f - x), r.getHeight()).toNearestInt(), juce::Justification::centredLeft, false);
    }
private:
    Skin skin; Icon icon = Icon::None; bool showDot = true; float tracking = 0.08f; juce::String smallCaption;
};

// ---- ArcKnob -----------------------------------------------------------------------------------------------------------------
/** Arc dial in three sizes (outer 84 / 68 / 52). A juce::Slider, so SliderAttachment works. Vertical drag, Shift = fine, double click = reset, click the number to type, drag the number up/down.
    Enabled: white arc + pointer. Disabled = LOCKED: sub colour and "• LOCKED". All sizes share one centre line and the same label rows (Slider area: kHeight). */
class ArcKnob : public juce::Slider
{
public:
    enum class Size { Large, Medium, Small };
    static constexpr int kDialBand = dim::knobL, kHeight = kDialBand + 10 + 28 + 18 + 16;
    explicit ArcKnob (Size s = Size::Medium) : size (s)
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        setWantsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    }
    void setDialSize (Size s) { size = s; repaint(); }
    int diameter() const { return size == Size::Large ? dim::knobL : size == Size::Medium ? dim::knobM : dim::knobS; }
    int arcWidth() const { return size == Size::Large ? dim::arcL : size == Size::Medium ? dim::arcM : dim::arcS; }
    float valuePx() const { return size == Size::Large ? dim::valL : size == Size::Medium ? dim::valM : dim::valS; }
    void setCaption (const juce::String& name, const juce::String& unit = {}) { caption = name; unitText = unit; repaint(); }
    void setBipolar (bool b) { bipolar = b; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const bool en = isEnabled();
        const float D = (float) diameter(), k = D / 84.0f, w = (float) arcWidth(), rr = D * 0.5f - w * 0.5f;
        const float cx = b.getCentreX(), cy = b.getY() + (float) kDialBand * 0.5f;
        const float a0 = -0.75f * juce::MathConstants<float>::pi, a1 = 0.75f * juce::MathConstants<float>::pi;
        const float p = (float) juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()));
        const float ang = a0 + p * (a1 - a0);
        juce::Path track; track.addCentredArc (cx, cy, rr, rr, 0.0f, a0, a1, true);
        g.setColour (col::ring); g.strokePath (track, juce::PathStrokeType (w));
        const float from = bipolar ? 0.0f : a0;
        if (std::abs (ang - from) > 0.002f)
        {
            juce::Path val; val.addCentredArc (cx, cy, rr, rr, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
            g.setColour (en ? juce::Colours::white : col::sub.withAlpha (0.85f)); g.strokePath (val, juce::PathStrokeType (w));
        }
        g.setColour (en ? col::text : col::sub);   // pointer: inner 13 to outer 34 (scaled for M / S)
        g.drawLine (cx + std::sin (ang) * 13.0f * k, cy - std::cos (ang) * 13.0f * k, cx + std::sin (ang) * 34.0f * k, cy - std::cos (ang) * 34.0f * k, 2.0f);

        if (editor == nullptr)
        {
            g.setColour (en ? col::text : col::sub); g.setFont (mono (valuePx()));
            g.drawText (getTextFromValue (getValue()).replace ("-", juce::String::fromUTF8 ("\xe2\x88\x92")), valueRect().toNearestInt(), juce::Justification::centred, false);
        }
        g.setColour (col::sub); g.setFont (sans (11.0f).withExtraKerningFactor (0.03f));
        auto nameR = juce::Rectangle<float> (b.getX(), valueRect().getBottom() + 1.0f, b.getWidth(), 16.0f).toNearestInt();
        g.drawText (caption + (unitText.isEmpty() ? juce::String() : " " + unitText), nameR, juce::Justification::centred, false);
        if (! en) { g.setFont (caps (11.0f, 0.08f)); g.drawText (juce::String::fromUTF8 ("\xe2\x80\xa2 LOCKED"), nameR.translated (0, 17), juce::Justification::centred, false); }
    }

    void mouseDown (const juce::MouseEvent& e) override { startValue = getValue(); dragged = false; juce::ignoreUnused (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! isEnabled() || e.mods.isPopupMenu() || e.getDistanceFromDragStartY() == 0) return;
        dragged = true;
        const double per = e.mods.isShiftDown() ? 1000.0 : 200.0;   // pixels for the whole range
        const double p0 = valueToProportionOfLength (startValue);
        setValue (proportionOfLengthToValue (juce::jlimit (0.0, 1.0, p0 - (double) e.getDistanceFromDragStartY() / per)), juce::sendNotificationSync);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! dragged && isEnabled() && ! e.mods.isPopupMenu() && valueRect().contains (e.position) && editor == nullptr) beginEdit();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (! isEnabled() || ! isDoubleClickReturnEnabled()) return;
        editor.reset();
        setValue (getDoubleClickReturnValue(), juce::sendNotificationSync);
        repaint();
    }
    void enablementChanged() override { repaint(); }
    void valueChanged() override { repaint(); }
    void focusOfChildComponentChanged (FocusChangeType) override {}

private:
    juce::Rectangle<float> valueRect() const { return { 0.0f, (float) kDialBand + 10.0f, (float) getWidth(), 28.0f }; }
    void beginEdit()
    {
        editor = std::make_unique<juce::TextEditor>();
        editor->setFont (mono (valuePx())); editor->setJustification (juce::Justification::centred);
        editor->setColour (juce::TextEditor::backgroundColourId, col::raised); editor->setColour (juce::TextEditor::textColourId, col::text);
        editor->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack); editor->setColour (juce::TextEditor::focusedOutlineColourId, col::selected);
        editor->setColour (juce::TextEditor::highlightColourId, col::selected);
        editor->setText (getTextFromValue (getValue()), false);
        editor->setBounds (valueRect().toNearestInt().withSizeKeepingCentre (juce::jmin (getWidth(), 96), 28));
        addAndMakeVisible (*editor);
        editor->onReturnKey = [this] { commit (true); };
        editor->onEscapeKey = [this] { commit (false); };
        editor->onFocusLost = [this] { commit (true); };
        editor->grabKeyboardFocus(); editor->selectAll();
    }
    void commit (bool apply)
    {
        if (editor == nullptr) return;
        if (apply) setValue (getValueFromText (editor->getText()), juce::sendNotificationSync);
        juce::Component::SafePointer<ArcKnob> sp (this);
        juce::MessageManager::callAsync ([sp] { if (sp != nullptr) { sp->editor.reset(); sp->repaint(); } });
        editor->setVisible (false);
    }
    Size size; juce::String caption, unitText; bool bipolar = false, dragged = false; double startValue = 0.0;
    std::unique_ptr<juce::TextEditor> editor;
};

// ---- LessonPicker ---------------------------------------------------------------------------------------------------------------
/** The middle of the lesson selector: "1-3  TITLE  ▪▪▪▪ ▾". Click opens a menu. Progress squares are 7 px: done = sub, current = white outline. */
class LessonPicker : public juce::Component
{
public:
    struct Item { juce::String code, title; bool passed = false; };
    std::function<void (int)> onSelect;
    void set (std::vector<Item> v, int sel) { items = std::move (v); selected = sel; repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        g.setColour (col::barBtn); g.fillRect (r);
        if (selected < 0 || selected >= (int) items.size()) return;
        const int n = (int) items.size(), sqW = n * 11 + 4;
        auto a = r.reduced (12, 0);
        a.removeFromRight (14);
        auto sq = a.removeFromRight (sqW);
        for (int i = 0; i < n; ++i)
        {
            const float x = (float) sq.getX() + (float) i * 11.0f, y = (float) sq.getCentreY() - 3.5f;
            if (i == selected) { g.setColour (juce::Colours::white); g.drawRect (x - 0.5f, y - 0.5f, 8.0f, 8.0f, 1.5f); }
            else { g.setColour (items[(size_t) i].passed ? col::sub : col::selected); g.fillRect (x, y, 7.0f, 7.0f); }
        }
        g.setColour (col::sub); { juce::Path t; const float cx = (float) getWidth() - 14.0f, cy = (float) getHeight() * 0.5f; t.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f); g.fillPath (t); }
        g.setColour (col::text); g.setFont (mono (13.0f, true));
        const auto code = items[(size_t) selected].code;
        auto codeR = a.removeFromLeft (44);
        g.drawText (code, codeR, juce::Justification::centredLeft, false);
        g.setFont (caps (11.0f)); g.drawFittedText (items[(size_t) selected].title.toUpperCase(), a.withTrimmedRight (6), juce::Justification::centredLeft, 1, 0.8f);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m;
        for (size_t i = 0; i < items.size(); ++i)
            m.addItem ((int) i + 1, items[i].code + "   " + items[i].title + (items[i].passed ? juce::String::fromUTF8 ("   \xe2\x9c\x93") : juce::String()), true, (int) i == selected);
        juce::Component::SafePointer<LessonPicker> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [sp] (int r) { if (sp != nullptr && r > 0 && sp->onSelect) sp->onSelect (r - 1); });
    }
    void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
private:
    std::vector<Item> items; int selected = 0;
};

// ---- vertical meters ------------------------------------------------------------------------------------------------------------
struct VBar
{
    juce::String value, name, unit;
    float frac = 0.0f;           // 0..1 along the bar
    bool fromTop = false;        // GR hangs from the top
    juce::Colour colour = col::text;
};
/** IN / GR / OUT bars: width 26, pitch 42, white (GR red). Number above the bar (mono 11), name and unit below. The bars span [top, bottom], the shared axis of the main graph (0 to -60 dB). */
inline void drawVBars (juce::Graphics& g, float x0, float top, float bottom, const std::vector<VBar>& bars)
{
    float x = x0;
    for (const auto& b : bars)
    {
        const float h = bottom - top;
        g.setColour (col::ring); g.fillRect (x, top, (float) dim::meterBarW, h);
        const float f = juce::jlimit (0.0f, 1.0f, b.frac);
        g.setColour (b.colour);
        if (b.fromTop) g.fillRect (x, top, (float) dim::meterBarW, h * f); else g.fillRect (x, bottom - h * f, (float) dim::meterBarW, h * f);
        const auto cell = juce::Rectangle<float> (x - 8.0f, 0.0f, (float) dim::meterBarW + 16.0f, 14.0f);
        g.setColour (col::text); g.setFont (mono (11.0f));
        g.drawText (b.value, cell.withY (top - 18.0f).toNearestInt(), juce::Justification::centred, false);
        g.setColour (col::sub); g.setFont (caps (11.0f, 0.08f));
        g.drawText (b.name, cell.withY (bottom + 5.0f).toNearestInt(), juce::Justification::centred, false);
        g.setFont (sans (11.0f)); g.drawText (b.unit, cell.withY (bottom + 20.0f).toNearestInt(), juce::Justification::centred, false);
        x += (float) dim::meterPitch;
    }
}

// ---- flat needle VU ---------------------------------------------------------------------------------------------------------------
struct VUTick { float pos; juce::String label; bool hot = false; };
struct VUSpec
{
    std::vector<VUTick> ticks;   // pos 0..1 along the arc (left to right)
    float hotFrom = -1.0f, hotTo = -1.0f;   // red zone (pos), -1 = none
    float needle = 0.0f;         // pos 0..1
    juce::String valueText;      // under the pivot (mono 22)
};
/** Flat VU face: dark arc, red hot zone, white needle with a round pivot, ticks with labels inside. Ballistics belong to the caller. */
/** scale = 1: the original look (labels inside the arc), unchanged for every product.
    scale > 1: only the geometry grows (arc radius, tick position and length, needle length); line widths and text sizes stay as they are.
    The tick labels then sit outside the arc (so the needle never covers them) and the face is anchored to the bottom of the area
    (pivot 36 px above it, value text below the pivot); the outer labels may reach up to ~10 px above the area's top. */
inline void drawFlatVU (juce::Graphics& g, juce::Rectangle<int> area, const VUSpec& s, float scale = 1.0f)
{
    const float half = 1.20f;   // half span in radians (about 138 degrees)
    const float W = (float) area.getWidth();
    const bool big = scale > 1.0f;
    const float R0 = juce::jmax (20.0f, juce::jmin (W * 0.5f - 24.0f, (float) area.getHeight() - 66.0f));
    const float Rr = big ? juce::jmin (R0 * scale, W * 0.5f - 44.0f) : R0;
    const juce::Point<float> pivot ((float) area.getCentreX(), big ? (float) area.getBottom() - 36.0f : (float) area.getY() + 24.0f + Rr);
    auto pt = [&] (float pos, float rad) { const float a = (pos * 2.0f - 1.0f) * half; return juce::Point<float> (pivot.x + rad * std::sin (a), pivot.y - rad * std::cos (a)); };
    juce::Path arc; arc.addCentredArc (pivot.x, pivot.y, Rr, Rr, 0.0f, -half, half, true);
    g.setColour (col::line); g.strokePath (arc, juce::PathStrokeType (5.0f));
    if (s.hotFrom >= 0.0f)
    {
        juce::Path hot; hot.addCentredArc (pivot.x, pivot.y, Rr, Rr, 0.0f, (s.hotFrom * 2.0f - 1.0f) * half, (s.hotTo * 2.0f - 1.0f) * half, true);
        g.setColour (col::gr); g.strokePath (hot, juce::PathStrokeType (5.0f));
    }
    const float k = big ? scale : 1.0f;   // tick geometry
    g.setFont (sans (11.0f));
    for (const auto& t : s.ticks)
    {
        g.setColour (t.hot ? col::gr : col::sub); g.drawLine ({ pt (t.pos, Rr + 4.0f * k), pt (t.pos, Rr + 9.0f * k) }, 1.5f);
        const auto c = pt (t.pos, big ? Rr + 9.0f * k + 11.0f : Rr - 15.0f);
        g.drawText (t.label, juce::Rectangle<float> (c.x - 18.0f, c.y - 7.0f, 36.0f, 14.0f).toNearestInt(), juce::Justification::centred, false);
    }
    const auto tip = pt (juce::jlimit (0.0f, 1.0f, s.needle), Rr + 2.0f);
    g.setColour (juce::Colours::white); g.drawLine ({ pivot, tip }, 3.0f);
    g.fillEllipse (pivot.x - 6.0f, pivot.y - 6.0f, 12.0f, 12.0f);
    g.setColour (col::text); g.setFont (mono (22.0f, true));
    g.drawText (s.valueText, juce::Rectangle<float> (area.toFloat().getX(), pivot.y + (big ? 10.0f : 12.0f), W, big ? 26.0f : 30.0f).toNearestInt(), juce::Justification::centred, false);
}

// ---- wrapped text with a real line height ---------------------------------------------------------------------------------------
/** Greedy wrap (spaces for Latin, any character for Japanese). */
inline std::vector<juce::String> wrapLines (const juce::Font& f, const juce::String& s, float width)
{
    std::vector<juce::String> out; juce::String cur;
    for (auto it = s.getCharPointer(); ! it.isEmpty(); ++it)
    {
        const auto c = *it;
        if (c == '\n') { out.push_back (cur); cur = {}; continue; }
        const auto t = cur + juce::String::charToString (c);
        if (textWidth (f, t) > width && cur.isNotEmpty())
        {
            const int sp = cur.lastIndexOfChar (' ');
            if (c != ' ' && sp > 0 && c < 0x2e80) { out.push_back (cur.substring (0, sp)); cur = cur.substring (sp + 1) + juce::String::charToString (c); }
            else { out.push_back (cur); cur = c == ' ' ? juce::String() : juce::String::charToString (c); }
        }
        else cur = t;
    }
    if (cur.isNotEmpty() || out.empty()) out.push_back (cur);
    return out;
}
/** Title / body text with a proper line height (default 1.4 x font size; 2-line titles are never cramped). Draws at most maxLines lines from the top of r. */
inline void drawLines (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Font f, juce::Colour c, int maxLines = 2, float lineMul = 1.4f)
{
    const auto lines = wrapLines (f, s, (float) r.getWidth());
    const float lh = f.getHeight() * lineMul;
    g.setColour (c); g.setFont (f);
    for (int i = 0; i < (int) lines.size() && i < maxLines; ++i)
        g.drawText (lines[(size_t) i], juce::Rectangle<float> ((float) r.getX(), (float) r.getY() + lh * (float) i, (float) r.getWidth(), lh).toNearestInt(), juce::Justification::centredLeft, false);
}

// ---- HelpBubble ---------------------------------------------------------------------------------------------------------------------
/** One hover help for everything: parameter names, buttons, switches, readout cells. Same look, follows the JA/EN setting and the HELP switch.
    Put it as the LAST child of the view, same bounds as the view (it never takes the mouse). attach() any component, or call showAt() for a painted cell. */
class HelpBubble : public juce::Component
{
public:
    std::function<bool()> isOn = [] { return true; };
    std::function<bool()> isJa = [] { return true; };
    HelpBubble() { setInterceptsMouseClicks (false, false); }
    ~HelpBubble() override { for (auto& e : entries) if (e.c != nullptr) e.c->removeMouseListener (this); }

    /** title may change at run time (HINT 1 / 3, STOP / PLAY): pass a function. */
    void attach (juce::Component& c, std::function<juce::String()> title, juce::String ja, juce::String en)
    { c.addMouseListener (this, false); entries.push_back ({ &c, std::move (title), std::move (ja), std::move (en) }); }
    void attach (juce::Component& c, const juce::String& title, juce::String ja, juce::String en)
    { attach (c, [title] { return title; }, std::move (ja), std::move (en)); }

    void showAt (juce::Rectangle<int> anchorInThis, const juce::String& title, const juce::String& body)
    { if (! isOn()) { hide(); return; } anchor = anchorInThis; t = title; b = body; repaint(); }
    void hide() { if (t.isNotEmpty() || b.isNotEmpty()) { t = {}; b = {}; repaint(); } }
    bool showing() const { return t.isNotEmpty(); }
    void previewFor (juce::Component& c) { for (auto& en : entries) if (en.c == &c) { showAt (getLocalArea (en.c, en.c->getLocalBounds()), en.title(), isJa() ? en.ja : en.en); return; } }   // for screenshots

    void paint (juce::Graphics& g) override
    {
        if (t.isEmpty() || b.isEmpty() || ! isOn()) return;
        const int w = 260;
        juce::AttributedString as; as.append (t.toUpperCase() + "\n", caps (11.0f, 0.08f), col::text); as.append (b, sans (12.0f), col::sub);
        as.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl; tl.createLayout (as, (float) w - 24.0f);
        const int h = (int) std::ceil (tl.getHeight()) + 22;
        auto bx = juce::Rectangle<int> (anchor.getX() - 8, anchor.getBottom() + 6, w, h);
        if (bx.getBottom() > getHeight() - 6) bx.setY (anchor.getY() - 6 - h);
        bx = bx.constrainedWithin (getLocalBounds().reduced (6));
        g.setColour (col::raised); g.fillRect (bx);
        g.setColour (col::selected); g.drawRect (bx, 1);
        tl.draw (g, bx.toFloat().reduced (12.0f, 11.0f));
    }
private:
    struct Entry { juce::Component* c; std::function<juce::String()> title; juce::String ja, en; };
    std::vector<Entry> entries; juce::Rectangle<int> anchor; juce::String t, b;
    void mouseEnter (const juce::MouseEvent& e) override
    {
        for (auto& en : entries)
            if (en.c == e.eventComponent)
            {
                if (! isOn()) return;
                showAt (getLocalArea (en.c, en.c->getLocalBounds()), en.title(), isJa() ? en.ja : en.en);
                return;
            }
    }
    void mouseExit (const juce::MouseEvent&) override { hide(); }
    void mouseDown (const juce::MouseEvent&) override { hide(); }
};

/** The controls every MSN screen shares. Leave a pointer null when a product does not have it. Texts are short and say what happens. */
struct CommonControls
{
    juce::Component *curve = nullptr, *help = nullptr, *live = nullptr, *stop = nullptr, *demo = nullptr, *track = nullptr, *bypass = nullptr, *match = nullptr,
                    *judge = nullptr, *answer = nullptr, *retry = nullptr, *lang = nullptr, *lesson = nullptr, *myMix = nullptr, *prev = nullptr, *next = nullptr,
                    *vuIn = nullptr, *vuOut = nullptr, *vuGr = nullptr, *hint = nullptr, *compare = nullptr, *role = nullptr, *song = nullptr, *picker = nullptr, *zoom = nullptr;
    juce::Component* level[3] { nullptr, nullptr, nullptr };
    std::function<juce::String()> stopTitle, hintTitle, langTitle;   // optional: titles that change
};
inline void attachCommonHelp (HelpBubble& h, const CommonControls& c)
{
    auto U = [] (const char* s) { return juce::String::fromUTF8 (s); };
    auto A = [&] (juce::Component* k, const char* t, const char* ja, const char* en) { if (k != nullptr) h.attach (*k, juce::String (t), U (ja), U (en)); };
    A (c.curve, "CURVE", "メイングラフに入力→出力のカーブを重ねて表示／非表示にします。", "Show or hide the input-to-output curve on the main graph.");
    A (c.help, "HELP", "このヘルプ表示のオン／オフ。オフにすると何も出ません。", "Turn these hover tips on or off.");
    A (c.live, "LIVE SCORE", "オンにすると、JUDGE を押さなくても点数が常に更新されます。", "On: the score updates all the time, no need to press JUDGE.");
    A (c.demo, "DEMO", "内蔵のデモ曲を入力にします。", "Use the built-in demo loop as the input.");
    A (c.track, "TRACK", "DAW のトラックの音を入力にします。DAW を再生すると鳴ります。", "Use the DAW track as the input. Play the DAW to hear it.");
    A (c.bypass, "BYPASS", "処理をやめて元の音に戻します。かけた効果を聴き比べます。", "Switch the processing off to hear the original and compare.");
    A (c.match, "LEVEL MATCH", "処理前と処理後の音量をそろえて聞き比べます。大きい方が良く聞こえる錯覚を防ぎます。", "Match the loudness before and after so the louder one does not just sound better.");
    A (c.judge, "JUDGE", "今の設定を採点します。数秒の測定のあと、点数と合否が出ます。", "Score the current setting. After a few seconds of measuring you get a score and pass or retry.");
    A (c.answer, "ANSWER", "答えの例を表示します。別の設定でも結果が合えば正解です。", "Show a worked answer. Any setting that reaches the result also passes.");
    A (c.retry, "RETRY", "同じ素材のまま、ツールを最初の値に戻してやり直します。", "Same material, tools back to their start values.");
    A (c.lesson, "LESSON", "練習モード：ミッションと判定。自分の曲の設定は退避され、戻ると元に戻ります。", "Lesson mode: missions and judging. Your own settings are kept and come back in My Mix.");
    A (c.myMix, "MY MIX", "自分の曲モード：DAW の音にそのままかかります。判定と点数はありません。", "My Mix: runs on the DAW audio as a real processor. No judging, no score.");
    A (c.prev, "PREVIOUS", "前のレッスンへ。", "Go to the previous lesson.");
    A (c.next, "NEXT", "次のレッスンへ。", "Go to the next lesson.");
    A (c.picker, "LESSON LIST", "レッスンの一覧を開きます。合格したものには印が付きます。", "Open the lesson list. Passed lessons are marked.");
    A (c.vuIn, "VU · IN", "VU メーターに入力（処理前）の音量を出します。0 VU は −18 dBFS です。", "Show the input level (before processing) on the VU meter. 0 VU = −18 dBFS.");
    A (c.vuOut, "VU · OUT", "VU メーターに出力（処理後）の音量を出します。0 VU は −18 dBFS です。", "Show the output level (after processing) on the VU meter. 0 VU = −18 dBFS.");
    A (c.vuGr, "VU · GR", "VU メーターにゲインリダクション（下げた量）を出します。", "Show gain reduction (how much the level is pulled down) on the VU meter.");
    A (c.compare, "HOLD: HEAR INPUT", "押している間だけ処理前の音を出します。音量は処理後にそろえます。", "While held you hear the input, level matched to the output.");
    A (c.role, "TRACK ROLE", "このトラックの役割。ガイドのランプの目安に使います。", "The role of this track. The guide lamps use it.");
    A (c.song, "DEMO SONG", "デモ曲を選びます。", "Choose the demo loop.");
    A (c.zoom, "ZOOM", "ウィンドウの大きさを変えます。", "Change the window size.");
    const char* lv[3] { "BEG", "INT", "ADV" };
    const char* lvJa[3] { "初級：合格の許容範囲が広めです。", "中級：合格の許容範囲は標準です。", "上級：許容範囲が狭く、細かい設定が必要です。" };
    const char* lvEn[3] { "Beginner: wide pass tolerance.", "Intermediate: standard pass tolerance.", "Advanced: narrow tolerance, fine settings needed." };
    for (int i = 0; i < 3; ++i) A (c.level[i], lv[i], lvJa[i], lvEn[i]);
    if (c.stop != nullptr)
        h.attach (*c.stop, c.stopTitle ? c.stopTitle : std::function<juce::String()> ([] { return juce::String ("STOP / PLAY"); }),
                  U ("デモの再生／停止。DAW を再生すると自動で TRACK に切り替わります（AUTO）。"), U ("Play or stop the demo. When the DAW plays it switches to TRACK (AUTO)."));
    if (c.hint != nullptr)
        h.attach (*c.hint, c.hintTitle ? c.hintTitle : std::function<juce::String()> ([] { return juce::String ("HINT"); }),
                  U ("ヒントを1つ開きます（最大3つ）。"), U ("Open one more hint (up to 3)."));
    if (c.lang != nullptr)
        h.attach (*c.lang, c.langTitle ? c.langTitle : std::function<juce::String()> ([] { return juce::String ("JA / EN"); }),
                  U ("言語の切り替え。問題・解説・判定コメント・ヘルプだけが切り替わります。"), U ("Switch language. Only questions, explanations, comments and help change."));
}

// ---- CreditLabel ----------------------------------------------------------------------------------------------------------------
/** "by Johan Plus Kei", bottom right, 11 px, sub colour. Same in every MSN product: place it right-aligned under the panels. */
class CreditLabel : public juce::Component
{
public:
    CreditLabel() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override { g.setColour (col::sub); g.setFont (sans (11.0f).withExtraKerningFactor (0.04f)); g.drawText ("by Johan Plus Kei", getLocalBounds(), juce::Justification::centredRight, false); }
};

// ---- top bar helpers --------------------------------------------------------------------------------------------------------------
inline void drawTopBar (juce::Graphics& g, juce::Rectangle<int> r) { g.setColour (col::bar); g.fillRect (r); }
inline void drawBarSeparator (juce::Graphics& g, int x, juce::Rectangle<int> bar) { g.setColour (col::selected.withAlpha (0.8f)); g.fillRect (x, bar.getY() + 10, 1, bar.getHeight() - 20); }

// ---- look and feel (popups, plain TextButtons such as the zoom button, text editors) ------------------------------------------------------
class FlatLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    FlatLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, col::raised);
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::selected);
        setColour (juce::PopupMenu::highlightedTextColourId, col::text);
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, col::text);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::TooltipWindow::backgroundColourId, col::raised);
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::selected);
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto c = b.getToggleState() || down ? col::barSel : col::barBtn;
        if (over) c = c.brighter (0.08f);
        g.setColour (c); g.fillRect (b.getLocalBounds());
    }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return caps (11.0f, 0.08f); }
    juce::Font getPopupMenuFont() override { return sans (13.0f); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override { g.fillAll (col::raised); g.setColour (col::selected); g.drawRect (0, 0, w, h, 1); }
    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
    {
        g.fillAll (col::raised); g.setColour (col::selected); g.drawRect (0, 0, w, h, 1);
        g.setColour (col::text); g.setFont (sans (12.0f)); g.drawFittedText (t, 6, 3, w - 12, h - 6, juce::Justification::centredLeft, 4);
    }
};
}
