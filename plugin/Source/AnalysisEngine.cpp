#include "AnalysisEngine.h"
#include "AudioLoader.h"

#include "otk/KeyNotation.h"

namespace otk
{

namespace
{
    juce::String num (double v, int decimals)
    {
        return juce::String (v, decimals);
    }

    juce::String joinDoubles (const std::vector<double>& v, int decimals)
    {
        juce::StringArray parts;
        parts.ensureStorageAllocated ((int) v.size());
        for (double d : v)
            parts.add (juce::String (d, decimals));
        return parts.joinIntoString (",");
    }

    std::vector<double> parseDoubles (const juce::String& s)
    {
        std::vector<double> out;
        juce::StringArray parts;
        parts.addTokens (s, ",", {});
        for (auto& p : parts)
            if (p.isNotEmpty())
                out.push_back (p.getDoubleValue());
        return out;
    }

    std::unique_ptr<juce::XmlElement> resultToXml (const AnalysisResult& r, bool includeDetails)
    {
        auto xml = std::make_unique<juce::XmlElement> ("RESULT");
        xml->setAttribute ("ok", r.ok);
        xml->setAttribute ("error", juce::String::fromUTF8 (r.error.c_str()));
        xml->setAttribute ("duration", r.durationSeconds);
        xml->setAttribute ("analysed", r.analysedSeconds);

        auto* k = xml->createNewChildElement ("KEY");
        k->setAttribute ("valid", r.key.valid);
        k->setAttribute ("tonic", r.key.tonic);
        k->setAttribute ("minor", r.key.minor);
        k->setAttribute ("confidence", r.key.confidence);
        k->setAttribute ("tuning", r.key.tuningCents);
        k->setAttribute ("ref", r.key.referenceHz);
        {
            juce::StringArray c;
            for (auto& cand : r.key.candidates)
                c.add (juce::String (cand.tonic) + ":" + juce::String ((int) cand.minor) + ":" + num (cand.score, 4) + ":" + num (cand.probability, 4));
            k->setAttribute ("candidates", c.joinIntoString (";"));
        }
        {
            juce::StringArray s;
            for (auto& seg : r.key.segments)
                s.add (num (seg.startSeconds, 2) + ":" + num (seg.endSeconds, 2) + ":" + juce::String (seg.tonic) + ":" + juce::String ((int) seg.minor));
            k->setAttribute ("segments", s.joinIntoString (";"));
        }
        {
            std::vector<double> ch (r.key.chroma.begin(), r.key.chroma.end());
            k->setAttribute ("chroma", joinDoubles (ch, 3));
        }

        auto* t = xml->createNewChildElement ("TEMPO");
        t->setAttribute ("valid", r.tempo.valid);
        t->setAttribute ("bpm", r.tempo.bpm);
        t->setAttribute ("confidence", r.tempo.confidence);
        t->setAttribute ("stable", r.tempo.stable);
        t->setAttribute ("min", r.tempo.minLocalBpm);
        t->setAttribute ("max", r.tempo.maxLocalBpm);
        t->setAttribute ("alternatives", joinDoubles (r.tempo.alternatives, 3));

        if (includeDetails)
        {
            t->setAttribute ("beats", joinDoubles (r.tempo.beats, 3));
            juce::StringArray curve;
            for (auto& p : r.tempo.tempoCurve)
                curve.add (num (p[0], 2) + ":" + num (p[1], 2));
            t->setAttribute ("curve", curve.joinIntoString (";"));

            // valni oblik: 300 točaka, 0..99
            juce::String wf;
            const size_t n = r.waveformPeaks.size();
            const int points = 300;
            for (int i = 0; i < points && n > 0; ++i)
            {
                const size_t a = n * (size_t) i / points, b = std::max (a + 1, n * (size_t) (i + 1) / points);
                float mx = 0.0f;
                for (size_t j = a; j < b && j < n; ++j)
                    mx = std::max (mx, r.waveformPeaks[j]);
                const int v = juce::jlimit (0, 99, (int) std::round (mx * 99.0f));
                wf << (v < 10 ? "0" : "") << v;
            }
            xml->setAttribute ("waveform", wf);
        }
        return xml;
    }

