#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"
#include "Theme.h"

#include <vector>

class OtkrivanjeEditor;

/** Valni oblik s beat gridom, segmentima tonaliteta i krivuljom tempa. */
class WaveformView final : public juce::Component
{
public:
    void setData (const otk::TrackEntry* track, std::vector<double> beats, double effectiveBpm, int notation);
    void paint (juce::Graphics&) override;

private:
    bool hasTrack = false;
    otk::TrackEntry entry;
    std::vector<double> beats;
    double bpm = 0.0;
    int notation = 0;
};

/** Desni panel s detaljima odabrane datoteke. */
class DetailView final : public juce::Component
{
public:
    explicit DetailView (OtkrivanjeEditor& owner);

    void setTrack (const otk::TrackEntry* track, const otk::AnalysisSettings& settings, int notation, double hostBpm);
    void setHostBpm (double bpm);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void paintKeyCard (juce::Graphics&, juce::Rectangle<int>);
    void paintTempoCard (juce::Graphics&, juce::Rectangle<int>);
    void paintChroma (juce::Graphics&, juce::Rectangle<int>);
    static void paintConfidence (juce::Graphics&, juce::Rectangle<int>, double value, juce::Colour);

    OtkrivanjeEditor& owner;
    bool hasTrack = false;
    otk::TrackEntry entry;
    otk::AnalysisSettings settings;
    int notation = 0;
    double hostBpm = 0.0;
    double effBpm = 0.0;

    juce::Rectangle<int> keyCard, tempoCard, waveArea, chromaArea, infoArea;
    juce::TextButton halfButton { "/2" }, normalButton { "x1" }, doubleButton { "x2" };
    juce::TextButton copyButton { "Kopiraj" }, reanalyseButton { "Ponovno analiziraj" };
    WaveformView waveform;
};

/** Popis datoteka (tablica). */
class TrackTable final : public juce::Component,
                         private juce::TableListBoxModel
{
public:
    explicit TrackTable (OtkrivanjeEditor& owner);

    void refresh (std::vector<otk::TrackEntry> entries, const otk::AnalysisSettings& settings, int notation);
    int getSelectedId() const;
    void selectId (int id);
    void resized() override;

private:
    int getNumRows() override;
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell (juce::Graphics&, int row, int column, int w, int h, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void cellClicked (int row, int column, const juce::MouseEvent&) override;
    void deleteKeyPressed (int lastRowSelected) override;
    void returnKeyPressed (int lastRowSelected) override;
    void sortOrderChanged (int columnId, bool forwards) override;

    void applySort();

    OtkrivanjeEditor& owner;
    juce::TableListBox table;
    std::vector<otk::TrackEntry> rows;
    otk::AnalysisSettings settings;
    int notation = 0;
    int sortColumn = 0;
    bool sortForwards = true;
    bool updatingSelection = false;
};

class OtkrivanjeEditor final : public juce::AudioProcessorEditor,
                               public juce::FileDragAndDropTarget,
                               private juce::ChangeListener,
                               private juce::Timer
{
public:
    explicit OtkrivanjeEditor (OtkrivanjeProcessor&);
    ~OtkrivanjeEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

    // pozivi iz podkomponenti
    void selectionChanged (int id);
    void showTrackMenu (int id);
    void removeTrack (int id);
    void reanalyse (int id);
    void setBpmFactor (double factor);
    void copySelected();

    otk::AnalysisEngine& engine() noexcept { return processor.getEngine(); }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshAll();
    void chooseFiles (bool folders);
    void exportCsv();
    void updateStatus();

    OtkrivanjeProcessor& processor;
    otk::theme::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    juce::TextButton addFilesButton { "+ Datoteke" }, addFolderButton { "+ Mapa" };
    juce::TextButton exportButton { "Izvezi CSV" }, clearButton { "Ocisti" };
    juce::ComboBox rangeBox, notationBox;
    juce::Label rangeLabel, notationLabel, statusLabel;

    TrackTable trackTable;
    DetailView detail;

    std::unique_ptr<juce::FileChooser> chooser;
    int selectedId = 0;
    bool dragOver = false;
    double lastHostBpm = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OtkrivanjeEditor)
};
