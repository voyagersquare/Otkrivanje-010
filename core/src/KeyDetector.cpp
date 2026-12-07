// Detekcija tonaliteta (key).
//
// Postupak:
//  1. STFT s dugim prozorom (8192 @ 11025 Hz = 0.74 s) do ~4.2 kHz.
//  2. Harmonijsko-perkusivno razdvajanje (medijan po vremenu / frekvenciji, meka maska)
//     kako bubnjevi i šum ne bi kvarili kromagram.
//  3. Spektralno "izbjeljivanje" i detekcija vrhova s paraboličnom interpolacijom frekvencije.
//  4. Procjena štimunga (odstupanje od A = 440 Hz) kružnim prosjekom odstupanja vrhova.
//  5. HPCP kromagram (12 klasa) s harmonijskim zbrajanjem (4 harmonika) + zasebni bas-kromagram.
//  6. Korelacija s profilima tonaliteta (Krumhansl-Kessler, Temperley, Sha'ath) i bas-profilom.
//  7. Modulacije: ocjene u kliznim prozorima + Viterbi s kaznom za promjenu.

#include "KeyDetector.h"
#include "DspUtils.h"
#include "FFT.h"

#include <cmath>
#include <complex>

namespace otk
{

namespace
{
    // Profili su zapisani relativno na toniku (indeks 0 = tonika).
    constexpr double kkMajor[12]   = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    constexpr double kkMinor[12]   = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    constexpr double tempMajor[12] = { 5.0, 2.0, 3.5, 2.0, 4.5, 4.0, 2.0, 4.5, 2.0, 3.5, 1.5, 4.0 };
    constexpr double tempMinor[12] = { 5.0, 2.0, 3.5, 4.5, 2.0, 4.0, 2.0, 4.5, 3.5, 2.0, 1.5, 4.0 };
    constexpr double shaMajor[12]  = { 7.24, 3.50, 3.58, 2.85, 5.82, 4.56, 2.45, 6.99, 3.39, 4.56, 4.07, 4.46 };
    constexpr double shaMinor[12]  = { 7.00, 3.14, 4.36, 5.40, 3.67, 4.09, 4.09, 6.20, 5.24, 3.11, 2.60, 3.44 };

    // Bas-profili: tonika i kvinta dominiraju, zatim stupnjevi tipičnih akorda.
    constexpr double bassMajor[12] = { 1.00, 0.05, 0.30, 0.05, 0.35, 0.55, 0.05, 0.75, 0.05, 0.45, 0.10, 0.15 };
    constexpr double bassMinor[12] = { 1.00, 0.05, 0.20, 0.45, 0.05, 0.50, 0.05, 0.70, 0.45, 0.05, 0.40, 0.10 };

    /** Profil s ugrađenim alikvotima: svaki ton doprinosi i klasama svojih harmonika
        (h = 1..8, amplituda s^(h-1)), jer i stvarni kromagram sadrži alikvote. */
    std::array<double, 12> withHarmonics (const double* profile, double s, int numHarmonics)
    {
        std::array<double, 12> out {};
        for (int pc = 0; pc < 12; ++pc)
        {
            double a = 1.0;
            for (int h = 1; h <= numHarmonics; ++h)
            {
                const int interval = ((int) std::lround (12.0 * std::log2 ((double) h))) % 12;
                out[(size_t) ((pc + interval) % 12)] += profile[pc] * a;
                a *= s;
            }
        }
        return out;
    }

    struct ProfileSet
    {
        std::array<double, 12> kkMaj, kkMin, tMaj, tMin, sMaj, sMin, bMaj, bMin;
    };

    const ProfileSet& profiles()
    {
        static const ProfileSet set = []
        {
            constexpr double s = 0.6; // tipično opadanje amplitude alikvota
            constexpr int H = 8;
            ProfileSet p;
            p.kkMaj = withHarmonics (kkMajor, s, H);
            p.kkMin = withHarmonics (kkMinor, s, H);
            p.tMaj = withHarmonics (tempMajor, s, H);
            p.tMin = withHarmonics (tempMinor, s, H);
            p.sMaj = withHarmonics (shaMajor, s, H);
            p.sMin = withHarmonics (shaMinor, s, H);
            p.bMaj = withHarmonics (bassMajor, s, std::min (H, 2));
            p.bMin = withHarmonics (bassMinor, s, std::min (H, 2));
            return p;
        }();
        return set;
    }

