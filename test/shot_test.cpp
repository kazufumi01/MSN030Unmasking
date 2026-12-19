// Copyright (c) Johan Plus Kei, Kazufumi Nishida
// Renders the editor to PNG: My Mix (a cut on a noisy input), and Lessons 3-3 (judged), 3-1.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static void run (UnmaskingProcessor& p, double sec)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rnd (5); float lp = 0.0f;
    for (int k = 0; k < (int) (sec * 48000 / 512); ++k)
    {
        if (p.isMyMix()) for (int i = 0; i < 512; ++i)   // a low-passed noise "track"
        { lp += 0.1f * ((rnd.nextFloat() - 0.5f) * 0.6f - lp); for (int c = 0; c < 2; ++c) b.setSample (c, i, lp * 2.0f); }
        else b.clear();
        p.processBlock (b, midi);
    }
}
static void setP (UnmaskingProcessor& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static void shot (UnmaskingProcessor& p, const juce::File& f)
{
    UnmaskingEditor ed (p); ed.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH);
    ed.tickForSnapshot();
    auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
    f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    unm_diag::log().fileOn = false;
    juce::Process::makeForegroundProcess();
    const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "shots"));
    dir.createDirectory();
    auto& prefs = ZoomPrefs::file();
    const auto savedPassed = prefs.getValue ("MSN030Unmasking.passed"), savedHints = prefs.getValue ("MSN030Unmasking.hints");
    {
        UnmaskingProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
        p.setRole (7);
        setP (p, pid::freq (1), 600.0f); setP (p, pid::gain (1), -6.0f); setP (p, pid::q (1), 1.5f); setP (p, pid::gain (3), 3.0f);
        UnmaskingProcessor q; q.setPlayConfigDetails (2, 2, 48000.0, 512); q.prepareToPlay (48000.0, 512); q.setRole (5);
        p.setRef (2, q.mySlot());
        {   juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rnd (8); float lp = 0, lp2 = 0, lp3 = 0, hp = 0;
            for (int k = 0; k < 6 * 48000 / 512; ++k)
            {   for (int i = 0; i < 512; ++i) { const float w = rnd.nextFloat() - 0.5f; lp += 0.1f * (w * 0.6f - lp); lp2 += 0.4f * (w - lp2); lp3 += 0.05f * (lp2 - lp3); for (int c = 0; c < 2; ++c) b.setSample (c, i, lp2 - lp3 + 0.1f * lp); }
                q.processBlock (b, midi);
                for (int i = 0; i < 512; ++i) { hp += 0.1f * ((rnd.nextFloat() - 0.5f) * 0.6f - hp); for (int c = 0; c < 2; ++c) b.setSample (c, i, hp * 2.0f); }
                p.processBlock (b, midi); } }
        shot (p, dir.getChildFile ("mymix.png"));
    }
    {
        UnmaskingProcessor p; p.setPlayConfigDetails (2, 2, 48000.0, 512); p.prepareToPlay (48000.0, 512);
        p.setMode (jpk::lab::Mode::Lessons); p.setMission (2); p.setLevel (1); p.setPlaying (true);
        const auto sp = p.collision(); const double fc = std::sqrt (sp.lo * sp.hi);
        setP (p, pid::freq (1), (float) (fc * 0.84)); setP (p, pid::gain (1), -4.0f); setP (p, pid::q (1), 1.8f);
        setP (p, pid::freq (2), (float) (fc * 1.19)); setP (p, pid::gain (2), -4.0f); setP (p, pid::q (2), 1.8f);
        run (p, 8.0); p.judge(); p.openHint(); p.openHint();
        shot (p, dir.getChildFile ("lesson_3-3.png"));
        p.setMission (0); p.setLevel (2); run (p, 8.0);
        shot (p, dir.getChildFile ("lesson_3-1.png"));
        p.setTrackSource (true); run (p, 1.0);
        shot (p, dir.getChildFile ("lesson_track.png"));
    }
    {   // ---- My Mix with several instances (synthetic signals; the registry holds all of them in this process)
        using R = jpk::lab::Role;
        const double fs = 48000.0, twoPi = 6.283185307179586;
        auto kick = [&] (double t) { const double ph = std::fmod (t, 0.5); const double env = ph < 0.25 ? std::exp (-ph / 0.06) : 0.0; return (float) (0.6 * env * (std::sin (twoPi * 60 * t) + 0.4 * std::sin (twoPi * 120 * t))); };
        auto bass = [&] (double t) { const double ph = std::fmod (t, 0.5); const double f = std::min (1.0, std::min (ph, 0.25 - ph) / 0.008); return ph < 0.25 ? (float) (std::max (0.0, f) * (0.5 * std::sin (twoPi * 80 * t) + 0.2 * std::sin (twoPi * 160 * t))) : 0.0f; };
        auto vox = [&] (double t) { return (float) (0.3 * std::sin (twoPi * 3000 * t) + 0.12 * std::sin (twoPi * 6000 * t) + 0.1 * std::sin (twoPi * 450 * t)); };
        UnmaskingProcessor a, b, c; for (auto* p : { &a, &b, &c }) { p->setPlayConfigDetails (2, 2, fs, 512); p->prepareToPlay (fs, 512); }
        a.setRole ((int) R::Kick); b.setRole ((int) R::Bass); c.setRole ((int) R::Vocal);
        b.setRef (2, a.mySlot());
        { juce::AudioBuffer<float> x (2, 512), y (2, 512), z (2, 512); juce::MidiBuffer midi; long n = 0;
          for (int k = 0; k < (int) (12.0 * fs / 512); ++k)
          { for (int i = 0; i < 512; ++i, ++n) { const double t = (double) n / fs; for (int ch = 0; ch < 2; ++ch) { x.setSample (ch, i, kick (t)); y.setSample (ch, i, bass (t)); z.setSample (ch, i, vox (t)); } }
            a.processBlock (x, midi); b.processBlock (y, midi); c.processBlock (z, midi); } }
        {   UnmaskingEditor ed (b); ed.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH); ed.tickForSnapshot();
            auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f); auto f = dir.getChildFile ("ov_3inst.png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os); }
        {   UnmaskingEditor ed (b); ed.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH); ed.tickForSnapshot();
            auto setP = [&] (UnmaskingProcessor& p, const juce::String& id, float v) { if (auto* pr = p.apvts.getParameter (id)) pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
            setP (a, pid::freq (1), 250.0f); setP (a, pid::gain (1), -6.0f); setP (a, pid::q (1), 1.4f); setP (a, pid::freq (2), 3000.0f); setP (a, pid::gain (2), 3.5f);   // the Kick's EQ: the amber line
            setP (b, pid::freq (1), 180.0f); setP (b, pid::gain (1), 2.5f);
            ed.previewRef (a.mySlot()); ed.tickForSnapshot();
            auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f); auto f = dir.getChildFile ("remote_ref.png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
            ed.previewApply(); ed.tickForSnapshot();   // APPLY: the advice is put into a Peak band of Bass (this) -> the REF tab still shows Kick
            auto img2 = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f); auto f2 = dir.getChildFile ("remote_apply.png"); f2.deleteFile(); juce::FileOutputStream os2 (f2); juce::PNGImageFormat().writeImageToStream (img2, os2); }
        b.undoApply();
        // side-by-side for the 2-instance view: drop the third
        auto menuShot = [&] (UnmaskingProcessor& p, const juce::String& btnText, const char* name, bool refTab)
        {
            UnmaskingEditor ed (p); ed.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH);
            ed.addToDesktop (0); ed.setVisible (true); ed.tickForSnapshot();
            std::function<juce::Button*(juce::Component*)> find = [&] (juce::Component* k) -> juce::Button*
            {   if (auto* bt = dynamic_cast<juce::Button*> (k)) if (bt->isShowing() && bt->getButtonText().startsWith (btnText)) return bt;
                for (auto* ch : k->getChildren()) if (auto* r = find (ch)) return r;
                return nullptr; };
            if (auto* btn = find (&ed))
            {
                auto base = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
                if (btn->onClick) btn->onClick();   // synchronous: the menu window exists now (when this process is not in front, JUCE closes it on the next timer tick)
                std::printf ("%s: %d desktop windows\n", name, juce::Desktop::getInstance().getNumComponents());
                for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                {   auto* w = juce::Desktop::getInstance().getComponent (i);
                    std::printf ("  win %d: %dx%d\n", i, w->getWidth(), w->getHeight());
                    if (w == &ed || w->getWidth() < 40) continue;
                    auto m = w->createComponentSnapshot (w->getLocalBounds(), true, 2.0f);
                    const auto bb = ed.getLocalArea (btn->getParentComponent(), btn->getBounds());
                    juce::Graphics g (base); g.drawImageAt (m, bb.getX() * 2, refTab ? (bb.getY() - w->getHeight() - 4) * 2 : (bb.getBottom() + 2) * 2);
                    break; }
                juce::PopupMenu::dismissAllActiveMenus(); juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
                auto f = dir.getChildFile (name); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (base, os);
            }
            else std::printf ("button '%s' not found\n", btnText.toRawUTF8());
        };
        menuShot (b, "OVERLAP:", "menu_ref.png", false);
        {   // diagnostics panel (Shift + click on the version text): after choosing Kick through the menu callback
            UnmaskingEditor ed (b); ed.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH); ed.tickForSnapshot();
            ed.menuResult (100 + a.mySlot(), false); ed.tickForSnapshot(); ed.showDiag (true); ed.tickForSnapshot();
            auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f); auto f = dir.getChildFile ("diag.png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
            std::printf ("%s\n", ed.diagText().toRawUTF8());
        }
        menuShot (b, "OTHER", "menu_remote.png", true);
        {   // TRACK ROLE menu: the OS popup cannot be captured here, so the same list is drawn by hand (same items, same order, selected = Drum Bus (Loop))
            UnmaskingProcessor d; d.setPlayConfigDetails (2, 2, fs, 512); d.prepareToPlay (fs, 512); d.setRole ((int) R::DrumBus);
            UnmaskingEditor ed (d); ed.setBounds (0, 0, UnmaskingView::kW, UnmaskingView::kH); ed.tickForSnapshot();
            auto base = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
            juce::Graphics g (base); g.addTransform (juce::AffineTransform::scale (2.0f));
            const int x = 40, y = 520 + 52, w = 244, rowH = 26, n = jpk::lab::kNumRoles;
            g.setColour (juce::Colour (0xff2b3542)); g.fillRoundedRectangle ((float) x, (float) y, (float) w, (float) (rowH * n + 8), 5.0f);
            for (int i = 0; i < n; ++i)
            {   auto row = juce::Rectangle<int> (x + 4, y + 4 + i * rowH, w - 8, rowH);
                if (i == (int) R::DrumBus) { g.setColour (juce::Colour (0xff3b485a)); g.fillRoundedRectangle (row.toFloat(), 4.0f); }
                g.setColour (juce::Colour (0xffe8eaed)); g.setFont (juce::FontOptions (14.0f));
                g.drawText (juce::String::fromUTF8 (jpk::lab::roleName (i, false)) + (i == (int) R::DrumBus ? juce::String::fromUTF8 ("   \xe2\x9c\x93") : juce::String()), row.withTrimmedLeft (10), juce::Justification::centredLeft, false);
            }
            auto f = dir.getChildFile ("role_menu.png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (base, os);
        }
    }
    prefs.setValue ("MSN030Unmasking.passed", savedPassed); prefs.setValue ("MSN030Unmasking.hints", savedHints); prefs.saveIfNeeded();
    std::printf ("shots written to %s\n", dir.getFullPathName().toRawUTF8());
    return 0;
}
