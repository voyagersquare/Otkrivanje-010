#include "PluginEditor.h"
#include "AudioLoader.h"
#include "DisplayHelpers.h"

using namespace otk;

namespace
{
    const double kRanges[][2] = { { 0, 0 }, { 50, 100 }, { 60, 120 }, { 70, 140 }, { 75, 150 }, { 80, 160 }, { 85, 170 }, { 90, 180 }, { 100, 200 } };
    constexpr int kNumRanges = (int) (sizeof (kRanges) / sizeof (kRanges[0]));

    constexpr int kToolbarH = 46;
    constexpr int kValuesH = 56;
    constexpr int kBottomH = 58;

    juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }

    juce::String percent (double v01)
    {
        return juce::String (juce::roundToInt (juce::jlimit (0.0, 1.0, v01) * 100.0)) + " %";
    }

    juce::String formatTimeTenths (double seconds)
    {
        seconds = std::max (0.0, seconds);
        const int tenths = (int) std::floor (seconds * 10.0);
        const int s = tenths / 10;
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) + "." + juce::String (tenths % 10);
    }

    juce::Font monoFont (float h)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain));
    }

    /** Tekst sa sjenom (čitljiv preko valnog oblika). */
    void drawShadowedText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Justification j, juce::Colour c)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f * c.getFloatAlpha()));
        g.drawText (s, r.translated (0.0f, 1.5f), j, false);
        g.setColour (c);
        g.drawText (s, r, j, false);
    }

    /** Naziv tona prema predznacima tonaliteta (D dur -> C#, F dur -> Bb). */
    juce::String noteName (int pc, bool hasKey, int tonic, bool minor)
    {
        static const char* sharps[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* flats[12]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        bool useSharps = true;
        if (hasKey)
        {
            const int relMajor = minor ? (tonic + 3) % 12 : tonic;
            useSharps = relMajor == 0 || relMajor == 7 || relMajor == 2 || relMajor == 9 || relMajor == 4 || relMajor == 11 || relMajor == 6;
        }
        return (useSharps ? sharps : flats)[((pc % 12) + 12) % 12];
    }

    juce::String statusWord (const TrackEntry& t)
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
// RenderedButton

RenderedButton::RenderedButton (const juce::String& name, juce::Image offImage, juce::Image onImage)
    : juce::Button (name), off (std::move (offImage)), on (std::move (onImage))
{
    setWantsKeyboardFocus (false);
}

void RenderedButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat();
    if (down)
        r = r.translated (0.0f, 1.0f);

    const auto& img = getToggleState() ? on : off;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (down ? 0.85f : 1.0f);
    g.drawImage (img, r, juce::RectanglePlacement::stretchToFit);
    g.setOpacity (1.0f);

    if (highlighted && ! down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRoundedRectangle (r.reduced (3.0f), 4.0f);
    }

    if (showsText && getButtonText().isNotEmpty())
    {
        g.setFont (theme::captionFont (10.5f));
        g.setColour (getToggleState() ? litColour : theme::textDim);
        g.drawText (getButtonText(), r.withTrimmedBottom (r.getHeight() * 0.18f), juce::Justification::centred, false);
    }
}

//==============================================================================
// DisplayView

DisplayView::DisplayView (OtkrivanjeEditor& o) : owner (o)
{
    background = OTK_IMAGE (display_bg_png);
    logo = OTK_IMAGE (logo_png);
    setOpaque (false);
}

void DisplayView::setData (DisplayData d)
{
    data = std::move (d);
    repaint();
}

void DisplayView::setPlayback (double positionSeconds, bool isPlaying, bool isLoaded)
{
    const bool changed = std::abs (positionSeconds - position) > 1e-4 || isPlaying != playing || isLoaded != loaded;
    position = positionSeconds;
    playing = isPlaying;
    loaded = isLoaded;
    if (changed || playing)
        repaint (screen);
}

void DisplayView::setLeftInset (int px)
{
    if (px != leftInset)
    {
        leftInset = px;
        resized();
        repaint();
    }
}

void DisplayView::resized()
{
    screen = getLocalBounds().reduced (16);
    auto r = screen.reduced (16, 0);
    noteRow = r.removeFromTop (44).withTrimmedTop (12);
    r.removeFromBottom (24);
    graph = r.withTrimmedTop (6);
    // dio zaslona koji nije prekriven popisom pjesama
    const int inset = juce::jlimit (0, graph.getWidth() / 2, leftInset - (graph.getX() - screen.getX()) + 12);
    centre = leftInset > 0 ? graph.withTrimmedLeft (inset) : graph;
    if (leftInset > 0)
        noteRow = noteRow.withTrimmedLeft (inset);
}

double DisplayView::duration() const
{
    const auto& r = data.entry.result;
    if (data.hasTrack && data.entry.status == TrackEntry::Status::Done)
        return std::max (0.1, r.analysedSeconds > 0.0 ? r.analysedSeconds : r.durationSeconds);
    return 1.0;
}

float DisplayView::xForTime (double t) const
{
    return (float) graph.getX() + (float) (t / duration()) * (float) graph.getWidth();
}

int DisplayView::beatIndexAt (double t) const
{
    const auto& b = data.beats;
    if (b.empty())
        return -1;
    auto it = std::upper_bound (b.begin(), b.end(), t);
    return (int) (it - b.begin()) - 1;
}

void DisplayView::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    theme::drawNineSlice (g, background, getLocalBounds(), 48);

    juce::Graphics::ScopedSaveState save (g);
    juce::Path clip;
    clip.addRoundedRectangle (screen.toFloat(), 9.0f);
    g.reduceClipRegion (clip);

    paintGrid (g);

    if (data.numTracks == 0)
    {
        paintEmpty (g);
        return;
    }

    const bool done = data.hasTrack && data.entry.status == TrackEntry::Status::Done;
    if (done)
        paintWaveform (g);
    paintNoteRow (g);
    paintCentre (g);
    if (done)
        paintCorners (g);

    if (dragOver)
    {
        g.setColour (theme::keyAccent.withAlpha (0.10f));
        g.fillRect (screen);
        g.setColour (theme::keyAccent.withAlpha (0.8f));
        g.drawRoundedRectangle (screen.toFloat().reduced (6.0f), 8.0f, 2.0f);
    }
}

void DisplayView::paintGrid (juce::Graphics& g)
{
    // vodoravne linije
    g.setColour (theme::screenGrid);
    for (int i = 1; i < 8; ++i)
    {
        const float y = (float) graph.getY() + (float) graph.getHeight() * (float) i / 8.0f;
        g.drawHorizontalLine (juce::roundToInt (y), (float) screen.getX(), (float) screen.getRight());
    }

    // okomite linije: vremenska skala ako postoji pjesma
    const bool done = data.hasTrack && data.entry.status == TrackEntry::Status::Done;
    g.setFont (theme::font (11.0f));
    if (done)
    {
        const double dur = duration();
        const double steps[] = { 5, 10, 15, 30, 60, 120, 300 };
        double step = 600;
        for (double s : steps)
            if (dur / s <= 10.0)
            {
                step = s;
                break;
            }
        for (double t = step; t < dur - step * 0.25; t += step)
        {
            const float x = xForTime (t);
            g.setColour (theme::screenGrid);
            g.drawVerticalLine (juce::roundToInt (x), (float) noteRow.getBottom() + 4.0f, (float) graph.getBottom());
            g.setColour (theme::screenFaint);
            g.drawText (display::formatTime (t), juce::Rectangle<float> (x - 30.0f, (float) graph.getBottom() + 4.0f, 60.0f, 16.0f),
                        juce::Justification::centred, false);
        }
    }
    else
    {
        for (int i = 1; i < 12; ++i)
        {
            const float x = (float) graph.getX() + (float) graph.getWidth() * (float) i / 12.0f;
            g.setColour (theme::screenGrid);
            g.drawVerticalLine (juce::roundToInt (x), (float) noteRow.getBottom() + 4.0f, (float) graph.getBottom());
        }
    }
}

