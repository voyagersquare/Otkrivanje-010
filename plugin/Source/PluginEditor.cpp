#include "PluginEditor.h"
#include "AudioLoader.h"
#include "DisplayHelpers.h"

using namespace otk;

namespace
{
    const double kRanges[][2] = { { 0, 0 }, { 50, 100 }, { 60, 120 }, { 70, 140 }, { 75, 150 }, { 80, 160 }, { 85, 170 }, { 90, 180 }, { 100, 200 } };
    constexpr int kNumRanges = (int) (sizeof (kRanges) / sizeof (kRanges[0]));

    juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }

    juce::String statusText (const TrackEntry& t)
    {
        switch (t.status)
        {
            case TrackEntry::Status::Pending:   return utf8 ("čeka");
            case TrackEntry::Status::Analysing: return juce::String (juce::roundToInt (t.progress * 100.0f)) + " %";
            case TrackEntry::Status::Failed:    return utf8 ("greška");
            case TrackEntry::Status::Done:      break;
        }
        return {};
    }
}

//==============================================================================
// WaveformView

void WaveformView::setData (const TrackEntry* track, std::vector<double> newBeats, double effectiveBpm, int newNotation)
{
    hasTrack = track != nullptr;
    if (hasTrack)
        entry = *track;
    beats = std::move (newBeats);
    bpm = effectiveBpm;
    notation = newNotation;
    repaint();
}

void WaveformView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (theme::panelRaised);
    g.fillRoundedRectangle (bounds, 6.0f);

    if (! hasTrack || entry.result.waveformPeaks.empty())
        return;

    const auto& r = entry.result;
    const double duration = std::max (0.1, r.analysedSeconds > 0.0 ? r.analysedSeconds : r.durationSeconds);
    auto area = bounds.reduced (6.0f, 6.0f);
    const float segH = r.key.segments.empty() ? 0.0f : 16.0f;
    auto segArea = area.removeFromBottom (segH);
    if (segH > 0.0f)
        area.removeFromBottom (3.0f);

    const auto xFor = [&] (double t) { return area.getX() + (float) (t / duration) * area.getWidth(); };

    // udarci
    if (! beats.empty())
    {
        const double pxPerBeat = area.getWidth() / (duration / std::max (1e-6, 60.0 / std::max (1.0, bpm)));
        const int step = pxPerBeat < 3.0 ? (pxPerBeat < 0.75 ? 16 : 4) : 1;
        for (size_t i = 0; i < beats.size(); i += (size_t) step)
        {
            const float x = xFor (beats[i]);
            const bool strong = (i % (size_t) (4 * step)) == 0;
            g.setColour (theme::bpmAccent.withAlpha (strong ? 0.35f : 0.14f));
            g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        }
    }

    // valni oblik
    const auto& wf = r.waveformPeaks;
    const float mid = area.getCentreY();
    const float halfH = area.getHeight() * 0.46f;
    juce::Path p;
    const int n = (int) wf.size();
    const int w = std::max (1, (int) area.getWidth());
    for (int x = 0; x < w; ++x)
    {
        const int a = n * x / w, b = std::max (a + 1, n * (x + 1) / w);
        float v = 0.0f;
        for (int i = a; i < b && i < n; ++i)
            v = std::max (v, wf[(size_t) i]);
        const float px = area.getX() + (float) x;
        p.addRectangle (px, mid - v * halfH, 1.0f, std::max (1.0f, 2.0f * v * halfH));
    }
    g.setColour (theme::text.withAlpha (0.55f));
    g.fillPath (p);

    // krivulja tempa (samo za promjenjiv tempo)
    if (! r.tempo.stable && r.tempo.tempoCurve.size() > 2)
    {
        double lo = 1e9, hi = 0.0;
        for (auto& c : r.tempo.tempoCurve)
        {
            lo = std::min (lo, c[1]);
            hi = std::max (hi, c[1]);
        }
        const double span = std::max (1.0, hi - lo);
        juce::Path curve;
        bool first = true;
        const double scale = (r.tempo.bpm > 0.0) ? bpm / r.tempo.bpm : 1.0;
        for (auto& c : r.tempo.tempoCurve)
        {
            const float x = xFor (c[0]);
            const float y = area.getBottom() - 4.0f - (float) ((c[1] - lo) / span) * (area.getHeight() - 8.0f);
            if (first)
                curve.startNewSubPath (x, y);
            else
                curve.lineTo (x, y);
            first = false;
        }
        g.setColour (theme::bpmAccent);
        g.strokePath (curve, juce::PathStrokeType (1.6f));
        g.setFont (theme::font (11.0f));
        g.drawText (juce::String (hi * scale, 1) + " BPM", area.removeFromTop (14.0f).toNearestInt(), juce::Justification::topRight);
        g.drawText (juce::String (lo * scale, 1) + " BPM", area.removeFromBottom (14.0f).toNearestInt(), juce::Justification::bottomRight);
    }

    // segmenti tonaliteta
    if (segH > 0.0f)
    {
        for (const auto& s : r.key.segments)
        {
            const float x0 = segArea.getX() + (float) (s.startSeconds / duration) * segArea.getWidth();
            const float x1 = segArea.getX() + (float) (std::min (s.endSeconds, duration) / duration) * segArea.getWidth();
            const auto col = theme::camelotColour (camelotNumber (s.tonic, s.minor), s.minor);
            juce::Rectangle<float> rr (x0, segArea.getY(), std::max (1.0f, x1 - x0 - 1.0f), segArea.getHeight());
            g.setColour (col.withAlpha (0.8f));
            g.fillRoundedRectangle (rr, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.setFont (theme::font (11.0f, true));
            g.drawText (display::keyText (s.tonic, s.minor, notation), rr.toNearestInt(), juce::Justification::centred, true);
        }
    }
}

