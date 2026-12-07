#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace otk::theme
{
    const juce::Colour background   { 0xff101217 };
    const juce::Colour panel        { 0xff1a1d24 };
    const juce::Colour panelRaised  { 0xff232731 };
    const juce::Colour outline      { 0xff2e3340 };
    const juce::Colour text         { 0xffe9ebf1 };
    const juce::Colour textDim      { 0xff8b91a1 };
    const juce::Colour keyAccent    { 0xff4fd1c5 };
    const juce::Colour bpmAccent    { 0xfff6ad55 };
    const juce::Colour danger       { 0xfff56565 };
    const juce::Colour selection    { 0xff2b3a4a };

    /** Boja tonaliteta prema Camelot kotaču (susjedni tonaliteti imaju slične boje). */
    inline juce::Colour camelotColour (int camelotNumber, bool minor)
    {
        const float hue = (float) ((camelotNumber - 1) % 12) / 12.0f;
        return juce::Colour::fromHSV (hue, minor ? 0.55f : 0.45f, minor ? 0.85f : 0.95f, 1.0f);
    }

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel()
        {
            setColourScheme ({ background, panel, panelRaised, outline, text, keyAccent, juce::Colours::black, panelRaised, text });

            setColour (juce::ResizableWindow::backgroundColourId, background);
            setColour (juce::TextButton::buttonColourId, panelRaised);
            setColour (juce::TextButton::buttonOnColourId, bpmAccent.withAlpha (0.35f));
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, text);
            setColour (juce::ComboBox::backgroundColourId, panelRaised);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::PopupMenu::backgroundColourId, panel);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, selection);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::ListBox::backgroundColourId, panel);
            setColour (juce::ListBox::outlineColourId, outline);
            setColour (juce::TableHeaderComponent::backgroundColourId, panelRaised);
            setColour (juce::TableHeaderComponent::textColourId, textDim);
            setColour (juce::TableHeaderComponent::outlineColourId, outline);
            setColour (juce::ScrollBar::thumbColourId, outline.brighter (0.3f));
            setColour (juce::Label::textColourId, text);
            setColour (juce::TooltipWindow::backgroundColourId, panelRaised);
            setColour (juce::TooltipWindow::textColourId, text);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                                   bool highlighted, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            auto c = b.getToggleState() ? findColour (juce::TextButton::buttonOnColourId) : bg;
            if (down)
                c = c.brighter (0.15f);
            else if (highlighted)
                c = c.brighter (0.08f);
            g.setColour (c);
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (b.getToggleState() ? bpmAccent : outline);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
        }
    };
}