void DisplayView::paintWaveform (juce::Graphics& g)
{
    const auto& r = data.entry.result;
    const auto& wf = r.waveformPeaks;
    if (wf.empty())
        return;

    const float mid = (float) graph.getCentreY();
    const float halfH = (float) graph.getHeight() * 0.34f;
    const int n = (int) wf.size();
    const int w = std::max (1, graph.getWidth());
    const float playX = loaded ? xForTime (position) : (float) graph.getX();

    juce::Path played, rest;
    for (int x = 0; x < w; x += 2)
    {
        const int a = n * x / w, b = std::max (a + 1, n * (x + 2) / w);
        float v = 0.0f;
        for (int i = a; i < b && i < n; ++i)
            v = std::max (v, wf[(size_t) i]);
        const float px = (float) (graph.getX() + x);
        const float h = std::max (1.0f, v * halfH);
        (px < playX ? played : rest).addRectangle (px, mid - h, 1.2f, 2.0f * h);
    }
    g.setColour (theme::screenDim.withAlpha (0.16f));
    g.fillPath (rest);
    g.setColour (theme::keyAccent.withAlpha (0.30f));
    g.fillPath (played);

    // udarci: kratke crtice uz donji rub (takt = dulja crtica)
    if (! data.beats.empty())
    {
        const double dur = duration();
        const double pxPerBeat = (double) graph.getWidth() / std::max (1.0, (double) data.beats.size()) * (data.beats.back() / dur);
        const size_t stepBeats = pxPerBeat < 2.5 ? (pxPerBeat < 0.7 ? 16 : 4) : 1;
        for (size_t i = 0; i < data.beats.size(); i += stepBeats)
        {
            const float x = xForTime (data.beats[i]);
            const bool bar = (i % 4) == 0;
            const float len = bar ? 9.0f : 5.0f;
            g.setColour (theme::bpmAccent.withAlpha (bar ? 0.55f : 0.30f));
            g.drawVerticalLine (juce::roundToInt (x), (float) graph.getBottom() - len, (float) graph.getBottom());
        }
    }

    // segmenti tonaliteta (modulacije)
    if (r.key.segments.size() > 1)
    {
        for (const auto& s : r.key.segments)
        {
            const float x0 = xForTime (s.startSeconds);
            const float x1 = xForTime (std::min (s.endSeconds, duration()));
            const auto col = theme::camelotColour (camelotNumber (s.tonic, s.minor), s.minor);
            g.setColour (col.withAlpha (0.75f));
            g.fillRect (juce::Rectangle<float> (x0, (float) graph.getBottom() - 14.0f, std::max (1.0f, x1 - x0 - 2.0f), 3.0f));
            g.setFont (theme::font (10.5f, true));
            g.drawText (display::keyText (s.tonic, s.minor, data.notation),
                        juce::Rectangle<float> (x0 + 3.0f, (float) graph.getBottom() - 30.0f, std::max (10.0f, x1 - x0 - 6.0f), 14.0f),
                        juce::Justification::centredLeft, true);
        }
    }

    // pozicija reprodukcije
    if (loaded)
    {
        const float x = playX;
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (theme::playhead.withAlpha (0.06f * (float) (4 - i)));
            g.fillRect (juce::Rectangle<float> (x - (float) i * 1.5f, (float) graph.getY(), (float) i * 3.0f, (float) graph.getHeight()));
        }
        g.setColour (theme::playhead);
        g.fillRect (juce::Rectangle<float> (x - 0.5f, (float) graph.getY(), 1.2f, (float) graph.getHeight()));
        juce::Path tri;
        tri.addTriangle (x - 5.0f, (float) graph.getY(), x + 5.0f, (float) graph.getY(), x, (float) graph.getY() + 6.0f);
        g.fillPath (tri);
    }
}

void DisplayView::paintNoteRow (juce::Graphics& g)
{
    // 12 "LED" oznaka tonova, osvijetljene prema kromagramu; ljestvica detektiranog tonaliteta je naglašena
    const bool done = data.hasTrack && data.entry.status == TrackEntry::Status::Done && data.entry.result.key.valid;
    const auto& k = data.entry.result.key;

    bool inScale[12] = {};
    if (done)
    {
        const int majorSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
        const int minorSteps[7] = { 0, 2, 3, 5, 7, 8, 10 };
        for (int i = 0; i < 7; ++i)
            inScale[(k.tonic + (k.minor ? minorSteps[i] : majorSteps[i])) % 12] = true;
    }

    const float pillW = std::min (46.0f, (float) noteRow.getWidth() / 12.0f - 6.0f);
    const float gap = 6.0f;
    const float total = 12.0f * pillW + 11.0f * gap;
    float x = (float) noteRow.getCentreX() - total * 0.5f;
    const float h = 20.0f;
    const float y = (float) noteRow.getCentreY() - h * 0.5f;

    for (int pc = 0; pc < 12; ++pc, x += pillW + gap)
    {
        juce::Rectangle<float> pill (x, y, pillW, h);
        const float v = done ? k.chroma[(size_t) pc] : 0.0f;
        const bool tonic = done && pc == k.tonic;
        const juce::Colour base = tonic ? theme::keyAccent : (inScale[pc] ? theme::screenText : theme::screenFaint);

        g.setColour (juce::Colour (0xff06101f).withAlpha (0.55f));
        g.fillRoundedRectangle (pill, 5.0f);
        if (done)
        {
            g.setColour (base.withAlpha (0.10f + 0.35f * v * (inScale[pc] ? 1.0f : 0.5f)));
            g.fillRoundedRectangle (pill, 5.0f);
        }
        g.setColour (tonic ? theme::keyAccent : base.withAlpha (inScale[pc] ? 0.55f : 0.25f));
        g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, tonic ? 1.4f : 1.0f);

        g.setFont (theme::font (11.5f, tonic || inScale[pc]));
        g.setColour (done ? base.withAlpha (inScale[pc] ? 0.95f : 0.45f) : theme::screenFaint);
        g.drawText (noteName (pc, done, k.tonic, k.minor), pill, juce::Justification::centred, false);
    }
}