    double pearsonRaw (const std::array<double, 12>& x, const double* profile, int tonic);

    double pearsonRotated (const std::array<double, 12>& x, const std::array<double, 12>& profile, int tonic)
    {
        return pearsonRaw (x, profile.data(), tonic);
    }

    double pearsonRaw (const std::array<double, 12>& x, const double* profile, int tonic)
    {
        double mx = 0.0, mp = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            mx += x[(size_t) i];
            mp += profile[i];
        }
        mx /= 12.0;
        mp /= 12.0;

        double sxy = 0.0, sxx = 0.0, syy = 0.0;
        for (int pc = 0; pc < 12; ++pc)
        {
            const double a = x[(size_t) pc] - mx;
            const double b = profile[((pc - tonic) % 12 + 12) % 12] - mp;
            sxy += a * b;
            sxx += a * a;
            syy += b * b;
        }
        if (sxx <= 1e-18 || syy <= 1e-18)
            return 0.0;
        return sxy / std::sqrt (sxx * syy);
    }

    struct Peak
    {
        float freq;
        float weight;
    };

    struct FramePeaks
    {
        std::vector<Peak> peaks;
        float weight = 0.0f; // težina okvira (0 = neaktivan)
    };

    void hpssHarmonic (std::vector<float>& mags, int numFrames, int numBins,
                       const std::atomic<bool>* cancel)
    {
        constexpr int timeHalf = 3;  // 7 okvira (~1.3 s)
        constexpr int freqHalf = 8;  // 17 binova (~23 Hz)

        std::vector<float> H ((size_t) numFrames * (size_t) numBins);
        std::vector<float> tmp;
        tmp.reserve (32);

        for (int t = 0; t < numFrames; ++t)
        {
            if ((t & 63) == 0)
                throwIfCancelled (cancel);
            const int a = std::max (0, t - timeHalf), b = std::min (numFrames - 1, t + timeHalf);
            for (int k = 0; k < numBins; ++k)
            {
                tmp.clear();
                for (int u = a; u <= b; ++u)
                    tmp.push_back (mags[(size_t) u * numBins + k]);
                const size_t mid = tmp.size() / 2;
                std::nth_element (tmp.begin(), tmp.begin() + (long) mid, tmp.end());
                H[(size_t) t * numBins + k] = tmp[mid];
            }
        }

        std::vector<float> row ((size_t) numBins);
        for (int t = 0; t < numFrames; ++t)
        {
            if ((t & 63) == 0)
                throwIfCancelled (cancel);
            float* m = &mags[(size_t) t * numBins];
            std::copy (m, m + numBins, row.begin());
            for (int k = 0; k < numBins; ++k)
            {
                const int a = std::max (0, k - freqHalf), b = std::min (numBins - 1, k + freqHalf);
                tmp.assign (row.begin() + a, row.begin() + b + 1);
                const size_t mid = tmp.size() / 2;
                std::nth_element (tmp.begin(), tmp.begin() + (long) mid, tmp.end());
                const float p = tmp[mid];
                const float h = H[(size_t) t * numBins + k];
                const float h2 = h * h, p2 = p * p;
                const float mask = (h2 + p2) > 0.0f ? h2 / (h2 + p2) : 0.0f;
                m[k] = row[(size_t) k] * mask;
            }
        }
    }

    constexpr int kChromaSubharmonics = 1;
    constexpr double kMinChromaFreq = 50.0;
    constexpr double kMaxChromaFreq = 4000.0;

