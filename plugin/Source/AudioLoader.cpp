#include "AudioLoader.h"
#include "MediaFoundationDecoder.h"

namespace otk
{

namespace
{
    const juce::StringArray& mediaFoundationExtensions()
    {
        static const juce::StringArray exts { ".m4a", ".aac", ".mp4", ".alac", ".m4b" };
        return exts;
    }

    juce::AudioFormatManager& formatManager()
    {
        // AudioFormatManager je samo popis formata; kreiranje čitača je sigurno iz više dretvi
        // jer svaki poziv dobiva vlastiti AudioFormatReader.
        static juce::AudioFormatManager manager;
        static const bool init = [] { manager.registerBasicFormats(); return true; }();
        juce::ignoreUnused (init);
        return manager;
    }

    bool tryMediaFoundation (const juce::File& file, double maxSeconds, const std::atomic<bool>* cancel, LoadedAudio& out)
    {
       #if JUCE_WINDOWS
        std::string err;
        double sr = 0.0, dur = 0.0;
        if (decodeWithMediaFoundation (file.getFullPathName().toWideCharPointer(), maxSeconds, cancel,
                                       out.mono, sr, dur, err))
        {
            out.ok = true;
            out.sampleRate = sr;
            out.durationSeconds = dur;
            return true;
        }
        out.error = juce::String::fromUTF8 (err.c_str());
        return false;
       #else
        juce::ignoreUnused (file, maxSeconds, cancel);
        out.error = juce::String::fromUTF8 ("Format nije podržan na ovom sustavu.");
        return false;
       #endif
    }
}

LoadedAudio loadAudioFileMono (const juce::File& file, double maxSeconds, const std::atomic<bool>* cancel)
{
    LoadedAudio out;

    if (! file.existsAsFile())
    {
        out.error = juce::String::fromUTF8 ("Datoteka ne postoji.");
        return out;
    }

    const auto ext = file.getFileExtension().toLowerCase();
    if (mediaFoundationExtensions().contains (ext))
    {
        tryMediaFoundation (file, maxSeconds, cancel, out);
        return out;
    }

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager().createReaderFor (file));
    if (reader == nullptr)
    {
        // npr. neobični MP3/WMA - pokušaj sistemski dekoder na Windowsu
        if (tryMediaFoundation (file, maxSeconds, cancel, out))
            return out;
        out.error = juce::String::fromUTF8 ("Format datoteke nije podržan ili je datoteka oštećena.");
        return out;
    }

    const double sr = reader->sampleRate;
    const auto totalFrames = (juce::int64) reader->lengthInSamples;
    const int numChannels = (int) juce::jlimit (1u, 8u, reader->numChannels);
    if (sr <= 0.0 || totalFrames <= 0)
    {
        out.error = juce::String::fromUTF8 ("Datoteka ne sadrži audio podatke.");
        return out;
    }

    out.sampleRate = sr;
    out.durationSeconds = (double) totalFrames / sr;

    const auto framesToRead = (juce::int64) std::min ((double) totalFrames, std::max (1.0, maxSeconds * sr));
    out.mono.resize ((size_t) framesToRead, 0.0f);

    constexpr int blockSize = 1 << 16;
    juce::AudioBuffer<float> block (numChannels, blockSize);
    const float scale = 1.0f / (float) numChannels;

    for (juce::int64 pos = 0; pos < framesToRead; pos += blockSize)
    {
        if (cancel != nullptr && cancel->load())
        {
            out.error = juce::String::fromUTF8 ("Prekinuto.");
            out.mono.clear();
            return out;
        }

        const int n = (int) std::min<juce::int64> (blockSize, framesToRead - pos);
        block.clear();
        if (! reader->read (&block, 0, n, pos, true, numChannels > 1))
        {
            // djelomično pročitano - nastavi s onim što imamo
            out.mono.resize ((size_t) pos);
            break;
        }

        float* dst = out.mono.data() + pos;
        for (int c = 0; c < numChannels; ++c)
        {
            const float* src = block.getReadPointer (c);
            for (int i = 0; i < n; ++i)
                dst[i] += src[i] * scale;
        }
    }

    out.ok = ! out.mono.empty();
    if (! out.ok)
        out.error = juce::String::fromUTF8 ("Datoteku nije moguće pročitati.");
    return out;
}

juce::String supportedAudioWildcard()
{
    juce::StringArray exts;
    for (auto* f : formatManager())
        for (auto& e : f->getFileExtensions())
            exts.addIfNotAlreadyThere ("*" + e.toLowerCase());
   #if JUCE_WINDOWS
    for (auto& e : mediaFoundationExtensions())
        exts.addIfNotAlreadyThere ("*" + e);
   #endif
    return exts.joinIntoString (";");
}

bool isSupportedAudioFile (const juce::File& file)
{
    const auto ext = file.getFileExtension().toLowerCase();
    if (ext.isEmpty())
        return false;
   #if JUCE_WINDOWS
    if (mediaFoundationExtensions().contains (ext))
        return true;
   #endif
    for (auto* f : formatManager())
        if (f->getFileExtensions().contains (ext, true))
            return true;
    return false;
}

juce::Array<juce::File> expandToAudioFiles (const juce::StringArray& paths)
{
    juce::Array<juce::File> files;
    for (const auto& p : paths)
    {
        const juce::File f (p);
        if (f.isDirectory())
        {
            for (const auto& entry : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
            {
                const auto& file = entry.getFile();
                if (isSupportedAudioFile (file) && ! file.getFileName().startsWithChar ('.'))
                    files.addIfNotAlreadyThere (file);
            }
        }
        else if (f.existsAsFile() && isSupportedAudioFile (f))
        {
            files.addIfNotAlreadyThere (f);
        }
    }

    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareNatural (b.getFullPathName()) < 0;
    });
    return files;
}

} // namespace otk