//==============================================================================
// DetailView

DetailView::DetailView (OtkrivanjeEditor& o) : owner (o)
{
    for (auto* b : { &halfButton, &normalButton, &doubleButton })
    {
        addAndMakeVisible (b);
        b->setClickingTogglesState (false);
    }
    halfButton.setTooltip (utf8 ("Prikaži upola sporiji tempo"));
    normalButton.setTooltip (utf8 ("Prikaži detektirani tempo"));
    doubleButton.setTooltip (utf8 ("Prikaži dvostruko brži tempo"));
    halfButton.onClick = [this] { owner.setBpmFactor (0.5); };
    normalButton.onClick = [this] { owner.setBpmFactor (1.0); };
    doubleButton.onClick = [this] { owner.setBpmFactor (2.0); };

    addAndMakeVisible (copyButton);
    copyButton.setTooltip (utf8 ("Kopiraj tonalitet i BPM u međuspremnik"));
    copyButton.onClick = [this] { owner.copySelected(); };

    addAndMakeVisible (reanalyseButton);
    reanalyseButton.onClick = [this] { if (hasTrack) owner.reanalyse (entry.id); };

    addAndMakeVisible (waveform);
}

void DetailView::setTrack (const TrackEntry* track, const AnalysisSettings& s, int n, double host)
{
    hasTrack = track != nullptr;
    settings = s;
    notation = n;
    hostBpm = host;
    if (hasTrack)
    {
        entry = *track;
        effBpm = display::effectiveBpm (entry, settings);
        waveform.setData (&entry, display::displayBeats (entry, effBpm), effBpm, notation);
    }
    else
    {
        effBpm = 0.0;
        waveform.setData (nullptr, {}, 0.0, notation);
    }

    const bool done = hasTrack && entry.status == TrackEntry::Status::Done;
    const bool tempoOk = done && entry.result.tempo.valid;
    for (auto* b : { &halfButton, &normalButton, &doubleButton })
        b->setVisible (tempoOk);
    halfButton.setToggleState (tempoOk && entry.bpmFactor < 0.75, juce::dontSendNotification);
    normalButton.setToggleState (tempoOk && entry.bpmFactor >= 0.75 && entry.bpmFactor <= 1.5, juce::dontSendNotification);
    doubleButton.setToggleState (tempoOk && entry.bpmFactor > 1.5, juce::dontSendNotification);
    if (tempoOk)
    {
        const double base = effBpm / entry.bpmFactor;
        halfButton.setButtonText ("/2  " + display::formatBpm (base * 0.5));
        normalButton.setButtonText (display::formatBpm (base));
        doubleButton.setButtonText ("x2  " + display::formatBpm (base * 2.0));
    }
    copyButton.setVisible (done);
    reanalyseButton.setVisible (hasTrack && (entry.status == TrackEntry::Status::Done || entry.status == TrackEntry::Status::Failed));
    waveform.setVisible (hasTrack);
    resized();
    repaint();
}

void DetailView::setHostBpm (double bpm)
{
    if (std::abs (bpm - hostBpm) > 1e-6)
    {
        hostBpm = bpm;
        repaint (tempoCard);
    }
}

void DetailView::resized()
{
    auto r = getLocalBounds().reduced (14);
    infoArea = r.removeFromTop (46);
    r.removeFromTop (8);

    auto cards = r.removeFromTop (196);
    keyCard = cards.removeFromLeft ((cards.getWidth() - 10) / 2);
    cards.removeFromLeft (10);
    tempoCard = cards;

    // gumbi alternativnog tempa na dnu kartice tempa
    auto altRow = tempoCard.reduced (14).removeFromBottom (26);
    const int bw = (altRow.getWidth() - 12) / 3;
    halfButton.setBounds (altRow.removeFromLeft (bw));
    altRow.removeFromLeft (6);
    normalButton.setBounds (altRow.removeFromLeft (bw));
    altRow.removeFromLeft (6);
    doubleButton.setBounds (altRow);

    r.removeFromTop (10);
    auto bottomRow = r.removeFromBottom (30);
    reanalyseButton.setBounds (bottomRow.removeFromRight (150));
    bottomRow.removeFromRight (8);
    copyButton.setBounds (bottomRow.removeFromRight (100));
    r.removeFromBottom (8);

    chromaArea = r.removeFromBottom (std::min (96, std::max (60, r.getHeight() / 3)));
    r.removeFromBottom (8);
    waveArea = r;
    waveform.setBounds (waveArea);
}

