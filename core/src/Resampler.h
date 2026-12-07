#pragma once

#include <atomic>
#include <cstddef>
#include <vector>

namespace otk
{

/** Kvalitetna promjena frekvencije uzorkovanja (windowed-sinc, Kaiser prozor). */
std::vector<float> resample (const float* input, std::size_t numSamples,
                             double sourceRate, double targetRate,
                             const std::atomic<bool>* cancel = nullptr);

} // namespace otk
