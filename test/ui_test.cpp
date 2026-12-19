// Copyright (c) Johan Plus Kei, Kazufumi Nishida
// UI integration test for "OVERLAP WITH" / "OTHER": the real editor, the real button, the real PopupMenu on the desktop.
// A menu item is "pressed" through JUCE's own trigger path (the accessibility press action calls the same
// triggerCurrentlyHighlightedItem() as a mouse click, and it exists only when JUCE would let a click choose the item).
// Then the menu callback is also called directly with item IDs, and the state, READOUT, legend and button text are checked.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>
#include <functional>
#include <map>

static int fails = 0;
static void check (bool ok, const juce::String& name, const juce::String& detail = {}) { std::printf ("%s  %s  %s\n", ok ? "PASS" : "FAIL", name.toRawUTF8(), detail.toRawUTF8()); if (! ok) ++fails; }

static void runAll (std::initializer_list<UnmaskingProcessor*> ps, double sec, std::function<float (int, double)> sig)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; static long n = 0;
    for (int k = 0; k < (int) (sec * 48000 / 512); ++k)
    {
        int idx = 0;
        for (auto* p : ps)
        {
            for (int i = 0; i < 512; ++i) { const float v = sig (idx, (double) (n + i) / 48000.0); b.setSample (0, i, v); b.setSample (1, i, v); }
            p->processBlock (b, midi); ++idx;
        }
        n += 512;
    }
}

static juce::Button* findButton (juce::Component* k, const juce::String& startsWith)
{
    if (auto* bt = dynamic_cast<juce::Button*> (k)) if (bt->isShowing() && bt->getButtonText().startsWith (startsWith)) return bt;
    for (auto* ch : k->getChildren()) if (auto* r = findButton (ch, startsWith)) return r;
    return nullptr;
}

struct MenuItemInfo { juce::Component* itemComp = nullptr; bool custom = false; bool pressable = false; juce::String title; };

// All items of the open PopupMenu window(s): by item ID for custom rows (CustomComponent::getItem()), by title for plain rows.
static void collectMenu (juce::Component* k, std::map<int, MenuItemInfo>& byId, std::map<juce::String, MenuItemInfo>& byTitle)
{
    for (auto* ch : k->getChildren())
    {
        if (auto* cc = dynamic_cast<juce::PopupMenu::CustomComponent*> (ch))
        {
            MenuItemInfo mi; mi.itemComp = ch->getParentComponent(); mi.custom = true;
            if (auto* h = mi.itemComp->getAccessibilityHandler()) mi.pressable = h->getActions().contains (juce::AccessibilityActionType::press);
            if (cc->getItem() != nullptr) byId[cc->getItem()->itemID] = mi;
            continue;
        }
        if (auto* h = ch->getAccessibilityHandler())
            if (h->getRole() == juce::AccessibilityRole::menuItem)
            {
                MenuItemInfo mi; mi.itemComp = ch; mi.title = h->getTitle(); mi.pressable = h->getActions().contains (juce::AccessibilityActionType::press);
                byTitle[mi.title] = mi;
            }
        collectMenu (ch, byId, byTitle);
    }
}

