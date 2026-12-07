#pragma once

#include <complex>
#include <vector>

namespace otk
{

/** Realni FFT (veličina = potencija broja 2) preko kompleksnog FFT-a pola veličine. */
class RealFFT
{
public:
    explicit RealFFT (int size);

    int size() const noexcept { return n; }
    int numBins() const noexcept { return n / 2 + 1; }

    /** input: n realnih uzoraka, output: n/2 + 1 kompleksnih binova (nenormalizirano). */
    void forward (const float* input, std::complex<float>* output);

    /** input: n/2 + 1 binova, output: n uzoraka (skalirano s 1/n). */
    void inverse (const std::complex<float>* input, float* output);

private:
    void transform (std::complex<float>* data, bool inverse) const;

    int n = 0, half = 0;
    std::vector<int> bitrev;
    std::vector<std::complex<float>> twiddle; // exp(-2πik/half), k < half/2
    std::vector<std::complex<float>> post;    // exp(-2πik/n), k <= half
    std::vector<std::complex<float>> work;
};

/** Hann prozor duljine n (periodični). */
std::vector<float> makeHann (int n);

} // namespace otk