void DisplayView::paintCentre (juce::Graphics& g)
{
    const auto& t = data.entry;
    const bool done = data.hasTrack && t.status == TrackEntry::Status::Done;

    auto area = centre.toFloat();
    // uzak prostor (npr. otvoren popis pjesama): tonalitet iznad tempa
    const bool stacked = area.getWidth() < 620.0f;
    const float cx = area.getCentreX();
    const float halfW = stacked ? area.getWidth() : area.getWidth() * 0.5f;

    // veličina velikih slova prema prostoru
    float bigH = juce::jlimit (34.0f, 116.0f, area.getHeight() * (stacked ? 0.17f : 0.30f));
    juce::String keyStr = utf8 ("\xe2\x80\x94"), bpmStr = utf8 ("\xe2\x80\x94");
    juce::String keySub, bpmSub;
    juce::Colour keyColour = theme::screenText;

    if (done)
    {
        const auto& k = t.result.key;
        if (k.valid)
        {
            keyStr = display::keyText (k.tonic, k.minor, data.notation);
            keyColour = theme::screenText;
            juce::StringArray other;
            for (int n = 0; n < 4; ++n)
                if (n != data.notation)
                    other.add (display::keyText (k.tonic, k.minor, n));
            keySub = other.joinIntoString (utf8 ("  \xc2\xb7  "));
        }
        else
            keySub = utf8 ("Tonalitet nije prepoznat");

        const auto& tp = t.result.tempo;
        if (tp.valid && data.effBpm > 0.0)
        {
            bpmStr = display::formatBpm (data.effBpm);
            const double scale = tp.bpm > 0.0 ? data.effBpm / tp.bpm : 1.0;
            bpmSub = tp.stable ? utf8 ("Stalan tempo")
                               : utf8 ("Promjenjiv tempo  ") + juce::String (tp.minLocalBpm * scale, 1) + utf8 (" \xe2\x80\x93 ") + juce::String (tp.maxLocalBpm * scale, 1);
        }
        else
            bpmSub = utf8 ("Tempo nije prepoznat");
    }

    for (int guard = 0; guard < 20; ++guard)
    {
        const float kw = juce::GlyphArrangement::getStringWidth (theme::displayFont (bigH), keyStr);
        const float bw = juce::GlyphArrangement::getStringWidth (theme::displayFont (bigH), bpmStr) + bigH * 0.9f;
        if (std::max (kw, bw) < halfW * 0.86f || bigH <= 30.0f)
            break;
        bigH *= 0.92f;
    }

    const float blockH = bigH + 52.0f;
    const float top = stacked ? area.getCentreY() - blockH - 8.0f : area.getCentreY() - blockH * 0.5f - 4.0f;
    const auto leftHalf = stacked ? juce::Rectangle<float> (area.getX(), top, halfW, blockH)
                                  : juce::Rectangle<float> (area.getX(), top, halfW, blockH);
    const auto rightHalf = stacked ? juce::Rectangle<float> (area.getX(), top + blockH + 16.0f, halfW, blockH)
                                   : juce::Rectangle<float> (cx, top, halfW, blockH);

    // razdjelnik
    if (stacked)
    {
        const float y = top + blockH + 8.0f;
        juce::ColourGradient grad (theme::screenDim.withAlpha (0.0f), cx - 160.0f, y, theme::screenDim.withAlpha (0.0f), cx + 160.0f, y, false);
        grad.addColour (0.5, theme::screenDim.withAlpha (0.45f));
        g.setGradientFill (grad);
        g.fillRect (juce::Rectangle<float> (cx - 160.0f, y - 0.5f, 320.0f, 1.0f));
    }
    else
    {
        juce::ColourGradient grad (theme::screenDim.withAlpha (0.0f), cx, top - 10.0f, theme::screenDim.withAlpha (0.0f), cx, top + blockH + 10.0f, false);
        grad.addColour (0.5, theme::screenDim.withAlpha (0.45f));
        g.setGradientFill (grad);
        g.fillRect (juce::Rectangle<float> (cx - 0.5f, top - 10.0f, 1.0f, blockH + 20.0f));
    }

    // pulsiranje na udarcima tijekom reprodukcije
    float pulse = 0.0f;
    int beatInBar = -1;
    if (done && playing && ! data.beats.empty())
    {
        const int bi = beatIndexAt (position);
        if (bi >= 0)
        {
            const double since = position - data.beats[(size_t) bi];
            pulse = (float) std::exp (-since / 0.11);
            beatInBar = bi % 4;
        }
    }

    // --- lijevo: tonalitet
    {
        auto r = leftHalf;
        g.setFont (theme::captionFont (11.0f));
        drawShadowedText (g, "TONALITET", r.removeFromTop (18.0f), juce::Justification::centred, theme::screenDim);
        auto big = r.removeFromTop (bigH + 6.0f);
        g.setFont (theme::displayFont (bigH));
        drawShadowedText (g, keyStr, big, juce::Justification::centred, keyColour);

        if (done && t.result.key.valid)
        {
            // Camelot boja kao mala oznaka ispod
            const auto col = theme::camelotColour (camelotNumber (t.result.key.tonic, t.result.key.minor), t.result.key.minor);
            g.setFont (theme::font (14.5f));
            const float tw = juce::GlyphArrangement::getStringWidth (theme::font (14.5f), keySub);
            auto sub = r.removeFromTop (24.0f);
            const float dotX = sub.getCentreX() - tw * 0.5f - 14.0f;
            g.setColour (col);
            g.fillEllipse (dotX, sub.getCentreY() - 4.0f, 8.0f, 8.0f);
            drawShadowedText (g, keySub, sub, juce::Justification::centred, theme::screenDim.brighter (0.25f));
        }
        else
        {
            g.setFont (theme::font (14.5f));
            drawShadowedText (g, keySub, r.removeFromTop (24.0f), juce::Justification::centred, theme::screenDim);
        }
    }

    // --- desno: tempo
    {
        auto r = rightHalf;
        g.setFont (theme::captionFont (11.0f));
        drawShadowedText (g, "TEMPO", r.removeFromTop (18.0f), juce::Justification::centred, theme::screenDim);
        auto big = r.removeFromTop (bigH + 6.0f);

        if (pulse > 0.01f)
        {
            const auto c = big.getCentre();
            juce::ColourGradient glow (theme::keyAccent.withAlpha (0.22f * pulse), c.x, c.y,
                                       theme::keyAccent.withAlpha (0.0f), c.x + big.getHeight() * 1.6f, c.y, true);
            g.setGradientFill (glow);
            g.fillEllipse (big.withSizeKeepingCentre (big.getHeight() * 3.2f, big.getHeight() * 1.5f));
        }

        const auto bigFont = theme::displayFont (bigH);
        const auto unitFont = theme::font (std::max (13.0f, bigH * 0.22f), true);
        const float numW = juce::GlyphArrangement::getStringWidth (bigFont, bpmStr);
        const float unitW = done && t.result.tempo.valid ? juce::GlyphArrangement::getStringWidth (unitFont, "BPM") + 8.0f : 0.0f;
        const float x0 = big.getCentreX() - (numW + unitW) * 0.5f;
        g.setFont (bigFont);
        const auto bpmColour = theme::screenText.interpolatedWith (theme::playhead, 0.35f * pulse);
        drawShadowedText (g, bpmStr, juce::Rectangle<float> (x0, big.getY(), numW + 4.0f, big.getHeight()), juce::Justification::centredLeft, bpmColour);
        if (unitW > 0.0f)
        {
            g.setFont (unitFont);
            const float baseline = big.getCentreY() + bigH * 0.36f;
            drawShadowedText (g, "BPM", juce::Rectangle<float> (x0 + numW + 8.0f, baseline - unitFont.getHeight(), unitW, unitFont.getHeight()),
                              juce::Justification::bottomLeft, theme::screenDim);
        }

        auto sub = r.removeFromTop (24.0f);
        g.setFont (theme::font (14.5f));
        drawShadowedText (g, bpmSub, sub, juce::Justification::centred, theme::screenDim.brighter (0.25f));

        // 4 točke: udarac unutar takta
        if (done && t.result.tempo.valid && loaded)
        {
            const float d = 6.0f, gap = 9.0f;
            float x = sub.getCentreX() - (4.0f * d + 3.0f * gap) * 0.5f;
            const float y = sub.getBottom() + 4.0f;
            for (int i = 0; i < 4; ++i, x += d + gap)
            {
                const bool lit = i == beatInBar;
                g.setColour (lit ? theme::playhead.withAlpha (0.35f + 0.65f * pulse) : theme::screenFaint.withAlpha (0.5f));
                g.fillEllipse (x, y, d, d);
            }
        }
    }

    // stanja bez rezultata
    if (! data.hasTrack)
        return;
    if (t.status == TrackEntry::Status::Pending || t.status == TrackEntry::Status::Analysing)
    {
        auto bar = juce::Rectangle<float> (cx - 140.0f, rightHalf.getBottom() + 18.0f, 280.0f, 4.0f);
        g.setColour (juce::Colour (0xff06101f).withAlpha (0.8f));
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (theme::keyAccent);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, t.progress)), 2.0f);
        g.setFont (theme::font (13.0f));
        g.setColour (theme::screenDim);
        g.drawText (t.status == TrackEntry::Status::Pending ? utf8 ("Čeka na analizu...") : utf8 ("Analiziram ") + t.file.getFileName(),
                    bar.translated (-120.0f, 10.0f).withWidth (520.0f).withHeight (20.0f), juce::Justification::centred, true);
    }
    else if (t.status == TrackEntry::Status::Failed)
    {
        g.setFont (theme::font (14.0f));
        g.setColour (theme::danger);
        g.drawFittedText (utf8 ("Analiza nije uspjela: ") + t.error,
                          juce::Rectangle<float> (area.getX() + 20.0f, rightHalf.getBottom() + 14.0f, area.getWidth() - 40.0f, 40.0f).toNearestInt(),
                          juce::Justification::centredTop, 2);
    }
}

