#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <vector>

namespace otk
{

struct LoadedAudio
{
    bool ok = false;
    juce::String error;
    std::vector<float> mono;      // mono signal (prosjek kanala), najviše maxSeconds
    double sampleRate = 0.0;
    double durationSeconds = 0.0; // puno trajanje datoteke
};

/** Učitava audio datoteku i miješa je u mono. Sigurno za pozadinske dretve. */
LoadedAudio loadAudioFileMono (const juce::File& file, double maxSeconds, const std::atomic<bool>* cancel = nullptr);

/** Podržane ekstenzije, npr. "*.wav;*.mp3;..." */
juce::String supportedAudioWildcard();

bool isSupportedAudioFile (const juce::File& file);

/** Proširuje mape u popis podržanih audio datoteka (rekurzivno). */
juce::Array<juce::File> expandToAudioFiles (const juce::StringArray& paths);

} // namespace otk