    void accumulateChroma (const FramePeaks& fp, double refHz,
                           std::array<double, 12>& treble, std::array<double, 12>& bass)
    {
        std::array<double, 12> t {}, b {};
        for (const auto& p : fp.peaks)
        {
            const double f = p.freq;
            // Alikvoti su modelirani u profilima tonaliteta (withHarmonics), pa se ovdje
            // vrhovi ne raspoređuju na subharmonike (kChromaSubharmonics = 1).
            for (int h = 1; h <= kChromaSubharmonics; ++h)
            {
                const double f0 = f / h;
                if (f0 < kMinChromaFreq)
                    break;
                const double midi = 69.0 + 12.0 * std::log2 (f0 / refHz);
                const double nearest = std::round (midi);
                const double d = midi - nearest;
                const double w = std::cos (kPi * d);
                const double weight = w * w * p.weight * std::pow (0.6, h - 1);
                const int pc = (((int) nearest) % 12 + 12) % 12;
                t[(size_t) pc] += weight;
            }

            if (f >= 40.0 && f <= 250.0)
            {
                const double midi = 69.0 + 12.0 * std::log2 (f / refHz);
                const double nearest = std::round (midi);
                const double d = midi - nearest;
                const double w = std::cos (kPi * d);
                const int pc = (((int) nearest) % 12 + 12) % 12;
                b[(size_t) pc] += w * w * p.weight;
            }
        }

        const double tMax = *std::max_element (t.begin(), t.end());
        const double bMax = *std::max_element (b.begin(), b.end());
        for (int i = 0; i < 12; ++i)
        {
            if (tMax > 0.0)
                treble[(size_t) i] = t[(size_t) i] / tMax * fp.weight;
            else
                treble[(size_t) i] = 0.0;
            if (bMax > 0.0)
                bass[(size_t) i] = b[(size_t) i] / bMax * fp.weight;
            else
                bass[(size_t) i] = 0.0;
        }
    }

    std::vector<KeySegment> detectSegments (const std::vector<std::array<double, 12>>& frameTreble,
                                            const std::vector<std::array<double, 12>>& frameBass,
                                            double framesPerSecond, double durationSeconds)
    {
        const int n = (int) frameTreble.size();
        const int win = (int) std::round (20.0 * framesPerSecond);
        const int hopW = (int) std::round (5.0 * framesPerSecond);
        if (n < win * 3 || hopW < 1)
            return {};

        std::vector<std::array<double, 24>> emissions;
        std::vector<double> centres;
        for (int s = 0; s + win <= n; s += hopW)
        {
            std::array<double, 12> t {}, b {};
            for (int i = s; i < s + win; ++i)
                for (int k = 0; k < 12; ++k)
                {
                    t[(size_t) k] += frameTreble[(size_t) i][(size_t) k];
                    b[(size_t) k] += frameBass[(size_t) i][(size_t) k];
                }
            emissions.push_back (scoreKeys (t, b));
            centres.push_back ((s + 0.5 * win) / framesPerSecond);
        }

        const int W = (int) emissions.size();
        if (W < 3)
            return {};

        constexpr double beta = 20.0;     // težina ocjene
        constexpr double switchCost = 9.0; // kazna za promjenu tonaliteta

        std::vector<std::array<double, 24>> delta ((size_t) W);
        std::vector<std::array<int, 24>> psi ((size_t) W);
        for (int s = 0; s < 24; ++s)
            delta[0][(size_t) s] = beta * emissions[0][(size_t) s];

        for (int w = 1; w < W; ++w)
        {
            int bestPrev = 0;
            for (int s = 1; s < 24; ++s)
                if (delta[(size_t) (w - 1)][(size_t) s] > delta[(size_t) (w - 1)][(size_t) bestPrev])
                    bestPrev = s;

            for (int s = 0; s < 24; ++s)
            {
                const double stay = delta[(size_t) (w - 1)][(size_t) s];
                const double sw = delta[(size_t) (w - 1)][(size_t) bestPrev] - switchCost;
                if (stay >= sw)
                {
                    delta[(size_t) w][(size_t) s] = stay + beta * emissions[(size_t) w][(size_t) s];
                    psi[(size_t) w][(size_t) s] = s;
                }
                else
                {
                    delta[(size_t) w][(size_t) s] = sw + beta * emissions[(size_t) w][(size_t) s];
                    psi[(size_t) w][(size_t) s] = bestPrev;
                }
            }
        }

        std::vector<int> path ((size_t) W);
        int last = 0;
        for (int s = 1; s < 24; ++s)
            if (delta[(size_t) (W - 1)][(size_t) s] > delta[(size_t) (W - 1)][(size_t) last])
                last = s;
        path[(size_t) (W - 1)] = last;
        for (int w = W - 1; w > 0; --w)
            path[(size_t) (w - 1)] = psi[(size_t) w][(size_t) path[(size_t) w]];

        // segmenti
        std::vector<KeySegment> segs;
        int startW = 0;
        for (int w = 1; w <= W; ++w)
        {
            if (w == W || path[(size_t) w] != path[(size_t) startW])
            {
                KeySegment seg;
                seg.startSeconds = (startW == 0) ? 0.0 : 0.5 * (centres[(size_t) (startW - 1)] + centres[(size_t) startW]);
                seg.endSeconds = (w == W) ? durationSeconds : 0.5 * (centres[(size_t) (w - 1)] + centres[(size_t) w]);
                seg.tonic = path[(size_t) startW] % 12;
                seg.minor = path[(size_t) startW] >= 12;
                segs.push_back (seg);
                startW = w;
            }
        }

        // spoji prekratke segmente sa susjedom
        bool changed = true;
        while (changed && segs.size() > 1)
        {
            changed = false;
            for (size_t i = 0; i < segs.size(); ++i)
            {
                if (segs[i].endSeconds - segs[i].startSeconds >= 20.0)
                    continue;
                if (i > 0)
                    segs[i - 1].endSeconds = segs[i].endSeconds;
                else
                    segs[i + 1].startSeconds = segs[i].startSeconds;
                segs.erase (segs.begin() + (long) i);
                changed = true;
                break;
            }
            // spoji susjedne iste
            for (size_t i = 1; i < segs.size(); ++i)
                if (segs[i].tonic == segs[i - 1].tonic && segs[i].minor == segs[i - 1].minor)
                {
                    segs[i - 1].endSeconds = segs[i].endSeconds;
                    segs.erase (segs.begin() + (long) i);
                    changed = true;
                    break;
                }
        }

        if (segs.size() < 2)
            return {};
        return segs;
    }
}