static juce::Component* openMenuWindow (juce::Component* editorWindow)
{
    for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
    {
        auto* w = juce::Desktop::getInstance().getComponent (i);
        if (w != editorWindow && w->getWidth() >= 40 && w->isVisible()) return w;
    }
    return nullptr;
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::Process::makeForegroundProcess();
    unm_diag::log().fileOn = false;   // do not write the test's events into the user's log
    using R = jpk::lab::Role;
    const double fs = 48000.0, twoPi = 6.283185307179586;

    UnmaskingProcessor a, b, c;
    for (auto* p : { &a, &b }) { p->setPlayConfigDetails (2, 2, fs, 512); p->prepareToPlay (fs, 512); }
    // c is registered but never prepared and never processed (a track the DAW keeps asleep): it must still be listed and choosable
    a.setRole ((int) R::Kick); b.setRole ((int) R::Bass); c.setRole ((int) R::Vocal);
    auto sig = [&] (int idx, double t) { return idx == 0 ? (float) (0.4 * std::sin (twoPi * 60 * t)) : (float) (0.3 * std::sin (twoPi * 80 * t)); };
    runAll ({ &a, &b }, 1.0, sig);

    UnmaskingEditor ed (b); ed.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH);
    ed.addToDesktop (juce::ComponentPeer::windowHasTitleBar); ed.setVisible (true); ed.toFront (true); ed.tickForSnapshot();
    for (int t = 0; t < 30 && ! juce::Process::isForegroundProcess(); ++t) { juce::Process::makeForegroundProcess(); pump (100); }
    std::printf ("foreground: %d\n", (int) juce::Process::isForegroundProcess());

    // ---- U1: OVERLAP WITH through the real button and the real menu
    auto pressInMenu = [&] (const juce::String& btnText, int itemId, const juce::String& itemTitle, const juce::String& testName) -> bool
    {
        juce::Button* btn = nullptr;
        for (auto& t : juce::StringArray::fromTokens (btnText, "|", "")) if (btn == nullptr) btn = findButton (&ed, t);
        if (btn == nullptr) { check (false, testName, "button '" + btnText + "' not found"); return false; }
        // The test process cannot be the foreground app here, and JUCE closes a menu ~10 ms after the first timer tick when no JUCE window has
        // focus (in a DAW the host is the foreground app, so this does not happen there). So the button's onClick is run synchronously,
        // the menu window it creates is inspected and its item pressed before the message loop runs again.
        if (btn->onClick) btn->onClick();
        auto* w = openMenuWindow (&ed);
        if (w == nullptr) { check (false, testName, "no menu window opened"); return false; }
        std::map<int, MenuItemInfo> byId; std::map<juce::String, MenuItemInfo> byTitle; collectMenu (w, byId, byTitle);
        juce::String ids; for (auto& kv : byId) ids << kv.first << (kv.second.pressable ? "(pressable) " : "(NOT pressable) ");
        MenuItemInfo* mi = nullptr;
        if (itemId > 0) { auto it = byId.find (itemId); if (it != byId.end()) mi = &it->second; }
        else { auto it = byTitle.find (itemTitle); if (it != byTitle.end()) mi = &it->second; }
        bool ok = false;
        if (mi == nullptr) check (false, testName, "item not in the menu; rows: " + ids);
        else if (! mi->pressable) check (false, testName, "the row is in the menu but JUCE will not trigger it on a click; rows: " + ids);
        else { ok = mi->itemComp->getAccessibilityHandler()->getActions().invoke (juce::AccessibilityActionType::press); pump (300); check (ok, testName, "rows: " + ids); }
        if (mi == nullptr || ! mi->pressable) pump (300);   // (the menu closes itself with result 0)
        juce::PopupMenu::dismissAllActiveMenus(); pump (100);
        return ok;
    };

    pressInMenu ("OFF|OVERLAP:|SIDE-CHAIN", 100 + a.mySlot(), {}, "U1a OVERLAP WITH menu: the row of #" + juce::String (a.mySlot() + 1) + " Kick can be clicked");
    runAll ({ &a, &b }, 0.5, sig); ed.tickForSnapshot();
    check (b.getRefMode() == 2 && b.getRefSlot() == a.mySlot(), "U1b after the click: refMode 2, refSlot = Kick", "mode " + juce::String (b.getRefMode()) + " slot " + juce::String (b.getRefSlot()));
    {
        auto r = b.reading();
        check (r.refKind == 2 && r.refSlot == a.mySlot() && r.hasA && r.refState == 1, "U1c the reading resolves to Kick (live)", "kind " + juce::String (r.refKind) + " state " + juce::String (r.refState));
        check (findButton (&ed, "OVERLAP: #" + juce::String (a.mySlot() + 1)) != nullptr, "U1d the OVERLAP WITH button shows the choice");
    }
    // the instance that never processed (c) is choosable too
    pressInMenu ("OFF|OVERLAP:|SIDE-CHAIN", 100 + c.mySlot(), {}, "U1e the never-processed instance #" + juce::String (c.mySlot() + 1) + " can be clicked");
    runAll ({ &a, &b }, 0.3, sig); ed.tickForSnapshot();
    check (b.getRefMode() == 2 && b.getRefSlot() == c.mySlot() && b.reading().refState == 2, "U1f it is chosen and reads as NO SIGNAL", "slot " + juce::String (b.getRefSlot()) + " state " + juce::String (b.reading().refState));
    pressInMenu ("OFF|OVERLAP:|SIDE-CHAIN", 0, "SIDE-CHAIN INPUT", "U1g SIDE-CHAIN INPUT (plain row) can be clicked");
    check (b.getRefMode() == 1, "U1g2 SIDE-CHAIN INPUT is chosen");
    pressInMenu ("OFF|OVERLAP:|SIDE-CHAIN", 0, "OFF", "U1g3 OFF (plain row) can be clicked");
    check (b.getRefMode() == 0, "U1h OFF clears the choice");

    // ---- U2: OTHER (remote) through the real button and the real menu
    pressInMenu ("OTHER", 100 + a.mySlot(), {}, "U2a OTHER menu: the row of Kick can be clicked");
    ed.tickForSnapshot();
    check (findButton (&ed, "OTHER #" + juce::String (a.mySlot() + 1)) != nullptr, "U2b the OTHER tab names Kick");

    // ---- U2c: on the OTHER tab the spectrum also draws the other instance's EQ curve and nodes; THIS / closing removes them
    {
        ed.tickForSnapshot();
        check (ed.otherShown() && ed.otherNodes() == 4, "U2c OTHER selected: the other EQ curve and 4 nodes are drawn");
        auto* ba = a.apvts.getParameter (pid::gain (1)); ba->setValueNotifyingHost (ba->convertTo0to1 (-6.0f)); ed.tickForSnapshot();
        check (std::abs (ed.otherParams().b[1].gainDb + 6.0) < 0.01, "U2d the drawn curve follows the other instance's gain (-6 dB)", juce::String (ed.otherParams().b[1].gainDb));
        ed.dragOtherNode (1, 1500.0, 4.0f);
        check (std::abs (a.apvts.getRawParameterValue (pid::gain (1))->load() - 4.0f) < 0.01 && std::abs (a.apvts.getRawParameterValue (pid::freq (1))->load() - 1500.0f) < 1.0f,
               "U2e dragging the other node writes FREQ / GAIN to that instance", juce::String (a.apvts.getRawParameterValue (pid::freq (1))->load()) + " Hz " + juce::String (a.apvts.getRawParameterValue (pid::gain (1))->load()) + " dB");
        if (auto* tb = findButton (&ed, "THIS")) tb->onClick();
        check (! ed.otherShown(), "U2f THIS: the other EQ is no longer drawn");
        ed.menuResult (100 + a.mySlot(), true); ed.tickForSnapshot();
        check (ed.otherShown(), "U2g OTHER chosen again: drawn");
        b.setMode (jpk::lab::Mode::Lessons); ed.tickForSnapshot();
        check (! ed.otherShown(), "U2h Lessons: the other EQ is not drawn");
        b.setMode (jpk::lab::Mode::MyMix); ed.tickForSnapshot();
    }

    // ---- U3: the callback called directly with item IDs 0, 1, 2, 100+slot (no menu)