void DisplayView::paintCorners (juce::Graphics& g)
{
    const auto& t = data.entry;
    const auto& k = t.result.key;
    const auto& tp = t.result.tempo;
    auto r = centre.toFloat().reduced (2.0f, 8.0f);
    const float lineH = 17.0f;
    const float bottomGap = k.segments.size() > 1 ? 30.0f : 16.0f;

    // gore lijevo: datoteka
    {
        auto a = r.withHeight (lineH * 2.0f + 2.0f).withWidth (r.getWidth() * 0.40f);
        g.setFont (theme::font (13.5f, true));
        drawShadowedText (g, t.file.getFileNameWithoutExtension(), a.removeFromTop (lineH + 2.0f), juce::Justification::centredLeft, theme::screenText.withAlpha (0.92f));
        juce::String sub = t.file.getFileExtension().substring (1).toUpperCase() + utf8 ("  \xc2\xb7  ") + display::formatTime (t.result.durationSeconds);
        if (t.result.analysedSeconds + 0.5 < t.result.durationSeconds)
            sub << utf8 ("  (analizirano ") << display::formatTime (t.result.analysedSeconds) << ")";
        g.setFont (theme::font (12.0f));
        drawShadowedText (g, sub, a, juce::Justification::centredLeft, theme::screenDim);
    }

    // gore desno: alternative
    {
        auto a = r.withHeight (lineH * 2.0f + 2.0f).withTrimmedLeft (r.getWidth() * 0.55f);
        g.setFont (theme::captionFont (10.5f));
        drawShadowedText (g, "ALTERNATIVE", a.removeFromTop (lineH), juce::Justification::centredRight, theme::screenFaint.brighter (0.3f));
        juce::StringArray alts;
        for (size_t i = 1; i < k.candidates.size() && alts.size() < 3; ++i)
        {
            const double pr = k.candidates[i].probability * 100.0;
            alts.add (display::keyText (k.candidates[i].tonic, k.candidates[i].minor, data.notation) + " "
                      + (pr < 1.0 ? juce::String ("<1") : juce::String (juce::roundToInt (pr))) + " %");
        }
        if (tp.valid && data.effBpm > 0.0)
            alts.add (display::formatBpm (data.effBpm * 0.5) + utf8 (" / ") + display::formatBpm (data.effBpm * 2.0) + " BPM");
        g.setFont (theme::font (12.5f));
        drawShadowedText (g, alts.joinIntoString (utf8 ("   \xc2\xb7   ")), a, juce::Justification::centredRight, theme::screenDim);
    }

    // dolje lijevo: štimung i modulacije
    {
        auto a = r.withTrimmedTop (r.getHeight() - (lineH * 2.0f + bottomGap)).withWidth (r.getWidth() * 0.5f).withTrimmedBottom (bottomGap);
        g.setFont (theme::font (12.5f));
        if (k.segments.size() > 1)
        {
            juce::StringArray mods;
            for (const auto& s : k.segments)
                mods.add (display::formatTime (s.startSeconds) + " " + display::keyText (s.tonic, s.minor, data.notation));
            drawShadowedText (g, utf8 ("Modulacije: ") + mods.joinIntoString (utf8 (" \xe2\x86\x92 ")), a.removeFromTop (lineH), juce::Justification::centredLeft, theme::keyAccent.withAlpha (0.9f));
        }
        else
            a.removeFromTop (lineH);
        if (k.valid)
        {
            juce::String tuning;
            tuning << utf8 ("Štimung  A = ") << juce::String (k.referenceHz, 1) << " Hz  (" << (k.tuningCents >= 0 ? "+" : "")
                   << juce::String (juce::roundToInt (k.tuningCents)) << " c)";
            drawShadowedText (g, tuning, a.removeFromTop (lineH), juce::Justification::centredLeft, theme::screenDim);
        }
    }

    // dolje desno: tempo projekta / status analize
    {
        auto a = r.withTrimmedTop (r.getHeight() - (lineH * 2.0f + bottomGap)).withTrimmedLeft (r.getWidth() * 0.5f).withTrimmedBottom (bottomGap);
        g.setFont (theme::font (12.5f));
        drawShadowedText (g, data.status, a.removeFromTop (lineH), juce::Justification::centredRight, theme::screenDim);
        if (data.hostBpm > 0.0)
        {
            juce::String host = "Projekt  " + display::formatBpm (data.hostBpm) + " BPM";
            if (tp.valid && std::abs (data.hostBpm - data.effBpm) > 0.005)
                host << "  (" << (data.effBpm - data.hostBpm >= 0 ? "+" : "") << juce::String (data.effBpm - data.hostBpm, 2) << ")";
            drawShadowedText (g, host, a.removeFromTop (lineH), juce::Justification::centredRight, theme::screenDim);
        }
        else if (tp.valid)
        {
            drawShadowedText (g, "Udaraca  " + juce::String ((int) tp.beats.size()) + utf8 ("   \xc2\xb7   pouzdanost ") + percent (tp.confidence),
                              a.removeFromTop (lineH), juce::Justification::centredRight, theme::screenDim);
        }
    }
}

void DisplayView::paintEmpty (juce::Graphics& g)
{
    paintNoteRow (g);
    auto r = graph.toFloat().reduced (30.0f, 20.0f);
    juce::Path border;
    border.addRoundedRectangle (r, 12.0f);
    juce::Path dashed;
    const float dashes[] = { 9.0f, 7.0f };
    juce::PathStrokeType (1.5f).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (dragOver ? theme::keyAccent : theme::screenFaint.withAlpha (0.7f));
    g.fillPath (dashed);

    const float cy = r.getCentreY() + 26.0f;
    if (logo.isValid() && r.getHeight() > 230.0f)
    {
        g.setOpacity (dragOver ? 1.0f : 0.92f);
        g.drawImage (logo, juce::Rectangle<float> (84.0f, 84.0f).withCentre ({ r.getCentreX(), cy - 100.0f }), juce::RectanglePlacement::centred);
        g.setOpacity (1.0f);
    }
    g.setFont (theme::displayFont (34.0f));
    drawShadowedText (g, dragOver ? utf8 ("Pusti za analizu") : utf8 ("Povuci pjesme ovdje"),
                      juce::Rectangle<float> (r.getX(), cy - 44.0f, r.getWidth(), 44.0f), juce::Justification::centred,
                      dragOver ? theme::keyAccent : theme::screenText);
    g.setFont (theme::font (14.0f));
    drawShadowedText (g, utf8 ("WAV, AIFF, FLAC, MP3, OGG, M4A/AAC  \xc2\xb7  ili klikni ovdje / \"+ Datoteke\" / \"+ Mapa\""),
                      juce::Rectangle<float> (r.getX(), cy + 8.0f, r.getWidth(), 22.0f), juce::Justification::centred, theme::screenDim);
}

void DisplayView::seekTo (int x)
{
    if (! loaded || ! data.hasTrack || data.entry.status != TrackEntry::Status::Done)
        return;
    const double t = juce::jlimit (0.0, duration(), (double) (x - graph.getX()) / std::max (1, graph.getWidth()) * duration());
    owner.seek (t);
}

void DisplayView::mouseDown (const juce::MouseEvent& e)
{
    if (data.numTracks == 0)
    {
        owner.chooseFiles (false);
        return;
    }
    if (e.mods.isPopupMenu())
    {
        if (data.hasTrack)
            owner.showTrackMenu (data.entry.id);
        return;
    }
    seekTo (e.x);
}

void DisplayView::mouseDrag (const juce::MouseEvent& e)
{
    if (data.numTracks > 0 && ! e.mods.isPopupMenu())
        seekTo (e.x);
}

//==============================================================================
// ValueStrip

void ValueStrip::setData (const DisplayData& d)
{
    cells.clear();
    const bool done = d.hasTrack && d.entry.status == TrackEntry::Status::Done;
    const auto& k = d.entry.result.key;
    const auto& t = d.entry.result.tempo;
    const auto dash = utf8 ("\xe2\x80\x94");
    const auto dim = theme::text;

    const bool keyOk = done && k.valid;
    const bool tempoOk = done && t.valid;
    const auto keyCol = keyOk ? theme::camelotColour (camelotNumber (k.tonic, k.minor), k.minor) : dim;

    cells.push_back ({ keyOk ? juce::String (camelot (k.tonic, k.minor)) : dash, "Camelot", keyCol });
    cells.push_back ({ keyOk ? juce::String (openKey (k.tonic, k.minor)) : dash, "Open Key", dim });
    cells.push_back ({ keyOk ? percent (k.confidence) : dash, utf8 ("Pouzdanost ključa"), dim });
    cells.push_back ({ keyOk ? juce::String (k.referenceHz, 1) + " Hz" : dash, utf8 ("Štimung"), dim });
    cells.push_back ({ tempoOk ? display::formatBpm (d.effBpm) : dash, "Tempo (BPM)", theme::bpmAccent });
    cells.push_back ({ tempoOk ? percent (t.confidence) : dash, "Pouzdanost tempa", dim });
    cells.push_back ({ tempoOk ? (t.stable ? utf8 ("stalan") : utf8 ("promjenjiv")) : dash, "Vrsta tempa", dim });
    cells.push_back ({ done ? display::formatTime (d.entry.result.durationSeconds) : dash, "Trajanje", dim });
    cells.push_back ({ d.hostBpm > 0.0 ? display::formatBpm (d.hostBpm) : dash, "Projekt BPM", dim });
    repaint();
}

void ValueStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff22252b), 0.0f, 0.0f, juce::Colour (0xff17191d), 0.0f, r.getBottom(), false));
    g.fillRect (r);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine (0, 0.0f, r.getWidth());
    g.setColour (theme::outline);
    g.drawHorizontalLine ((int) r.getBottom() - 1, 0.0f, r.getWidth());

    if (cells.empty())
        return;

    auto inner = r.reduced (16.0f, 6.0f);
    const float cw = inner.getWidth() / (float) cells.size();
    for (size_t i = 0; i < cells.size(); ++i)
    {
        auto c = juce::Rectangle<float> (inner.getX() + cw * (float) i, inner.getY(), cw, inner.getHeight());
        if (i > 0)
        {
            g.setColour (theme::outline);
            g.fillRect (juce::Rectangle<float> (c.getX() - 1.0f, c.getY() + 4.0f, 1.0f, c.getHeight() - 8.0f));
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillRect (juce::Rectangle<float> (c.getX(), c.getY() + 4.0f, 1.0f, c.getHeight() - 8.0f));
        }
        g.setFont (theme::font (15.0f, true));
        g.setColour (cells[i].colour);
        g.drawText (cells[i].value, c.removeFromTop (c.getHeight() * 0.56f), juce::Justification::centredBottom, true);
        g.setFont (theme::font (10.5f));
        g.setColour (theme::textDim);
        g.drawText (cells[i].label, c.withTrimmedTop (2.0f), juce::Justification::centredTop, true);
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
    table.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    table.setOutlineThickness (0);

    auto& h = table.getHeader();
    h.addColumn ("#", colIndex, 34, 30, 50, juce::TableHeaderComponent::notResizable | juce::TableHeaderComponent::sortable);
    h.addColumn ("Datoteka", colName, 220, 100, 2000, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("Tonalitet", colKey, 78, 60, 140, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("Camelot", colCamelot, 60, 50, 90, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("BPM", colBpm, 64, 50, 100, juce::TableHeaderComponent::defaultFlags);
    h.setStretchToFitActive (true);
    h.setPopupMenuActive (false);
}

void TrackTable::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b1628));
    g.fillRect (r);
    g.setColour (theme::screenFaint.withAlpha (0.6f));
    g.fillRect (r.removeFromRight (1.0f));
}

void TrackTable::resized()
{
    table.setBounds (getLocalBounds().withTrimmedRight (1));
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
        switch (sortColumn)
        {
            case colName:    return a.file.getFileName().compareNatural (b.file.getFileName()) < 0;
            case colKey:
            case colCamelot: return keyOf (a) < keyOf (b);
            case colBpm:     return display::effectiveBpm (a, settings) < display::effectiveBpm (b, settings);
            default:         return false;
        }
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
    bool found = false;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].id == id)
        {
            table.selectRow ((int) i, true, true);
            found = true;
            break;
        }
    if (! found)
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
        g.fillAll (theme::selection.withAlpha (0.9f));
    else if (row % 2 == 1)
        g.fillAll (juce::Colours::white.withAlpha (0.025f));
}