    AnalysisResult resultFromXml (const juce::XmlElement& xml)
    {
        AnalysisResult r;
        r.ok = xml.getBoolAttribute ("ok");
        r.error = xml.getStringAttribute ("error").toStdString();
        r.durationSeconds = xml.getDoubleAttribute ("duration");
        r.analysedSeconds = xml.getDoubleAttribute ("analysed");

        if (auto* k = xml.getChildByName ("KEY"))
        {
            r.key.valid = k->getBoolAttribute ("valid");
            r.key.tonic = k->getIntAttribute ("tonic");
            r.key.minor = k->getBoolAttribute ("minor");
            r.key.confidence = k->getDoubleAttribute ("confidence");
            r.key.tuningCents = k->getDoubleAttribute ("tuning");
            r.key.referenceHz = k->getDoubleAttribute ("ref", 440.0);

            juce::StringArray cands;
            cands.addTokens (k->getStringAttribute ("candidates"), ";", {});
            for (auto& c : cands)
            {
                juce::StringArray f;
                f.addTokens (c, ":", {});
                if (f.size() == 4)
                    r.key.candidates.push_back ({ f[0].getIntValue(), f[1].getIntValue() != 0, f[2].getDoubleValue(), f[3].getDoubleValue() });
            }

            juce::StringArray segs;
            segs.addTokens (k->getStringAttribute ("segments"), ";", {});
            for (auto& s : segs)
            {
                juce::StringArray f;
                f.addTokens (s, ":", {});
                if (f.size() == 4)
                    r.key.segments.push_back ({ f[0].getDoubleValue(), f[1].getDoubleValue(), f[2].getIntValue(), f[3].getIntValue() != 0 });
            }

            const auto ch = parseDoubles (k->getStringAttribute ("chroma"));
            for (size_t i = 0; i < 12 && i < ch.size(); ++i)
                r.key.chroma[i] = (float) ch[i];
        }

        if (auto* t = xml.getChildByName ("TEMPO"))
        {
            r.tempo.valid = t->getBoolAttribute ("valid");
            r.tempo.bpm = t->getDoubleAttribute ("bpm");
            r.tempo.confidence = t->getDoubleAttribute ("confidence");
            r.tempo.stable = t->getBoolAttribute ("stable", true);
            r.tempo.minLocalBpm = t->getDoubleAttribute ("min");
            r.tempo.maxLocalBpm = t->getDoubleAttribute ("max");
            r.tempo.alternatives = parseDoubles (t->getStringAttribute ("alternatives"));
            r.tempo.beats = parseDoubles (t->getStringAttribute ("beats"));

            juce::StringArray curve;
            curve.addTokens (t->getStringAttribute ("curve"), ";", {});
            for (auto& c : curve)
            {
                juce::StringArray f;
                f.addTokens (c, ":", {});
                if (f.size() == 2)
                    r.tempo.tempoCurve.push_back ({ f[0].getDoubleValue(), f[1].getDoubleValue() });
            }
        }

        const auto wf = xml.getStringAttribute ("waveform");
        for (int i = 0; i + 1 < wf.length(); i += 2)
            r.waveformPeaks.push_back ((float) wf.substring (i, i + 2).getIntValue() / 99.0f);

        return r;
    }

    juce::String csvField (juce::String s)
    {
        if (s.containsAnyOf (";\"\n\r"))
            return "\"" + s.replace ("\"", "\"\"") + "\"";
        return s;
    }