#if UNM_HAS_MENU_HOOK
    ed.menuResult (0, false);   check (b.getRefMode() == 0, "U3a id 0 (dismissed) changes nothing");
    ed.menuResult (100 + a.mySlot(), false); runAll ({ &a, &b }, 0.5, sig); ed.tickForSnapshot();
    check (b.getRefMode() == 2 && b.getRefSlot() == a.mySlot() && b.reading().hasA, "U3b id 100+slot chooses Kick");
    check (ed.legendText().contains ("Kick"), "U3c the spectrum legend names Kick", ed.legendText());
    check (findButton (&ed, "OVERLAP: #" + juce::String (a.mySlot() + 1)) != nullptr, "U3d the button names Kick");
    check (ed.readoutWhy().isEmpty(), "U3e READOUT has no warning while Kick is live", ed.readoutWhy());
    ed.menuResult (100 + c.mySlot(), false); runAll ({ &a, &b }, 0.3, sig); ed.tickForSnapshot();
    check (ed.readoutWhy().contains ("NO SIGNAL"), "U3f READOUT says NO SIGNAL for the never-processed one", ed.readoutWhy());
    ed.menuResult (2, false); check (b.getRefMode() == 1, "U3g id 2 = SIDE-CHAIN INPUT");
    ed.menuResult (1, false); check (b.getRefMode() == 0, "U3h id 1 = OFF");
    // the editor is closed and opened again: the choice stays
    ed.menuResult (100 + a.mySlot(), false);
