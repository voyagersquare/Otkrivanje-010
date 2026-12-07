// Detekcija tempa (BPM) i udaraca (beat grid).
//
// Postupak:
//  1. Onset envelope: SuperFlux (log-magnitudni spektar, max-filtar po frekvenciji)
//     zasebno za niski, srednji i visoki pojas, normalizirano i zbrojeno.
//  2. Periodičnost: generalizirana autokorelacija u preklapajućim prozorima (~12 s),
//     pojačanje harmonika (L, 2L, 4L) -> salijentnost tempa po BPM-u.
//  3. Odabir metričke razine (oktave): log-normalna apriorna razdioba oko 120 BPM
//     + kazna za "izmjenjivanje" jakih/slabih udaraca (znak da je tempo dvostruko prebrz).
//  4. Praćenje udaraca dinamičkim programiranjem (Ellis 2007).
//  5. Za stalan tempo: precizno podešavanje perioda i faze rešetke (decimalni BPM).
//     Za promjenjiv tempo: krivulja lokalnog tempa.

#include "TempoDetector.h"
#include "DspUtils.h"
#include "FFT.h"

#include <cmath>
#include <limits>

namespace otk
{

namespace
{
    struct OnsetEnvelope
    {
        std::vector<float> odf;   // kombinirani, normalizirani onset envelope
        double fps = 0.0;
    };

    OnsetEnvelope computeOnsetEnvelope (const std::vector<float>& x, double sr,
                                        const ProgressCallback& progress,
                                        const std::atomic<bool>* cancel)
    {
        constexpr int N = 1024;
        constexpr int hop = 128;
        const int numBins = N / 2 + 1;
        const double binHz = sr / N;

        OnsetEnvelope env;
        env.fps = sr / hop;

        const int numFrames = (int) (x.size() / hop) + 1;
        if (numFrames < 8)
            return env;

        RealFFT fft (N);
        const auto window = makeHann (N);
        std::vector<float> frame ((size_t) N);
        std::vector<std::complex<float>> spec ((size_t) numBins);

        // granice pojaseva
        const int kLowStart = std::max (1, (int) std::round (30.0 / binHz));
        const int kLowEnd = std::max (kLowStart + 1, (int) std::round (200.0 / binHz));
        const int kMidEnd = std::max (kLowEnd + 1, (int) std::round (2000.0 / binHz));
        const int kHighEnd = std::min (numBins - 2, (int) std::round (std::min (11000.0, sr * 0.48) / binHz));

        constexpr int lag = 2; // usporedba s okvirom t-2 (~11.6 ms)
        std::vector<std::vector<float>> history (lag + 1, std::vector<float> ((size_t) numBins, 0.0f));

        std::vector<float> low ((size_t) numFrames, 0.0f), mid ((size_t) numFrames, 0.0f), high ((size_t) numFrames, 0.0f);

        const long long len = (long long) x.size();
        for (int t = 0; t < numFrames; ++t)
        {
            if ((t & 1023) == 0)
            {
                throwIfCancelled (cancel);
                if (progress)
                    progress (0.6f * (float) t / (float) numFrames);
            }

            const long long start = (long long) t * hop - N / 2;
            for (int i = 0; i < N; ++i)
            {
                const long long idx = start + i;
                frame[(size_t) i] = (idx >= 0 && idx < len) ? x[(size_t) idx] * window[(size_t) i] : 0.0f;
            }
            fft.forward (frame.data(), spec.data());

            auto& cur = history[(size_t) (t % (lag + 1))];
            for (int k = 0; k < numBins; ++k)
                cur[(size_t) k] = std::log1p (std::abs (spec[(size_t) k]));

            if (t < lag)
                continue;

            const auto& ref = history[(size_t) ((t - lag) % (lag + 1))];
            double sLow = 0.0, sMid = 0.0, sHigh = 0.0;
            for (int k = kLowStart; k <= kHighEnd; ++k)
            {
                const float r = std::max ({ ref[(size_t) (k - 1)], ref[(size_t) k], ref[(size_t) (k + 1)] });
                const float d = cur[(size_t) k] - r;
                if (d <= 0.0f)
                    continue;
                if (k < kLowEnd)
                    sLow += d;
                else if (k < kMidEnd)
                    sMid += d;
                else
                    sHigh += d;
            }
            low[(size_t) t] = (float) sLow;
            mid[(size_t) t] = (float) sMid;
            high[(size_t) t] = (float) sHigh;
        }

        auto normalise = [] (std::vector<float>& v)
        {
            const double s = stddev (v);
            const double m = mean (v);
            if (s < 1e-9)
            {
                std::fill (v.begin(), v.end(), 0.0f);
                return;
            }
            for (auto& e : v)
                e = (float) ((e - m) / s);
        };

        normalise (low);
        normalise (mid);
        normalise (high);

        std::vector<float> odf ((size_t) numFrames);
        for (int t = 0; t < numFrames; ++t)
            odf[(size_t) t] = 1.0f * low[(size_t) t] + 1.0f * mid[(size_t) t] + 0.8f * high[(size_t) t];

        odf = gaussianSmooth (odf, 1.0);
        const auto avg = movingAverage (odf, (int) std::round (0.2 * env.fps));
        for (size_t i = 0; i < odf.size(); ++i)
            odf[i] = std::max (0.0f, odf[i] - avg[i]);

        const double s = stddev (odf);
        if (s > 1e-9)
            for (auto& v : odf)
                v = (float) (v / s);
        else
            std::fill (odf.begin(), odf.end(), 0.0f);

        env.odf = std::move (odf);
        return env;
    }

