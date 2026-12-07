// Sintetički generator glazbe s poznatim tonalitetom i tempom, za testiranje.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace otk::test
{

struct SynthSpec
{
    double bpm = 120.0;
    int tonic = 0;
    bool minor = false;
    double tuningCents = 0.0;
    double seconds = 30.0;
    std::uint32_t seed = 1;
    int style = 0;            // 0 pop/rock, 1 four-on-the-floor (EDM), 2 balada bez bubnjeva, 3 swing/hip-hop, 4 samo bubnjevi
    double tempoDrift = 0.0;  // relativna amplituda sporih promjena tempa (npr. 0.04 = ±4 %)
    double modulateAt = -1.0; // vrijeme modulacije (s), < 0 = bez
    int modTonic = 0;
    bool modMinor = false;
    double noiseLevel = 0.003;
};

namespace detail
{
    constexpr double pi = 3.14159265358979323846;

    inline double midiToHz (double midi, double cents)
    {
        return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0 + cents / 1200.0);
    }

    enum class Env { Pad, Pluck, Piano, Bass };

    inline void addTone (std::vector<float>& buf, double sr, double start, double dur, double freq,
                         double amp, int partials, Env env, double vibratoCents = 0.0, double partialTilt = 1.0)
    {
        const long long s0 = (long long) std::floor (start * sr);
        const long long total = (long long) ((dur + (env == Env::Pad ? 0.15 : 0.6)) * sr);
        const double nyq = sr * 0.45;
        for (int p = 1; p <= partials; ++p)
        {
            const double f = freq * p * (1.0 + 0.0004 * (p - 1) * (env == Env::Piano ? 1.0 : 0.0));
            if (f >= nyq)
                break;
            const double pa = amp / std::pow ((double) p, partialTilt);

            double attack = 0.05, decayRate = 0.0, releaseRate = 30.0;
            switch (env)
            {
                case Env::Pad:   attack = 0.05;  decayRate = 0.0;            releaseRate = 30.0; break;
                case Env::Pluck: attack = 0.005; decayRate = 3.0 + p * 0.8;  releaseRate = 40.0; break;
                case Env::Piano: attack = 0.004; decayRate = 1.2 + p * 0.5;  releaseRate = 25.0; break;
                case Env::Bass:  attack = 0.01;  decayRate = 2.5;            releaseRate = 40.0; break;
            }
            const double decayStep = std::exp (-decayRate / sr);
            const double releaseStep = std::exp (-releaseRate / sr);
            const long long durSamples = (long long) (dur * sr);
            const double attackSamples = attack * sr;

            double decay = 1.0, release = 1.0;
            double phase = 0.0;
            double vib = 1.0;
            const double baseInc = 2.0 * pi * f / sr;
            // rotacijski oscilator (brz) kad nema vibrata
            double c = 1.0, s = 0.0;
            const double cw = std::cos (baseInc), sw = std::sin (baseInc);
            for (long long i = 0; i < total; ++i)
            {
                const long long idx = s0 + i;
                if (idx >= (long long) buf.size())
                    break;
                const double e = std::min (1.0, (double) i / attackSamples) * decay * release;
                decay *= decayStep;
                if (i >= durSamples)
                    release *= releaseStep;

                double out;
                if (vibratoCents > 0.0)
                {
                    if ((i & 31) == 0)
                    {
                        const double t = (double) i / sr;
                        vib = std::pow (2.0, vibratoCents / 1200.0 * std::sin (2.0 * pi * 5.2 * t) * std::min (1.0, t / 0.3));
                    }
                    phase += baseInc * vib;
                    out = std::sin (phase);
                }
                else
                {
                    const double nc = c * cw - s * sw;
                    s = s * cw + c * sw;
                    c = nc;
                    out = s;
                }
                if (idx >= 0)
                    buf[(size_t) idx] += (float) (pa * e * out);
                if (e < 1e-4 && i > (long long) attackSamples)
                    break;
            }
        }
    }

    inline void addKick (std::vector<float>& buf, double sr, double start, double amp)
    {
        const long long s0 = (long long) (start * sr);
        double phase = 0.0;
        for (long long i = 0; i < (long long) (0.35 * sr); ++i)
        {
            const long long idx = s0 + i;
            if (idx < 0 || idx >= (long long) buf.size())
                break;
            const double t = (double) i / sr;
            const double f = 48.0 + 110.0 * std::exp (-t * 35.0);
            phase += 2.0 * pi * f / sr;
            buf[(size_t) idx] += (float) (amp * std::exp (-t * 9.0) * std::sin (phase));
        }
    }

    inline void addNoiseHit (std::vector<float>& buf, double sr, double start, double amp, double decay,
                             bool highpass, std::mt19937& rng, double toneHz = 0.0)
    {
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        const long long s0 = (long long) (start * sr);
        float prev = 0.0f;
        for (long long i = 0; i < (long long) (6.0 / decay * sr); ++i)
        {
            const long long idx = s0 + i;
            if (idx < 0 || idx >= (long long) buf.size())
                break;
            const double t = (double) i / sr;
            float n = u (rng);
            float v = highpass ? (n - prev) * 0.5f : n;
            prev = n;
            double s = v;
            if (toneHz > 0.0)
                s = 0.6 * v + 0.6 * std::sin (2.0 * pi * toneHz * t);
            buf[(size_t) idx] += (float) (amp * std::exp (-t * decay) * s);
        }
    }

    inline std::vector<int> scaleOf (bool minor)
    {
        return minor ? std::vector<int> { 0, 2, 3, 5, 7, 8, 10 } : std::vector<int> { 0, 2, 4, 5, 7, 9, 11 };
    }
}

