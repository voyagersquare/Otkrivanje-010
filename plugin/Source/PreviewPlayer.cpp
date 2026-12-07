#include "PreviewPlayer.h"
#include "MediaFoundationDecoder.h"

#include <algorithm>
#include <cmath>

namespace otk
{

namespace
{
    constexpr double kMaxPreviewSeconds = 30.0 * 60.0;

    /** Izvor zvuka iz memorije (16-bit isprepleteni stereo). */
    class Int16StereoSource final : public juce::PositionableAudioSource
    {
    public:
        explicit Int16StereoSource (std::vector<int16_t> d) : data (std::move (d)) {}

        void prepareToPlay (int, double) override {}
        void releaseResources() override {}

        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            const auto total = getTotalLength();
            auto p = pos.load();
            auto* l = info.buffer->getWritePointer (0, info.startSample);
            auto* r = info.buffer->getNumChannels() > 1 ? info.buffer->getWritePointer (1, info.startSample) : nullptr;
            constexpr float scale = 1.0f / 32768.0f;
            for (int i = 0; i < info.numSamples; ++i, ++p)
            {
                float lv = 0.0f, rv = 0.0f;
                if (p >= 0 && p < total)
                {
                    lv = (float) data[(size_t) p * 2] * scale;
                    rv = (float) data[(size_t) p * 2 + 1] * scale;
                }
                l[i] = r != nullptr ? lv : 0.5f * (lv + rv);
                if (r != nullptr)
                    r[i] = rv;
            }
            for (int ch = 2; ch < info.buffer->getNumChannels(); ++ch)
                info.buffer->clear (ch, info.startSample, info.numSamples);
            pos.store (p);
        }

        void setNextReadPosition (juce::int64 newPosition) override { pos.store (newPosition); }
        juce::int64 getNextReadPosition() const override             { return pos.load(); }
        juce::int64 getTotalLength() const override                  { return (juce::int64) (data.size() / 2); }
        bool isLooping() const override                              { return false; }

    private:
        std::vector<int16_t> data;
        std::atomic<juce::int64> pos { 0 };
    };

    bool isMediaFoundationExtension (const juce::File& f)
    {
        static const juce::StringArray exts { ".m4a", ".aac", ".mp4", ".alac", ".m4b" };
        return exts.contains (f.getFileExtension().toLowerCase());
    }

    juce::AudioFormatManager& formats()
    {
        static juce::AudioFormatManager manager;
        static const bool init = [] { manager.registerBasicFormats(); return true; }();
        juce::ignoreUnused (init);
        return manager;
    }
}

PreviewPlayer::PreviewPlayer() : juce::Thread ("Otkrivanje player loader")
{
    readAheadThread.startThread();
    startThread();
}

PreviewPlayer::~PreviewPlayer()
{
    signalThreadShouldExit();
    ++requestGeneration;
    notify();
    stopThread (5000);

    const juce::ScopedLock sl (apiLock);
    transport.setSource (nullptr);
    source.reset();
    reader.reset();
    readAheadThread.stopThread (2000);
}

//==============================================================================
// audio dretva

void PreviewPlayer::prepareToPlay (double sampleRate, int maxBlockSize)
{
    const juce::ScopedLock sl (apiLock);
    deviceRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    deviceBlock = std::max (32, maxBlockSize);
    scratch.setSize (2, std::max (deviceBlock, 2048), false, false, true);
    transport.prepareToPlay (deviceBlock, deviceRate);
    prepared = true;
    clickRemaining = 0;
}

void PreviewPlayer::releaseResources()
{
    const juce::ScopedLock sl (apiLock);
    transport.releaseResources();
    prepared = false;
}