void DetailView::paintConfidence (juce::Graphics& g, juce::Rectangle<int> r, double value, juce::Colour c)
{
    const auto rf = r.toFloat();
    g.setColour (theme::outline);
    g.fillRoundedRectangle (rf, rf.getHeight() * 0.5f);
    g.setColour (c);
    g.fillRoundedRectangle (rf.withWidth (rf.getWidth() * (float) juce::jlimit (0.0, 1.0, value)), rf.getHeight() * 0.5f);
}

void DetailView::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    if (! hasTrack)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (15.0f));
        g.drawFittedText (utf8 ("Odaberi datoteku s popisa za prikaz detalja."), getLocalBounds(), juce::Justification::centred, 2);
        return;
    }

    // naslov
    {
        auto r = infoArea;
        g.setColour (theme::text);
        g.setFont (theme::font (18.0f, true));
        g.drawText (entry.file.getFileName(), r.removeFromTop (24), juce::Justification::centredLeft, true);
        g.setColour (theme::textDim);
        g.setFont (theme::font (12.5f));
        juce::String sub;
        if (entry.status == TrackEntry::Status::Done)
        {
            sub << "Trajanje " << display::formatTime (entry.result.durationSeconds);
            if (entry.result.analysedSeconds + 0.5 < entry.result.durationSeconds)
                sub << utf8 (" (analizirano prvih ") << display::formatTime (entry.result.analysedSeconds) << ")";
            sub << "   |   ";
        }
        sub << entry.file.getParentDirectory().getFullPathName();
        g.drawText (sub, r, juce::Justification::centredLeft, true);
    }

    if (entry.status != TrackEntry::Status::Done)
    {
        auto r = keyCard.getUnion (tempoCard);
        g.setColour (theme::panel);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setFont (theme::font (16.0f));
        if (entry.status == TrackEntry::Status::Failed)
        {
            g.setColour (theme::danger);
            g.drawFittedText (utf8 ("Analiza nije uspjela: ") + entry.error, r.reduced (20), juce::Justification::centred, 3);
        }
        else
        {
            g.setColour (theme::textDim);
            const bool running = entry.status == TrackEntry::Status::Analysing;
            g.drawText (running ? utf8 ("Analiziram...") : utf8 ("Čeka na analizu..."), r.reduced (20).removeFromTop (r.getHeight() / 2), juce::Justification::centredBottom);
            if (running)
                paintConfidence (g, r.reduced (60, 0).withHeight (8).withCentre (r.getCentre().translated (0, 16)), entry.progress, theme::keyAccent);
        }
        return;
    }

    paintKeyCard (g, keyCard);
    paintTempoCard (g, tempoCard);
    paintChroma (g, chromaArea);
}

void DetailView::paintKeyCard (juce::Graphics& g, juce::Rectangle<int> card)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (card.toFloat(), 8.0f);
    auto r = card.reduced (14);
    const auto& k = entry.result.key;

    g.setColour (theme::textDim);
    g.setFont (theme::font (12.0f, true));
    g.drawText ("TONALITET", r.removeFromTop (16), juce::Justification::centredLeft);

    if (! k.valid)
    {
        g.setColour (theme::textDim);
        g.setFont (theme::font (15.0f));
        g.drawFittedText (utf8 ("Tonalitet nije prepoznat (netonalan zapis)."), r, juce::Justification::centred, 2);
        return;
    }

    const auto col = theme::camelotColour (camelotNumber (k.tonic, k.minor), k.minor);
    g.setColour (col);
    g.setFont (theme::font (38.0f, true));
    g.drawText (display::keyText (k.tonic, k.minor, notation), r.removeFromTop (46), juce::Justification::centredLeft);

    g.setColour (theme::text);
    g.setFont (theme::font (14.0f));
    juce::String line;
    line << display::keyText (k.tonic, k.minor, notation == 0 ? 1 : 0) << "   |   Camelot " << camelot (k.tonic, k.minor)
         << "   |   Open Key " << openKey (k.tonic, k.minor);
    g.drawText (line, r.removeFromTop (20), juce::Justification::centredLeft, true);

    r.removeFromTop (8);
    auto confRow = r.removeFromTop (14);
    g.setColour (theme::textDim);
    g.setFont (theme::font (12.0f));
    g.drawText ("Pouzdanost " + juce::String (juce::roundToInt (k.confidence * 100.0)) + " %", confRow.removeFromLeft (110), juce::Justification::centredLeft);
    paintConfidence (g, confRow.reduced (0, 3), k.confidence, theme::keyAccent);

    r.removeFromTop (8);
    juce::StringArray alts;
    for (size_t i = 1; i < k.candidates.size() && alts.size() < 3; ++i)
    {
        const double pr = k.candidates[i].probability * 100.0;
        alts.add (display::keyText (k.candidates[i].tonic, k.candidates[i].minor, notation) + " "
                  + (pr < 1.0 ? juce::String ("<1") : juce::String (juce::roundToInt (pr))) + " %");
    }
    g.setColour (theme::textDim);
    g.drawText ("Alternative: " + alts.joinIntoString ("  |  "), r.removeFromTop (18), juce::Justification::centredLeft, true);

    juce::String tuning;
    tuning << utf8 ("Štimung: A = ") << juce::String (k.referenceHz, 1) << " Hz (" << (k.tuningCents >= 0 ? "+" : "")
           << juce::String (juce::roundToInt (k.tuningCents)) << " c)";
    g.drawText (tuning, r.removeFromTop (18), juce::Justification::centredLeft, true);

    if (! k.segments.empty())
    {
        juce::StringArray mods;
        for (const auto& s : k.segments)
            mods.add (display::formatTime (s.startSeconds) + " " + display::keyText (s.tonic, s.minor, notation));
        g.setColour (theme::keyAccent);
        g.drawText ("Modulacije: " + mods.joinIntoString (" > "), r.removeFromTop (18), juce::Justification::centredLeft, true);
    }
}