    /** Akumulirana generalizirana autokorelacija preko preklapajućih prozora. */
    std::vector<float> accumulatedAutocorrelation (const std::vector<float>& odf, int& windowLength)
    {
        const int n = (int) odf.size();
        int W = std::min (2048, n);
        windowLength = W;
        int M = 1;
        while (M < 2 * W)
            M <<= 1;

        RealFFT fft (M);
        std::vector<float> buf ((size_t) M), acf ((size_t) M);
        std::vector<std::complex<float>> spec ((size_t) M / 2 + 1);
        std::vector<double> sum ((size_t) W, 0.0);

        // energije prozora za težine
        std::vector<int> starts;
        const int hopW = 256;
        for (int s = 0; s + W <= n; s += hopW)
            starts.push_back (s);
        if (starts.empty())
            starts.push_back (0);

        std::vector<double> energies;
        for (int s : starts)
        {
            double e = 0.0;
            for (int i = 0; i < W; ++i)
                e += odf[(size_t) (s + i)] * odf[(size_t) (s + i)];
            energies.push_back (e);
        }
        const double medE = std::max (1e-9, median (energies));

        for (size_t wi = 0; wi < starts.size(); ++wi)
        {
            const int s = starts[wi];
            double m = 0.0;
            for (int i = 0; i < W; ++i)
                m += odf[(size_t) (s + i)];
            m /= W;

            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < W; ++i)
                buf[(size_t) i] = (float) (odf[(size_t) (s + i)] - m);

            fft.forward (buf.data(), spec.data());
            for (auto& c : spec)
                c = { std::sqrt (std::abs (c)), 0.0f }; // generalizirana ACF, kompresija 0.5
            fft.inverse (spec.data(), acf.data());

            const double a0 = acf[0];
            if (a0 <= 1e-12)
                continue;

            const double weight = std::min (1.0, energies[wi] / medE);
            for (int L = 0; L < W; ++L)
            {
                const double bias = (double) W / (double) std::max (1, W - L);
                sum[(size_t) L] += weight * (acf[(size_t) L] / a0) * std::min (bias, 4.0);
            }
        }

