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

    // ukupno trajanje
    {
        PROPVARIANT var;
        PropVariantInit (&var);
        if (SUCCEEDED (reader->GetPresentationAttribute ((DWORD) MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &var)))
        {
            if (var.vt == VT_UI8)
                durationSecondsOut = (double) var.uhVal.QuadPart / 1.0e7; // jedinice od 100 ns
        }
        PropVariantClear (&var);
    }

    const size_t maxFrames = (size_t) std::max (1.0, maxSeconds * (double) rate);
    monoOut.reserve (std::min<size_t> (maxFrames, (size_t) (durationSecondsOut > 0 ? durationSecondsOut * rate + rate : rate * 600)));
    const float scale = 1.0f / (float) channels;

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

        const auto* f = reinterpret_cast<const float*> (data);
        const size_t frames = length / (sizeof (float) * channels);
        for (size_t i = 0; i < frames && monoOut.size() < maxFrames; ++i)
        {
            float acc = 0.0f;
            for (UINT32 c = 0; c < channels; ++c)
                acc += f[i * channels + c];
            monoOut.push_back (acc * scale);
        }
        buffer->Unlock();

        if (monoOut.size() >= maxFrames)
            break;
    }

    sampleRateOut = (double) rate;
    if (durationSecondsOut <= 0.0)
        durationSecondsOut = (double) monoOut.size() / (double) rate;

    if (monoOut.empty())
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

} // namespace otk

#endif
