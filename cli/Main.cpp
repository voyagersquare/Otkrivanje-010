// otkrivanje-cli: analiza datoteka/mapa iz naredbenog retka i mjerenje točnosti.
//
//   otkrivanje-cli [opcije] <datoteke ili mape>...
//     --csv <datoteka.csv>       spremi rezultate u CSV
//     --range <min>-<max>        raspon BPM-a (npr. 70-140)
//     --eval <točno.csv>         usporedi s točnim vrijednostima (stupci: datoteka;tonalitet;bpm)
//     --threads <n>              broj paralelnih analiza (zadano: broj jezgri)

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include "AudioLoader.h"
#include "otk/Analysis.h"
#include "otk/KeyNotation.h"

#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <thread>

namespace
{
    struct Row
    {
        juce::File file;
        otk::AnalysisResult result;
        juce::String error;
        double seconds = 0.0;
    };

    struct Truth
    {
        bool hasKey = false;
        int tonic = 0;
        bool minor = false;
        double bpm = 0.0;
    };

    juce::String normaliseName (const juce::String& s)
    {
        return juce::File::createFileWithoutCheckingPath (s.trim().unquoted()).getFileNameWithoutExtension().toLowerCase().trim();
    }

    std::map<juce::String, Truth> loadTruth (const juce::File& f)
    {
        std::map<juce::String, Truth> out;
        juce::StringArray lines;
        lines.addLines (f.loadFileAsString());
        for (auto line : lines)
        {
            line = line.trim();
            if (line.isEmpty() || line.startsWithChar ('#'))
                continue;
            juce::StringArray cols;
            const juce::String sep = line.containsChar (';') ? ";" : (line.containsChar ('\t') ? "\t" : ",");
            cols.addTokens (line, sep, "\"");
            if (cols.size() < 2)
                continue;
            Truth t;
            for (int i = 1; i < cols.size(); ++i)
            {
                const auto c = cols[i].trim().unquoted();
                int tonic = 0;
                bool minor = false;
                if (! t.hasKey && otk::parseKey (c.toStdString(), tonic, minor))
                {
                    t.hasKey = true;
                    t.tonic = tonic;
                    t.minor = minor;
                }
                else if (t.bpm <= 0.0 && c.replaceCharacter (',', '.').getDoubleValue() > 20.0)
                {
                    t.bpm = c.replaceCharacter (',', '.').getDoubleValue();
                }
            }
            if (t.hasKey || t.bpm > 0.0)
                out[normaliseName (cols[0])] = t;
        }
        return out;
    }

    void printUsage()
    {
        std::printf ("Upotreba: otkrivanje-cli [opcije] <datoteke ili mape>...\n"
                     "  --csv <datoteka.csv>   spremi rezultate u CSV\n"
                     "  --range <min>-<max>    raspon BPM-a, npr. 70-140\n"
                     "  --eval <tocno.csv>     usporedi s tocnim vrijednostima (datoteka;tonalitet;bpm)\n"
                     "  --threads <n>          broj paralelnih analiza\n");
    }
}

