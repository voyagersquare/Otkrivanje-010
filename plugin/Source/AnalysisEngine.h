#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include "otk/Analysis.h"

#include <atomic>
#include <memory>
#include <vector>

namespace otk
{

struct TrackEntry
{
    enum class Status { Pending, Analysing, Done, Failed };

    int id = 0;
    juce::File file;
    Status status = Status::Pending;
    float progress = 0.0f;
    juce::String error;
    AnalysisResult result;
    double bpmFactor = 1.0;   // korisnikov odabir alternative (0.5 / 1 / 2)

    double displayBpm() const { return result.tempo.valid ? result.tempo.bpm * bpmFactor : 0.0; }
};

/** Red čekanja za analizu datoteka u pozadinskoj dretvi. Dijeli se između procesora i editora. */
class AnalysisEngine : public juce::ChangeBroadcaster,
                       private juce::Thread
{
public:
    AnalysisEngine();
    ~AnalysisEngine() override;

    /** Dodaje datoteke ili mape (rekurzivno). Vraća broj dodanih datoteka. */
    int addPaths (const juce::StringArray& paths);

    void removeTrack (int id);
    void clear();
    void reanalyse (int id);
    void reanalyseAll();
    void setBpmFactor (int id, double factor);

    std::vector<TrackEntry> snapshot() const;
    bool getTrack (int id, TrackEntry& out) const;
    int numPending() const;
    bool isBusy() const;

    AnalysisSettings getSettings() const;
    void setSettings (const AnalysisSettings& s);

    /** CSV izvoz (UTF-8, odvojeno točka-zarezom radi Excela s hrvatskim postavkama). */
    juce::String toCsv() const;

    std::unique_ptr<juce::XmlElement> saveState() const;
    void loadState (const juce::XmlElement& xml);

private:
    void run() override;

    mutable juce::CriticalSection lock;
    std::vector<TrackEntry> tracks;
    AnalysisSettings settings;
    int nextId = 1;
    std::atomic<bool> cancelCurrent { false };
    int currentId = 0;
    juce::WaitableEvent workAvailable;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalysisEngine)
};

} // namespace otk
