// Sintetički benchmark: nasumični zapisi s poznatim tonalitetom i tempom -> postotak točnosti.
// Upotreba: otk_bench [broj_zapisa] [seed]
#include "Synth.h"

#include "otk/Analysis.h"
#include "otk/KeyNotation.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>

int main (int argc, char** argv)
{
    using namespace otk;
    const int count = argc > 1 ? std::atoi (argv[1]) : 60;
    const unsigned seed = argc > 2 ? (unsigned) std::atoi (argv[2]) : 2024u;

    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> uni (0.0, 1.0);

    int keyExact = 0, tempoAcc1 = 0, tempoAcc2 = 0, preciseOk = 0, preciseTotal = 0;
    double keyMirex = 0.0;
    int relErr = 0, fifthErr = 0, parErr = 0, otherErr = 0;
    double totalAudio = 0.0, totalTime = 0.0;

    for (int i = 0; i < count; ++i)
    {
        test::SynthSpec s;
        s.tonic = (int) (rng() % 12);
        s.minor = uni (rng) < 0.5;
        s.style = (int) (rng() % 4);
        s.bpm = 70.0 + uni (rng) * 110.0;
        if (s.style == 1)
            s.bpm = 115.0 + uni (rng) * 30.0;
        s.bpm = std::round (s.bpm * 100.0) / 100.0;
        s.tuningCents = (uni (rng) < 0.3) ? (uni (rng) - 0.5) * 60.0 : 0.0;
        s.tempoDrift = (s.style == 0 && uni (rng) < 0.3) ? 0.03 : 0.0;
        s.seed = rng();
        s.seconds = 30.0 + uni (rng) * 30.0;
        s.noiseLevel = 0.002 + uni (rng) * 0.01;

        const double sr = (uni (rng) < 0.5) ? 44100.0 : 48000.0;
        const auto x = test::synthesize (s, sr);
        const float* ch[1] = { x.data() };

        const auto t0 = std::chrono::steady_clock::now();
        const auto r = Analyzer().analyse (ch, 1, x.size(), sr);
        const auto t1 = std::chrono::steady_clock::now();
        totalTime += std::chrono::duration<double> (t1 - t0).count();
        totalAudio += s.seconds;

        const double ks = mirexKeyScore (r.key.tonic, r.key.minor, s.tonic, s.minor);
        keyMirex += ks;
        if (ks == 1.0) ++keyExact;
        else if (ks == 0.5) ++fifthErr;
        else if (ks == 0.3) ++relErr;
        else if (ks == 0.2) ++parErr;
        else ++otherErr;

        const double est = r.tempo.bpm;
        const bool a1 = std::abs (est - s.bpm) <= 0.04 * s.bpm;
        bool a2 = a1;
        for (double f : { 0.5, 2.0, 1.0 / 3.0, 3.0 })
            a2 = a2 || std::abs (est - s.bpm * f) <= 0.04 * s.bpm * f;
        tempoAcc1 += a1 ? 1 : 0;
        tempoAcc2 += a2 ? 1 : 0;

        if (s.tempoDrift == 0.0 && a1)
        {
            ++preciseTotal;
            if (std::abs (est - s.bpm) < 0.1)
                ++preciseOk;
        }

        std::printf ("%3d  stil %d  %-9s -> %-9s %s | %7.2f -> %7.2f %s\n", i, s.style,
                     keyNameStandard (s.tonic, s.minor).c_str(), keyNameStandard (r.key.tonic, r.key.minor).c_str(),
                     ks == 1.0 ? "  " : "!!", s.bpm, est, a1 ? "  " : (a2 ? "~~" : "!!"));
        if (ks < 1.0 && r.key.candidates.size() >= 2)
        {
            double refScore = 0.0;
            for (auto& c : r.key.candidates)
                if (c.tonic == s.tonic && c.minor == s.minor)
                    refScore = c.score;
            std::printf ("       top %s %.3f, %s %.3f, točan %.3f\n", keyNameShort (r.key.candidates[0].tonic, r.key.candidates[0].minor).c_str(), r.key.candidates[0].score,
                         keyNameShort (r.key.candidates[1].tonic, r.key.candidates[1].minor).c_str(), r.key.candidates[1].score, refScore);
        }
    }

    std::printf ("\n=== Rezultati (%d zapisa) ===\n", count);
    std::printf ("Tonalitet točno:        %5.1f %%\n", 100.0 * keyExact / count);
    std::printf ("Tonalitet MIREX ocjena: %5.1f %%\n", 100.0 * keyMirex / count);
    std::printf ("  greške: kvinta %d, paralelni %d, istoimeni %d, ostalo %d\n", fifthErr, relErr, parErr, otherErr);
    std::printf ("Tempo Accuracy1 (±4%%):  %5.1f %%\n", 100.0 * tempoAcc1 / count);
    std::printf ("Tempo Accuracy2 (oktave): %5.1f %%\n", 100.0 * tempoAcc2 / count);
    if (preciseTotal > 0)
        std::printf ("Tempo preciznost ±0.1 BPM (stalni tempo): %5.1f %%\n", 100.0 * preciseOk / preciseTotal);
    std::printf ("Brzina: %.1fx brže od realnog vremena\n", totalAudio / std::max (1e-9, totalTime));
    return 0;
}
