#include "MediaFoundationDecoder.h"

#if defined(_WIN32)

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mfreadwrite.h>
#include <propvarutil.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace otk
{

namespace
{
    template <typename T>
    struct ComPtr
    {
        T* p = nullptr;
        ComPtr() = default;
        ComPtr (const ComPtr&) = delete;
        ComPtr& operator= (const ComPtr&) = delete;
        ~ComPtr() { reset(); }
        void reset()
        {
            if (p != nullptr)
            {
                p->Release();
                p = nullptr;
            }
        }
        T** operator&() { reset(); return &p; }
        T* operator->() const { return p; }
        explicit operator bool() const { return p != nullptr; }
    };

    struct MFSession
    {
        bool comInitialised = false;
        bool mfStarted = false;

        MFSession()
        {
            const HRESULT hr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
            comInitialised = SUCCEEDED (hr); // RPC_E_CHANGED_MODE: COM već radi u drugom modu - u redu
            mfStarted = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE));
        }

        ~MFSession()
        {
            if (mfStarted)
                MFShutdown();
            if (comInitialised)
                CoUninitialize();
        }
    };
}

static bool decodeWithMediaFoundationStream (const std::wstring& path,
                                      const std::atomic<bool>* cancel,
                                      const std::function<void (unsigned channels, double sampleRate, double durationSeconds)>& onFormat,
                                      const std::function<bool (const float* interleaved, size_t frames)>& onChunk,
                                      std::string& errorOut)
{
    MFSession session;
    if (! session.mfStarted)
    {
        errorOut = "Media Foundation nije dostupan.";
        return false;
    }

    ComPtr<IMFSourceReader> reader;
    if (FAILED (MFCreateSourceReaderFromURL (path.c_str(), nullptr, &reader)) || ! reader)
    {
        errorOut = "Format datoteke nije podržan.";
        return false;
    }

    const DWORD audioStream = (DWORD) MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    reader->SetStreamSelection ((DWORD) MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED (reader->SetStreamSelection (audioStream, TRUE)))
    {
        errorOut = "Datoteka nema audio zapis.";
        return false;
    }

    {
        ComPtr<IMFMediaType> wanted;
        if (FAILED (MFCreateMediaType (&wanted)))
        {
            errorOut = "Media Foundation greška.";
            return false;
        }
        wanted->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        wanted->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_Float);
        if (FAILED (reader->SetCurrentMediaType (audioStream, nullptr, wanted.p)))
        {
            errorOut = "Dekoder za ovaj format nije dostupan.";
            return false;
        }
    }

    UINT32 channels = 0, rate = 0;
    {
        ComPtr<IMFMediaType> actual;
        if (FAILED (reader->GetCurrentMediaType (audioStream, &actual)))
        {
            errorOut = "Media Foundation greška.";
            return false;
        }
        GUID subtype {};
        actual->GetGUID (MF_MT_SUBTYPE, &subtype);
        actual->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &channels);
        actual->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
        if (subtype != MFAudioFormat_Float || channels == 0 || rate == 0)
        {
            errorOut = "Neočekivan audio format.";
            return false;
        }
    }

    double durationSeconds = 0.0;
    {
        PROPVARIANT var;
        PropVariantInit (&var);
        if (SUCCEEDED (reader->GetPresentationAttribute ((DWORD) MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &var)))
        {
            if (var.vt == VT_UI8)
                durationSeconds = (double) var.uhVal.QuadPart / 1.0e7; // jedinice od 100 ns
        }
        PropVariantClear (&var);
    }

    onFormat ((unsigned) channels, (double) rate, durationSeconds);

    for (;;)
    {
        if (cancel != nullptr && cancel->load())
        {
            errorOut = "Prekinuto.";
            return false;
        }

        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        if (FAILED (reader->ReadSample (audioStream, 0, nullptr, &flags, nullptr, &sample)))
            break;
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0)
            break;
        if (! sample)
            continue;

        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED (sample->ConvertToContiguousBuffer (&buffer)))
            continue;

        BYTE* data = nullptr;
        DWORD length = 0;
        if (FAILED (buffer->Lock (&data, nullptr, &length)))
            continue;

        const bool more = onChunk (reinterpret_cast<const float*> (data), length / (sizeof (float) * channels));
        buffer->Unlock();
        if (! more)
            break;
    }
    return true;
}

