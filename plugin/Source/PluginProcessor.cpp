#include "PluginProcessor.h"
#include "PluginEditor.h"

OtkrivanjeProcessor::BusesProperties OtkrivanjeProcessor::makeBuses()
{
    // U samostalnom programu nema ulaza (izbjegava upozorenje o povratnoj vezi mikrofona);
    // kao plugin u DAW-u signal samo prolazi kroz (stereo ulaz -> stereo izlaz).
    if (juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone)
        return BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);

    return BusesProperties()
        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

OtkrivanjeProcessor::OtkrivanjeProcessor()
    : AudioProcessor (makeBuses()),
      standalone (juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone)
{
}

void OtkrivanjeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    player.prepareToPlay (sampleRate, samplesPerBlock);
}

void OtkrivanjeProcessor::releaseResources()
{
    player.releaseResources();
}

bool OtkrivanjeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    if (standalone)
        return true;

    return layouts.getMainInputChannelSet() == out;
}

void OtkrivanjeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                hostBpm.store (*bpm);

    // Ulazni signal prolazi nepromijenjen (u samostalnom programu nema ulaza),
    // a reprodukcija odabrane datoteke (PLAY) se pribraja izlazu.
    if (getTotalNumInputChannels() == 0)
        buffer.clear();
    else
        for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
            buffer.clear (ch, 0, buffer.getNumSamples());

    player.addNextBlock (buffer);
}

juce::AudioProcessorEditor* OtkrivanjeProcessor::createEditor()
{
    return new OtkrivanjeEditor (*this);
}

void OtkrivanjeProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto xml = engine.saveState();
    xml->setAttribute ("notation", notation);
    xml->setAttribute ("width", editorWidth);
    xml->setAttribute ("height", editorHeight);
    xml->setAttribute ("list", listVisible);
    xml->setAttribute ("click", player.isClickEnabled());
    xml->setAttribute ("volume", (double) player.getGain());
    copyXmlToBinary (*xml, destData);
}

void OtkrivanjeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        notation = juce::jlimit (0, 3, xml->getIntAttribute ("notation", 0));
        editorWidth = xml->getIntAttribute ("width", editorWidth);
        editorHeight = xml->getIntAttribute ("height", editorHeight);
        listVisible = xml->getBoolAttribute ("list", listVisible);
        player.setClickEnabled (xml->getBoolAttribute ("click", false));
        player.setGain ((float) xml->getDoubleAttribute ("volume", 1.0));
        engine.loadState (*xml);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OtkrivanjeProcessor();
}
