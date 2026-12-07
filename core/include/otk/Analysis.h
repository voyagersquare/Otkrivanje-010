// Otkrivanje - detekcija tonaliteta (key) i tempa (BPM)
// Javno sučelje jezgre za analizu. Jezgra ne ovisi o JUCE-u.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace otk
{

/** Postavke analize. */
struct AnalysisSettings
{
    /** Raspon tempa u koji se rezultat "presavija" (×2 / ÷2).
        0 / 0 znači automatski odabir (bez prisilnog raspona). */
    double minBpm = 0.0;
    double maxBpm = 0.0;

    /** Traži promjene tonaliteta unutar pjesme. */
    bool detectKeyChanges = true;

    /** Analizira se najviše ovoliko sekundi audija (od početka). */
    double maxSeconds = 20.0 * 60.0;
};

struct KeyCandidate
{
    int tonic = 0;        // 0 = C, 1 = C#, ... 11 = B
    bool minor = false;
    double score = 0.0;   // korelacija s profilom (-1..1)
    double probability = 0.0; // 0..1 (relativno među 24 tonaliteta)
};

struct KeySegment
{
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    int tonic = 0;
    bool minor = false;
};

struct KeyResult
{
    bool valid = false;
    int tonic = 0;
    bool minor = false;
    double confidence = 0.0;                 // 0..1
    std::vector<KeyCandidate> candidates;    // sortirano, najbolji prvi (top 5)
    double tuningCents = 0.0;                // odstupanje od A = 440 Hz
    double referenceHz = 440.0;
    std::vector<KeySegment> segments;        // > 1 element ako postoji modulacija
    std::array<float, 12> chroma {};         // prosječni kromagram (C..B), normaliziran na max = 1
};

struct TempoResult
{
    bool valid = false;
    double bpm = 0.0;              // glavni rezultat (decimalni)
    double confidence = 0.0;       // 0..1
    bool stable = true;            // stalan tempo?
    double minLocalBpm = 0.0;      // raspon lokalnog tempa (za promjenjiv tempo)
    double maxLocalBpm = 0.0;
    std::vector<double> beats;     // vremena udaraca u sekundama (beat grid)
    std::vector<std::array<double, 2>> tempoCurve; // (vrijeme s, BPM)
    std::vector<double> alternatives; // tipično bpm/2 i bpm*2
};

struct AnalysisResult
{
    bool ok = false;
    std::string error;
    double durationSeconds = 0.0;
    double analysedSeconds = 0.0;
    KeyResult key;
    TempoResult tempo;
    std::vector<float> waveformPeaks;   // pregled valnog oblika (0..1), fiksni broj točaka
};

using ProgressCallback = std::function<void (float progress01)>;

/** Glavna klasa za analizu. Sigurno ju je pozivati iz pozadinske dretve. */
class Analyzer
{
public:
    /** channels: pokazivači na kanale (float, -1..1), numSamples po kanalu. */
    AnalysisResult analyse (const float* const* channels,
                            int numChannels,
                            std::size_t numSamples,
                            double sampleRate,
                            const AnalysisSettings& settings = {},
                            const ProgressCallback& progress = {},
                            const std::atomic<bool>* cancel = nullptr) const;
};

/** Pomoćna funkcija: presavija tempo u zadani raspon (×2 / ÷2). */
double foldTempoIntoRange (double bpm, double minBpm, double maxBpm);

} // namespace otk
