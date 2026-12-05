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
void SampleFinderAudioProcessor::getStateInformation(juce::MemoryBlock&) {}
void SampleFinderAudioProcessor::setStateInformation(const void*, int) {}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SampleFinderAudioProcessor(); }