void DetailView::paintTempoCard (juce::Graphics& g, juce::Rectangle<int> card)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (card.toFloat(), 8.0f);
    auto r = card.reduced (14);
    r.removeFromBottom (32); // gumbi
    const auto& t = entry.result.tempo;

    g.setColour (theme::textDim);
    g.setFont (theme::font (12.0f, true));
    g.drawText ("TEMPO", r.removeFromTop (16), juce::Justification::centredLeft);

    if (! t.valid)
    {
        g.setFont (theme::font (15.0f));
        g.drawFittedText (utf8 ("Tempo nije prepoznat (nema izraženog ritma)."), r, juce::Justification::centred, 2);
        return;
    }

    auto big = r.removeFromTop (46);
    g.setColour (theme::bpmAccent);
    g.setFont (theme::font (38.0f, true));
    const auto bpmText = display::formatBpm (effBpm);
    g.drawText (bpmText, big, juce::Justification::centredLeft);
    const int textW = juce::GlyphArrangement::getStringWidthInt (theme::font (38.0f, true), bpmText);
    g.setFont (theme::font (16.0f));
    g.drawText ("BPM", big.withTrimmedLeft (textW + 8).withTrimmedBottom (6), juce::Justification::bottomLeft);

    g.setColour (theme::text);
    g.setFont (theme::font (14.0f));
    const double scale = t.bpm > 0.0 ? effBpm / t.bpm : 1.0;
    juce::String kind = t.stable ? utf8 ("Stalan tempo")
                                 : utf8 ("Promjenjiv tempo: ") + juce::String (t.minLocalBpm * scale, 1) + " - " + juce::String (t.maxLocalBpm * scale, 1) + " BPM";
    g.drawText (kind, r.removeFromTop (20), juce::Justification::centredLeft, true);

    r.removeFromTop (8);
    auto confRow = r.removeFromTop (14);
    g.setColour (theme::textDim);
    g.setFont (theme::font (12.0f));
    g.drawText ("Pouzdanost " + juce::String (juce::roundToInt (t.confidence * 100.0)) + " %", confRow.removeFromLeft (110), juce::Justification::centredLeft);
    paintConfidence (g, confRow.reduced (0, 3), t.confidence, theme::bpmAccent);

    r.removeFromTop (8);
    g.setColour (theme::textDim);
    if (hostBpm > 0.0)
    {
        juce::String hostLine = "Tempo projekta: " + display::formatBpm (hostBpm) + " BPM";
        if (std::abs (hostBpm - effBpm) > 0.005)
            hostLine << "  (razlika " << (effBpm - hostBpm >= 0 ? "+" : "") << juce::String (effBpm - hostBpm, 2) << ")";
        g.drawText (hostLine, r.removeFromTop (18), juce::Justification::centredLeft, true);
    }
    g.drawText ("Udaraca: " + juce::String ((int) t.beats.size()) + utf8 ("   |   Odaberi metričku razinu:"), r.removeFromTop (18), juce::Justification::centredLeft, true);
}

void DetailView::paintChroma (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (area.toFloat(), 6.0f);
    const auto& k = entry.result.key;
    if (! k.valid)
        return;

    auto r = area.reduced (10, 6);
    auto labelRow = r.removeFromBottom (14);
    g.setColour (theme::textDim);
    g.setFont (theme::font (11.0f, true));
    g.drawText ("KROMAGRAM", r.removeFromTop (12), juce::Justification::centredLeft);

    // ljestvica detektiranog tonaliteta
    const int majorSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
    const int minorSteps[7] = { 0, 2, 3, 5, 7, 8, 10 };
    bool inScale[12] = {};
    for (int i = 0; i < 7; ++i)
        inScale[(k.tonic + (k.minor ? minorSteps[i] : majorSteps[i])) % 12] = true;

    const float bw = (float) r.getWidth() / 12.0f;
    for (int pc = 0; pc < 12; ++pc)
    {
        const float v = k.chroma[(size_t) pc];
        const float x = (float) r.getX() + pc * bw;
        const float h = v * (float) r.getHeight();
        auto bar = juce::Rectangle<float> (x + 3.0f, (float) r.getBottom() - h, bw - 6.0f, h);
        g.setColour (pc == k.tonic ? theme::keyAccent : (inScale[pc] ? theme::keyAccent.withAlpha (0.5f) : theme::outline.brighter (0.2f)));
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (inScale[pc] ? theme::text : theme::textDim);
        g.drawText (tonicName (pc, k.minor), juce::Rectangle<float> (x, (float) labelRow.getY(), bw, (float) labelRow.getHeight()).toNearestInt(), juce::Justification::centred);
    }
}

