#pragma once

#include <juce_data_structures/juce_data_structures.h>

namespace otk
{

/** Postavke koje vrijede za program i za plugin (npr. zadnja mapa s pjesmama).
    Spremaju se u %APPDATA%\Otkrivanje\Otkrivanje.prefs. Koristi se preko juce::SharedResourcePointer. */
class AppSettings
{
public:
    AppSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Otkrivanje";
        o.filenameSuffix = ".prefs";
        o.folderName = "Otkrivanje";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = 0; // sprema odmah, bez timera
        file = std::make_unique<juce::PropertiesFile> (o);
    }

    /** Zadnja mapa za zadani ključ; ako je nema (ili je obrisana) vraća fallback. */
    juce::File getFolder (const juce::String& key, const juce::File& fallback) const
    {
        const juce::File f (file->getValue (key));
        return (file->containsKey (key) && f.isDirectory()) ? f : fallback;
    }

    void setFolder (const juce::String& key, const juce::File& folder)
    {
        if (folder.isDirectory())
            file->setValue (key, folder.getFullPathName());
    }

    static constexpr const char* audioFolderKey = "lastAudioFolder";
    static constexpr const char* csvFolderKey = "lastCsvFolder";

private:
    std::unique_ptr<juce::PropertiesFile> file;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AppSettings)
};

} // namespace otk
