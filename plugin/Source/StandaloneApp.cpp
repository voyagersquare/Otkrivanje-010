// Samostalni program (Otkrivanje.exe): vlastiti prozor umjesto JUCE-ova zadanog.
//  - nema gumba "Options" u naslovnoj traci; postavke zvuka otvara gumb "Postavke" u sučelju
//  - crna (zatamnjeno staklo) naslovna traka
//  - postavke zvuka podržavaju ASIO (ako je program preveden s ASIO SDK-om), WASAPI i DirectSound

#include "PluginProcessor.h"
#include "Theme.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace
{

juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }

/** Hrvatski prijevod JUCE-ovih tekstova u postavkama zvuka. */
void installCroatianStrings()
{
    const char* pairs[][2] = {
        { "Audio device type:", "Vrsta upravljačkog programa:" },
        { "Output:", "Izlaz:" },
        { "Input:", "Ulaz:" },
        { "Device:", "Uređaj:" },
        { "Sample rate:", "Frekvencija uzorkovanja:" },
        { "Audio buffer size:", "Veličina buffera:" },
        { "Active output channels:", "Aktivni izlazni kanali:" },
        { "Active input channels:", "Aktivni ulazni kanali:" },
        { "Test", "Test" },
        { "Plays a test tone", "Pušta probni ton" },
        { "Control Panel", "Upravljačka ploča" },
        { "Opens the device's own control panel", "Otvara upravljačku ploču uređaja (ASIO)" },
        { "Reset Device", "Ponovno pokreni uređaj" },
        { "Resets the audio interface - sometimes needed after changing a device's properties in its custom control panel",
          "Ponovno pokreće zvučnu karticu - ponekad potrebno nakon promjena u njezinoj upravljačkoj ploči" },
        { "Show advanced settings...", "Napredne postavke..." },
        { "Error when trying to open audio device!", "Greška pri otvaranju zvučnog uređaja!" },
        { "(no audio output channels found)", "(nema izlaznih kanala)" },
        { "(no audio input channels found)", "(nema ulaznih kanala)" },
        { "none", "nijedan" },
        { "OK", "U redu" },
    };

    juce::String text ("language: Croatian\ncountries: hr\n\n");
    for (const auto& p : pairs)
        text << "\"" << p[0] << "\" = \"" << utf8 (p[1]) << "\"\n";
    juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (text, false));
}

/** Izgled cijelog programa: tema sučelja + crna naslovna traka prozora i dijaloga. */
class AppLookAndFeel final : public otk::theme::LookAndFeel
{
public:
    AppLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff1b1e23));
        setColour (juce::DocumentWindow::textColourId, otk::theme::textDim);
        setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15181c));
        setColour (juce::ListBox::outlineColourId, otk::theme::outline);
        setColour (juce::ToggleButton::tickColourId, otk::theme::keyAccent);
        setColour (juce::ToggleButton::tickDisabledColourId, otk::theme::textDim);
        setColour (juce::ToggleButton::textColourId, otk::theme::text);
        logo = OTK_IMAGE (logo_png);
    }

    void drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g, int w, int h,
                                     int titleSpaceX, int titleSpaceW, const juce::Image*, bool) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h);

        // zatamnjeno crno staklo: blagi prijelaz, odsjaj u gornjoj polovici i tanka svijetla crta na vrhu
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff141619), 0.0f, 0.0f, juce::Colour (0xff030304), 0.0f, (float) h, false));
        g.fillRect (r);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.055f), 0.0f, 0.0f,
                                                 juce::Colours::white.withAlpha (0.0f), 0.0f, (float) h * 0.55f, false));
        g.fillRect (r.withHeight ((float) h * 0.55f));
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawHorizontalLine (0, 0.0f, (float) w);
        g.setColour (juce::Colours::black);
        g.drawHorizontalLine (h - 1, 0.0f, (float) w);

        const bool active = window.isActiveWindow();
        auto textArea = juce::Rectangle<int> (titleSpaceX, 0, titleSpaceW, h);

        if (logo.isValid())
        {
            const auto icon = juce::Rectangle<float> ((float) titleSpaceX + 2.0f, ((float) h - 18.0f) * 0.5f, 18.0f, 18.0f);
            g.setOpacity (active ? 1.0f : 0.6f);
            g.drawImage (logo, icon, juce::RectanglePlacement::centred);
            g.setOpacity (1.0f);
            textArea.removeFromLeft (26);
        }

        g.setColour (otk::theme::text.withAlpha (active ? 0.85f : 0.5f));
        g.setFont (otk::theme::captionFont (11.5f));
        g.drawText (window.getName().toUpperCase(), textArea, juce::Justification::centredLeft, true);
    }

    juce::Button* createDocumentWindowButton (int buttonType) override
    {
        return new TitleButton (buttonType);
    }

    void positionDocumentWindowButtons (juce::DocumentWindow&, int titleBarX, int titleBarY, int titleBarW, int titleBarH,
                                        juce::Button* minimiseButton, juce::Button* maximiseButton, juce::Button* closeButton,
                                        bool) override
    {
        const int bw = 44;
        int x = titleBarX + titleBarW;
        for (auto* b : { closeButton, maximiseButton, minimiseButton })
            if (b != nullptr)
            {
                x -= bw;
                b->setBounds (x, titleBarY, bw, titleBarH);
            }
    }