std::array<double, 24> scoreKeys (const std::array<double, 12>& chroma,
                                  const std::array<double, 12>& bassChroma)
{
    std::array<double, 24> scores {};
    double bassSum = 0.0;
    for (auto v : bassChroma)
        bassSum += v;
    const bool haveBass = bassSum > 1e-9;
    constexpr double bassWeight = 0.3;
    constexpr double minorBias = 0.01; // blaga korekcija sklonosti profila prema duru
    const double wBass = haveBass ? bassWeight : 0.0;
    const double wTreble = 1.0 - wBass;

    for (int tonic = 0; tonic < 12; ++tonic)
    {
        const auto& P = profiles();
        const double maj = (pearsonRotated (chroma, P.kkMaj, tonic)
                          + pearsonRotated (chroma, P.tMaj, tonic)
                          + pearsonRotated (chroma, P.sMaj, tonic)) / 3.0;
        const double min = (pearsonRotated (chroma, P.kkMin, tonic)
                          + pearsonRotated (chroma, P.tMin, tonic)
                          + pearsonRotated (chroma, P.sMin, tonic)) / 3.0;

        const double bMaj = haveBass ? pearsonRotated (bassChroma, P.bMaj, tonic) : 0.0;
        const double bMin = haveBass ? pearsonRotated (bassChroma, P.bMin, tonic) : 0.0;

        scores[(size_t) tonic] = wTreble * maj + wBass * bMaj;
        scores[(size_t) tonic + 12] = wTreble * min + wBass * bMin + minorBias;
    }
    return scores;
}