        std::vector<float> out ((size_t) W);
        for (int L = 0; L < W; ++L)
            out[(size_t) L] = (float) sum[(size_t) L];
        // normalizacija tako da je maksimum izvan nule = 1
        const double mx = *std::max_element (out.begin() + std::min<long> (4, W - 1), out.end());
        if (mx > 1e-12)
            for (auto& v : out)
                v = (float) (v / mx);
        return out;
    }

    struct SalienceCurve
    {
        std::vector<double> bpm;
        std::vector<double> value;
    };

    double acfAt (const std::vector<float>& acf, double lag)
    {
        if (lag >= (double) acf.size() - 1)
            return 0.0;
        return std::max (0.0, interpAt (acf, lag));
    }

    double salienceAt (const std::vector<float>& acf, double fps, double bpm)
    {
        const double L = 60.0 * fps / bpm;
        return acfAt (acf, L) + 0.5 * acfAt (acf, 2.0 * L) + 0.25 * acfAt (acf, 4.0 * L);
    }

    SalienceCurve computeSalience (const std::vector<float>& acf, double fps)
    {
        SalienceCurve c;
        const double step = std::pow (2.0, 1.0 / 240.0);
        for (double b = 30.0; b <= 320.0; b *= step)
        {
            c.bpm.push_back (b);
            c.value.push_back (salienceAt (acf, fps, b));
        }
        return c;
    }

    /** Srednja vrijednost envelope-a na impulsima perioda P s fazom phi. */
    double pulseMean (const std::vector<float>& sm, double phi, double P, int parity = -1)
    {
        double acc = 0.0;
        int count = 0;
        int k = 0;
        for (double pos = phi; pos < (double) sm.size() - 1; pos += P, ++k)
        {
            if (parity >= 0 && (k & 1) != parity)
                continue;
            acc += interpAt (sm, pos);
            ++count;
        }
        return count > 0 ? acc / count : 0.0;
    }

    double bestPhase (const std::vector<float>& sm, double P)
    {
        double best = -1.0, bestPhi = 0.0;
        const int steps = std::max (4, (int) std::ceil (P));
        for (int i = 0; i < steps; ++i)
        {
            const double phi = P * i / steps;
            const double v = pulseMean (sm, phi, P);
            if (v > best)
            {
                best = v;
                bestPhi = phi;
            }
        }
        return bestPhi;
    }

    /** Omjer jakih/slabih impulsa (izmjenjivanje) - veliki omjer znači da je tempo vjerojatno prebrz. */
    double alternationRatio (const std::vector<float>& sm, double P)
    {
        const double phi = bestPhase (sm, P);
        const double even = pulseMean (sm, phi, P, 0);
        const double odd = pulseMean (sm, phi, P, 1);
        const double lo = std::min (even, odd), hi = std::max (even, odd);
        return hi / std::max (1e-6, lo);
    }

    double tempoPrior (double bpm)
    {
        const double mu = 120.0, sigmaOct = 0.55;
        const double z = std::log2 (bpm / mu) / sigmaOct;
        return std::exp (-0.5 * z * z);
    }

    struct Candidate
    {
        double bpm = 0.0;
        double salience = 0.0;
        double score = 0.0;
    };