void PreviewPlayer::addNextBlock (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numOut = buffer.getNumChannels();
    if (numOut == 0 || scratch.getNumSamples() == 0)
        return;

    const bool isPlayingNow = playing.load();
    const float targetGain = isPlayingNow ? gain.load() : 0.0f;

    for (int start = 0; start < numSamples;)
    {
        const int n = std::min (numSamples - start, scratch.getNumSamples());

        // dok svira, transport se uvijek čita (i kad je glasnoća 0, da pozicija i klik idu dalje);
        // nakon pauze još jedan blok za glatko utišavanje
        if (isPlayingNow || smoothedGain > 1.0e-4f)
        {
            const double t0 = transport.getCurrentPosition();
            juce::AudioSourceChannelInfo info (&scratch, 0, n);
            transport.getNextAudioBlock (info);
            const double t1 = transport.getCurrentPosition();

            // de-click: glatki prijelaz glasnoće (i kod PLAY/pauze)
            const float g0 = smoothedGain;
            const float g1 = targetGain;
            smoothedGain = isPlayingNow ? g1 : 0.0f;
            for (int ch = 0; ch < numOut; ++ch)
            {
                const int src = numOut == 1 ? -1 : std::min (ch, 1);
                if (src < 0)
                {
                    buffer.addFromWithRamp (0, start, scratch.getReadPointer (0), n, 0.5f * g0, 0.5f * g1);
                    buffer.addFromWithRamp (0, start, scratch.getReadPointer (1), n, 0.5f * g0, 0.5f * g1);
                }
                else
                {
                    buffer.addFromWithRamp (ch, start, scratch.getReadPointer (src), n, g0, g1);
                }
            }

            if (playing.load())
            {
                if (t1 > t0 && t1 - t0 < 1.0)
                    renderClicks (buffer, start, t0, n);
                positionSeconds.store (t1);
            }

            if (playing.load() && ! transport.isPlaying())
            {
                // kraj pjesme
                playing.store (false);
                positionSeconds.store (lengthSeconds.load());
            }
        }

        start += n;
    }
}

void PreviewPlayer::renderClicks (juce::AudioBuffer<float>& buffer, int bufferOffset, double startSeconds, int numSamples)
{
    const double secondsPerSample = 1.0 / deviceRate;
    const double endSeconds = startSeconds + numSamples * secondsPerSample;

    // udarac unutar [startSeconds, endSeconds)
    int beatOffset = -1;
    {
        const juce::SpinLock::ScopedTryLockType tl (beatLock);
        if (tl.isLocked() && ! beats.empty())
        {
            auto it = std::lower_bound (beats.begin(), beats.end(), startSeconds);
            if (it != beats.end() && *it < endSeconds)
            {
                beatOffset = juce::jlimit (0, numSamples - 1, (int) std::floor ((*it - startSeconds) / secondsPerSample));
                lastBeatTime.store (*it);
            }
        }
    }

    if (! clickEnabled.load())
    {
        clickRemaining = 0;
        return;
    }
    if (beatOffset < 0 && clickRemaining <= 0)
        return;

    const int numOut = buffer.getNumChannels();
    const double inc = juce::MathConstants<double>::twoPi * clickFreq / deviceRate;
    constexpr float amp = 0.45f;

    for (int i = 0; i < numSamples; ++i)
    {
        if (i == beatOffset)
        {
            clickLength = std::max (1, (int) (0.030 * deviceRate));
            clickRemaining = clickLength;
            clickPhase = 0.0;
        }
        if (clickRemaining <= 0)
        {
            if (beatOffset < i)
                break;
            continue;
        }
        const float env = std::exp (-6.0f * (float) (clickLength - clickRemaining) / (float) clickLength);
        const float v = amp * env * (float) std::sin (clickPhase);
        clickPhase += inc;
        --clickRemaining;
        for (int ch = 0; ch < numOut; ++ch)
            buffer.addSample (ch, bufferOffset + i, v);
    }
}

//==============================================================================
// sučelje

juce::String PreviewPlayer::getError() const
{
    const juce::ScopedLock sl (requestLock);
    return error;
}

void PreviewPlayer::setBeats (std::vector<double> beatTimes)
{
    std::sort (beatTimes.begin(), beatTimes.end());
    const juce::SpinLock::ScopedLockType sl (beatLock);
    beats.swap (beatTimes);
}

void PreviewPlayer::load (int trackId, const juce::File& file, bool autoPlay)
{
    {
        const juce::ScopedLock sl (requestLock);
        requestFile = file;
        requestId = trackId;
        requestAutoPlay = autoPlay;
        error.clear();
    }
    playing.store (false);
    state.store (State::Loading);
    loadedTrackId.store (trackId);
    ++requestGeneration;
    notify();
}

void PreviewPlayer::unload()
{
    ++requestGeneration;
    const juce::ScopedLock sl (apiLock);
    playing.store (false);
    transport.setSource (nullptr);
    source.reset();
    reader.reset();
    lengthSeconds.store (0.0);
    positionSeconds.store (0.0);
    loadedTrackId.store (0);
    state.store (State::Empty);
}