void TrackTable::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (row < 0 || row >= (int) rows.size())
        return;
    const auto& t = rows[(size_t) row];
    const bool done = t.status == TrackEntry::Status::Done;
    juce::Rectangle<int> r (4, 0, w - 8, h);

    g.setFont (theme::font (13.0f));
    switch (column)
    {
        case colIndex:
            g.setColour (theme::screenFaint.brighter (0.3f));
            g.drawText (juce::String (row + 1), r, juce::Justification::centredLeft);
            break;

        case colName:
            g.setColour (t.status == TrackEntry::Status::Failed ? theme::danger : theme::screenText);
            g.drawText (t.file.getFileNameWithoutExtension(), r, juce::Justification::centredLeft, true);
            break;

        case colKey:
            if (done && t.result.key.valid)
            {
                g.setColour (theme::camelotColour (camelotNumber (t.result.key.tonic, t.result.key.minor), t.result.key.minor));
                g.setFont (theme::font (13.0f, true));
                g.drawText (display::keyText (t.result.key.tonic, t.result.key.minor, notation), r, juce::Justification::centredLeft, true);
            }
            else if (t.status == TrackEntry::Status::Analysing)
            {
                auto bar = r.reduced (0, h / 2 - 2).toFloat();
                g.setColour (juce::Colour (0xff06101f));
                g.fillRoundedRectangle (bar, 2.0f);
                g.setColour (theme::keyAccent);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * t.progress), 2.0f);
            }
            else
            {
                g.setColour (theme::screenDim);
                g.drawText (done ? utf8 ("\xe2\x80\x94") : statusWord (t), r, juce::Justification::centredLeft);
            }
            break;

        case colCamelot:
            if (done && t.result.key.valid)
            {
                g.setColour (theme::screenText);
                g.drawText (camelot (t.result.key.tonic, t.result.key.minor), r, juce::Justification::centredLeft);
            }
            break;

        case colBpm:
            if (done && t.result.tempo.valid)
            {
                g.setColour (theme::bpmAccent);
                g.setFont (theme::font (13.0f, true));
                g.drawText (display::formatBpm (display::effectiveBpm (t, settings)), r, juce::Justification::centredRight);
            }
            else if (t.status == TrackEntry::Status::Analysing)
            {
                g.setColour (theme::screenDim);
                g.drawText (statusWord (t), r, juce::Justification::centredRight);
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

void TrackTable::cellDoubleClicked (int row, int, const juce::MouseEvent&)
{
    if (row >= 0 && row < (int) rows.size())
        owner.playSelected();
}

void TrackTable::deleteKeyPressed (int)
{
    if (const int id = getSelectedId())
        owner.removeTrack (id);
}

void TrackTable::returnKeyPressed (int)
{
    owner.playSelected();
}

//==============================================================================
// Editor

OtkrivanjeEditor::OtkrivanjeEditor (OtkrivanjeProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      display (*this), trackTable (*this),
      playButton ("PLAY", OTK_IMAGE (btn_play_off_png), OTK_IMAGE (btn_play_on_png)),
      stopButton ("STOP", OTK_IMAGE (btn_stop_off_png), OTK_IMAGE (btn_stop_on_png)),
      clickButton ("KLIK", OTK_IMAGE (btn_off_png), OTK_IMAGE (btn_on_png))
{
    setLookAndFeel (&lnf);
    toolbarImage = OTK_IMAGE (toolbar_bg_png);
    bottomImage = OTK_IMAGE (bottombar_bg_png);
    logoImage = OTK_IMAGE (logo_png);

    // --- gornja traka
    for (auto* b : { &prevButton, &nextButton, &addFilesButton, &addFolderButton, &exportButton, &clearButton, &listButton })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }

    // postavke zvuka (izlazni uređaj, ASIO, buffer) postoje samo u samostalnom programu; u DAW-u zvuk vodi DAW
    if (processor.showAudioSettings)
    {
        addAndMakeVisible (settingsButton);
        settingsButton.setWantsKeyboardFocus (false);
        settingsButton.setTooltip (utf8 ("Postavke zvuka: izlazni uređaj (ASIO, WASAPI...), frekvencija i veličina buffera"));
        settingsButton.onClick = [this] { if (processor.showAudioSettings) processor.showAudioSettings(); };
    }
    clearButton.setButtonText (utf8 ("Očisti"));
    prevButton.setTooltip (utf8 ("Prethodna pjesma"));
    nextButton.setTooltip (utf8 ("Sljedeća pjesma"));
    addFilesButton.setTooltip ("Dodaj audio datoteke (WAV, AIFF, FLAC, MP3, OGG, M4A...)");
    addFolderButton.setTooltip ("Dodaj sve audio datoteke iz mape (i podmapa)");
    exportButton.setTooltip ("Spremi rezultate svih pjesama u CSV tablicu (Excel)");
    clearButton.setTooltip ("Ukloni sve datoteke s popisa");
    listButton.setTooltip (utf8 ("Prikaži / sakrij popis svih pjesama"));
    listButton.setClickingTogglesState (true);

    prevButton.onClick = [this] { stepTrack (-1); };
    nextButton.onClick = [this] { stepTrack (1); };
    addFilesButton.onClick = [this] { chooseFiles (false); };
    addFolderButton.onClick = [this] { chooseFiles (true); };
    exportButton.onClick = [this] { exportCsv(); };
    clearButton.onClick = [this]
    {
        player().unload();
        engine().clear();
        selectedId = 0;
    };
    listButton.onClick = [this] { setListVisible (listButton.getToggleState()); };

    addAndMakeVisible (trackBox);
    trackBox.setWantsKeyboardFocus (false);
    trackBox.setTextWhenNothingSelected (utf8 ("Nema pjesama"));
    trackBox.setTextWhenNoChoicesAvailable (utf8 ("Nema pjesama"));
    trackBox.setTooltip (utf8 ("Odabrana pjesma"));
    trackBox.onChange = [this]
    {
        const int idx = trackBox.getSelectedItemIndex();
        if (idx >= 0 && idx < (int) trackBoxIds.size() && trackBoxIds[(size_t) idx] != selectedId)
            selectionChanged (trackBoxIds[(size_t) idx]);
    };

    rangeBox.addItem ("BPM: auto", 1);
    for (int i = 1; i < kNumRanges; ++i)
        rangeBox.addItem ("BPM " + juce::String ((int) kRanges[i][0]) + utf8 ("\xe2\x80\x93") + juce::String ((int) kRanges[i][1]), i + 1);
    rangeBox.setTooltip (utf8 ("Raspon tempa. Ako je detektirani tempo upola ili dvostruko od očekivanog, odaberi raspon u kojem se nalazi tvoja glazba."));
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
    rangeBox.setWantsKeyboardFocus (false);

    notationBox.addItem (utf8 ("Klasična (A mol)"), 1);
    notationBox.addItem ("Kratka (Am)", 2);
    notationBox.addItem ("Camelot (8A)", 3);
    notationBox.addItem ("Open Key (1m)", 4);
    notationBox.setSelectedId (processor.notation + 1, juce::dontSendNotification);
    notationBox.setTooltip (utf8 ("Način zapisa tonaliteta"));
    notationBox.onChange = [this]
    {
        processor.notation = notationBox.getSelectedId() - 1;
        refreshAll();
    };
    addAndMakeVisible (notationBox);
    notationBox.setWantsKeyboardFocus (false);

    // --- sredina
    addAndMakeVisible (display);
    addAndMakeVisible (values);
    addChildComponent (trackTable);

    // --- donja traka
    playButton.setTooltip (utf8 ("Reproduciraj / pauziraj (razmaknica)"));
    stopButton.setTooltip (utf8 ("Zaustavi i vrati na početak"));
    clickButton.setTooltip (utf8 ("Klik metronoma na detektiranim udarcima (provjera beat grida)"));
    clickButton.setLitColour (theme::keyAccent);
    clickButton.setShowsText (true);
    playButton.onClick = [this] { playSelected(); };
    stopButton.onClick = [this] { player().stop(); updateTransportButtons(); display.setPlayback (0.0, false, player().getState() == PreviewPlayer::State::Ready); };
    clickButton.setClickingTogglesState (true);
    clickButton.setToggleState (player().isClickEnabled(), juce::dontSendNotification);
    clickButton.onClick = [this] { player().setClickEnabled (clickButton.getToggleState()); };
    for (auto* b : { &playButton, &stopButton, &clickButton })
        addAndMakeVisible (b);

    volume.setSliderStyle (juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setRange (0.0, 1.0, 0.0);
    volume.setValue (std::sqrt (player().getGain()), juce::dontSendNotification);
    volume.setDoubleClickReturnValue (true, 1.0);
    volume.setTooltip (utf8 ("Glasnoća reprodukcije"));
    volume.setWantsKeyboardFocus (false);
    volume.onValueChange = [this] { player().setGain ((float) (volume.getValue() * volume.getValue())); };
    addAndMakeVisible (volume);

    for (auto* b : { &halfButton, &normalButton, &doubleButton, &copyButton, &reanalyseButton })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }
    halfButton.setTooltip (utf8 ("Prikaži upola sporiji tempo"));
    normalButton.setTooltip (utf8 ("Prikaži detektirani tempo"));
    doubleButton.setTooltip (utf8 ("Prikaži dvostruko brži tempo"));
    copyButton.setTooltip (utf8 ("Kopiraj tonalitet i BPM u međuspremnik"));
    reanalyseButton.setTooltip (utf8 ("Ponovno analiziraj odabranu pjesmu"));
    halfButton.onClick = [this] { setBpmFactor (0.5); };
    normalButton.onClick = [this] { setBpmFactor (1.0); };
    doubleButton.onClick = [this] { setBpmFactor (2.0); };
    copyButton.onClick = [this] { copySelected(); };
    reanalyseButton.onClick = [this] { if (selectedId != 0) reanalyse (selectedId); };

    engine().addChangeListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (900, 560, 2400, 1600);
    setSize (juce::jlimit (900, 2400, processor.editorWidth), juce::jlimit (560, 1600, processor.editorHeight));

    listButton.setToggleState (processor.listVisible, juce::dontSendNotification);
    setListVisible (processor.listVisible);

    selectedId = player().getLoadedTrackId();
    refreshAll();
    startTimerHz (30);
}

OtkrivanjeEditor::~OtkrivanjeEditor()
{
    engine().removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void OtkrivanjeEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    // gornja traka
    auto top = getLocalBounds().removeFromTop (kToolbarH);
    g.drawImage (toolbarImage, top.toFloat(), juce::RectanglePlacement::stretchToFit);
    g.setColour (theme::outline);
    g.drawHorizontalLine (top.getBottom() - 1, 0.0f, (float) getWidth());
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());

    g.setOpacity (1.0f);
    g.drawImage (logoImage, juce::Rectangle<float> (9.0f, (float) (kToolbarH - 32) * 0.5f, 32.0f, 32.0f), juce::RectanglePlacement::centred);
    if (getWidth() >= titleMinWidth())
    {
        g.setColour (theme::text);
        g.setFont (theme::captionFont (12.5f));
        g.drawText ("OTKRIVANJE", juce::Rectangle<int> (48, 9, 110, 16), juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::captionFont (9.0f));
        g.drawText ("KEY  &  BPM", juce::Rectangle<int> (48, 24, 110, 12), juce::Justification::centredLeft);
    }

    // donja traka
    auto bottom = getLocalBounds().removeFromBottom (kBottomH);
    g.setOpacity (1.0f);
    g.drawImage (bottomImage, bottom.toFloat(), juce::RectanglePlacement::stretchToFit);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine (bottom.getY(), 0.0f, (float) getWidth());

    // vremenski zaslon (LCD)
    if (! timeArea.isEmpty())
    {
        auto lcd = timeArea.toFloat();
        g.setColour (juce::Colour (0xff070b12));
        g.fillRoundedRectangle (lcd, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (lcd.translated (0.0f, 1.0f), 4.0f, 1.0f);
        g.setColour (theme::outline);
        g.drawRoundedRectangle (lcd, 4.0f, 1.0f);

        const bool ready = player().getState() == PreviewPlayer::State::Ready;
        const double len = ready ? player().getLength() : display.getData().entry.result.durationSeconds;
        const double pos = ready ? player().getPosition() : 0.0;
        g.setFont (monoFont (15.0f));
        g.setColour (theme::playhead.withAlpha (ready ? 0.95f : 0.5f));
        g.drawText (formatTimeTenths (pos), lcd.withTrimmedRight (lcd.getWidth() * 0.45f), juce::Justification::centredRight, false);
        g.setColour (theme::screenFaint);
        g.setFont (monoFont (12.0f));
        g.drawText ("/ " + display::formatTime (len), lcd.withTrimmedLeft (lcd.getWidth() * 0.57f), juce::Justification::centredLeft, false);
    }

    // ikona zvučnika
    if (! volumeIconArea.isEmpty())
    {
        auto a = volumeIconArea.toFloat();
        juce::Path sp;
        const float cx = a.getX() + 2.0f, cy = a.getCentreY();
        sp.startNewSubPath (cx, cy - 3.0f);
        sp.lineTo (cx + 4.0f, cy - 3.0f);
        sp.lineTo (cx + 9.0f, cy - 7.0f);
        sp.lineTo (cx + 9.0f, cy + 7.0f);
        sp.lineTo (cx + 4.0f, cy + 3.0f);
        sp.lineTo (cx, cy + 3.0f);
        sp.closeSubPath();
        g.setColour (theme::textDim);
        g.fillPath (sp);
        juce::Path arc;
        arc.addCentredArc (cx + 10.0f, cy, 5.0f, 5.0f, 0.0f, 0.6f, 2.55f, true);
        g.strokePath (arc, juce::PathStrokeType (1.4f));
    }

    // status
    if (! statusArea.isEmpty())
    {
        g.setFont (theme::font (12.0f));
        g.setColour (theme::textDim);
        juce::String s;
        const auto st = player().getState();
        if (st == PreviewPlayer::State::Loading)
            s = utf8 ("Učitavam za reprodukciju...");
        else if (st == PreviewPlayer::State::Failed)
            s = utf8 ("Reprodukcija nije moguća: ") + player().getError();
        else
            s = lastStatus;
        g.drawFittedText (s, statusArea, juce::Justification::centred, 2);
    }
}

int OtkrivanjeEditor::titleMinWidth() const
{
    // naziv programa u traci samo kad ima dovoljno mjesta za izbornik pjesama
    return settingsButton.isVisible() ? 1180 : 1080;
}

void OtkrivanjeEditor::resized()
{
    processor.editorWidth = getWidth();
    processor.editorHeight = getHeight();

    // gornja traka
    {
        auto r = getLocalBounds().removeFromTop (kToolbarH).reduced (8, 9);
        r.removeFromLeft (getWidth() >= titleMinWidth() ? 150 : 40);

        rangeBox.setBounds (r.removeFromRight (settingsButton.isVisible() ? 104 : 116));
        r.removeFromRight (6);
        notationBox.setBounds (r.removeFromRight (settingsButton.isVisible() ? 132 : 148));
        r.removeFromRight (6);
        listButton.setBounds (r.removeFromRight (62));
        r.removeFromRight (14);

        if (settingsButton.isVisible())
        {
            settingsButton.setBounds (r.removeFromRight (72));
            r.removeFromRight (4);
        }
        clearButton.setBounds (r.removeFromRight (58));
        r.removeFromRight (4);
        exportButton.setBounds (r.removeFromRight (46));
        r.removeFromRight (4);
        addFolderButton.setBounds (r.removeFromRight (64));
        r.removeFromRight (4);
        addFilesButton.setBounds (r.removeFromRight (84));
        r.removeFromRight (14);

        prevButton.setBounds (r.removeFromLeft (26));
        r.removeFromLeft (3);
        nextButton.setBounds (r.removeFromRight (26));
        r.removeFromRight (3);
        trackBox.setBounds (r);
    }

    // donja traka
    {
        auto r = getLocalBounds().removeFromBottom (kBottomH).reduced (12, 0);
        const int bh = 30, bw = 76;
        auto row = r.withSizeKeepingCentre (r.getWidth(), bh);
        playButton.setBounds (row.removeFromLeft (bw));
        row.removeFromLeft (6);
        stopButton.setBounds (row.removeFromLeft (bw));
        row.removeFromLeft (14);
        clickButton.setBounds (row.removeFromLeft (bw));
        row.removeFromLeft (14);
        timeArea = row.removeFromLeft (148).reduced (0, 1);
        row.removeFromLeft (16);
        volumeIconArea = row.removeFromLeft (24);
        volume.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (14);

        reanalyseButton.setBounds (row.removeFromRight (66).reduced (0, 3));
        row.removeFromRight (4);
        copyButton.setBounds (row.removeFromRight (70).reduced (0, 3));
        row.removeFromRight (12);
        doubleButton.setBounds (row.removeFromRight (40).reduced (0, 3));
        row.removeFromRight (2);
        normalButton.setBounds (row.removeFromRight (40).reduced (0, 3));
        row.removeFromRight (2);
        halfButton.setBounds (row.removeFromRight (40).reduced (0, 3));
        row.removeFromRight (10);
        statusArea = row;
    }

    // sredina
    auto mid = getLocalBounds().withTrimmedTop (kToolbarH).withTrimmedBottom (kBottomH);
    values.setBounds (mid.removeFromBottom (kValuesH));
    display.setBounds (mid.reduced (6, 4));

    auto screen = display.getScreenArea().translated (display.getX(), display.getY());
    trackTable.setBounds (screen.withWidth (juce::jlimit (300, 480, (int) (screen.getWidth() * 0.42))));
    setListVisible (processor.listVisible);
}

bool OtkrivanjeEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        playSelected();
        return true;
    }
    if (key == juce::KeyPress::homeKey)
    {
        player().stop();
        return true;
    }
    if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey)
    {
        if (player().getState() == PreviewPlayer::State::Ready)
            seek (player().getPosition() + (key == juce::KeyPress::leftKey ? -5.0 : 5.0));
        return true;
    }
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
    {
        stepTrack (key == juce::KeyPress::upKey ? -1 : 1);
        return true;
    }
    if (key == juce::KeyPress ('c', juce::ModifierKeys::commandModifier, 0))
    {
        copySelected();
        return true;
    }
    return false;
}