#endif
    ed.removeFromDesktop();
#if UNM_HAS_MENU_HOOK
    {
        UnmaskingEditor ed2 (b); ed2.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH); runAll ({ &a, &b }, 0.3, sig); ed2.tickForSnapshot();
        check (b.getRefMode() == 2 && b.getRefSlot() == a.mySlot() && ed2.legendText().contains ("Kick"), "U3i a new editor keeps and shows the choice");
    }
#endif
#if UNM_HAS_MENU_HOOK
    {   // ---- U4: diagnostics panel text and the log file
        UnmaskingEditor ed3 (b); ed3.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH); ed3.tickForSnapshot(); ed3.showDiag (true);
        const auto t = ed3.diagText();
        check (t.contains ("process id") && t.contains ("registry addr") && t.contains ("format") && t.contains ("refSlot #" + juce::String (a.mySlot() + 1)), "U4a diagnostics show pid, registry, format and the choice");
        check (t.contains ("menu callback  id " + juce::String (100 + a.mySlot())) && t.contains ("setRef") && t.contains ("registered"), "U4b the event log holds menu results, setRef and registrations");
        unm_diag::log().fileOn = true; const auto f = unm_diag::logFile(); const auto marker = "ui_test log file check " + juce::String (juce::Time::currentTimeMillis());
        unm_diag::event (-1, marker); unm_diag::log().fileOn = false;
        check (f.loadFileAsString().contains (marker), "U4c events are appended to " + f.getFullPathName());
    }
#endif
    {   // V: the number under the VU is a peak hold (0.1.11)
        VuPeakHold h; double t = 0.0; float shown = -90.0f; float needle = -10.0f;
        auto step = [&] (int ms, float n) { for (int i = 0; i < ms / 33; ++i) { t += 33.0; needle = n; shown = h.update (n, t); } };
        step (500, -10.0f);
        check (std::abs (shown - (-10.0f)) < 0.01f, "V1 a steady needle shows the same number", juce::String (shown));
        step (33, 0.0f);   // the needle jumps up
        check (shown >= needle - 0.001f, "V2 the number is at least the needle on the very frame it rises", juce::String (shown));
        float minGap = 1e9f; for (int i = 0; i < 200; ++i) { step (33, i % 2 ? -3.0f : 2.0f); minGap = std::min (minGap, shown - needle); }
        check (minGap >= -0.001f, "V3 the number is never below the needle (fast swings)", juce::String (minGap));
        step (33, 3.0f);   // peak 3.0, then the needle drops to -10
        const float peak = shown;
        step (1300, -10.0f);
        check (std::abs (shown - peak) < 0.01f, "V4 the peak is held for about 1.5 s", juce::String (shown));
        step (1000, -10.0f);   // 1.5 s passed + 0.8 s of falling => about 8 dB down
        check (shown < peak - 5.0f && shown > peak - 11.0f, "V5 then falls at about 10 dB/s", juce::String (peak - shown));
        step (4000, -10.0f);
        check (std::abs (shown - needle) < 0.01f, "V6 after the needle stops the number returns to it", juce::String (shown));
        step (2000, -90.0f); h.reset(); shown = h.update (-5.0f, t + 33.0);
        check (std::abs (shown + 5.0f) < 0.01f, "V7 after reset (IN / OUT) it starts from the current needle", juce::String (shown));
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