//==============================================================================
// TrackTable

namespace
{
    enum Columns { colIndex = 1, colName, colKey, colCamelot, colBpm };
}

TrackTable::TrackTable (OtkrivanjeEditor& o) : owner (o)
{
    addAndMakeVisible (table);
    table.setModel (this);
    table.setRowHeight (26);
    table.setMultipleSelectionEnabled (false);
    table.setColour (juce::ListBox::backgroundColourId, theme::panel);

    auto& h = table.getHeader();
    h.addColumn ("#", colIndex, 34, 30, 50, juce::TableHeaderComponent::notResizable | juce::TableHeaderComponent::sortable);
    h.addColumn ("Datoteka", colName, 240, 100, 2000, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("Tonalitet", colKey, 78, 60, 140, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("Camelot", colCamelot, 62, 50, 90, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("BPM", colBpm, 68, 50, 100, juce::TableHeaderComponent::defaultFlags);
    h.setStretchToFitActive (true);
    h.setPopupMenuActive (false);
}

void TrackTable::resized()
{
    table.setBounds (getLocalBounds());
}

void TrackTable::refresh (std::vector<TrackEntry> entries, const AnalysisSettings& s, int n)
{
    const int selected = getSelectedId();
    rows = std::move (entries);
    settings = s;
    notation = n;
    applySort();
    table.updateContent();
    selectId (selected);
    table.repaint();
}

void TrackTable::applySort()
{
    if (sortColumn == 0 || sortColumn == colIndex)
    {
        if (! sortForwards)
            std::reverse (rows.begin(), rows.end());
        return;
    }

    auto keyOf = [] (const TrackEntry& t) -> int
    {
        if (t.status != TrackEntry::Status::Done || ! t.result.key.valid)
            return 1000;
        return camelotNumber (t.result.key.tonic, t.result.key.minor) * 2 + (t.result.key.minor ? 0 : 1);
    };

    std::stable_sort (rows.begin(), rows.end(), [this, &keyOf] (const TrackEntry& a, const TrackEntry& b)
    {
        bool less = false;
        switch (sortColumn)
        {
            case colName:    less = a.file.getFileName().compareNatural (b.file.getFileName()) < 0; break;
            case colKey:
            case colCamelot: less = keyOf (a) < keyOf (b); break;
            case colBpm:     less = display::effectiveBpm (a, settings) < display::effectiveBpm (b, settings); break;
            default: break;
        }
        return less;
    });
    if (! sortForwards)
        std::reverse (rows.begin(), rows.end());
}

void TrackTable::sortOrderChanged (int columnId, bool forwards)
{
    sortColumn = columnId;
    sortForwards = forwards;
    const int selected = getSelectedId();
    std::stable_sort (rows.begin(), rows.end(), [] (const TrackEntry& a, const TrackEntry& b) { return a.id < b.id; });
    applySort();
    table.updateContent();
    selectId (selected);
    table.repaint();
}

int TrackTable::getSelectedId() const
{
    const int row = table.getSelectedRow();
    return (row >= 0 && row < (int) rows.size()) ? rows[(size_t) row].id : 0;
}

void TrackTable::selectId (int id)
{
    updatingSelection = true;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].id == id)
        {
            table.selectRow ((int) i, true, true);
            updatingSelection = false;
            return;
        }
    if (id == 0 || rows.empty())
        table.deselectAllRows();
    updatingSelection = false;
}

int TrackTable::getNumRows()
{
    return (int) rows.size();
}

void TrackTable::paintRowBackground (juce::Graphics& g, int row, int, int, bool selected)
{
    if (selected)
        g.fillAll (theme::selection);
    else if (row % 2 == 1)
        g.fillAll (theme::panel.brighter (0.03f));
}

void TrackTable::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (row < 0 || row >= (int) rows.size())
        return;
    const auto& t = rows[(size_t) row];
    const bool done = t.status == TrackEntry::Status::Done;
    juce::Rectangle<int> r (4, 0, w - 8, h);

    g.setFont (theme::font (13.5f));
    switch (column)
    {
        case colIndex:
            g.setColour (theme::textDim);
            g.drawText (juce::String (row + 1), r, juce::Justification::centredLeft);
            break;

        case colName:
            g.setColour (t.status == TrackEntry::Status::Failed ? theme::danger : theme::text);
            g.drawText (t.file.getFileNameWithoutExtension(), r, juce::Justification::centredLeft, true);
            break;

        case colKey:
            if (done && t.result.key.valid)
            {
                g.setColour (theme::camelotColour (camelotNumber (t.result.key.tonic, t.result.key.minor), t.result.key.minor));
                g.setFont (theme::font (13.5f, true));
                g.drawText (display::keyText (t.result.key.tonic, t.result.key.minor, notation), r, juce::Justification::centredLeft, true);
            }
            else if (t.status == TrackEntry::Status::Analysing)
            {
                auto bar = r.reduced (0, h / 2 - 3).toFloat();
                g.setColour (theme::outline);
                g.fillRoundedRectangle (bar, 3.0f);
                g.setColour (theme::keyAccent);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * t.progress), 3.0f);
            }
            else
            {
                g.setColour (theme::textDim);
                g.drawText (done ? "-" : statusText (t), r, juce::Justification::centredLeft);
            }
            break;

        case colCamelot:
            if (done && t.result.key.valid)
            {
                g.setColour (theme::text);
                g.drawText (camelot (t.result.key.tonic, t.result.key.minor), r, juce::Justification::centredLeft);
            }
            break;

        case colBpm:
            if (done && t.result.tempo.valid)
            {
                g.setColour (theme::bpmAccent);
                g.setFont (theme::font (13.5f, true));
                g.drawText (display::formatBpm (display::effectiveBpm (t, settings)), r, juce::Justification::centredRight);
            }
            else if (t.status == TrackEntry::Status::Analysing)
            {
                g.setColour (theme::textDim);
                g.drawText (statusText (t), r, juce::Justification::centredRight);
            }
            break;

        default:
            break;
    }
}

