// Copyright (c) Johan Plus Kei, Kazufumi Nishida
#pragma once
// Diagnostics for "OVERLAP WITH" / "OTHER" (v0.1.9): a process-wide event log (last 50 events, shown in the hidden diagnostics panel)
// and the same lines appended to ~/Library/Logs/JPK/MSN030.log (Windows: %APPDATA%/JPK/Logs/MSN030.log), rotated at 1 MB.
// Message thread only (constructor / destructor / editor / host calls that JUCE makes there). Never called from the audio thread.
#include <juce_core/juce_core.h>
#include <deque>
#if JUCE_WINDOWS
 #include <process.h>
#else
 #include <unistd.h>
#endif

namespace unm_diag
{
constexpr int kKeep = 50;
constexpr juce::int64 kRotateBytes = 1024 * 1024;

inline int pid()
{
   #if JUCE_WINDOWS
    return (int) _getpid();
   #else
    return (int) ::getpid();
   #endif
}

inline juce::File logFile()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Logs/JPK/MSN030.log");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("JPK/Logs/MSN030.log");
   #endif
}

struct Log
{
    juce::CriticalSection lock;
    std::deque<juce::String> lines;   // newest last
    bool fileOn = true;               // tests switch it off
};
inline Log& log() { static Log l; return l; }

/** "hh:mm:ss.mmm [pid] #slot text" into the panel buffer and the file. slot < 0 = no slot. */
inline void event (int slot, const juce::String& text)
{
    const auto now = juce::Time::getCurrentTime();
    const juce::String line = now.formatted ("%H:%M:%S") + "." + juce::String (now.getMilliseconds()).paddedLeft ('0', 3)
                            + " [" + juce::String (pid()) + "] " + (slot >= 0 ? "#" + juce::String (slot + 1) + " " : juce::String ("   ")) + text;
    auto& l = log();
    const juce::ScopedLock sl (l.lock);
    l.lines.push_back (line);
    while ((int) l.lines.size() > kKeep) l.lines.pop_front();
    if (! l.fileOn) return;
    auto f = logFile();
    if (! f.getParentDirectory().exists()) f.getParentDirectory().createDirectory();
    if (f.getSize() > kRotateBytes)
    {
        auto old = f.getSiblingFile ("MSN030.1.log");
        old.deleteFile(); f.moveFileTo (old);
    }
    f.appendText (now.formatted ("%Y-%m-%d ") + line + "\n", false, false, "\n");
}

inline std::vector<juce::String> recent()
{
    auto& l = log();
    const juce::ScopedLock sl (l.lock);
    return { l.lines.begin(), l.lines.end() };
}
}