bool decodeWithMediaFoundation (const std::wstring& path,
                                double maxSeconds,
                                const std::atomic<bool>* cancel,
                                std::vector<float>& monoOut,
                                double& sampleRateOut,
                                double& durationSecondsOut,
                                std::string& errorOut)
{
    monoOut.clear();
    sampleRateOut = 0.0;
    durationSecondsOut = 0.0;
    unsigned numChannels = 1;
    size_t maxFrames = 1;
    float scale = 1.0f;

    const bool ok = decodeWithMediaFoundationStream (path, cancel,
        [&] (unsigned ch, double sr, double dur)
        {
            numChannels = ch;
            sampleRateOut = sr;
            durationSecondsOut = dur;
            scale = 1.0f / (float) ch;
            maxFrames = (size_t) std::max (1.0, maxSeconds * sr);
            monoOut.reserve (std::min<size_t> (maxFrames, (size_t) (dur > 0 ? dur * sr + sr : sr * 600)));
        },
        [&] (const float* f, size_t frames)
        {
            for (size_t i = 0; i < frames && monoOut.size() < maxFrames; ++i)
            {
                float acc = 0.0f;
                for (unsigned c = 0; c < numChannels; ++c)
                    acc += f[i * numChannels + c];
                monoOut.push_back (acc * scale);
            }
            return monoOut.size() < maxFrames;
        },
        errorOut);

    if (! ok)
        return false;

    if (durationSecondsOut <= 0.0 && sampleRateOut > 0.0)
        durationSecondsOut = (double) monoOut.size() / sampleRateOut;

    if (monoOut.empty())
    {
        errorOut = "Datoteka ne sadrži audio podatke.";
        return false;
    }
    return true;
}

bool decodeWithMediaFoundationStereo16 (const std::wstring& path,
                                        double maxSeconds,
                                        const std::atomic<bool>* cancel,
                                        std::vector<int16_t>& interleavedOut,
                                        double& sampleRateOut,
                                        std::string& errorOut)
{
    interleavedOut.clear();
    sampleRateOut = 0.0;
    unsigned numChannels = 1;
    size_t maxValues = 2;

    const bool ok = decodeWithMediaFoundationStream (path, cancel,
        [&] (unsigned ch, double sr, double dur)
        {
            numChannels = ch;
            sampleRateOut = sr;
            maxValues = 2 * (size_t) std::max (1.0, maxSeconds * sr);
            interleavedOut.reserve (std::min<size_t> (maxValues, 2 * (size_t) (dur > 0 ? dur * sr + sr : sr * 600)));
        },
        [&] (const float* f, size_t frames)
        {
            const auto toI16 = [] (float v) { return (int16_t) std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f); };
            for (size_t i = 0; i < frames && interleavedOut.size() < maxValues; ++i)
            {
                const float l = f[i * numChannels];
                const float r = numChannels > 1 ? f[i * numChannels + 1] : l;
                interleavedOut.push_back (toI16 (l));
                interleavedOut.push_back (toI16 (r));
            }
            return interleavedOut.size() < maxValues;
        },
        errorOut);

    if (! ok)
        return false;
    if (interleavedOut.empty())
    {
        errorOut = "Datoteka ne sadrži audio podatke.";
        return false;
    }
    return true;
}

} // namespace otk

#else

namespace otk
{

bool decodeWithMediaFoundation (const std::wstring&, double, const std::atomic<bool>*,
                                std::vector<float>&, double&, double&, std::string& errorOut)
{
    errorOut = "Format nije podržan na ovom sustavu.";
    return false;
}

bool decodeWithMediaFoundationStereo16 (const std::wstring&, double, const std::atomic<bool>*,
                                        std::vector<int16_t>&, double&, std::string& errorOut)
{
    errorOut = "Format nije podržan na ovom sustavu.";
    return false;
}

} // namespace otk

#endif