    /** Dinamičko programiranje za praćenje udaraca (Ellis 2007). Vraća indekse okvira. */
    std::vector<int> trackBeats (const std::vector<float>& odf, double period, double tightness,
                                 const std::atomic<bool>* cancel)
    {
        const int n = (int) odf.size();
        if (n < 4 || period < 2.0)
            return {};

        // lokalni score: envelope zaglađen Gaussom širine period/32
        const auto local = gaussianSmooth (odf, std::max (0.5, period / 32.0));

        std::vector<double> C ((size_t) n, 0.0);
        std::vector<int> back ((size_t) n, -1);

        const int pMinOff = (int) std::round (2.0 * period);
        const int pMaxOff = std::max (1, (int) std::round (period / 2.0));

        // predizračun kazni za odmak
        std::vector<double> penalty ((size_t) pMinOff + 1, 0.0);
        for (int d = pMaxOff; d <= pMinOff; ++d)
        {
            const double l = std::log ((double) d / period);
            penalty[(size_t) d] = -tightness * l * l;
        }

        for (int t = 0; t < n; ++t)
        {
            if ((t & 4095) == 0)
                throwIfCancelled (cancel);

            double best = -std::numeric_limits<double>::infinity();
            int arg = -1;
            const int pStart = std::max (0, t - pMinOff);
            const int pEnd = t - pMaxOff;
            for (int p = pStart; p <= pEnd; ++p)
            {
                const double v = C[(size_t) p] + penalty[(size_t) (t - p)];
                if (v > best)
                {
                    best = v;
                    arg = p;
                }
            }
            if (arg >= 0 && best > 0.0)
            {
                C[(size_t) t] = local[(size_t) t] + best;
                back[(size_t) t] = arg;
            }
            else
            {
                C[(size_t) t] = local[(size_t) t];
            }
        }

        // završni udarac: zadnji lokalni maksimum C koji je iznad polovine medijana maksimuma
        std::vector<int> maxima;
        for (int t = 1; t + 1 < n; ++t)
            if (C[(size_t) t] >= C[(size_t) (t - 1)] && C[(size_t) t] > C[(size_t) (t + 1)])
                maxima.push_back (t);
        if (maxima.empty())
            return {};

        std::vector<double> maxVals;
        for (int t : maxima)
            maxVals.push_back (C[(size_t) t]);
        const double thr = 0.5 * median (maxVals);

        int last = maxima.back();
        for (auto it = maxima.rbegin(); it != maxima.rend(); ++it)
            if (C[(size_t) *it] > thr)
            {
                last = *it;
                break;
            }

        std::vector<int> beats;
        for (int t = last; t >= 0; t = back[(size_t) t])
        {
            beats.push_back (t);
            if (back[(size_t) t] < 0)
                break;
        }
        std::reverse (beats.begin(), beats.end());

        // ukloni udarce u tišini na početku/kraju
        const auto energy = gaussianSmooth (odf, period);
        std::vector<float> beatEnergy;
        for (int b : beats)
            beatEnergy.push_back (energy[(size_t) b]);
        const double medBeat = median (beatEnergy);
        const double cut = 0.15 * medBeat;
        size_t first = 0, lastIdx = beats.size();
        while (first < beats.size() && energy[(size_t) beats[first]] < cut)
            ++first;
        while (lastIdx > first && energy[(size_t) beats[lastIdx - 1]] < cut)
            --lastIdx;
        return std::vector<int> (beats.begin() + (long) first, beats.begin() + (long) lastIdx);
    }

    /** Sub-okvirna korekcija položaja udarca prema lokalnom vrhu envelope-a. */
    std::vector<double> refineBeatPositions (const std::vector<int>& beats, const std::vector<float>& sm)
    {
        std::vector<double> out;
        out.reserve (beats.size());
        const int n = (int) sm.size();
        for (int b : beats)
        {
            int best = b;
            for (int d = -2; d <= 2; ++d)
            {
                const int i = b + d;
                if (i > 0 && i < n - 1 && sm[(size_t) i] > sm[(size_t) best])
                    best = i;
            }
            double pos = best;
            if (best > 0 && best < n - 1)
                pos += parabolicOffset (sm[(size_t) (best - 1)], sm[(size_t) best], sm[(size_t) (best + 1)]);
            out.push_back (pos);
        }
        return out;
    }

    struct GridFit
    {
        double period = 0.0;   // u okvirima
        double phase = 0.0;    // položaj udarca s indeksom 0 (okviri)
        int firstIndex = 0;
        int lastIndex = 0;
        double residualRms = 0.0; // u okvirima
        bool ok = false;
    };

