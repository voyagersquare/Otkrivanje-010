#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "AnalysisEngine.h"
#include "PreviewPlayer.h"

#include <atomic>
#include <functional>

class OtkrivanjeProcessor final : public juce::AudioProcessor
{
public:
    OtkrivanjeProcessor();
    ~OtkrivanjeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    otk::AnalysisEngine& getEngine() noexcept { return engine; }
    otk::PreviewPlayer& getPlayer() noexcept { return player; }

    /** Tempo projekta iz DAW-a (0 ako nije poznat). */
    double getHostBpm() const noexcept { return hostBpm.load(); }

    bool isStandalone() const noexcept { return standalone; }

    /** Postavlja samostalni program: otvara postavke zvuka (izlazni uređaj, ASIO...). U DAW-u je prazno. */
    std::function<void()> showAudioSettings;

    // UI postavke koje se spremaju u projekt
    int notation = 0;   // 0 klasična, 1 kratka, 2 Camelot, 3 Open Key
    int editorWidth = 1060, editorHeight = 680;
    bool listVisible = false;

private:
    static BusesProperties makeBuses();

    otk::AnalysisEngine engine;
    otk::PreviewPlayer player;
    std::atomic<double> hostBpm { 0.0 };
    const bool standalone;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OtkrivanjeProcessor)
};
