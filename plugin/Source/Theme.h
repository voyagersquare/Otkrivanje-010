#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "OtkAssets.h"

namespace otk::theme
{
    // osnovne boje (tamno sučelje, plavi zaslon u stilu studijske opreme)
    const juce::Colour background   { 0xff17191d };
    const juce::Colour panel        { 0xff1e2126 };
    const juce::Colour panelRaised  { 0xff2a2e35 };
    const juce::Colour outline      { 0xff0b0c0e };
    const juce::Colour text         { 0xffe9edf3 };
    const juce::Colour textDim      { 0xff8a93a3 };
    const juce::Colour keyAccent    { 0xff5fd4ff };
    const juce::Colour bpmAccent    { 0xffffb35c };
    const juce::Colour danger       { 0xffff6b6b };
    const juce::Colour selection    { 0xff2c4466 };

    // zaslon
    const juce::Colour screenText   { 0xfff1f6ff };
    const juce::Colour screenDim    { 0xff8fa6c8 };
    const juce::Colour screenFaint  { 0xff587499 };
    const juce::Colour screenGrid   { 0x18c8dcff };
    const juce::Colour playhead     { 0xff7fe3ff };

    /** Boja tonaliteta prema Camelot kotaču (susjedni tonaliteti imaju slične boje). */
    inline juce::Colour camelotColour (int camelotNumber, bool minor)
    {
        const float hue = (float) ((camelotNumber - 1) % 12) / 12.0f;
        return juce::Colour::fromHSV (hue, minor ? 0.55f : 0.45f, minor ? 0.95f : 1.0f, 1.0f);
    }

    //==========================================================================
    // fontovi Inter (ugrađeni u plugin)

    struct Typefaces
    {
        juce::Typeface::Ptr regular, semibold, displayLight;

        static const Typefaces& get()
        {
            static const Typefaces t;
            return t;
        }

    private:
        Typefaces()
            : regular (juce::Typeface::createSystemTypefaceFor (OtkAssets::InterRegular_otf, (size_t) OtkAssets::InterRegular_otfSize)),
              semibold (juce::Typeface::createSystemTypefaceFor (OtkAssets::InterSemiBold_otf, (size_t) OtkAssets::InterSemiBold_otfSize)),
              displayLight (juce::Typeface::createSystemTypefaceFor (OtkAssets::InterDisplayLight_otf, (size_t) OtkAssets::InterDisplayLight_otfSize))
        {
        }
    };

    inline juce::Font font (float height, bool bold = false)
    {
        const auto& t = Typefaces::get();
        auto tf = bold ? t.semibold : t.regular;
        if (tf == nullptr)
            return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
        return juce::Font (juce::FontOptions (tf).withHeight (height));
    }

    /** Veliki, tanki font za tonalitet i BPM. */
    inline juce::Font displayFont (float height)
    {
        const auto& t = Typefaces::get();
        if (t.displayLight == nullptr)
            return font (height);
        return juce::Font (juce::FontOptions (t.displayLight).withHeight (height));
    }

    /** Tekst s razmakom između slova (za male naslove). */
    inline juce::Font captionFont (float height)
    {
        return font (height, true).withExtraKerningFactor (0.12f);
    }

    //==========================================================================
    // slike (renderirane u Blenderu, 2x rezolucija)

    inline juce::Image image (const char* data, int size)
    {
        return juce::ImageCache::getFromMemory (data, size);
    }

    #define OTK_IMAGE(name) ::otk::theme::image (OtkAssets::name, OtkAssets::name##Size)