    /** Robusna linearna regresija položaja udaraca po indeksu udarca. */
    GridFit fitGrid (const std::vector<double>& beats, double periodGuess)
    {
        GridFit g;
        if (beats.size() < 8)
            return g;

        std::vector<int> idx (beats.size());
        idx[0] = 0;
        for (size_t i = 1; i < beats.size(); ++i)
        {
            const double steps = std::max (1.0, std::round ((beats[i] - beats[i - 1]) / periodGuess));
            idx[i] = idx[i - 1] + (int) steps;
        }

        std::vector<bool> use (beats.size(), true);
        double slope = periodGuess, icpt = beats[0];
        for (int iter = 0; iter < 3; ++iter)
        {
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            int cnt = 0;
            for (size_t i = 0; i < beats.size(); ++i)
            {
                if (! use[i])
                    continue;
                const double xi = idx[i], yi = beats[i];
                sx += xi;
                sy += yi;
                sxx += xi * xi;
                sxy += xi * yi;
                ++cnt;
            }
            if (cnt < 8)
                return g;
            const double den = cnt * sxx - sx * sx;
            if (std::abs (den) < 1e-9)
                return g;
            slope = (cnt * sxy - sx * sy) / den;
            icpt = (sy - slope * sx) / cnt;

            // odbaci odstupanja
            double ss = 0.0;
            int c2 = 0;
            for (size_t i = 0; i < beats.size(); ++i)
            {
                const double r = beats[i] - (icpt + slope * idx[i]);
                use[i] = std::abs (r) < 0.2 * slope;
                if (use[i])
                {
                    ss += r * r;
                    ++c2;
                }
            }
            g.residualRms = c2 > 0 ? std::sqrt (ss / c2) : 1e9;
        }

        g.period = slope;
        g.phase = icpt;
        g.firstIndex = idx.front();
        g.lastIndex = idx.back();
        g.ok = slope > 1.0;
        return g;
    }

    /** Fino podešavanje perioda i faze rešetke maksimizacijom energije na udarcima. */
    void refineGrid (GridFit& g, const std::vector<float>& sm)
    {
        auto objective = [&] (double P, double phi)
        {
            double acc = 0.0;
            for (int k = g.firstIndex; k <= g.lastIndex; ++k)
                acc += interpAt (sm, phi + k * P);
            return acc;
        };

        double P = g.period, phi = g.phase;
        double pSpan = P * 0.003, phiSpan = P * 0.12;
        for (int round = 0; round < 4; ++round)
        {
            double best = -1.0, bestP = P, bestPhi = phi;
            for (int i = -15; i <= 15; ++i)
            {
                const double p = P + pSpan * i / 15.0;
                for (int j = -10; j <= 10; ++j)
                {
                    const double f = phi + phiSpan * j / 10.0;
                    const double v = objective (p, f);
                    if (v > best)
                    {
                        best = v;
                        bestP = p;
                        bestPhi = f;
                    }
                }
            }
            P = bestP;
            phi = bestPhi;
            pSpan *= 0.25;
            phiSpan *= 0.25;
        }
        g.period = P;
        g.phase = phi;
    }

    std::vector<double> foldBeats (const std::vector<double>& beatsSec, double factor, const std::vector<float>& sm, double fps)
    {
        if (beatsSec.size() < 2)
            return beatsSec;

        if (factor > 1.5) // udvostruči: umetni sredine
        {
            std::vector<double> out;
            for (size_t i = 0; i + 1 < beatsSec.size(); ++i)
            {
                out.push_back (beatsSec[i]);
                out.push_back (0.5 * (beatsSec[i] + beatsSec[i + 1]));
            }
            out.push_back (beatsSec.back());
            return out;
        }
        if (factor < 0.75) // prepolovi: zadrži parnu ili neparnu fazu (jaču)
        {
            double e0 = 0.0, e1 = 0.0;
            for (size_t i = 0; i < beatsSec.size(); ++i)
                ((i & 1) ? e1 : e0) += interpAt (sm, beatsSec[i] * fps);
            const size_t startIdx = (e1 > e0) ? 1 : 0;
            std::vector<double> out;
            for (size_t i = startIdx; i < beatsSec.size(); i += 2)
                out.push_back (beatsSec[i]);
            return out;
        }
        return beatsSec;
    }
}