void TrackTable::selectedRowsChanged (int)
{
    if (! updatingSelection)
        owner.selectionChanged (getSelectedId());
}

void TrackTable::cellClicked (int row, int, const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && row >= 0 && row < (int) rows.size())
    {
        table.selectRow (row);
        owner.showTrackMenu (rows[(size_t) row].id);
    }
}

void TrackTable::deleteKeyPressed (int)
{
    if (const int id = getSelectedId())
        owner.removeTrack (id);
}

void TrackTable::returnKeyPressed (int)
{
    owner.copySelected();
}

//==============================================================================
// Editor

OtkrivanjeEditor::OtkrivanjeEditor (OtkrivanjeProcessor& p)
    : AudioProcessorEditor (&p), processor (p), trackTable (*this), detail (*this)
{
    setLookAndFeel (&lnf);

    for (auto* b : { &addFilesButton, &addFolderButton, &exportButton, &clearButton })
        addAndMakeVisible (b);

    clearButton.setButtonText (utf8 ("Očisti"));
    addFilesButton.setTooltip ("Dodaj audio datoteke (WAV, AIFF, FLAC, MP3, OGG, M4A...)");
    addFolderButton.setTooltip ("Dodaj sve audio datoteke iz mape (i podmapa)");
    exportButton.setTooltip ("Spremi rezultate u CSV tablicu (Excel)");
    clearButton.setTooltip ("Ukloni sve datoteke s popisa");

    addFilesButton.onClick = [this] { chooseFiles (false); };
    addFolderButton.onClick = [this] { chooseFiles (true); };
    exportButton.onClick = [this] { exportCsv(); };
    clearButton.onClick = [this]
    {
        engine().clear();
        selectedId = 0;
    };

    rangeLabel.setText ("Raspon BPM", juce::dontSendNotification);
    rangeLabel.setColour (juce::Label::textColourId, theme::textDim);
    addAndMakeVisible (rangeLabel);
    rangeBox.addItem ("Automatski", 1);
    for (int i = 1; i < kNumRanges; ++i)
        rangeBox.addItem (juce::String ((int) kRanges[i][0]) + " - " + juce::String ((int) kRanges[i][1]), i + 1);
    rangeBox.setTooltip (utf8 ("Ako je detektirani tempo upola ili dvostruko od očekivanog, odaberi raspon u kojem se nalazi tvoja glazba."));
    {
        const auto s = engine().getSettings();
        int sel = 1;
        for (int i = 1; i < kNumRanges; ++i)
            if (std::abs (s.minBpm - kRanges[i][0]) < 0.5 && std::abs (s.maxBpm - kRanges[i][1]) < 0.5)
                sel = i + 1;
        rangeBox.setSelectedId (sel, juce::dontSendNotification);
    }
    rangeBox.onChange = [this]
    {
        const int i = juce::jlimit (0, kNumRanges - 1, rangeBox.getSelectedId() - 1);
        auto s = engine().getSettings();
        s.minBpm = kRanges[i][0];
        s.maxBpm = kRanges[i][1];
        engine().setSettings (s);
    };
    addAndMakeVisible (rangeBox);

    notationLabel.setText ("Notacija", juce::dontSendNotification);
    notationLabel.setColour (juce::Label::textColourId, theme::textDim);
    addAndMakeVisible (notationLabel);
    notationBox.addItem (utf8 ("Klasična (A mol)"), 1);
    notationBox.addItem ("Kratka (Am)", 2);
    notationBox.addItem ("Camelot (8A)", 3);
    notationBox.addItem ("Open Key (1m)", 4);
    notationBox.setSelectedId (processor.notation + 1, juce::dontSendNotification);
    notationBox.onChange = [this]
    {
        processor.notation = notationBox.getSelectedId() - 1;
        refreshAll();
    };
    addAndMakeVisible (notationBox);

    statusLabel.setColour (juce::Label::textColourId, theme::textDim);
    statusLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (statusLabel);

    addAndMakeVisible (trackTable);
    addAndMakeVisible (detail);

    engine().addChangeListener (this);

    setResizable (true, true);
    setResizeLimits (820, 540, 2400, 1600);
    setSize (juce::jlimit (820, 2400, processor.editorWidth), juce::jlimit (540, 1600, processor.editorHeight));

    refreshAll();
    startTimerHz (4);
}

