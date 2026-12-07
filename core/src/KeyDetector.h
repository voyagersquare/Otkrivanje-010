#pragma once

#include "otk/Analysis.h"

#include <atomic>
#include <vector>

namespace otk
{

/** Detekcija tonaliteta. Ulaz: mono signal (preporučeno 11025 Hz). */
KeyResult detectKey (const std::vector<float>& mono, double sampleRate,
                     const AnalysisSettings& settings,
                     const ProgressCallback& progress,
                     const std::atomic<bool>* cancel);

/** Ocjena 24 tonaliteta za zadani kromagram (treble) i bas-kromagram.
    Indeks: tonic + (minor ? 12 : 0). Izloženo radi testiranja. */
std::array<double, 24> scoreKeys (const std::array<double, 12>& chroma,
                                  const std::array<double, 12>& bassChroma);

} // namespace otk
