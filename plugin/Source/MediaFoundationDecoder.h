#pragma once

// Dekodiranje formata koje JUCE ne čita na Windowsu (M4A/AAC/ALAC/MP4 audio) preko
// Windows Media Foundationa, koji je ugrađen u Windows 10/11.

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace otk
{

/** Vraća true ako je dekodiranje uspjelo. Dostupno samo na Windowsu (inače vraća false). */
bool decodeWithMediaFoundation (const std::wstring& path,
                                double maxSeconds,
                                const std::atomic<bool>* cancel,
                                std::vector<float>& monoOut,
                                double& sampleRateOut,
                                double& durationSecondsOut,
                                std::string& errorOut);

/** Dekodira u isprepleteni stereo (L, R, L, R...) 16-bitni zapis za reprodukciju (PLAY). */
bool decodeWithMediaFoundationStereo16 (const std::wstring& path,
                                        double maxSeconds,
                                        const std::atomic<bool>* cancel,
                                        std::vector<int16_t>& interleavedOut,
                                        double& sampleRateOut,
                                        std::string& errorOut);

} // namespace otk