int main (int argc, char** argv)
{
    juce::StringArray inputs;
    juce::File csvOut, evalFile;
    otk::AnalysisSettings settings;
    settings.maxSeconds = 15.0 * 60.0;
    int threads = (int) std::max (1u, std::thread::hardware_concurrency());

    for (int i = 1; i < argc; ++i)
    {
        const juce::String a = juce::String::fromUTF8 (argv[i]);
        if (a == "--csv" && i + 1 < argc)
            csvOut = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[++i]));
        else if (a == "--eval" && i + 1 < argc)
            evalFile = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[++i]));
        else if (a == "--range" && i + 1 < argc)
        {
            const juce::String r = argv[++i];
            settings.minBpm = r.upToFirstOccurrenceOf ("-", false, false).getDoubleValue();
            settings.maxBpm = r.fromFirstOccurrenceOf ("-", false, false).getDoubleValue();
        }
        else if (a == "--threads" && i + 1 < argc)
            threads = juce::jlimit (1, 64, juce::String (argv[++i]).getIntValue());
        else if (a == "-h" || a == "--help")
        {
            printUsage();
            return 0;
        }
        else
            inputs.add (juce::File::getCurrentWorkingDirectory().getChildFile (a).getFullPathName());
    }

    const auto files = otk::expandToAudioFiles (inputs);
    if (files.isEmpty())
    {
        printUsage();
        std::printf ("\nNema podrzanih audio datoteka.\n");
        return 1;
    }

    std::vector<Row> rows ((size_t) files.size());
    std::atomic<int> next { 0 }, finished { 0 };
    std::mutex printMutex;

    auto worker = [&]
    {
        for (;;)
        {
            const int i = next++;
            if (i >= files.size())
                break;
            auto& row = rows[(size_t) i];
            row.file = files[i];
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto loaded = otk::loadAudioFileMono (row.file, settings.maxSeconds);
            if (loaded.ok)
            {
                const float* ch[1] = { loaded.mono.data() };
                row.result = otk::Analyzer().analyse (ch, 1, loaded.mono.size(), loaded.sampleRate, settings);
                row.result.durationSeconds = loaded.durationSeconds;
                if (! row.result.ok)
                    row.error = juce::String::fromUTF8 (row.result.error.c_str());
            }
            else
                row.error = loaded.error;
            row.seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;

            const std::lock_guard<std::mutex> lg (printMutex);
            const int n = ++finished;
            if (row.error.isNotEmpty())
                std::printf ("[%d/%d] %-40s  GRESKA: %s\n", n, files.size(), row.file.getFileName().toRawUTF8(), row.error.toRawUTF8());
            else
            {
                const auto& r = row.result;
                std::printf ("[%d/%d] %-40s  %-4s %-4s %4s  %7.2f BPM%s\n", n, files.size(), row.file.getFileName().toRawUTF8(),
                             r.key.valid ? otk::keyNameShort (r.key.tonic, r.key.minor).c_str() : "-",
                             r.key.valid ? otk::camelot (r.key.tonic, r.key.minor).c_str() : "-",
                             r.key.valid ? (juce::String (juce::roundToInt (r.key.confidence * 100)) + "%").toRawUTF8() : "",
                             r.tempo.valid ? r.tempo.bpm : 0.0, r.tempo.valid && ! r.tempo.stable ? " (promjenjiv)" : "");
            }
            std::fflush (stdout);
        }
    };

    std::vector<std::thread> pool;
    for (int t = 0; t < std::min (threads, files.size()); ++t)
        pool.emplace_back (worker);
    for (auto& t : pool)
        t.join();

    if (csvOut != juce::File())
    {
        juce::String csv;
        csv << "Datoteka;Tonalitet;Camelot;Open Key;Pouzdanost;BPM;Stalan tempo;Pouzdanost BPM;Stimung Hz;Putanja\r\n";
        for (const auto& row : rows)
        {
            const auto& r = row.result;
            csv << row.file.getFileName() << ";";
            if (r.key.valid)
                csv << otk::keyNameShort (r.key.tonic, r.key.minor) << ";" << otk::camelot (r.key.tonic, r.key.minor) << ";"
                    << otk::openKey (r.key.tonic, r.key.minor) << ";" << juce::String (r.key.confidence, 2) << ";";
            else
                csv << ";;;;";
            if (r.tempo.valid)
                csv << juce::String (r.tempo.bpm, 2) << ";" << (r.tempo.stable ? "da" : "ne") << ";" << juce::String (r.tempo.confidence, 2) << ";";
            else
                csv << ";;;";
            csv << (r.key.valid ? juce::String (r.key.referenceHz, 1) : juce::String()) << ";" << row.file.getFullPathName() << "\r\n";
        }
        if (csvOut.replaceWithText (csv, false, false, "\r\n"))
            std::printf ("\nCSV spremljen: %s\n", csvOut.getFullPathName().toRawUTF8());
    }

    if (evalFile.existsAsFile())
    {
        const auto truth = loadTruth (evalFile);
        int nKey = 0, keyExact = 0, nTempo = 0, acc1 = 0, acc2 = 0;
        double mirex = 0.0;
        int fifth = 0, rel = 0, par = 0, other = 0;
        for (const auto& row : rows)
        {
            const auto it = truth.find (normaliseName (row.file.getFileName()));
            if (it == truth.end())
                continue;
            const auto& t = it->second;
            const auto& r = row.result;
            if (t.hasKey)
            {
                ++nKey;
                const double s = r.key.valid ? otk::mirexKeyScore (r.key.tonic, r.key.minor, t.tonic, t.minor) : 0.0;
                mirex += s;
                if (s > 0.99) ++keyExact;
                else if (s > 0.49) ++fifth;
                else if (s > 0.29) ++rel;
                else if (s > 0.19) ++par;
                else ++other;
            }
            if (t.bpm > 0.0)
            {
                ++nTempo;
                const double e = r.tempo.valid ? r.tempo.bpm : 0.0;
                const bool a1 = std::abs (e - t.bpm) <= 0.04 * t.bpm;
                bool a2 = a1;
                for (double f : { 0.5, 2.0, 1.0 / 3.0, 3.0 })
                    a2 = a2 || std::abs (e - t.bpm * f) <= 0.04 * t.bpm * f;
                acc1 += a1 ? 1 : 0;
                acc2 += a2 ? 1 : 0;
            }
        }
        std::printf ("\n=== Usporedba s %s ===\n", evalFile.getFileName().toRawUTF8());
        if (nKey > 0)
        {
            std::printf ("Tonalitet: %d datoteka, tocno %.1f %%, MIREX ocjena %.1f %%\n", nKey, 100.0 * keyExact / nKey, 100.0 * mirex / nKey);
            std::printf ("  greske: kvinta %d, paralelni dur/mol %d, istoimeni dur/mol %d, ostalo %d\n", fifth, rel, par, other);
        }
        if (nTempo > 0)
            std::printf ("Tempo: %d datoteka, Accuracy1 (+-4%%) %.1f %%, Accuracy2 (s oktavama) %.1f %%\n", nTempo, 100.0 * acc1 / nTempo, 100.0 * acc2 / nTempo);
        if (nKey == 0 && nTempo == 0)
            std::printf ("Nijedna datoteka nije pronadena u %s (usporedba po nazivu datoteke).\n", evalFile.getFileName().toRawUTF8());
    }

    return 0;
}