/** Generira mono signal (frekvencija uzorkovanja sr). */
inline std::vector<float> synthesize (const SynthSpec& spec, double sr)
{
    using namespace detail;
    std::mt19937 rng (spec.seed);
    std::uniform_real_distribution<double> uni (0.0, 1.0);

    std::vector<float> buf ((size_t) (spec.seconds * sr), 0.0f);

    // vremena udaraca (uz moguće sporo kolebanje tempa)
    std::vector<double> beats;
    {
        double t = 0.25 + 0.5 * uni (rng);
        const double driftPeriod = 18.0 + 10.0 * uni (rng);
        while (t < spec.seconds)
        {
            beats.push_back (t);
            const double bpmNow = spec.bpm * (1.0 + spec.tempoDrift * std::sin (2.0 * pi * t / driftPeriod));
            double dt = 60.0 / bpmNow;
            if (spec.tempoDrift > 0.0) // ljudska nepreciznost
                dt *= 1.0 + 0.01 * (uni (rng) - 0.5);
            t += dt;
        }
    }

    const std::vector<std::vector<int>> majorProgs = { { 0, 4, 5, 3 }, { 0, 3, 4, 0 }, { 0, 5, 3, 4 }, { 1, 4, 0, 0 }, { 0, 3, 0, 4 }, { 5, 3, 0, 4 } };
    const std::vector<std::vector<int>> minorProgs = { { 0, 5, 2, 6 }, { 0, 3, 4, 0 }, { 0, 6, 5, 4 }, { 0, 3, 0, 4 }, { 0, 5, 3, 4 }, { 0, 0, 3, 4 } };

    auto progFor = [&] (bool minor) { return minor ? minorProgs[(size_t) (rng() % minorProgs.size())] : majorProgs[(size_t) (rng() % majorProgs.size())]; };

    auto prog1 = progFor (spec.minor);
    auto prog2 = progFor (spec.modMinor);
    const double cents = spec.tuningCents;
    const int style = spec.style;
    const bool drums = style != 2;
    const bool harmony = style != 4;
    const double swing = (style == 3) ? 0.62 : 0.5;

    const int beatsPerChord = (style == 1) ? 8 : 4;
    double melodyNextFree = 0.0;
    int melodyDegree = 2;

    for (size_t b = 0; b < beats.size(); ++b)
    {
        const double t = beats[b];
        const double nextT = (b + 1 < beats.size()) ? beats[b + 1] : t + 60.0 / spec.bpm;
        const double beatLen = nextT - t;
        const int beatInBar = (int) (b % 4);

        const bool modulated = spec.modulateAt >= 0.0 && t >= spec.modulateAt;
        const int tonic = modulated ? spec.modTonic : spec.tonic;
        const bool minor = modulated ? spec.modMinor : spec.minor;
        const auto& prog = modulated ? prog2 : prog1;
        const auto scale = scaleOf (minor);

        const int chordIdx = (int) ((b / (size_t) beatsPerChord) % prog.size());
        const int degree = prog[(size_t) chordIdx];
        std::vector<int> chord;
        for (int j = 0; j < 3; ++j)
        {
            const int d = degree + 2 * j;
            int pcRel = scale[(size_t) (d % 7)] + 12 * (d / 7);
            chord.push_back (pcRel);
        }
        if (minor && degree == 4 && style != 1)
            chord[1] = 11; // dominanta harmonijskog mola (V dur)

        if (harmony)
        {
            // akordi na početku akorda (pad) ili komping
            if (b % (size_t) beatsPerChord == 0)
            {
                const double chordDur = beatLen * beatsPerChord;
                for (int pc : chord)
                {
                    const double midi = 60 + tonic + pc - (tonic + pc > 7 ? 12 : 0) + 0.0;
                    if (style == 2)
                        addTone (buf, sr, t, chordDur, midiToHz (midi, cents), 0.05, 8, Env::Pad, 0.0, 1.3);
                    else
                        addTone (buf, sr, t, chordDur, midiToHz (midi, cents), 0.035, 10, Env::Pad, 0.0, 1.0);
                }
            }

            // ritamski komping (piano) na udarcima / arpeggio za baladu
            if (style == 2)
            {
                for (int s = 0; s < 2; ++s)
                {
                    const int pc = chord[(size_t) ((beatInBar * 2 + s) % 3)];
                    const double midi = 72 + tonic + pc - (tonic + pc > 7 ? 12 : 0);
                    addTone (buf, sr, t + s * beatLen * 0.5, beatLen * 0.5, midiToHz (midi, cents), 0.07, 8, Env::Piano);
                }
            }
            else if (style == 0 || style == 3)
            {
                for (int pc : chord)
                {
                    const double midi = 64 + tonic + pc - (tonic + pc > 5 ? 12 : 0);
                    addTone (buf, sr, t + (1.0 - swing) * 0.0, beatLen * 0.4, midiToHz (midi, cents), 0.03, 8, Env::Piano);
                }
            }

            // bas
            const int rootPc = chord[0];
            const double bassMidi = 36 + ((tonic + rootPc) % 12);
            if (style == 1)
                addTone (buf, sr, t + beatLen * 0.5, beatLen * 0.45, midiToHz (bassMidi, cents), 0.22, 6, Env::Bass);
            else if (style == 2)
            {
                if (beatInBar == 0)
                    addTone (buf, sr, t, beatLen * 3.5, midiToHz (bassMidi, cents), 0.15, 5, Env::Bass);
            }
            else
            {
                const double bm = (beatInBar == 2 && uni (rng) < 0.4) ? bassMidi + 7 : bassMidi;
                addTone (buf, sr, t, beatLen * 0.9, midiToHz (bm, cents), 0.2, 6, Env::Bass);
            }

            // melodija
            if (t >= melodyNextFree && uni (rng) < 0.85)
            {
                const int step = (int) std::floor (uni (rng) * 5.0) - 2;
                melodyDegree = std::clamp (melodyDegree + step, 0, 9);
                if (uni (rng) < 0.35) // na akordske tonove
                    melodyDegree = degree + 2 * (int) (rng() % 3);
                const int pcRel = scale[(size_t) (melodyDegree % 7)] + 12 * (melodyDegree / 7);
                const double midi = 72 + tonic + pcRel - (tonic > 5 ? 12 : 0);
                const int lenBeats = 1 + (int) (rng() % 2);
                addTone (buf, sr, t, beatLen * lenBeats * 0.95, midiToHz (midi, cents), 0.06, 6, Env::Pluck, 18.0);
                melodyNextFree = t + beatLen * lenBeats - 1e-3;
            }
        }

        if (drums)
        {
            const double offbeat = t + beatLen * swing;
            if (style == 1)
            {
                addKick (buf, sr, t, 0.7);
                addNoiseHit (buf, sr, offbeat, 0.12, 50.0, true, rng);
                if (beatInBar == 1 || beatInBar == 3)
                    addNoiseHit (buf, sr, t, 0.18, 22.0, false, rng, 200.0);
                addNoiseHit (buf, sr, t + beatLen * 0.25, 0.04, 70.0, true, rng);
                addNoiseHit (buf, sr, t + beatLen * 0.75, 0.04, 70.0, true, rng);
            }
            else
            {
                if (beatInBar == 0 || beatInBar == 2 || (style == 3 && beatInBar == 1 && uni (rng) < 0.3))
                    addKick (buf, sr, t, 0.6);
                if (style == 0 && beatInBar == 2 && uni (rng) < 0.3)
                    addKick (buf, sr, offbeat, 0.45);
                if (beatInBar == 1 || beatInBar == 3)
                    addNoiseHit (buf, sr, t, 0.3, 20.0, false, rng, 190.0);
                addNoiseHit (buf, sr, t, 0.08, 45.0, true, rng);
                addNoiseHit (buf, sr, offbeat, 0.06, 45.0, true, rng);
            }
        }
    }

    // šum
    std::normal_distribution<float> gauss (0.0f, (float) spec.noiseLevel);
    for (auto& v : buf)
        v += gauss (rng);

    // normalizacija
    float peak = 0.0f;
    for (auto v : buf)
        peak = std::max (peak, std::abs (v));
    if (peak > 0.0f)
        for (auto& v : buf)
            v *= 0.9f / peak;
    return buf;
}

} // namespace otk::test
