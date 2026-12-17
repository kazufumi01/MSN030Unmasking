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
    }
    prefs.setValue ("MSN030Unmasking.passed", savedPassed); prefs.setValue ("MSN030Unmasking.hints", savedHints); prefs.saveIfNeeded();
    std::printf ("shots written to %s\n", dir.getFullPathName().toRawUTF8());
    return 0;
}