private:
    /** Gumbi naslovne trake u stilu Windowsa 11, na crnoj podlozi. */
    class TitleButton final : public juce::Button
    {
    public:
        explicit TitleButton (int t) : juce::Button ("titlebar"), type (t)
        {
            setWantsKeyboardFocus (false);
            setTooltip (t == juce::DocumentWindow::closeButton ? utf8 ("Zatvori")
                      : t == juce::DocumentWindow::minimiseButton ? utf8 ("Smanji") : utf8 ("Povećaj"));
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const bool close = type == juce::DocumentWindow::closeButton;
            if (over || down)
            {
                g.setColour (close ? juce::Colour (down ? 0xffa8121c : 0xffc42b1c)
                                   : juce::Colours::white.withAlpha (down ? 0.14f : 0.09f));
                g.fillRect (getLocalBounds());
            }

            const auto c = getLocalBounds().toFloat().getCentre();
            g.setColour ((over && close) ? juce::Colours::white : otk::theme::text.withAlpha (0.8f));
            const float s = 5.0f;
            if (close)
            {
                g.drawLine (c.x - s, c.y - s, c.x + s, c.y + s, 1.1f);
                g.drawLine (c.x - s, c.y + s, c.x + s, c.y - s, 1.1f);
            }
            else if (type == juce::DocumentWindow::minimiseButton)
            {
                g.drawLine (c.x - s, c.y, c.x + s, c.y, 1.1f);
            }
            else
            {
                g.drawRect (juce::Rectangle<float> (2.0f * s, 2.0f * s).withCentre (c), 1.1f);
            }
        }

    private:
        int type;
    };

    juce::Image logo;
};

/** Prozor programa: JUCE-ov StandaloneFilterWindow bez gumba "Options". */
class MainWindow final : public juce::StandaloneFilterWindow
{
public:
    MainWindow (const juce::String& title, std::unique_ptr<juce::StandalonePluginHolder> holder)
        : juce::StandaloneFilterWindow (title, juce::Colours::black, std::move (holder))
    {
        setTitleBarHeight (32);
        setTitleBarButtonsRequired (juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton, false);
        hideOptionsButton();
    }

    void resized() override
    {
        juce::StandaloneFilterWindow::resized();
        hideOptionsButton();
    }

private:
    void hideOptionsButton()
    {
        for (auto* child : getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (child))
                if (b->getButtonText() == "Options")
                    b->setVisible (false);
    }
};

/** Sadržaj dijaloga s postavkama zvuka. */
class AudioSettingsContent final : public juce::Component
{
public:
    AudioSettingsContent (juce::StandalonePluginHolder& h)
        : holder (h),
          selector (h.deviceManager, 0, 0, 1, 2, false, false, true, false)
    {
        addAndMakeVisible (selector);

        note.setText (utf8 ("Za najmanje kašnjenje odaberi ASIO (npr. upravljački program zvučne kartice ili ASIO4ALL). "
                            "Postavke se pamte."), juce::dontSendNotification);
        note.setColour (juce::Label::textColourId, otk::theme::textDim);
        note.setFont (otk::theme::font (12.5f));
        note.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (note);

        setSize (520, 420);
    }

