#include "otk/Analysis.h"

#include "DspUtils.h"
#include "KeyDetector.h"
#include "Resampler.h"
#include "TempoDetector.h"

#include <cmath>

namespace otk
{

namespace
{
    constexpr double kTempoRate = 22050.0;
    constexpr double kKeyRate = 11025.0;
    constexpr int kWaveformPoints = 1200;
}

AnalysisResult Analyzer::analyse (const float* const* channels,
                                  int numChannels,
                                  std::size_t numSamples,
                                  double sampleRate,
                                  const AnalysisSettings& settings,
                                  const ProgressCallback& progress,
                                  const std::atomic<bool>* cancel) const
{
    AnalysisResult result;

    if (channels == nullptr || numChannels <= 0 || numSamples == 0 || sampleRate <= 0.0)
    {
        result.error = "Nema audio podataka.";
        return result;
    }

    result.durationSeconds = (double) numSamples / sampleRate;

    try
    {
        const auto maxSamples = (std::size_t) std::max (1.0, settings.maxSeconds * sampleRate);
        const std::size_t n = std::min (numSamples, maxSamples);
        result.analysedSeconds = (double) n / sampleRate;

        // 1. mono
        std::vector<float> mono (n, 0.0f);
        const float scale = 1.0f / (float) numChannels;
        for (int c = 0; c < numChannels; ++c)
        {
            const float* src = channels[c];
            if (src == nullptr)
                continue;
            for (std::size_t i = 0; i < n; ++i)
                mono[i] += src[i] * scale;
        }

        // pregled valnog oblika
        result.waveformPeaks.assign (kWaveformPoints, 0.0f);
        float globalPeak = 0.0f;
        for (int p = 0; p < kWaveformPoints; ++p)
        {
            const std::size_t a = n * (std::size_t) p / kWaveformPoints;
            const std::size_t b = std::max (a + 1, n * (std::size_t) (p + 1) / kWaveformPoints);
            float mx = 0.0f;
            for (std::size_t i = a; i < b && i < n; ++i)
                mx = std::max (mx, std::abs (mono[i]));
            result.waveformPeaks[(size_t) p] = mx;
            globalPeak = std::max (globalPeak, mx);
        }
        if (globalPeak > 0.0f)
            for (auto& v : result.waveformPeaks)
                v /= globalPeak;

        if (globalPeak < 1e-6f)
        {
            result.error = "Datoteka je tiha (nema signala).";
            return result;
        }

        auto stage = [&progress] (float from, float to)
        {
            return ProgressCallback ([&progress, from, to] (float p)
            {
                if (progress)
                    progress (from + (to - from) * p);
            });
        };

        if (progress)
            progress (0.01f);

        // 2. resampling
        auto x22 = resample (mono.data(), mono.size(), sampleRate, kTempoRate, cancel);
        mono.clear();
        mono.shrink_to_fit();
        if (progress)
            progress (0.12f);

        // 3. tempo
        result.tempo = detectTempo (x22, kTempoRate, settings, stage (0.12f, 0.5f), cancel);

        // 4. tonalitet
        auto x11 = resample (x22.data(), x22.size(), kTempoRate, kKeyRate, cancel);
        x22.clear();
        x22.shrink_to_fit();
        if (progress)
            progress (0.55f);

        result.key = detectKey (x11, kKeyRate, settings, stage (0.55f, 0.99f), cancel);

        result.ok = result.key.valid || result.tempo.valid;
        if (! result.ok)
            result.error = "Analiza nije uspjela (prekratak ili netonalan zapis).";

        if (progress)
            progress (1.0f);
    }
    catch (const Cancelled&)
    {
        result.ok = false;
        result.error = "Prekinuto.";
    }
    catch (const std::exception& e)
    {
        result.ok = false;
        result.error = std::string ("Greška: ") + e.what();
    }

    return result;
}

} // namespace otk
