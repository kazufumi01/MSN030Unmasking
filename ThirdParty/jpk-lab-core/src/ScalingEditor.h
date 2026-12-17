#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// =============================================================================
//  Whole-window vector zoom + dynamic base width for collapsible right drawer
// =============================================================================
struct ZoomPrefs
{
    static juce::PropertiesFile& file()
    {
        static juce::PropertiesFile f ([] {
            juce::PropertiesFile::Options o;
            o.applicationName = "JPK Anatomy Plugins";
            o.filenameSuffix = ".settings";
            o.osxLibrarySubFolder = "Application Support";
            o.folderName = "JPK";
            return o;
        }());
        return f;
    }
    static float load (const juce::String& key) { return (float) file().getDoubleValue (key, 1.0); }
    static void save (const juce::String& key, float z) { file().setValue (key, (double) z); file().saveIfNeeded(); }
};

inline const juce::Array<float>& zoomSteps()
{
    static const juce::Array<float> z { 0.75f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 1.75f, 2.0f };
    return z;
}

class ZoomButton : public juce::TextButton
{
public:
    std::function<float()> get;
    std::function<void (float)> set;
    ZoomButton()
    {
        setWantsKeyboardFocus (false);
        onClick = [this] { showMenu(); };
        setTooltip ("Window size / 表示倍率");
    }
    void refresh() { if (get) setButtonText (juce::String (juce::roundToInt (get() * 100.0f)) + "%"); }
private:
    void showMenu()
    {
        juce::PopupMenu m;
        const float now = get ? get() : 1.0f;
        for (int i = 0; i < zoomSteps().size(); ++i)
        {
            const float z = zoomSteps()[i];
            m.addItem (i + 1, juce::String (juce::roundToInt (z * 100.0f)) + "%", true, std::abs (z - now) < 0.01f);
        }
        juce::Component::SafePointer<ZoomButton> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                         [sp] (int r)
                         {
                             if (sp != nullptr && r > 0 && r <= zoomSteps().size() && sp->set)
                                 sp->set (zoomSteps()[r - 1]);
                         });
    }
};

template <class View, class Proc>
class ScalingEditor : public juce::AudioProcessorEditor
{
public:
    ScalingEditor (Proc& p, int w, int h, const juce::String& prefKey)
        : juce::AudioProcessorEditor (p), proc (p), view (p), baseW (w), baseH (h), key (prefKey)
    {
        addAndMakeVisible (view);
        view.setBounds (0, 0, w, h);
        view.zoom.get = [this] { return zoom; };
        view.zoom.set = [this] (float z) { setZoom (z); };
        view.onBaseSizeChanged = [this] (int nw, int nh) { setBaseSize (nw, nh); };

        float z = proc.uiState.hasProperty ("zoom") ? (float) proc.uiState.getProperty ("zoom") : ZoomPrefs::load (key);
        z = juce::jlimit (0.5f, 2.5f, z);
        setResizable (true, true);
        applyLimits();
        setZoom (z);
    }

    void setBaseSize (int nw, int nh)
    {
        if (baseW == nw && baseH == nh) return;
        const float keepZoom = zoom;
        baseW = nw;
        baseH = nh;
        changingLayout = true;
        view.setBounds (0, 0, baseW, baseH);
        applyLimits();
        setSize (juce::roundToInt (baseW * keepZoom), juce::roundToInt (baseH * keepZoom));
        changingLayout = false;
        resized();
    }

    void setZoom (float z)
    {
        z = juce::jlimit (0.5f, 2.5f, z);
        zoom = z;
        setSize (juce::roundToInt (baseW * z), juce::roundToInt (baseH * z));
    }

    void resized() override
    {
        if (! changingLayout)
            zoom = juce::jlimit (0.5f, 2.5f, (float) getWidth() / (float) baseW);
        view.setTransform (juce::AffineTransform::scale (zoom));
        proc.uiState.setProperty ("zoom", zoom, nullptr);
        ZoomPrefs::save (key, zoom);
        view.zoom.refresh();
    }

    View& getView() { return view; }

private:
    void applyLimits()
    {
        setResizeLimits (juce::roundToInt (baseW * 0.5f), juce::roundToInt (baseH * 0.5f),
                         juce::roundToInt (baseW * 2.5f), juce::roundToInt (baseH * 2.5f));
        if (auto* c = getConstrainer())
            c->setFixedAspectRatio ((double) baseW / (double) baseH);
    }

    Proc& proc;
    View view;
    int baseW, baseH;
    juce::String key;
    float zoom = 1.0f;
    bool changingLayout = false;
};