    ~AudioSettingsContent() override
    {
        holder.saveAudioDeviceState();
        if (holder.settings != nullptr)
            if (auto* props = dynamic_cast<juce::PropertiesFile*> (holder.settings.get()))
                props->saveIfNeeded();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1b1e23));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        note.setBounds (r.removeFromBottom (36));
        selector.setBounds (r);
    }

private:
    juce::StandalonePluginHolder& holder;
    juce::AudioDeviceSelectorComponent selector;
    juce::Label note;
};

//==============================================================================

class OtkrivanjeStandaloneApp final : public juce::JUCEApplication
{
public:
    OtkrivanjeStandaloneApp()
    {
        juce::PropertiesFile::Options options;
        options.applicationName     = juce::CharPointer_UTF8 (JucePlugin_Name);
        options.filenameSuffix      = ".settings";
        options.osxLibrarySubFolder = "Application Support";
       #if JUCE_LINUX || JUCE_BSD
        options.folderName          = "~/.config";
       #else
        options.folderName          = "";
       #endif
        appProperties.setStorageParameters (options);
    }

    const juce::String getApplicationName() override           { return juce::CharPointer_UTF8 (JucePlugin_Name); }
    const juce::String getApplicationVersion() override        { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override                 { return true; }
    void anotherInstanceStarted (const juce::String&) override {}

    void initialise (const juce::String&) override
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        installCroatianStrings();

        // samo izlaz (stereo): program ne koristi ulaz zvučne kartice
        juce::Array<juce::StandalonePluginHolder::PluginInOuts> channels;
        channels.add ({ 0, 2 });
        auto holder = std::make_unique<juce::StandalonePluginHolder> (appProperties.getUserSettings(), false,
                                                                      juce::String(), nullptr, channels, false);

        // gumb "Postavke" u sučelju otvara postavke zvuka (mora biti postavljeno prije stvaranja sučelja)
        if (auto* proc = dynamic_cast<OtkrivanjeProcessor*> (holder->processor.get()))
            proc->showAudioSettings = [this] { showAudioSettings(); };

        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        {
            pluginHolder = std::move (holder);
            return;
        }

        mainWindow = std::make_unique<MainWindow> (getApplicationName(), std::move (holder));
        mainWindow->setVisible (true);
    }

    void shutdown() override
    {
        settingsDialog.deleteAndZero();
        pluginHolder = nullptr;
        mainWindow = nullptr;
        appProperties.saveIfNeeded();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        juce::LocalisedStrings::setCurrentMappings (nullptr);
    }

    void systemRequestedQuit() override
    {
        if (pluginHolder != nullptr)
            pluginHolder->savePluginState();
        if (mainWindow != nullptr)
            mainWindow->getPluginHolder()->savePluginState();

        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
        {
            juce::Timer::callAfterDelay (100, []
            {
                if (auto app = juce::JUCEApplicationBase::getInstance())
                    app->systemRequestedQuit();
            });
        }
        else
        {
            quit();
        }
    }

private:
    void showAudioSettings()
    {
        auto* holder = mainWindow != nullptr ? mainWindow->getPluginHolder() : pluginHolder.get();
        if (holder == nullptr)
            return;

        if (settingsDialog != nullptr)
        {
            settingsDialog->toFront (true);
            return;
        }

        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new AudioSettingsContent (*holder));
        o.dialogTitle = "Postavke zvuka";
        o.dialogBackgroundColour = juce::Colours::black;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = false;
        o.resizable = true;
        o.componentToCentreAround = mainWindow.get();

        auto* dw = o.create();
        dw->setTitleBarHeight (30);
        dw->setResizeLimits (440, 340, 1000, 900);
        dw->enterModalState (true, nullptr, true);
        settingsDialog = dw;
    }

    AppLookAndFeel lookAndFeel;
    juce::ApplicationProperties appProperties;
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder;
    juce::Component::SafePointer<juce::DialogWindow> settingsDialog;
};

} // namespace

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new OtkrivanjeStandaloneApp();
}