KeyResult detectKey (const std::vector<float>& x, double sr,
                     const AnalysisSettings& settings,
                     const ProgressCallback& progress,
                     const std::atomic<bool>* cancel)
{
    KeyResult result;

    constexpr int N = 8192;
    constexpr int hop = 2048;
    const double binHz = sr / N;
    const int kMax = std::min (N / 2 - 2, (int) std::round (4200.0 / binHz));
    const int numBins = kMax + 2;
    const int numFrames = (int) (x.size() / hop) + 1;
    const double framesPerSecond = sr / hop;
    const double durationSeconds = (double) x.size() / sr;

    if (durationSeconds < 3.0)
        return result;

    RealFFT fft (N);
    const auto window = makeHann (N);
    std::vector<float> frame ((size_t) N);
    std::vector<std::complex<float>> spec ((size_t) N / 2 + 1);
    std::vector<float> mags ((size_t) numFrames * (size_t) numBins);

    const long long len = (long long) x.size();
    for (int t = 0; t < numFrames; ++t)
    {
        if ((t & 63) == 0)
        {
            throwIfCancelled (cancel);
            if (progress)
                progress (0.3f * (float) t / (float) numFrames);
        }
        const long long start = (long long) t * hop - N / 2;
        for (int i = 0; i < N; ++i)
        {
            const long long idx = start + i;
            frame[(size_t) i] = (idx >= 0 && idx < len) ? x[(size_t) idx] * window[(size_t) i] : 0.0f;
        }
        fft.forward (frame.data(), spec.data());
        float* m = &mags[(size_t) t * numBins];
        for (int k = 0; k < numBins; ++k)
            m[k] = std::abs (spec[(size_t) k]);
    }

    hpssHarmonic (mags, numFrames, numBins, cancel);
    if (progress)
        progress (0.6f);

    // energije okvira (harmonijski dio)
    std::vector<double> energy ((size_t) numFrames, 0.0);
    double maxEnergy = 0.0;
    for (int t = 0; t < numFrames; ++t)
    {
        const float* m = &mags[(size_t) t * numBins];
        double e = 0.0;
        for (int k = 1; k < numBins; ++k)
            e += (double) m[k] * m[k];
        energy[(size_t) t] = e;
        maxEnergy = std::max (maxEnergy, e);
    }
    if (maxEnergy <= 1e-12)
        return result;

    // detekcija vrhova po okvirima
    std::vector<FramePeaks> framePeaks ((size_t) numFrames);
    std::vector<double> prefix ((size_t) numBins + 1);
    const int kMin = std::max (2, (int) std::floor (38.0 / binHz));

    for (int t = 0; t < numFrames; ++t)
    {
        if ((t & 127) == 0)
            throwIfCancelled (cancel);

        auto& fp = framePeaks[(size_t) t];
        const double rel = energy[(size_t) t] / maxEnergy;
        if (rel < 1e-4)
            continue;
        fp.weight = (float) std::sqrt (rel);

        const float* m = &mags[(size_t) t * numBins];
        prefix[0] = 0.0;
        float rowMax = 0.0f;
        for (int k = 0; k < numBins; ++k)
        {
            prefix[(size_t) k + 1] = prefix[(size_t) k] + m[k];
            rowMax = std::max (rowMax, m[k]);
        }
        const float floorLevel = rowMax * 1e-3f;

        for (int k = kMin; k < kMax; ++k)
        {
            const float v = m[k];
            if (v <= floorLevel || v <= m[k - 1] || v < m[k + 1])
                continue;

            const int hw = std::max (8, (int) std::round (k * 0.06));
            const int a = std::max (0, k - hw), b = std::min (numBins - 1, k + hw);
            const double env = (prefix[(size_t) b + 1] - prefix[(size_t) a]) / (double) (b - a + 1);
            if (env <= 0.0)
                continue;
            const double ratio = v / env;
            if (ratio < 1.5)
                continue;

            const double lm1 = std::log (std::max (1e-12f, m[k - 1]));
            const double l0 = std::log (std::max (1e-12f, v));
            const double lp1 = std::log (std::max (1e-12f, m[k + 1]));
            const double off = parabolicOffset (lm1, l0, lp1);
            const double f = (k + off) * binHz;
            if (f < 38.0 || f > kMaxChromaFreq)
                continue;

            // težina vrha: linearna amplituda (relativno na najjači vrh okvira), tako da
            // slabiji alikvoti ne dobiju istu težinu kao osnovni tonovi
            fp.peaks.push_back ({ (float) f, v / rowMax });
        }
    }

    if (progress)
        progress (0.75f);

    // procjena štimunga
    double re = 0.0, im = 0.0;
    for (const auto& fp : framePeaks)
        for (const auto& p : fp.peaks)
        {
            if (p.freq < 80.0f || p.freq > 2000.0f)
                continue;
            const double semis = 12.0 * std::log2 (p.freq / 440.0);
            const double w = p.weight * fp.weight;
            re += w * std::cos (kTwoPi * semis);
            im += w * std::sin (kTwoPi * semis);
        }
    double tuningSemis = 0.0;
    if (re * re + im * im > 1e-18)
        tuningSemis = std::atan2 (im, re) / kTwoPi; // -0.5 .. 0.5
    result.tuningCents = tuningSemis * 100.0;
    result.referenceHz = 440.0 * std::pow (2.0, tuningSemis / 12.0);

    // kromagrami
    std::vector<std::array<double, 12>> frameTreble ((size_t) numFrames), frameBass ((size_t) numFrames);
    std::array<double, 12> treble {}, bass {};
    for (int t = 0; t < numFrames; ++t)
    {
        const auto& fp = framePeaks[(size_t) t];
        if (fp.weight <= 0.0f || fp.peaks.empty())
        {
            frameTreble[(size_t) t].fill (0.0);
            frameBass[(size_t) t].fill (0.0);
            continue;
        }
        accumulateChroma (fp, result.referenceHz, frameTreble[(size_t) t], frameBass[(size_t) t]);
        for (int k = 0; k < 12; ++k)
        {
            treble[(size_t) k] += frameTreble[(size_t) t][(size_t) k];
            bass[(size_t) k] += frameBass[(size_t) t][(size_t) k];
        }
    }

    const double tMax = *std::max_element (treble.begin(), treble.end());
    if (tMax <= 1e-12)
        return result;
    for (int k = 0; k < 12; ++k)
        result.chroma[(size_t) k] = (float) (treble[(size_t) k] / tMax);

    const auto scores = scoreKeys (treble, bass);

    // vjerojatnosti (softmax)
    constexpr double gamma = 30.0;
    double maxScore = *std::max_element (scores.begin(), scores.end());
    std::array<double, 24> probs {};
    double psum = 0.0;
    for (int i = 0; i < 24; ++i)
    {
        probs[(size_t) i] = std::exp (gamma * (scores[(size_t) i] - maxScore));
        psum += probs[(size_t) i];
    }

    std::vector<KeyCandidate> all;
    for (int i = 0; i < 24; ++i)
    {
        KeyCandidate c;
        c.tonic = i % 12;
        c.minor = i >= 12;
        c.score = scores[(size_t) i];
        c.probability = probs[(size_t) i] / psum;
        all.push_back (c);
    }
    std::sort (all.begin(), all.end(), [] (const KeyCandidate& a, const KeyCandidate& b) { return a.score > b.score; });
    all.resize (5);

    result.candidates = all;
    result.tonic = all[0].tonic;
    result.minor = all[0].minor;
    result.confidence = all[0].probability;
    result.valid = true;

    if (settings.detectKeyChanges)
        result.segments = detectSegments (frameTreble, frameBass, framesPerSecond, durationSeconds);

    // Kod modulacije glavni tonalitet je onaj koji traje najdulje (kao u DJ programima),
    // a kandidati su tonaliteti segmenata s udjelom u trajanju.
    if (result.segments.size() > 1)
    {
        std::array<double, 24> dur {};
        double total = 0.0;
        for (const auto& seg : result.segments)
        {
            dur[(size_t) (seg.tonic + (seg.minor ? 12 : 0))] += seg.endSeconds - seg.startSeconds;
            total += seg.endSeconds - seg.startSeconds;
        }

        std::vector<int> order;
        for (int i = 0; i < 24; ++i)
            if (dur[(size_t) i] > 0.0)
                order.push_back (i);
        std::sort (order.begin(), order.end(), [&dur] (int a, int b) { return dur[(size_t) a] > dur[(size_t) b]; });

        std::vector<KeyCandidate> cands;
        for (int i : order)
        {
            KeyCandidate c;
            c.tonic = i % 12;
            c.minor = i >= 12;
            c.score = scores[(size_t) i];
            c.probability = dur[(size_t) i] / std::max (1e-9, total);
            cands.push_back (c);
        }
        for (const auto& c : result.candidates)
        {
            if (cands.size() >= 5)
                break;
            const int idx = c.tonic + (c.minor ? 12 : 0);
            if (dur[(size_t) idx] <= 0.0)
            {
                auto copy = c;
                copy.probability = 0.0;
                cands.push_back (copy);
            }
        }

        result.candidates = cands;
        result.tonic = cands.front().tonic;
        result.minor = cands.front().minor;
        result.confidence = cands.front().probability;
    }

    if (progress)
        progress (1.0f);
    return result;
}

} // namespace otk
