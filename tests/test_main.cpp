// Jedinični i funkcionalni testovi jezgre (bez vanjskih ovisnosti).
#include "Synth.h"

#include "../core/src/FFT.h"
#include "../core/src/Resampler.h"
#include "otk/Analysis.h"
#include "otk/KeyNotation.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace
{
    int failures = 0;
    int checks = 0;

#define CHECK(cond)                                                                    \
    do                                                                                 \
    {                                                                                  \
        ++checks;                                                                      \
        if (! (cond))                                                                  \
        {                                                                              \
            ++failures;                                                                \
            std::printf ("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                              \
    } while (0)

    void run (const char* name, const std::function<void()>& fn)
    {
        const int before = failures;
        std::printf ("[test] %s\n", name);
        fn();
        std::printf ("  -> %s\n", failures == before ? "OK" : "GREŠKA");
    }

    otk::AnalysisResult analyseMono (const std::vector<float>& x, double sr, const otk::AnalysisSettings& s = {})
    {
        const float* ch[1] = { x.data() };
        return otk::Analyzer().analyse (ch, 1, x.size(), sr, s);
    }

    bool tempoWithin (double est, double ref, double tol) { return std::abs (est - ref) <= tol * ref; }
}

int main()
{
    using namespace otk;

    run ("FFT: sinus u ispravnom binu i povratna transformacija", []
    {
        const int n = 1024;
        RealFFT fft (n);
        std::vector<float> x ((size_t) n), y ((size_t) n);
        for (int i = 0; i < n; ++i)
            x[(size_t) i] = (float) std::sin (2.0 * 3.141592653589793 * 37.0 * i / n) + 0.25f;
        std::vector<std::complex<float>> X ((size_t) fft.numBins());
        fft.forward (x.data(), X.data());
        int best = 1;
        for (int k = 1; k < fft.numBins(); ++k)
            if (std::abs (X[(size_t) k]) > std::abs (X[(size_t) best]))
                best = k;
        CHECK (best == 37);
        CHECK (std::abs (std::abs (X[37]) - n / 2.0) < 1.0);
        CHECK (std::abs (X[0].real() - 0.25 * n) < 0.5);
        fft.inverse (X.data(), y.data());
        double err = 0.0;
        for (int i = 0; i < n; ++i)
            err = std::max (err, (double) std::abs (x[(size_t) i] - y[(size_t) i]));
        CHECK (err < 1e-4);
    });

    run ("Resampler: 44100 -> 22050 čuva frekvenciju i amplitudu", []
    {
        const double sr = 44100.0;
        std::vector<float> x ((size_t) sr);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (0.5 * std::sin (2.0 * 3.141592653589793 * 1000.0 * (double) i / sr));
        auto y = resample (x.data(), x.size(), sr, 22050.0);
        CHECK (std::abs ((double) y.size() - 22050.0) <= 1.0);
        double peak = 0.0;
        int crossings = 0;
        for (size_t i = 1000; i + 1000 < y.size(); ++i)
        {
            peak = std::max (peak, (double) std::abs (y[i]));
            if (y[i - 1] < 0.0f && y[i] >= 0.0f)
                ++crossings;
        }
        CHECK (std::abs (peak - 0.5) < 0.01);
        const double freq = crossings / ((y.size() - 2000.0) / 22050.0);
        CHECK (std::abs (freq - 1000.0) < 3.0);
    });

    run ("Notacija: Camelot, Open Key, parsiranje, MIREX", []
    {
        CHECK (camelot (0, false) == "8B");
        CHECK (camelot (9, true) == "8A");
        CHECK (camelot (7, false) == "9B");
        CHECK (camelot (4, true) == "9A");
        CHECK (camelot (11, false) == "1B");
        CHECK (camelot (8, true) == "1A");
        CHECK (openKey (0, false) == "1d");
        CHECK (openKey (9, true) == "1m");
        CHECK (openKey (11, false) == "6d");
        CHECK (keyNameStandard (9, true) == "A mol");
        CHECK (keyNameShort (10, false) == "Bb");

        int t = -1;
        bool m = false;
        CHECK (parseKey ("Am", t, m) && t == 9 && m);
        CHECK (parseKey ("F# major", t, m) && t == 6 && ! m);
        CHECK (parseKey ("Bbm", t, m) && t == 10 && m);
        CHECK (parseKey ("eb minor", t, m) && t == 3 && m);
        CHECK (parseKey ("8A", t, m) && t == 9 && m);
        CHECK (parseKey ("1B", t, m) && t == 11 && ! m);
        CHECK (parseKey ("1d", t, m) && t == 0 && ! m);
        CHECK (parseKey ("C# minor", t, m) && t == 1 && m);
        CHECK (parseKey ("B", t, m) && t == 11 && ! m);
        CHECK (! parseKey ("xyz", t, m));

        CHECK (mirexKeyScore (0, false, 0, false) == 1.0);
        CHECK (mirexKeyScore (7, false, 0, false) == 0.5);
        CHECK (mirexKeyScore (9, true, 0, false) == 0.3);
        CHECK (mirexKeyScore (0, true, 0, false) == 0.2);
        CHECK (mirexKeyScore (2, false, 0, false) == 0.0);

        CHECK (std::abs (foldTempoIntoRange (65.0, 80.0, 160.0) - 130.0) < 1e-9);
        CHECK (std::abs (foldTempoIntoRange (174.0, 80.0, 160.0) - 87.0) < 1e-9);
    });

    run ("Tišina i prekratak zapis ne ruše program", []
    {
        std::vector<float> silence (44100 * 10, 0.0f);
        auto r = analyseMono (silence, 44100.0);
        CHECK (! r.ok);
        CHECK (! r.key.valid);
        CHECK (! r.tempo.valid);

        std::vector<float> tiny (100, 0.1f);
        auto r2 = analyseMono (tiny, 44100.0);
        CHECK (! r2.tempo.valid);
    });

    run ("Tempo: stalni tempo, više stilova (±1 %, oktava ispravna)", []
    {
        const double sr = 44100.0;
        const double tempos[] = { 128.0, 140.0, 95.0, 110.0, 124.0, 100.0 };
        const int styles[] = { 1, 1, 0, 0, 3, 0 };
        int good = 0;
        for (int i = 0; i < 6; ++i)
        {
            test::SynthSpec s;
            s.bpm = tempos[i];
            s.style = styles[i];
            s.tonic = i;
            s.minor = (i % 2) == 1;
            s.seed = 100 + (unsigned) i;
            s.seconds = 40.0;
            auto x = test::synthesize (s, sr);
            auto r = analyseMono (x, sr);
            const bool ok = r.tempo.valid && tempoWithin (r.tempo.bpm, s.bpm, 0.01);
            std::printf ("    %.2f BPM (stil %d) -> %.3f %s\n", s.bpm, s.style, r.tempo.bpm, ok ? "" : "  <-- ");
            good += ok ? 1 : 0;
        }
        CHECK (good >= 5);
    });

    run ("Tempo: decimalna preciznost za elektroniku (±0.05 BPM)", []
    {
        const double sr = 44100.0;
        const double tempos[] = { 127.5, 123.85, 174.0 };
        for (double bpm : tempos)
        {
            test::SynthSpec s;
            s.bpm = bpm;
            s.style = 1;
            s.seed = 7;
            s.seconds = 60.0;
            auto x = test::synthesize (s, sr);
            AnalysisSettings set;
            if (bpm > 160.0)
            {
                set.minBpm = 100.0;
                set.maxBpm = 200.0;
            }
            auto r = analyseMono (x, sr, set);
            std::printf ("    %.2f -> %.3f (stabilan: %d)\n", bpm, r.tempo.bpm, (int) r.tempo.stable);
            CHECK (r.tempo.valid && std::abs (r.tempo.bpm - bpm) < 0.05);
            CHECK (r.tempo.stable);
        }
    });

    run ("Tempo: promjenjiv tempo (živa svirka)", []
    {
        const double sr = 44100.0;
        test::SynthSpec s;
        s.bpm = 104.0;
        s.style = 0;
        s.tempoDrift = 0.05;
        s.seed = 21;
        s.seconds = 60.0;
        auto x = test::synthesize (s, sr);
        auto r = analyseMono (x, sr);
        std::printf ("    104 ±5 %% -> %.2f (stabilan: %d, raspon %.1f-%.1f)\n", r.tempo.bpm, (int) r.tempo.stable, r.tempo.minLocalBpm, r.tempo.maxLocalBpm);
        CHECK (r.tempo.valid && tempoWithin (r.tempo.bpm, 104.0, 0.04));
        CHECK (! r.tempo.stable);
    });

    run ("Tonalitet: dur i mol u više stilova", []
    {
        const double sr = 44100.0;
        int good = 0, total = 0;
        for (int i = 0; i < 12; ++i)
        {
            test::SynthSpec s;
            s.tonic = (i * 5) % 12;
            s.minor = (i % 2) == 0;
            s.style = i % 4;
            s.bpm = 90.0 + 7.0 * i;
            s.seed = 300 + (unsigned) i;
            s.seconds = 40.0;
            auto x = test::synthesize (s, sr);
            auto r = analyseMono (x, sr);
            const bool ok = r.key.valid && r.key.tonic == s.tonic && r.key.minor == s.minor;
            std::printf ("    %-8s (stil %d) -> %-8s (%.0f %%) %s\n", keyNameStandard (s.tonic, s.minor).c_str(), s.style,
                         keyNameStandard (r.key.tonic, r.key.minor).c_str(), r.key.confidence * 100.0, ok ? "" : "  <--");
            good += ok ? 1 : 0;
            ++total;
        }
        CHECK (good >= 11);
    });

    run ("Štimung: procjena odstupanja od A=440", []
    {
        const double sr = 44100.0;
        const double offsets[] = { -35.0, 0.0, 22.0 };
        for (double c : offsets)
        {
            test::SynthSpec s;
            s.tonic = 2;
            s.minor = false;
            s.style = 2;
            s.tuningCents = c;
            s.seed = 55;
            s.seconds = 30.0;
            auto x = test::synthesize (s, sr);
            auto r = analyseMono (x, sr);
            std::printf ("    %+.0f centi -> %+.1f centi (A = %.1f Hz), tonalitet %s\n", c, r.key.tuningCents, r.key.referenceHz,
                         keyNameStandard (r.key.tonic, r.key.minor).c_str());
            CHECK (std::abs (r.key.tuningCents - c) < 4.0);
            CHECK (r.key.tonic == 2 && ! r.key.minor);
        }
    });

    run ("Modulacija: promjena tonaliteta usred pjesme", []
    {
        const double sr = 44100.0;
        test::SynthSpec s;
        s.tonic = 0;
        s.minor = false;
        s.modulateAt = 70.0;
        s.modTonic = 2;
        s.modMinor = false;
        s.style = 0;
        s.bpm = 118.0;
        s.seed = 77;
        s.seconds = 140.0;
        auto x = test::synthesize (s, sr);
        auto r = analyseMono (x, sr);
        std::printf ("    segmenata: %zu\n", r.key.segments.size());
        for (const auto& seg : r.key.segments)
            std::printf ("      %.1f - %.1f s: %s\n", seg.startSeconds, seg.endSeconds, keyNameStandard (seg.tonic, seg.minor).c_str());
        CHECK (r.key.segments.size() == 2);
        if (r.key.segments.size() == 2)
        {
            CHECK (r.key.segments[0].tonic == 0 && ! r.key.segments[0].minor);
            CHECK (r.key.segments[1].tonic == 2 && ! r.key.segments[1].minor);
            CHECK (std::abs (r.key.segments[1].startSeconds - 70.0) < 15.0);
        }

        // bez modulacije -> nema segmenata
        test::SynthSpec s2 = s;
        s2.modulateAt = -1.0;
        s2.seed = 78;
        auto x2 = test::synthesize (s2, sr);
        auto r2 = analyseMono (x2, sr);
        std::printf ("    bez modulacije, segmenata: %zu\n", r2.key.segments.size());
        CHECK (r2.key.segments.empty());
    });

    std::printf ("\n%d provjera, %d neuspjelih\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