OtkrivanjeEditor::~OtkrivanjeEditor()
{
    engine().removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void OtkrivanjeEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    auto header = getLocalBounds().removeFromTop (52);
    g.setColour (theme::panel);
    g.fillRect (header);
    g.setColour (theme::outline);
    g.drawHorizontalLine (header.getBottom() - 1, 0.0f, (float) getWidth());

    g.setColour (theme::text);
    g.setFont (theme::font (20.0f, true));
    g.drawText ("OTKRIVANJE", header.withTrimmedLeft (16).removeFromLeft (150), juce::Justification::centredLeft);
    g.setColour (theme::textDim);
    g.setFont (theme::font (11.0f));
    g.drawText ("KEY  &  BPM", header.withTrimmedLeft (16).removeFromLeft (150).translated (0, 16), juce::Justification::centredLeft);
}

void OtkrivanjeEditor::paintOverChildren (juce::Graphics& g)
{
    const bool empty = engine().snapshot().empty();
    auto content = getLocalBounds().withTrimmedTop (52).reduced (10);

    if (empty || dragOver)
    {
        auto r = empty ? content : content.reduced (4);
        if (empty)
        {
            g.setColour (theme::background);
            g.fillRect (content);
        }
        else
        {
            g.setColour (theme::background.withAlpha (0.75f));
            g.fillRect (content);
        }
        juce::Path border;
        border.addRoundedRectangle (r.toFloat().reduced (8.0f), 12.0f);
        juce::Path dashed;
        const float dashes[] = { 10.0f, 7.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, border, dashes, 2);
        g.setColour (dragOver ? theme::keyAccent : theme::outline.brighter (0.4f));
        g.fillPath (dashed);

        const int cy = r.getCentreY();
        g.setColour (dragOver ? theme::keyAccent : theme::text);
        g.setFont (theme::font (22.0f, true));
        g.drawText (dragOver ? utf8 ("Pusti za analizu") : utf8 ("Povuci audio datoteke ili mape ovdje"),
                    juce::Rectangle<int> (r.getX(), cy - 36, r.getWidth(), 30), juce::Justification::centred);
        g.setColour (theme::textDim);
        g.setFont (theme::font (14.0f));
        g.drawText (utf8 ("WAV, AIFF, FLAC, MP3, OGG, M4A/AAC  -  ili klikni \"+ Datoteke\" / \"+ Mapa\""),
                    juce::Rectangle<int> (r.getX(), cy + 4, r.getWidth(), 22), juce::Justification::centred);
    }
}

void OtkrivanjeEditor::resized()
{
    processor.editorWidth = getWidth();
    processor.editorHeight = getHeight();

    auto header = getLocalBounds().removeFromTop (52).reduced (10, 11);
    header.removeFromLeft (150);
    addFilesButton.setBounds (header.removeFromLeft (100));
    header.removeFromLeft (6);
    addFolderButton.setBounds (header.removeFromLeft (80));
    header.removeFromLeft (6);
    exportButton.setBounds (header.removeFromLeft (96));
    header.removeFromLeft (6);
    clearButton.setBounds (header.removeFromLeft (70));
    header.removeFromLeft (12);

    notationBox.setBounds (header.removeFromRight (150));
    notationLabel.setBounds (header.removeFromRight (64));
    header.removeFromRight (8);
    rangeBox.setBounds (header.removeFromRight (116));
    rangeLabel.setBounds (header.removeFromRight (82));
    statusLabel.setBounds (header);

    auto content = getLocalBounds().withTrimmedTop (52).reduced (10);
    const int leftW = juce::jlimit (320, 620, (int) (content.getWidth() * 0.42));
    trackTable.setBounds (content.removeFromLeft (leftW));
    content.removeFromLeft (4);
    detail.setBounds (content);
}

bool OtkrivanjeEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        const juce::File file (f);
        if (file.isDirectory() || isSupportedAudioFile (file))
            return true;
    }
    return false;
}

void OtkrivanjeEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    dragOver = true;
    repaint();
}

void OtkrivanjeEditor::fileDragExit (const juce::StringArray&)
{
    dragOver = false;
    repaint();
}

void OtkrivanjeEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    const bool wasEmpty = engine().snapshot().empty();
    engine().addPaths (files);
    if (wasEmpty)
    {
        const auto snap = engine().snapshot();
        if (! snap.empty())
            selectedId = snap.front().id;
    }
    refreshAll();
}