void OtkrivanjeEditor::setListVisible (bool visible)
{
    processor.listVisible = visible;
    trackTable.setVisible (visible);
    if (visible)
        trackTable.toFront (false);
    display.setLeftInset (visible ? trackTable.getRight() - display.getX() - display.getScreenArea().getX() : 0);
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
    display.setDragOver (true);
}

void OtkrivanjeEditor::fileDragExit (const juce::StringArray&)
{
    display.setDragOver (false);
}

void OtkrivanjeEditor::filesDropped (const juce::StringArray& files, int, int)
{
    display.setDragOver (false);

    // zapamti mapu s pjesmama (za mapu: nju samu, za datoteku: mapu u kojoj je)
    if (! files.isEmpty())
    {
        const juce::File first (files[0]);
        appSettings->setFolder (AppSettings::audioFolderKey, first.isDirectory() ? first : first.getParentDirectory());
    }
    const auto before = engine().snapshot();
    engine().addPaths (files);
    const auto after = engine().snapshot();

    // odaberi prvu novu pjesmu
    for (const auto& t : after)
        if (std::none_of (before.begin(), before.end(), [&t] (const TrackEntry& b) { return b.id == t.id; }))
        {
            selectedId = t.id;
            break;
        }
    refreshAll();
    ensurePlayerHasSelection (false);
}

void OtkrivanjeEditor::chooseFiles (bool folders)
{
    const auto chooserFlags = juce::FileBrowserComponent::openMode
                     | (folders ? juce::FileBrowserComponent::canSelectDirectories
                                : (juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems));

    // dijalog se otvara u mapi iz koje je zadnji put uzeta pjesma
    const auto start = appSettings->getFolder (AppSettings::audioFolderKey,
                                               juce::File::getSpecialLocation (juce::File::userMusicDirectory));

    chooser = std::make_unique<juce::FileChooser> (folders ? utf8 ("Odaberi mapu s glazbom") : utf8 ("Odaberi audio datoteke"),
                                                   start,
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

    const auto csvFolder = appSettings->getFolder (AppSettings::csvFolderKey,
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
    chooser = std::make_unique<juce::FileChooser> ("Spremi CSV", csvFolder.getChildFile ("otkrivanje.csv"), "*.csv");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file == juce::File())
            return;
        if (! file.hasFileExtension ("csv"))
            file = file.withFileExtension ("csv");
        appSettings->setFolder (AppSettings::csvFolderKey, file.getParentDirectory());
        if (! file.replaceWithText (engine().toCsv(), false, false, "\r\n"))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Otkrivanje",
                                                    utf8 ("Datoteku nije moguće spremiti:\n") + file.getFullPathName());
    });
}