    /** Crta sliku razvučenu po principu "9-slice": rubovi (border u pikselima slike) ostaju neiskrivljeni. */
    inline void drawNineSlice (juce::Graphics& g, const juce::Image& img, juce::Rectangle<int> dest, int border, float imageScale = 2.0f)
    {
        if (! img.isValid() || dest.isEmpty())
            return;
        const int iw = img.getWidth(), ih = img.getHeight();
        const int b = border;
        const int d = juce::roundToInt ((float) border / imageScale);
        const int sx[4] = { 0, b, iw - b, iw };
        const int sy[4] = { 0, b, ih - b, ih };
        const int dx[4] = { dest.getX(), dest.getX() + d, dest.getRight() - d, dest.getRight() };
        const int dy[4] = { dest.getY(), dest.getY() + d, dest.getBottom() - d, dest.getBottom() };
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 3; ++x)
                if (dx[x + 1] > dx[x] && dy[y + 1] > dy[y])
                    g.drawImage (img, dx[x], dy[y], dx[x + 1] - dx[x], dy[y + 1] - dy[y],
                                 sx[x], sy[y], sx[x + 1] - sx[x], sy[y + 1] - sy[y]);
    }

    //==========================================================================

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            if (auto tf = Typefaces::get().regular)
                setDefaultSansSerifTypeface (tf);

            setColourScheme ({ background, panel, panelRaised, outline, text, keyAccent, juce::Colours::black, panelRaised, text });

            setColour (juce::ResizableWindow::backgroundColourId, background);
            setColour (juce::TextButton::buttonColourId, panelRaised);
            setColour (juce::TextButton::buttonOnColourId, selection);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, keyAccent);
            setColour (juce::ComboBox::backgroundColourId, panelRaised);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff22262c));
            setColour (juce::PopupMenu::highlightedBackgroundColourId, selection);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::ListBox::backgroundColourId, juce::Colour (0xf0101827));
            setColour (juce::ListBox::outlineColourId, outline);
            setColour (juce::TableHeaderComponent::backgroundColourId, juce::Colour (0xff1a2333));
            setColour (juce::TableHeaderComponent::textColourId, screenDim);
            setColour (juce::TableHeaderComponent::outlineColourId, juce::Colour (0xff0d1420));
            setColour (juce::ScrollBar::thumbColourId, screenFaint);
            setColour (juce::Label::textColourId, text);
            setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff22262c));
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, outline);
            setColour (juce::Slider::thumbColourId, text);
            setColour (juce::Slider::trackColourId, keyAccent);
            setColour (juce::Slider::backgroundColourId, outline);
        }

        /** Gumbi alatne trake: tamni, zaobljeni, s finim odsjajem na vrhu. */
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                   bool highlighted, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();
            auto top = juce::Colour (0xff3a3f48), bottom = juce::Colour (0xff25292f);
            if (on)
            {
                top = juce::Colour (0xff2d4a6e);
                bottom = juce::Colour (0xff1d3250);
            }
            if (down)
                std::swap (top, bottom);
            else if (highlighted)
            {
                top = top.brighter (0.12f);
                bottom = bottom.brighter (0.12f);
            }
            g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3.0f, r.getRight() - 3.0f);
            g.setColour (outline);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
        {
            return font (juce::jmin (13.0f, (float) buttonHeight * 0.52f));
        }

        void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
            const bool hot = box.isMouseOver (true);
            auto top = juce::Colour (0xff353a43), bottom = juce::Colour (0xff22262c);
            if (hot)
            {
                top = top.brighter (0.1f);
                bottom = bottom.brighter (0.1f);
            }
            g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3.0f, r.getRight() - 3.0f);
            g.setColour (outline);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);

            // dvostruka strelica (gore/dolje)
            const float cx = (float) width - 12.0f, cy = (float) height * 0.5f;
            juce::Path p;
            p.addTriangle (cx - 3.5f, cy - 1.5f, cx + 3.5f, cy - 1.5f, cx, cy - 6.0f);
            p.addTriangle (cx - 3.5f, cy + 1.5f, cx + 3.5f, cy + 1.5f, cx, cy + 6.0f);
            g.setColour (textDim);
            g.fillPath (p);
        }

        juce::Font getComboBoxFont (juce::ComboBox& box) override
        {
            return font (juce::jmin (13.0f, (float) box.getHeight() * 0.52f));
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }

        juce::Font getPopupMenuFont() override { return font (14.0f); }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                               float, float, juce::Slider::SliderStyle, juce::Slider&) override
        {
            const float cy = (float) y + (float) height * 0.5f;
            auto track = juce::Rectangle<float> ((float) x, cy - 2.0f, (float) width, 4.0f);
            g.setColour (juce::Colour (0xff0b0c0e));
            g.fillRoundedRectangle (track.expanded (0.0f, 1.0f), 3.0f);
            g.setColour (keyAccent.withAlpha (0.8f));
            g.fillRoundedRectangle (track.withRight (sliderPos), 2.0f);
            const auto knob = juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ sliderPos, cy });
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe8ebf0), 0.0f, knob.getY(), juce::Colour (0xff9aa1ab), 0.0f, knob.getBottom(), false));
            g.fillEllipse (knob);
            g.setColour (outline);
            g.drawEllipse (knob, 1.0f);
        }

        void drawTooltip (juce::Graphics& g, const juce::String& textToShow, int width, int height) override
        {
            g.fillAll (findColour (juce::TooltipWindow::backgroundColourId));
            g.setColour (findColour (juce::TooltipWindow::outlineColourId));
            g.drawRect (0, 0, width, height);
            g.setColour (text);
            g.setFont (font (13.0f));
            g.drawFittedText (textToShow, juce::Rectangle<int> (width, height).reduced (6, 3), juce::Justification::centredLeft, 4);
        }

        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
        {
            const int textW = juce::GlyphArrangement::getStringWidthInt (font (13.0f), tipText);
            const int w = juce::jmin (360, textW + 16);
            const int lines = juce::jmax (1, textW / 344 + 1);
            const int h = 8 + lines * 17;
            return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                         screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6,
                                         w, h).constrainedWithin (parentArea);
        }
    };
}