    juce::String decimalComma (double v, int decimals)
    {
        return juce::String (v, decimals).replaceCharacter ('.', ',');
    }
}

AnalysisEngine::AnalysisEngine() : juce::Thread ("Otkrivanje analiza")
{
    settings.detectKeyChanges = true;
    settings.maxSeconds = 15.0 * 60.0;
    startThread (juce::Thread::Priority::low);
}

AnalysisEngine::~AnalysisEngine()
{
    cancelCurrent = true;
    signalThreadShouldExit();
    workAvailable.signal();
    stopThread (10000);
}

int AnalysisEngine::addPaths (const juce::StringArray& paths)
{
    const auto files = expandToAudioFiles (paths);
    int added = 0;
    {
        const juce::ScopedLock sl (lock);
        for (const auto& f : files)
        {
            const bool exists = std::any_of (tracks.begin(), tracks.end(), [&f] (const TrackEntry& t) { return t.file == f; });
            if (exists)
                continue;
            TrackEntry e;
            e.id = nextId++;
            e.file = f;
            tracks.push_back (std::move (e));
            ++added;
        }
    }
    if (added > 0)
    {
        workAvailable.signal();
        sendChangeMessage();
    }
    return added;
}

void AnalysisEngine::removeTrack (int id)
{
    {
        const juce::ScopedLock sl (lock);
        if (currentId == id)
            cancelCurrent = true;
        tracks.erase (std::remove_if (tracks.begin(), tracks.end(), [id] (const TrackEntry& t) { return t.id == id; }), tracks.end());
    }
    sendChangeMessage();
}

void AnalysisEngine::clear()
{
    {
        const juce::ScopedLock sl (lock);
        if (currentId != 0)
            cancelCurrent = true;
        tracks.clear();
    }
    sendChangeMessage();
}

void AnalysisEngine::reanalyse (int id)
{
    {
        const juce::ScopedLock sl (lock);
        for (auto& t : tracks)
            if (t.id == id)
            {
                if (currentId == id)
                    cancelCurrent = true;
                t.status = TrackEntry::Status::Pending;
                t.progress = 0.0f;
                t.error.clear();
                t.bpmFactor = 1.0;
            }
    }
    workAvailable.signal();
    sendChangeMessage();
}

void AnalysisEngine::reanalyseAll()
{
    {
        const juce::ScopedLock sl (lock);
        if (currentId != 0)
            cancelCurrent = true;
        for (auto& t : tracks)
        {
            t.status = TrackEntry::Status::Pending;
            t.progress = 0.0f;
            t.error.clear();
            t.bpmFactor = 1.0;
        }
    }
    workAvailable.signal();
    sendChangeMessage();
}

void AnalysisEngine::setBpmFactor (int id, double factor)
{
    {
        const juce::ScopedLock sl (lock);
        for (auto& t : tracks)
            if (t.id == id)
                t.bpmFactor = factor;
    }
    sendChangeMessage();
}

std::vector<TrackEntry> AnalysisEngine::snapshot() const
{
    const juce::ScopedLock sl (lock);
    return tracks;
}

bool AnalysisEngine::getTrack (int id, TrackEntry& out) const
{
    const juce::ScopedLock sl (lock);
    for (const auto& t : tracks)
        if (t.id == id)
        {
            out = t;
            return true;
        }
    return false;
}

int AnalysisEngine::numPending() const
{
    const juce::ScopedLock sl (lock);
    return (int) std::count_if (tracks.begin(), tracks.end(), [] (const TrackEntry& t)
    {
        return t.status == TrackEntry::Status::Pending || t.status == TrackEntry::Status::Analysing;
    });
}

bool AnalysisEngine::isBusy() const
{
    return numPending() > 0;
}

AnalysisSettings AnalysisEngine::getSettings() const
{
    const juce::ScopedLock sl (lock);
    return settings;
}

void AnalysisEngine::setSettings (const AnalysisSettings& s)
{
    {
        const juce::ScopedLock sl (lock);
        settings = s;
    }
    sendChangeMessage();
}

void AnalysisEngine::run()
{
    juce::int64 lastNotify = 0;

    while (! threadShouldExit())
    {
        int id = 0;
        juce::File file;
        AnalysisSettings s;
        {
            const juce::ScopedLock sl (lock);
            for (auto& t : tracks)
                if (t.status == TrackEntry::Status::Pending)
                {
                    t.status = TrackEntry::Status::Analysing;
                    t.progress = 0.0f;
                    id = t.id;
                    file = t.file;
                    break;
                }
            s = settings;
            currentId = id;
            cancelCurrent = false;
        }

        if (id == 0)
        {
            workAvailable.wait (500);
            continue;
        }

        sendChangeMessage();

        // analiza se uvijek radi bez presavijanja; raspon BPM-a primjenjuje se kod prikaza
        s.minBpm = 0.0;
        s.maxBpm = 0.0;

        auto setProgress = [this, id, &lastNotify] (float p)
        {
            {
                const juce::ScopedLock sl (lock);
                for (auto& t : tracks)
                    if (t.id == id)
                        t.progress = p;
            }
            const auto now = juce::Time::currentTimeMillis();
            if (now - lastNotify > 120)
            {
                lastNotify = now;
                sendChangeMessage();
            }
        };

        AnalysisResult result;
        auto loaded = loadAudioFileMono (file, s.maxSeconds, &cancelCurrent);
        if (loaded.ok && ! cancelCurrent)
        {
            setProgress (0.08f);
            const float* ch[1] = { loaded.mono.data() };
            result = Analyzer().analyse (ch, 1, loaded.mono.size(), loaded.sampleRate, s,
                                         [&setProgress] (float p) { setProgress (0.08f + 0.92f * p); },
                                         &cancelCurrent);
            result.durationSeconds = loaded.durationSeconds;
        }
        else
        {
            result.ok = false;
            result.error = loaded.error.toStdString();
        }
        loaded.mono.clear();

        {
            const juce::ScopedLock sl (lock);
            const bool cancelled = cancelCurrent.load();
            for (auto& t : tracks)
            {
                if (t.id != id)
                    continue;
                if (cancelled)
                {
                    if (t.status == TrackEntry::Status::Analysing)
                        t.status = TrackEntry::Status::Pending;
                    break;
                }
                t.result = std::move (result);
                t.progress = 1.0f;
                if (t.result.ok)
                {
                    t.status = TrackEntry::Status::Done;
                    t.error.clear();
                }
                else
                {
                    t.status = TrackEntry::Status::Failed;
                    t.error = juce::String::fromUTF8 (t.result.error.c_str());
                }
                break;
            }
            currentId = 0;
            cancelCurrent = false;
        }
        sendChangeMessage();
    }
}

juce::String AnalysisEngine::toCsv() const
{
    const auto snap = snapshot();
    const auto s = getSettings();

    juce::String csv;
    csv << juce::String::fromUTF8 ("\xEF\xBB\xBF"); // BOM za Excel
    csv << "Datoteka;Tonalitet;Kratko;Camelot;Open Key;Pouzdanost tonaliteta (%);BPM;Tempo;Pouzdanost BPM (%);"
           "Stimung (Hz);Modulacije;Trajanje (s);Putanja\r\n";

    for (const auto& t : snap)
    {
        if (t.status != TrackEntry::Status::Done)
        {
            csv << csvField (t.file.getFileName()) << ";;;;;;;;;;;;" << csvField (t.file.getFullPathName()) << "\r\n";
            continue;
        }
        const auto& r = t.result;
        juce::String keyStd, keyShort, cam, ok, keyConf, tuning, mods;
        if (r.key.valid)
        {
            keyStd = juce::String::fromUTF8 (keyNameStandard (r.key.tonic, r.key.minor).c_str());
            keyShort = keyNameShort (r.key.tonic, r.key.minor);
            cam = camelot (r.key.tonic, r.key.minor);
            ok = openKey (r.key.tonic, r.key.minor);
            keyConf = juce::String (juce::roundToInt (r.key.confidence * 100.0));
            tuning = decimalComma (r.key.referenceHz, 1);
            juce::StringArray m;
            for (auto& seg : r.key.segments)
                m.add (juce::String (juce::roundToInt (seg.startSeconds)) + "s " + keyNameShort (seg.tonic, seg.minor));
            mods = m.joinIntoString (" > ");
        }

        juce::String bpm, tempoType, bpmConf;
        if (r.tempo.valid)
        {
            const double b = foldTempoIntoRange (r.tempo.bpm, s.minBpm, s.maxBpm) * t.bpmFactor;
            bpm = decimalComma (b, 2);
            tempoType = r.tempo.stable ? "stalan" : ("promjenjiv " + juce::String (juce::roundToInt (r.tempo.minLocalBpm)) + "-" + juce::String (juce::roundToInt (r.tempo.maxLocalBpm)));
            bpmConf = juce::String (juce::roundToInt (r.tempo.confidence * 100.0));
        }

        csv << csvField (t.file.getFileName()) << ";" << csvField (keyStd) << ";" << keyShort << ";" << cam << ";" << ok << ";"
            << keyConf << ";" << bpm << ";" << tempoType << ";" << bpmConf << ";" << tuning << ";" << csvField (mods) << ";"
            << decimalComma (r.durationSeconds, 1) << ";" << csvField (t.file.getFullPathName()) << "\r\n";
    }
    return csv;
}

std::unique_ptr<juce::XmlElement> AnalysisEngine::saveState() const
{
    auto xml = std::make_unique<juce::XmlElement> ("OTKRIVANJE");
    xml->setAttribute ("version", 1);

    const auto snap = snapshot();
    const auto s = getSettings();
    xml->setAttribute ("bpmMin", s.minBpm);
    xml->setAttribute ("bpmMax", s.maxBpm);

    const bool details = snap.size() <= 100;
    for (const auto& t : snap)
    {
        auto* e = xml->createNewChildElement ("TRACK");
        e->setAttribute ("path", t.file.getFullPathName());
        e->setAttribute ("factor", t.bpmFactor);
        const bool done = t.status == TrackEntry::Status::Done || t.status == TrackEntry::Status::Failed;
        e->setAttribute ("status", done ? (t.status == TrackEntry::Status::Done ? "done" : "failed") : "pending");
        e->setAttribute ("error", t.error);
        if (done)
            e->addChildElement (resultToXml (t.result, details).release());
    }
    return xml;
}

void AnalysisEngine::loadState (const juce::XmlElement& xml)
{
    if (! xml.hasTagName ("OTKRIVANJE"))
        return;

    {
        const juce::ScopedLock sl (lock);
        if (currentId != 0)
            cancelCurrent = true;
        tracks.clear();

        settings.minBpm = xml.getDoubleAttribute ("bpmMin", 0.0);
        settings.maxBpm = xml.getDoubleAttribute ("bpmMax", 0.0);

        for (auto* e : xml.getChildWithTagNameIterator ("TRACK"))
        {
            TrackEntry t;
            t.id = nextId++;
            t.file = juce::File (e->getStringAttribute ("path"));
            t.bpmFactor = e->getDoubleAttribute ("factor", 1.0);
            const auto status = e->getStringAttribute ("status");
            t.error = e->getStringAttribute ("error");
            if (auto* r = e->getChildByName ("RESULT"))
            {
                t.result = resultFromXml (*r);
                t.status = status == "failed" ? TrackEntry::Status::Failed : TrackEntry::Status::Done;
                t.progress = 1.0f;
            }
            else
            {
                t.status = TrackEntry::Status::Pending;
            }
            tracks.push_back (std::move (t));
        }
    }
    workAvailable.signal();
    sendChangeMessage();
}

} // namespace otk
