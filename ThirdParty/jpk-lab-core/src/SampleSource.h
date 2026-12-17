#pragma once
// jpk-lab-core — looping WAV/AIFF/FLAC material for practice.
// Files live in one folder (default ~/Music/JPK Lab Samples). The user can drop stems exported
// from their own songs there; nothing has to be bundled with the plugin.
// Loading happens on the message thread; the audio thread only swaps a pointer under a try-lock.
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <optional>

namespace jpk
{
class SampleSource
{
public:
    static juce::File defaultFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("JPK Lab Samples");
    }

    static juce::Array<juce::File> listFiles (const juce::File& folder = defaultFolder())
    {
        juce::Array<juce::File> files;
        if (folder.isDirectory())
            for (const auto& e : juce::RangedDirectoryIterator (folder, false, "*.wav;*.aif;*.aiff;*.flac", juce::File::findFiles))
                files.add (e.getFile());
        struct ByName { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } };
        ByName sorter; files.sort (sorter);
        return files;
    }

    /** RMS level (dBFS, both channels, ignoring near-silent 50 ms blocks) — used to normalise material. */
    static float gatedRmsDb (const juce::AudioBuffer<float>& b, double fs)
    {
        const int blk = std::max (64, (int) (fs * 0.05));
        double sum = 0.0; long long n = 0;
        for (int start = 0; start + blk <= b.getNumSamples(); start += blk)
        {
            double e = 0.0;
            for (int c = 0; c < b.getNumChannels(); ++c) { const float* d = b.getReadPointer (c, start); for (int i = 0; i < blk; ++i) e += (double) d[i] * d[i]; }
            e /= (double) blk * b.getNumChannels();
            if (e > 1.0e-7) { sum += e; ++n; }   // skip blocks quieter than −70 dBFS
        }
        return n > 0 ? (float) (10.0 * std::log10 (sum / (double) n)) : -200.0f;
    }

    /** Message thread. Reads, converts to stereo and to the given sample rate, then hands it to the audio thread.
        normaliseToDb: if set (e.g. −18), the material is scaled so its gated RMS sits at that level. */
    bool load (const juce::File& file, double targetSampleRate, juce::String* error = nullptr, std::optional<float> normaliseToDb = std::nullopt)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr) { if (error) *error = "cannot read " + file.getFileName(); return false; }
        const auto maxSamples = (juce::int64) (reader->sampleRate * 600.0); // 10 min cap
        const int len = (int) std::min (reader->lengthInSamples, maxSamples);
        if (len < 64) { if (error) *error = "file too short"; return false; }

        juce::AudioBuffer<float> raw (2, len);
        reader->read (&raw, 0, len, 0, true, reader->numChannels > 1);
        if (reader->numChannels == 1) raw.copyFrom (1, 0, raw, 0, 0, len);

        auto fresh = std::make_unique<juce::AudioBuffer<float>>();
        const double ratio = reader->sampleRate / targetSampleRate;
        if (std::abs (ratio - 1.0) < 1.0e-6) fresh->makeCopyOf (raw);
        else
        {
            const int outLen = (int) std::floor (len / ratio);
            fresh->setSize (2, outLen);
            for (int c = 0; c < 2; ++c)
            {
                juce::LagrangeInterpolator li;
                li.process (ratio, raw.getReadPointer (c), fresh->getWritePointer (c), outLen);
            }
        }
        if (normaliseToDb.has_value())
        {
            const float rms = gatedRmsDb (*fresh, targetSampleRate);
            if (rms > -150.0f) fresh->applyGain (juce::Decibels::decibelsToGain (juce::jlimit (-30.0f, 30.0f, *normaliseToDb - rms)));
        }
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            std::swap (buffer, fresh);
            pos = 0;
        }
        loadedName = file.getFileNameWithoutExtension();
        return true;   // the previous buffer (now in `fresh`) is freed here, on the message thread
    }

    /** Message thread. */
    void unload()
    {
        std::unique_ptr<juce::AudioBuffer<float>> old;
        { const juce::SpinLock::ScopedLockType sl (lock); std::swap (buffer, old); pos = 0; }
        loadedName = {};
    }
    bool hasMaterial() const { return loadedName.isNotEmpty(); }
    const juce::String& name() const { return loadedName; }
    void restart() { restartRequested = true; }

    /** Audio thread: writes the looping material into out (nCh ≤ 2). Silence if nothing is loaded or a load is in progress. */
    void render (juce::AudioBuffer<float>& out, int nCh, int n, float gain = 1.0f)
    {
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (! sl.isLocked() || buffer == nullptr || buffer->getNumSamples() == 0)
        {
            for (int c = 0; c < nCh; ++c) out.clear (c, 0, n);
            return;
        }
        if (restartRequested.exchange (false)) pos = 0;
        const int len = buffer->getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const float l = buffer->getSample (0, pos) * gain, r = buffer->getSample (1, pos) * gain;
            if (nCh == 1) out.setSample (0, i, 0.5f * (l + r));
            else { out.setSample (0, i, l); out.setSample (1, i, r); }
            if (++pos >= len) pos = 0;
        }
    }

private:
    juce::SpinLock lock;
    std::unique_ptr<juce::AudioBuffer<float>> buffer;
    int pos = 0;
    std::atomic<bool> restartRequested { false };
    juce::String loadedName;
};
} // namespace jpk
