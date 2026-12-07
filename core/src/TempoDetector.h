#pragma once

#include "otk/Analysis.h"

#include <atomic>
#include <vector>

namespace otk
{

/** Detekcija tempa i udaraca. Ulaz: mono signal (preporučeno 22050 Hz). */
TempoResult detectTempo (const std::vector<float>& mono, double sampleRate,
                         const AnalysisSettings& settings,
                         const ProgressCallback& progress,
                         const std::atomic<bool>* cancel);

} // namespace otk