double foldTempoIntoRange (double bpm, double minBpm, double maxBpm)
{
    if (bpm <= 0.0 || minBpm <= 0.0 || maxBpm <= minBpm)
        return bpm;
    int guard = 0;
    while (bpm < minBpm && guard++ < 8)
        bpm *= 2.0;
    while (bpm >= maxBpm && guard++ < 16)
        bpm *= 0.5;
    return bpm;
}

TempoResult detectTempo (const std::vector<float>& mono, double sampleRate,
                         const AnalysisSettings& settings,
                         const ProgressCallback& progress,
                         const std::atomic<bool>* cancel)
{
    TempoResult result;

    const auto env = computeOnsetEnvelope (mono, sampleRate, progress, cancel);
    const double fps = env.fps;
    const auto& odf = env.odf;

    // treba barem ~6 sekundi materijala
    if (odf.size() < (size_t) (6.0 * fps))
        return result;

    double odfEnergy = 0.0;
    for (auto v : odf)
        odfEnergy += v;
    if (odfEnergy < 1e-6)
        return result; // tišina

    throwIfCancelled (cancel);

    int W = 0;
    const auto acf = accumulatedAutocorrelation (odf, W);
    const auto sal = computeSalience (acf, fps);

    if (progress)
        progress (0.7f);

    // lokalni maksimumi salijentnosti u rasponu pretrage
    const double searchMin = 40.0, searchMax = 250.0;
    std::vector<Candidate> cands;
    for (size_t i = 1; i + 1 < sal.bpm.size(); ++i)
    {
        const double b = sal.bpm[i];
        if (b < searchMin || b > searchMax)
            continue;
        if (sal.value[i] >= sal.value[i - 1] && sal.value[i] > sal.value[i + 1])
        {
            const double off = parabolicOffset (sal.value[i - 1], sal.value[i], sal.value[i + 1]);
            const double stepLog = std::log (sal.bpm[i + 1] / sal.bpm[i]);
            Candidate c;
            c.bpm = b * std::exp (off * stepLog);
            c.salience = salienceAt (acf, fps, c.bpm);
            cands.push_back (c);
        }
    }
    if (cands.empty())
        return result;

    std::sort (cands.begin(), cands.end(), [] (const Candidate& a, const Candidate& b) { return a.salience > b.salience; });
    if (cands.size() > 8)
        cands.resize (8);

    const auto sm = gaussianSmooth (odf, 1.5);

    for (auto& c : cands)
    {
        const double P = 60.0 * fps / c.bpm;
        const double alt = alternationRatio (sm, P);
        const double altPenalty = 1.0 / (1.0 + 0.8 * std::max (0.0, alt - 1.5));
        c.score = c.salience * tempoPrior (c.bpm) * altPenalty;
    }
    std::sort (cands.begin(), cands.end(), [] (const Candidate& a, const Candidate& b) { return a.score > b.score; });

    const Candidate best = cands.front();
    double secondScore = 0.0;
    for (size_t i = 1; i < cands.size(); ++i)
        secondScore = std::max (secondScore, cands[i].score);

    throwIfCancelled (cancel);

    // praćenje udaraca
    const double period = 60.0 * fps / best.bpm;
    const auto beatFrames = trackBeats (odf, period, 100.0, cancel);
    if (progress)
        progress (0.85f);

    auto beatPos = refineBeatPositions (beatFrames, sm);

    double bpm = best.bpm;
    bool stable = true;
    std::vector<double> beatsSec;

    // lokalni tempo iz razmaka udaraca
    std::vector<double> localBpm, localTimes;
    if (beatPos.size() >= 4)
    {
        std::vector<double> ibi;
        for (size_t i = 1; i < beatPos.size(); ++i)
            ibi.push_back (beatPos[i] - beatPos[i - 1]);
        const int half = 4;
        for (size_t i = 0; i < ibi.size(); ++i)
        {
            const size_t a = i >= (size_t) half ? i - half : 0;
            const size_t b = std::min (ibi.size(), i + half + 1);
            std::vector<double> w (ibi.begin() + (long) a, ibi.begin() + (long) b);
            // uzmi u obzir samo razmake bliske periodu (preskočeni udarci se dijele)
            for (auto& v : w)
            {
                const double k = std::max (1.0, std::round (v / period));
                v /= k;
            }
            const double medIbi = median (w);
            if (medIbi > 0.0)
            {
                localBpm.push_back (60.0 * fps / medIbi);
                localTimes.push_back (0.5 * (beatPos[i] + beatPos[i + 1]) / fps);
            }
        }
    }

    if (! localBpm.empty())
    {
        const double p10 = percentile (localBpm, 0.1);
        const double p90 = percentile (localBpm, 0.9);
        const double med = median (localBpm);
        stable = (p90 - p10) / med < 0.035;
        result.minLocalBpm = p10;
        result.maxLocalBpm = p90;
    }

    GridFit grid = fitGrid (beatPos, period);
    if (grid.ok && grid.residualRms > 0.08 * grid.period)
        stable = false;

    if (stable && grid.ok)
    {
        refineGrid (grid, sm);
        bpm = 60.0 * fps / grid.period;

        // rešetka preko cijelog trajanja
        const double totalFrames = (double) odf.size();
        const int kStart = (int) std::ceil (-grid.phase / grid.period);
        for (int k = kStart;; ++k)
        {
            const double pos = grid.phase + k * grid.period;
            if (pos >= totalFrames)
                break;
            if (pos >= 0.0)
                beatsSec.push_back (pos / fps);
        }
    }
    else
    {
        if (! localBpm.empty())
            bpm = median (localBpm);
        for (double p : beatPos)
            beatsSec.push_back (p / fps);
    }

    // presavijanje u zadani raspon
    if (settings.minBpm > 0.0 && settings.maxBpm > settings.minBpm)
    {
        const double folded = foldTempoIntoRange (bpm, settings.minBpm, settings.maxBpm);
        double factor = folded / bpm;
        while (factor > 1.5)
        {
            beatsSec = foldBeats (beatsSec, 2.0, sm, fps);
            factor *= 0.5;
        }
        while (factor < 0.75)
        {
            beatsSec = foldBeats (beatsSec, 0.5, sm, fps);
            factor *= 2.0;
        }
        const double scale = folded / bpm;
        for (auto& v : localBpm)
            v *= scale;
        result.minLocalBpm *= scale;
        result.maxLocalBpm *= scale;
        bpm = folded;
    }

    // krivulja tempa (zaglađena)
    for (size_t i = 0; i < localBpm.size(); ++i)
        result.tempoCurve.push_back ({ localTimes[i], localBpm[i] });

    // pouzdanost: jačina pulsa na udarcima i jednoznačnost metričke razine
    double onBeat = 0.0;
    for (double t : beatsSec)
        onBeat += interpAt (sm, t * fps);
    onBeat = beatsSec.empty() ? 0.0 : onBeat / (double) beatsSec.size();
    const double overall = std::max (1e-6, mean (sm));
    const double pulse = clamp01 ((onBeat / overall - 1.05) / 1.2);
    const double ambiguity = secondScore > 0.0 ? clamp01 ((best.score / secondScore - 1.0) / 0.6) : 1.0;
    result.confidence = clamp01 (pulse * (0.6 + 0.4 * ambiguity));

    result.valid = bpm > 0.0;
    result.bpm = bpm;
    result.stable = stable;
    if (stable)
    {
        result.minLocalBpm = bpm;
        result.maxLocalBpm = bpm;
    }
    result.beats = std::move (beatsSec);
    result.alternatives = { bpm * 0.5, bpm * 2.0 };

    if (progress)
        progress (1.0f);
    return result;
}

} // namespace otk
