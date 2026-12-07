#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <vector>

namespace otk
{

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

struct Cancelled {};

inline void throwIfCancelled (const std::atomic<bool>* cancel)
{
    if (cancel != nullptr && cancel->load (std::memory_order_relaxed))
        throw Cancelled {};
}

/** Pomični prosjek s poluširinom halfWidth (prozor 2*halfWidth+1), rubovi skraćeni. */
inline std::vector<float> movingAverage (const std::vector<float>& x, int halfWidth)
{
    const size_t n = x.size();
    std::vector<double> prefix (n + 1, 0.0);
    for (size_t i = 0; i < n; ++i)
        prefix[i + 1] = prefix[i] + x[i];

    std::vector<float> out (n);
    for (size_t i = 0; i < n; ++i)
    {
        const size_t a = (i >= (size_t) halfWidth) ? i - (size_t) halfWidth : 0;
        const size_t b = std::min (n, i + (size_t) halfWidth + 1);
        out[i] = (float) ((prefix[b] - prefix[a]) / (double) (b - a));
    }
    return out;
}

/** Gaussovo zaglađivanje (sigma u uzorcima). */
inline std::vector<float> gaussianSmooth (const std::vector<float>& x, double sigma)
{
    if (sigma <= 0.0 || x.empty())
        return x;

    const int r = std::max (1, (int) std::ceil (3.0 * sigma));
    std::vector<float> k ((size_t) (2 * r + 1));
    double sum = 0.0;
    for (int i = -r; i <= r; ++i)
    {
        const double v = std::exp (-0.5 * (i * i) / (sigma * sigma));
        k[(size_t) (i + r)] = (float) v;
        sum += v;
    }
    for (auto& v : k)
        v = (float) (v / sum);

    const int n = (int) x.size();
    std::vector<float> out ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        double acc = 0.0, wsum = 0.0;
        for (int j = -r; j <= r; ++j)
        {
            const int idx = i + j;
            if (idx < 0 || idx >= n)
                continue;
            acc += x[(size_t) idx] * k[(size_t) (j + r)];
            wsum += k[(size_t) (j + r)];
        }
        out[(size_t) i] = (float) (wsum > 0 ? acc / wsum : 0.0);
    }
    return out;
}

/** Linearna interpolacija vrijednosti na (necijelom) indeksu; izvan raspona = 0. */
inline double interpAt (const std::vector<float>& x, double idx)
{
    if (idx < 0.0)
        return 0.0;
    const size_t i0 = (size_t) idx;
    if (i0 + 1 >= x.size())
        return (i0 < x.size()) ? x[i0] : 0.0;
    const double f = idx - (double) i0;
    return x[i0] * (1.0 - f) + x[i0 + 1] * f;
}

inline double mean (const std::vector<float>& x)
{
    if (x.empty())
        return 0.0;
    double s = 0.0;
    for (auto v : x)
        s += v;
    return s / (double) x.size();
}

inline double stddev (const std::vector<float>& x)
{
    if (x.size() < 2)
        return 0.0;
    const double m = mean (x);
    double s = 0.0;
    for (auto v : x)
        s += (v - m) * (v - m);
    return std::sqrt (s / (double) (x.size() - 1));
}

template <typename T>
inline double median (std::vector<T> v)
{
    if (v.empty())
        return 0.0;
    const size_t mid = v.size() / 2;
    std::nth_element (v.begin(), v.begin() + (long) mid, v.end());
    double m = v[mid];
    if (v.size() % 2 == 0)
    {
        const auto lowerMax = *std::max_element (v.begin(), v.begin() + (long) mid);
        m = 0.5 * (m + lowerMax);
    }
    return m;
}

template <typename T>
inline double percentile (std::vector<T> v, double p)
{
    if (v.empty())
        return 0.0;
    std::sort (v.begin(), v.end());
    const double pos = std::clamp (p, 0.0, 1.0) * (double) (v.size() - 1);
    const size_t i0 = (size_t) pos;
    const size_t i1 = std::min (v.size() - 1, i0 + 1);
    const double f = pos - (double) i0;
    return v[i0] * (1.0 - f) + v[i1] * f;
}

/** Parabolička interpolacija vrha: vraća pomak (-0.5..0.5) u odnosu na srednji uzorak. */
inline double parabolicOffset (double ym1, double y0, double yp1)
{
    const double d = ym1 - 2.0 * y0 + yp1;
    if (std::abs (d) < 1e-12)
        return 0.0;
    return std::clamp (0.5 * (ym1 - yp1) / d, -0.5, 0.5);
}

inline double clamp01 (double v) { return std::clamp (v, 0.0, 1.0); }

} // namespace otk
