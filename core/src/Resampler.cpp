#include "Resampler.h"
#include "DspUtils.h"

#include <cmath>

namespace otk
{

namespace
{
    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        const double q = x * x / 4.0;
        for (int k = 1; k < 50; ++k)
        {
            term *= q / ((double) k * (double) k);
            sum += term;
            if (term < sum * 1e-12)
                break;
        }
        return sum;
    }

    struct SincTable
    {
        static constexpr int halfWidth = 16;     // broj nul-točaka sinc-a sa svake strane
        static constexpr int resolution = 512;   // točaka po jedinici
        std::vector<float> table;

        SincTable()
        {
            const double beta = 8.0;
            const double i0b = besselI0 (beta);
            const int size = halfWidth * resolution + 2;
            table.resize ((size_t) size);
            for (int i = 0; i < size; ++i)
            {
                const double u = (double) i / resolution;
                double v = 0.0;
                if (u < halfWidth)
                {
                    const double sinc = (u == 0.0) ? 1.0 : std::sin (kPi * u) / (kPi * u);
                    const double r = u / halfWidth;
                    const double win = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
                    v = sinc * win;
                }
                table[(size_t) i] = (float) v;
            }
        }

        float at (double u) const
        {
            const double pos = u * resolution;
            const size_t i = (size_t) pos;
            if (i + 1 >= table.size())
                return 0.0f;
            const float f = (float) (pos - (double) i);
            return table[i] + (table[i + 1] - table[i]) * f;
        }
    };

    const SincTable& sincTable()
    {
        static const SincTable t;
        return t;
    }
}

std::vector<float> resample (const float* input, std::size_t numSamples,
                             double sourceRate, double targetRate,
                             const std::atomic<bool>* cancel)
{
    if (numSamples == 0 || sourceRate <= 0.0 || targetRate <= 0.0)
        return {};

    if (std::abs (sourceRate - targetRate) < 1e-9)
        return std::vector<float> (input, input + numSamples);

    const auto& table = sincTable();
    const double ratio = sourceRate / targetRate;           // ulaznih uzoraka po izlaznom
    const double cutoff = std::min (1.0, 1.0 / ratio) * 0.94; // relativno na Nyquist ulaza
    const double halfWidthInput = SincTable::halfWidth / cutoff;
    const int taps = (int) std::ceil (halfWidthInput);

    const auto outLen = (std::size_t) std::floor ((double) numSamples / ratio);
    std::vector<float> out (outLen);

    const long long n = (long long) numSamples;
    for (std::size_t j = 0; j < outLen; ++j)
    {
        if ((j & 0xFFFF) == 0)
            throwIfCancelled (cancel);

        const double t = (double) j * ratio;
        const long long base = (long long) std::floor (t);
        const long long a = std::max (0LL, base - taps + 1);
        const long long b = std::min (n - 1, base + taps);

        double acc = 0.0;
        for (long long i = a; i <= b; ++i)
        {
            const double u = std::abs (t - (double) i) * cutoff;
            if (u >= SincTable::halfWidth)
                continue;
            acc += (double) input[i] * table.at (u);
        }
        out[j] = (float) (acc * cutoff);
    }
    return out;
}

} // namespace otk
