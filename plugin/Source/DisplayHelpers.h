#pragma once

#include <juce_core/juce_core.h>

#include "AnalysisEngine.h"
#include "otk/KeyNotation.h"

#include <cmath>

namespace otk::display
{

inline double effectiveBpm (const TrackEntry& t, const AnalysisSettings& s)
{
    if (! t.result.tempo.valid)
        return 0.0;
    return foldTempoIntoRange (t.result.tempo.bpm, s.minBpm, s.maxBpm) * t.bpmFactor;
}

/** Udarci prilagođeni prikazanom tempu (udvostručeni / prepolovljeni). */
inline std::vector<double> displayBeats (const TrackEntry& t, double effBpm)
{
    std::vector<double> beats = t.result.tempo.beats;
    if (! t.result.tempo.valid || beats.size() < 2 || effBpm <= 0.0)
        return beats;

    double ratio = effBpm / t.result.tempo.bpm;
    int guard = 0;
    while (ratio > 1.5 && guard++ < 4)
    {
        std::vector<double> out;
        out.reserve (beats.size() * 2);
        for (size_t i = 0; i + 1 < beats.size(); ++i)
        {
            out.push_back (beats[i]);
            out.push_back (0.5 * (beats[i] + beats[i + 1]));
        }
        out.push_back (beats.back());
        beats.swap (out);
        ratio *= 0.5;
    }
    while (ratio < 0.75 && guard++ < 8)
    {
        std::vector<double> out;
        for (size_t i = 0; i < beats.size(); i += 2)
            out.push_back (beats[i]);
        beats.swap (out);
        ratio *= 2.0;
    }
    return beats;
}

inline juce::String formatBpm (double bpm)
{
    return bpm > 0.0 ? juce::String (bpm, 2) : juce::String ("-");
}

inline juce::String formatTime (double seconds)
{
    const int s = (int) std::round (seconds);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

inline juce::String keyText (int tonic, bool minor, int notation)
{
    switch (notation)
    {
        case 1:  return juce::String (keyNameShort (tonic, minor));
        case 2:  return juce::String (camelot (tonic, minor));
        case 3:  return juce::String (openKey (tonic, minor));
        default: return juce::String::fromUTF8 (keyNameStandard (tonic, minor).c_str());
    }
}

/** Tekst za međuspremnik, npr. "A mol (Am, 8A) - 127.98 BPM". */
inline juce::String summaryText (const TrackEntry& t, const AnalysisSettings& s)
{
    juce::String out;
    if (t.result.key.valid)
        out << juce::String::fromUTF8 (keyNameStandard (t.result.key.tonic, t.result.key.minor).c_str())
            << " (" << keyNameShort (t.result.key.tonic, t.result.key.minor) << ", " << camelot (t.result.key.tonic, t.result.key.minor) << ")";
    if (t.result.tempo.valid)
    {
        if (out.isNotEmpty())
            out << " - ";
        out << formatBpm (effectiveBpm (t, s)) << " BPM";
    }
    return out;
}

} // namespace otk::display