void OtkrivanjeEditor::chooseFiles (bool folders)
{
    const auto chooserFlags = juce::FileBrowserComponent::openMode
                     | (folders ? juce::FileBrowserComponent::canSelectDirectories
                                : (juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems));

    chooser = std::make_unique<juce::FileChooser> (folders ? utf8 ("Odaberi mapu s glazbom") : utf8 ("Odaberi audio datoteke"),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   folders ? juce::String() : supportedAudioWildcard());
    chooser->launchAsync (chooserFlags, [this] (const juce::FileChooser& fc)
    {
        juce::StringArray paths;
        for (const auto& f : fc.getResults())
            paths.add (f.getFullPathName());
        if (paths.isEmpty())
            return;
        filesDropped (paths, 0, 0);
    });
}

void OtkrivanjeEditor::exportCsv()
{
    if (engine().snapshot().empty())
        return;

    chooser = std::make_unique<juce::FileChooser> ("Spremi CSV",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("otkrivanje.csv"),
                                                   "*.csv");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file == juce::File())
            return;
        if (! file.hasFileExtension ("csv"))
            file = file.withFileExtension ("csv");
        if (! file.replaceWithText (engine().toCsv(), false, false, "\r\n"))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Otkrivanje",
                                                    utf8 ("Datoteku nije moguće spremiti:\n") + file.getFullPathName());
    });
}

void OtkrivanjeEditor::selectionChanged (int id)
{
    selectedId = id;
    TrackEntry t;
    const bool ok = id != 0 && engine().getTrack (id, t);
    detail.setTrack (ok ? &t : nullptr, engine().getSettings(), processor.notation, processor.getHostBpm());
}

void OtkrivanjeEditor::showTrackMenu (int id)
{
    TrackEntry t;
    if (! engine().getTrack (id, t))
        return;

    juce::PopupMenu m;
    m.addItem (1, "Kopiraj rezultat", t.status == TrackEntry::Status::Done);
    m.addItem (2, "Ponovno analiziraj");
    m.addItem (3, utf8 ("Prikaži u mapi"));
    m.addSeparator();
    m.addItem (4, "Ukloni s popisa");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, id, t] (int result)
    {
        switch (result)
        {
            case 1: juce::SystemClipboard::copyTextToClipboard (display::summaryText (t, engine().getSettings())); break;
            case 2: reanalyse (id); break;
            case 3: t.file.revealToUser(); break;
            case 4: removeTrack (id); break;
            default: break;
        }
    });
}

void OtkrivanjeEditor::removeTrack (int id)
{
    engine().removeTrack (id);
    if (selectedId == id)
        selectedId = 0;
}

void OtkrivanjeEditor::reanalyse (int id)
{
    engine().reanalyse (id);
}

void OtkrivanjeEditor::setBpmFactor (double factor)
{
    if (selectedId != 0)
        engine().setBpmFactor (selectedId, factor);
}

void OtkrivanjeEditor::copySelected()
{
    TrackEntry t;
    if (selectedId != 0 && engine().getTrack (selectedId, t) && t.status == TrackEntry::Status::Done)
        juce::SystemClipboard::copyTextToClipboard (display::summaryText (t, engine().getSettings()));
}

void OtkrivanjeEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshAll();
}

void OtkrivanjeEditor::timerCallback()
{
    const double host = processor.getHostBpm();
    if (std::abs (host - lastHostBpm) > 1e-6)
    {
        lastHostBpm = host;
        detail.setHostBpm (host);
    }
}

void OtkrivanjeEditor::refreshAll()
{
    const auto snap = engine().snapshot();
    const auto s = engine().getSettings();

    if (selectedId == 0 && ! snap.empty())
        selectedId = snap.front().id;
    if (selectedId != 0 && std::none_of (snap.begin(), snap.end(), [this] (const TrackEntry& t) { return t.id == selectedId; }))
        selectedId = snap.empty() ? 0 : snap.front().id;

    trackTable.refresh (snap, s, processor.notation);
    trackTable.selectId (selectedId);

    const TrackEntry* sel = nullptr;
    for (const auto& t : snap)
        if (t.id == selectedId)
            sel = &t;
    detail.setTrack (sel, s, processor.notation, processor.getHostBpm());

    updateStatus();
    repaint();
}

void OtkrivanjeEditor::updateStatus()
{
    const auto snap = engine().snapshot();
    int done = 0, failed = 0;
    for (const auto& t : snap)
    {
        if (t.status == TrackEntry::Status::Done)
            ++done;
        else if (t.status == TrackEntry::Status::Failed)
            ++failed;
    }
    const int total = (int) snap.size();
    juce::String s;
    if (total == 0)
        s = "";
    else if (done + failed < total)
        s = "Analiziram " + juce::String (done + failed + 1) + " / " + juce::String (total);
    else
        s = juce::String (done) + " / " + juce::String (total) + utf8 (" gotovo") + (failed > 0 ? ", " + juce::String (failed) + utf8 (" s greškom") : juce::String());
    statusLabel.setText (s, juce::dontSendNotification);
}