void PreviewPlayer::play()
{
    const juce::ScopedLock sl (apiLock);
    if (state.load() != State::Ready)
        return;
    if (positionSeconds.load() >= lengthSeconds.load() - 0.02)
    {
        transport.setPosition (0.0);
        positionSeconds.store (0.0);
    }
    if (! transport.isPlaying())
        transport.start();
    lastBeatTime.store (-1.0);
    playing.store (true);
}

void PreviewPlayer::pause()
{
    playing.store (false);
}

void PreviewPlayer::togglePlay()
{
    if (playing.load())
        pause();
    else
        play();
}

void PreviewPlayer::stop()
{
    const juce::ScopedLock sl (apiLock);
    playing.store (false);
    transport.setPosition (0.0);
    positionSeconds.store (0.0);
    lastBeatTime.store (-1.0);
}

void PreviewPlayer::setPosition (double seconds)
{
    const juce::ScopedLock sl (apiLock);
    if (state.load() != State::Ready)
        return;
    seconds = juce::jlimit (0.0, std::max (0.0, lengthSeconds.load() - 0.01), seconds);
    transport.setPosition (seconds);
    positionSeconds.store (seconds);
    lastBeatTime.store (-1.0);
    if (playing.load() && ! transport.isPlaying())
        transport.start();
}

//==============================================================================
// učitavanje

void PreviewPlayer::installSource (std::unique_ptr<juce::PositionableAudioSource> src,
                                   std::unique_ptr<juce::AudioFormatReader> newReader,
                                   double sourceRate, int id, bool autoPlay)
{
    const juce::ScopedLock sl (apiLock);
    playing.store (false);
    transport.setSource (nullptr);
    source = std::move (src);   // stari izvor se briše prije starog čitača
    reader = std::move (newReader);

    const bool fromDisk = reader != nullptr;
    transport.setSource (source.get(), fromDisk ? 65536 : 0, fromDisk ? &readAheadThread : nullptr, sourceRate, 2);
    transport.setPosition (0.0);
    transport.start();

    lengthSeconds.store (transport.getLengthInSeconds());
    positionSeconds.store (0.0);
    lastBeatTime.store (-1.0);
    loadedTrackId.store (id);
    state.store (State::Ready);
    if (autoPlay)
        playing.store (true);
}

void PreviewPlayer::run()
{
    int handled = requestGeneration.load();

    while (! threadShouldExit())
    {
        if (requestGeneration.load() == handled)
        {
            wait (-1);
            continue;
        }

        const int gen = requestGeneration.load();
        handled = gen;

        juce::File file;
        int id = 0;
        bool autoPlay = false;
        {
            const juce::ScopedLock sl (requestLock);
            file = requestFile;
            id = requestId;
            autoPlay = requestAutoPlay;
        }

        std::atomic<bool> cancel { false };
        juce::String err;

        std::unique_ptr<juce::AudioFormatReader> rdr;
        if (! isMediaFoundationExtension (file))
            rdr.reset (formats().createReaderFor (file));

        if (rdr != nullptr && rdr->sampleRate > 0.0 && rdr->lengthInSamples > 0)
        {
            const double rate = rdr->sampleRate;
            auto src = std::make_unique<juce::AudioFormatReaderSource> (rdr.get(), false);
            if (requestGeneration.load() == gen)
                installSource (std::move (src), std::move (rdr), rate, id, autoPlay);
            continue;
        }

        // M4A/AAC (i ostalo što JUCE ne čita) preko Windows Media Foundationa
        std::vector<int16_t> pcm;
        double rate = 0.0;
        std::string mfError;
        bool ok = false;
       #if JUCE_WINDOWS
        ok = decodeWithMediaFoundationStereo16 (file.getFullPathName().toWideCharPointer(), kMaxPreviewSeconds,
                                                &cancel, pcm, rate, mfError);
       #else
        mfError = "Format nije podržan na ovom sustavu.";
       #endif

        if (requestGeneration.load() != gen)
            continue;

        if (ok && rate > 0.0)
        {
            installSource (std::make_unique<Int16StereoSource> (std::move (pcm)), nullptr, rate, id, autoPlay);
        }
        else
        {
            const juce::ScopedLock sl (requestLock);
            error = file.existsAsFile() ? juce::String::fromUTF8 (mfError.c_str())
                                        : juce::String::fromUTF8 ("Datoteka ne postoji.");
            state.store (State::Failed);
        }
    }
}

} // namespace otk