void OtkrivanjeEditor::selectionChanged (int id)
{
    if (id == selectedId)
        return;
    selectedId = id;
    ensurePlayerHasSelection (player().isPlaying());
    refreshAll();
}

void OtkrivanjeEditor::ensurePlayerHasSelection (bool autoPlay)
{
    if (selectedId == 0)
        return;
    if (player().getLoadedTrackId() == selectedId)
        return;
    TrackEntry t;
    if (engine().getTrack (selectedId, t))
        player().load (selectedId, t.file, autoPlay);
}

void OtkrivanjeEditor::playSelected()
{
    if (selectedId == 0)
        return;
    if (player().getLoadedTrackId() != selectedId || player().getState() == PreviewPlayer::State::Failed)
    {
        TrackEntry t;
        if (engine().getTrack (selectedId, t))
            player().load (selectedId, t.file, true);
        return;
    }
    if (player().getState() == PreviewPlayer::State::Loading)
    {
        TrackEntry t;
        if (engine().getTrack (selectedId, t))
            player().load (selectedId, t.file, true);
        return;
    }
    player().togglePlay();
    updateTransportButtons();
}

void OtkrivanjeEditor::seek (double seconds)
{
    player().setPosition (seconds);
    display.setPlayback (player().getPosition(), player().isPlaying(), player().getState() == PreviewPlayer::State::Ready);
    repaint (timeArea);
}

void OtkrivanjeEditor::stepTrack (int delta)
{
    if (trackBoxIds.empty())
        return;
    auto it = std::find (trackBoxIds.begin(), trackBoxIds.end(), selectedId);
    int idx = it == trackBoxIds.end() ? 0 : (int) (it - trackBoxIds.begin()) + delta;
    idx = juce::jlimit (0, (int) trackBoxIds.size() - 1, idx);
    selectionChanged (trackBoxIds[(size_t) idx]);
}

void OtkrivanjeEditor::showTrackMenu (int id)
{
    TrackEntry t;
    if (! engine().getTrack (id, t))
        return;

    juce::PopupMenu m;
    m.addItem (5, utf8 ("Reproduciraj"));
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
            case 5: selectionChanged (id); if (! player().isPlaying()) playSelected(); break;
            default: break;
        }
    });
}

void OtkrivanjeEditor::removeTrack (int id)
{
    if (player().getLoadedTrackId() == id)
        player().unload();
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

void OtkrivanjeEditor::updateTransportButtons()
{
    const bool playing = player().isPlaying();
    playButton.setToggleState (playing, juce::dontSendNotification);
    stopButton.setToggleState (false, juce::dontSendNotification);
}

void OtkrivanjeEditor::timerCallback()
{
    const bool ready = player().getState() == PreviewPlayer::State::Ready;
    const bool playing = player().isPlaying();
    const double pos = player().getPosition();
    display.setPlayback (pos, playing, ready && player().getLoadedTrackId() == selectedId);

    if (playing != lastPlaying || std::abs (pos - lastPosition) > 0.04)
    {
        lastPlaying = playing;
        lastPosition = pos;
        updateTransportButtons();
        repaint (timeArea);
        repaint (statusArea);
    }

    const double host = processor.getHostBpm();
    if (std::abs (host - lastHostBpm) > 1e-6)
    {
        lastHostBpm = host;
        refreshAll();
    }
}

juce::String OtkrivanjeEditor::statusText (const std::vector<TrackEntry>& snap) const
{
    int done = 0, failed = 0;
    for (const auto& t : snap)
    {
        if (t.status == TrackEntry::Status::Done)
            ++done;
        else if (t.status == TrackEntry::Status::Failed)
            ++failed;
    }
    const int total = (int) snap.size();
    if (total == 0)
        return {};
    if (done + failed < total)
        return "Analiziram " + juce::String (done + failed + 1) + " / " + juce::String (total);
    return juce::String (done) + " / " + juce::String (total) + utf8 (" analizirano")
         + (failed > 0 ? ", " + juce::String (failed) + utf8 (" s greškom") : juce::String());
}

void OtkrivanjeEditor::refreshAll()
{
    const auto snap = engine().snapshot();
    const auto s = engine().getSettings();

    if (selectedId != 0 && std::none_of (snap.begin(), snap.end(), [this] (const TrackEntry& t) { return t.id == selectedId; }))
        selectedId = 0;
    if (selectedId == 0 && ! snap.empty())
        selectedId = snap.front().id;

    // padajući izbornik pjesama (obnavlja se samo kad se promijeni sadržaj)
    {
        std::vector<int> ids;
        juce::StringArray items;
        for (size_t i = 0; i < snap.size(); ++i)
        {
            const auto& t = snap[i];
            juce::String item = juce::String ((int) i + 1) + ".  " + t.file.getFileNameWithoutExtension();
            if (t.status == TrackEntry::Status::Done)
            {
                juce::StringArray bits;
                if (t.result.key.valid)
                    bits.add (display::keyText (t.result.key.tonic, t.result.key.minor, processor.notation));
                if (t.result.tempo.valid)
                    bits.add (display::formatBpm (display::effectiveBpm (t, s)));
                if (! bits.isEmpty())
                    item << utf8 ("   \xe2\x80\x94   ") << bits.joinIntoString (utf8 ("  \xc2\xb7  "));
            }
            ids.push_back (t.id);
            items.add (item);
        }

        juce::StringArray current;
        for (int i = 0; i < trackBox.getNumItems(); ++i)
            current.add (trackBox.getItemText (i));
        if (current != items || ids != trackBoxIds)
        {
            trackBox.clear (juce::dontSendNotification);
            trackBox.addItemList (items, 1);
            trackBoxIds = ids;
        }
        auto it = std::find (trackBoxIds.begin(), trackBoxIds.end(), selectedId);
        if (it != trackBoxIds.end())
            trackBox.setSelectedItemIndex ((int) (it - trackBoxIds.begin()), juce::dontSendNotification);
        else
            trackBox.setSelectedId (0, juce::dontSendNotification);
    }

    trackTable.refresh (snap, s, processor.notation);
    trackTable.selectId (selectedId);

    DisplayData d;
    d.settings = s;
    d.notation = processor.notation;
    d.hostBpm = processor.getHostBpm();
    d.numTracks = (int) snap.size();
    lastStatus = statusText (snap);
    d.status = (! snap.empty() && engine().isBusy()) ? lastStatus : juce::String();
    for (const auto& t : snap)
        if (t.id == selectedId)
        {
            d.hasTrack = true;
            d.entry = t;
        }

    const bool done = d.hasTrack && d.entry.status == TrackEntry::Status::Done;
    if (done)
    {
        d.effBpm = display::effectiveBpm (d.entry, s);
        d.beats = display::displayBeats (d.entry, d.effBpm);
    }
    ensurePlayerHasSelection (false);
    if (player().getLoadedTrackId() == selectedId)
        player().setBeats (d.beats);

    const bool tempoOk = done && d.entry.result.tempo.valid;
    for (auto* b : { &halfButton, &normalButton, &doubleButton })
        b->setEnabled (tempoOk);
    halfButton.setToggleState (tempoOk && d.entry.bpmFactor < 0.75, juce::dontSendNotification);
    normalButton.setToggleState (tempoOk && d.entry.bpmFactor >= 0.75 && d.entry.bpmFactor <= 1.5, juce::dontSendNotification);
    doubleButton.setToggleState (tempoOk && d.entry.bpmFactor > 1.5, juce::dontSendNotification);
    copyButton.setEnabled (done);
    reanalyseButton.setEnabled (d.hasTrack && (d.entry.status == TrackEntry::Status::Done || d.entry.status == TrackEntry::Status::Failed));
    prevButton.setEnabled (snap.size() > 1);
    nextButton.setEnabled (snap.size() > 1);
    playButton.setEnabled (d.hasTrack);
    stopButton.setEnabled (d.hasTrack);

    values.setData (d);
    display.setData (std::move (d));
    repaint();
}
