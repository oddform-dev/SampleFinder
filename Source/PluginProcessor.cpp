#include "PluginProcessor.h"
#include "PluginEditor.h"

SampleFinderAudioProcessor::SampleFinderAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
void SampleFinderAudioProcessor::prepareToPlay(double, int) {}
void SampleFinderAudioProcessor::releaseResources() {}
void SampleFinderAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(buffer); // Transparent pass-through in the foundation milestone.
}
juce::AudioProcessorEditor* SampleFinderAudioProcessor::createEditor() { return new SampleFinderAudioProcessorEditor(*this); }
void SampleFinderAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = std::make_unique<juce::XmlElement>("SampleFinderState");
    for (const auto& root : libraryManager.getRoots())
        state->createNewChildElement("ROOT")->setAttribute("path", root);
    copyXmlToBinary(*state, destination);
}

void SampleFinderAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> state(getXmlFromBinary(data, sizeInBytes));
    if (state == nullptr || !state->hasTagName("SampleFinderState"))
        return;

    juce::StringArray restoredRoots;
    for (auto* child : state->getChildIterator())
        if (child->hasTagName("ROOT"))
            restoredRoots.add(child->getStringAttribute("path"));

    libraryManager.setRoots(restoredRoots);
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SampleFinderAudioProcessor(); }