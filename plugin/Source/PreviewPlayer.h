#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>
#include <vector>

namespace otk
{

/** Reprodukcija odabrane datoteke (PLAY / STOP) s opcionalnim klikom metronoma na detektiranim udarcima.

    Datoteka se otvara u pozadinskoj dretvi; JUCE formati se čitaju s diska (read-ahead), a formati koje
    dekodira Windows Media Foundation (M4A/AAC...) dekodiraju se u memoriju (16-bit stereo).
    Zvuk se miješa u izlaz procesora u processBlock(). */
class PreviewPlayer : private juce::Thread
{
public:
    enum class State { Empty, Loading, Ready, Failed };

    PreviewPlayer();
    ~PreviewPlayer() override;

    // --- audio dretva ---
    void prepareToPlay (double sampleRate, int maxBlockSize);
    void releaseResources();
    /** Dodaje (miješa) zvuk reprodukcije u buffer. */
    void addNextBlock (juce::AudioBuffer<float>& buffer);

    // --- dretva sučelja ---
    /** Učitava datoteku (asinkrono). trackId služi samo za praćenje koja je pjesma učitana. */
    void load (int trackId, const juce::File& file, bool autoPlay);
    void unload();

    void play();
    void pause();
    void togglePlay();
    /** STOP: zaustavlja i vraća na početak. */
    void stop();
    void setPosition (double seconds);

    bool isPlaying() const noexcept         { return playing.load(); }
    double getPosition() const noexcept     { return positionSeconds.load(); }
    double getLength() const noexcept       { return lengthSeconds.load(); }
    int getLoadedTrackId() const noexcept   { return loadedTrackId.load(); }
    State getState() const noexcept         { return state.load(); }
    juce::String getError() const;

    void setBeats (std::vector<double> beatTimes);
    void setClickEnabled (bool on) noexcept { clickEnabled.store (on); }
    bool isClickEnabled() const noexcept    { return clickEnabled.load(); }
    void setGain (float g) noexcept         { gain.store (juce::jlimit (0.0f, 2.0f, g)); }
    float getGain() const noexcept          { return gain.load(); }

    /** Vrijeme (u sekundama pozicije pjesme) zadnjeg odsviranog udarca, za pulsiranje u sučelju. */
    double getLastBeatTime() const noexcept { return lastBeatTime.load(); }

private:
    void run() override;
    void installSource (std::unique_ptr<juce::PositionableAudioSource> src,
                        std::unique_ptr<juce::AudioFormatReader> reader,
                        double sourceRate, int id, bool autoPlay);
    void renderClicks (juce::AudioBuffer<float>& buffer, int bufferOffset, double startSeconds, int numSamples);

    juce::TimeSliceThread readAheadThread { "Otkrivanje read-ahead" };
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::PositionableAudioSource> source;
    std::unique_ptr<juce::AudioFormatReader> reader;
    juce::AudioBuffer<float> scratch;

    juce::CriticalSection apiLock;      // poziva sučelje i dretva za učitavanje
    juce::CriticalSection requestLock;
    juce::File requestFile;
    int requestId = 0;
    bool requestAutoPlay = false;
    std::atomic<int> requestGeneration { 0 };
    juce::String error;

    juce::SpinLock beatLock;
    std::vector<double> beats;

    double deviceRate = 44100.0;
    int deviceBlock = 512;
    bool prepared = false;

    std::atomic<bool> playing { false };
    std::atomic<bool> clickEnabled { false };
    std::atomic<float> gain { 1.0f };
    std::atomic<double> positionSeconds { 0.0 };
    std::atomic<double> lengthSeconds { 0.0 };
    std::atomic<double> lastBeatTime { -1.0 };
    std::atomic<int> loadedTrackId { 0 };
    std::atomic<State> state { State::Empty };

    // stanje klika (samo audio dretva)
    int clickRemaining = 0;
    int clickLength = 0;
    double clickPhase = 0.0;
    double clickFreq = 1600.0;
    float smoothedGain = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreviewPlayer)
};

} // namespace otk
