#include "FFT.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <stdexcept>

namespace otk
{

namespace
{
    constexpr double twoPi = 6.283185307179586476925286766559;
}

RealFFT::RealFFT (int size) : n (size), half (size / 2)
{
    if (size < 4 || (size & (size - 1)) != 0)
        throw std::invalid_argument ("RealFFT: size must be a power of two >= 4");

    int bits = 0;
    while ((1 << bits) < half)
        ++bits;

    bitrev.resize ((size_t) half);
    for (int i = 0; i < half; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if (i & (1 << b))
                r |= 1 << (bits - 1 - b);
        bitrev[(size_t) i] = r;
    }

    twiddle.resize ((size_t) std::max (1, half / 2));
    for (int k = 0; k < (int) twiddle.size(); ++k)
    {
        const double a = -twoPi * k / half;
        twiddle[(size_t) k] = { (float) std::cos (a), (float) std::sin (a) };
    }

    post.resize ((size_t) half + 1);
    for (int k = 0; k <= half; ++k)
    {
        const double a = -twoPi * k / n;
        post[(size_t) k] = { (float) std::cos (a), (float) std::sin (a) };
    }

    work.resize ((size_t) half);
}

void RealFFT::transform (std::complex<float>* data, bool inverse) const
{
    for (int i = 0; i < half; ++i)
    {
        const int j = bitrev[(size_t) i];
        if (i < j)
            std::swap (data[i], data[j]);
    }

    for (int len = 2; len <= half; len <<= 1)
    {
        const int step = half / len;
        const int h = len / 2;
        for (int i = 0; i < half; i += len)
        {
            for (int k = 0; k < h; ++k)
            {
                auto w = twiddle[(size_t) (k * step)];
                if (inverse)
                    w = std::conj (w);
                const auto u = data[i + k];
                const auto v = data[i + k + h] * w;
                data[i + k] = u + v;
                data[i + k + h] = u - v;
            }
        }
    }
}

void RealFFT::forward (const float* input, std::complex<float>* output)
{
    for (int m = 0; m < half; ++m)
        work[(size_t) m] = { input[2 * m], input[2 * m + 1] };

    transform (work.data(), false);

    const auto z0 = work[0];
    output[0] = { z0.real() + z0.imag(), 0.0f };
    output[half] = { z0.real() - z0.imag(), 0.0f };

    const std::complex<float> minusHalfI (0.0f, -0.5f);
    for (int k = 1; k < half; ++k)
    {
        const auto zk = work[(size_t) k];
        const auto zc = std::conj (work[(size_t) (half - k)]);
        const auto e = (zk + zc) * 0.5f;
        const auto o = (zk - zc) * minusHalfI;
        output[k] = e + post[(size_t) k] * o;
    }
}

void RealFFT::inverse (const std::complex<float>* input, float* output)
{
    const std::complex<float> i1 (0.0f, 1.0f);
    for (int k = 0; k < half; ++k)
    {
        const auto xk = input[k];
        const auto xc = std::conj (input[half - k]);
        const auto e = (xk + xc) * 0.5f;
        const auto o = (xk - xc) * 0.5f * std::conj (post[(size_t) k]);
        work[(size_t) k] = e + i1 * o;
    }

    transform (work.data(), true);

    const float scale = 1.0f / (float) half;
    for (int m = 0; m < half; ++m)
    {
        output[2 * m] = work[(size_t) m].real() * scale;
        output[2 * m + 1] = work[(size_t) m].imag() * scale;
    }
}

std::vector<float> makeHann (int n)
{
    std::vector<float> w ((size_t) n);
    for (int i = 0; i < n; ++i)
        w[(size_t) i] = (float) (0.5 - 0.5 * std::cos (twoPi * i / n));
    return w;
}

} // namespace otk
