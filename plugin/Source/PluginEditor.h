#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include "AppSettings.h"
#include "PluginProcessor.h"
#include "Theme.h"

#include <vector>

class OtkrivanjeEditor;

/** Gumb nacrtan slikama iz Blendera (isključeno / uključeno), s opcionalnim tekstom. */
class RenderedButton final : public juce::Button
{
public:
    RenderedButton (const juce::String& name, juce::Image offImage, juce::Image onImage);
    void setLitColour (juce::Colour c) { litColour = c; }
    void setShowsText (bool b)         { showsText = b; repaint(); }

protected:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Image off, on;
    juce::Colour litColour { otk::theme::keyAccent };
    bool showsText = false;
};

/** Podaci koje zaslon prikazuje (kopija, da crtanje ne ovisi o zaključavanju). */
struct DisplayData
{
    bool hasTrack = false;
    otk::TrackEntry entry;
    otk::AnalysisSettings settings;
    int notation = 0;
    double effBpm = 0.0;
    std::vector<double> beats;
    double hostBpm = 0.0;
    int numTracks = 0;
    juce::String status;
};

/** Veliki plavi zaslon: tonalitet i BPM u sredini, ostali podaci okolo, valni oblik, udarci i pozicija reprodukcije. */
class DisplayView final : public juce::Component
{
public:
    explicit DisplayView (OtkrivanjeEditor& owner);

    void setData (DisplayData d);
    const DisplayData& getData() const noexcept { return data; }
    /** Poziva se ~30 puta u sekundi; vraća true ako je potrebno ponovno crtanje. */
    void setPlayback (double positionSeconds, bool isPlaying, bool loaded);
    void setDragOver (bool b) { dragOver = b; repaint(); }
    /** Širina popisa pjesama koji prekriva lijevi dio zaslona (0 = skriven). */
    void setLeftInset (int px);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    juce::Rectangle<int> getScreenArea() const noexcept { return screen; }

private:
    void paintGrid (juce::Graphics&);
    void paintWaveform (juce::Graphics&);
    void paintNoteRow (juce::Graphics&);
    void paintCentre (juce::Graphics&);
    void paintCorners (juce::Graphics&);
    void paintEmpty (juce::Graphics&);
    void seekTo (int x);
    double duration() const;
    float xForTime (double t) const;
    int beatIndexAt (double t) const;

    OtkrivanjeEditor& owner;
    DisplayData data;
    juce::Image background, logo;
    juce::Rectangle<int> screen, noteRow, graph, centre;
    double position = 0.0;
    int leftInset = 0;
    bool playing = false, loaded = false, dragOver = false;
};

/** Traka s vrijednostima i oznakama ispod zaslona (vrijednost gore, naziv dolje). */
class ValueStrip final : public juce::Component
{
public:
    void setData (const DisplayData& d);
    void paint (juce::Graphics&) override;

private:
    struct Cell { juce::String value, label; juce::Colour colour; };
    std::vector<Cell> cells;
};

/** Popis datoteka (tablica), prikazuje se kao ladica preko zaslona. */
class TrackTable final : public juce::Component,
                         private juce::TableListBoxModel
{
public:
    explicit TrackTable (OtkrivanjeEditor& owner);

    void refresh (std::vector<otk::TrackEntry> entries, const otk::AnalysisSettings& settings, int notation);
    int getSelectedId() const;
    void selectId (int id);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    int getNumRows() override;
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell (juce::Graphics&, int row, int column, int w, int h, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void cellClicked (int row, int column, const juce::MouseEvent&) override;
    void cellDoubleClicked (int row, int column, const juce::MouseEvent&) override;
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
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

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
    void seek (double seconds);
    void playSelected();
    void chooseFiles (bool folders);

    otk::AnalysisEngine& engine() noexcept { return processor.getEngine(); }
    otk::PreviewPlayer& player() noexcept  { return processor.getPlayer(); }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshAll();
    void exportCsv();
    juce::String statusText (const std::vector<otk::TrackEntry>& snap) const;
    void stepTrack (int delta);
    void ensurePlayerHasSelection (bool autoPlay);
    void updateTransportButtons();
    void setListVisible (bool visible);
    int titleMinWidth() const;

    OtkrivanjeProcessor& processor;
    otk::theme::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    juce::Image toolbarImage, bottomImage, logoImage;

    // gornja traka
    juce::TextButton prevButton { juce::String::fromUTF8 ("\xe2\x97\x80") }, nextButton { juce::String::fromUTF8 ("\xe2\x96\xb6") };
    juce::ComboBox trackBox;
    juce::TextButton addFilesButton { "+ Datoteke" }, addFolderButton { "+ Mapa" };
    juce::TextButton exportButton { "CSV" }, clearButton { "Ocisti" }, listButton { "Popis" }, settingsButton { "Postavke" };
    juce::ComboBox rangeBox, notationBox;

    // sredina
    DisplayView display;
    TrackTable trackTable;
    ValueStrip values;

    // donja traka
    RenderedButton playButton, stopButton, clickButton;
    juce::Slider volume;
    juce::TextButton halfButton { "/2" }, normalButton { "x1" }, doubleButton { "x2" };
    juce::TextButton copyButton { "Kopiraj" }, reanalyseButton { "Ponovi" };
    juce::Rectangle<int> timeArea, statusArea, volumeIconArea;

    juce::SharedResourcePointer<otk::AppSettings> appSettings;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<int> trackBoxIds;
    int selectedId = 0;
    double lastHostBpm = 0.0;
    bool lastPlaying = false;
    double lastPosition = -1.0;
    juce::String lastStatus;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OtkrivanjeEditor)
};
