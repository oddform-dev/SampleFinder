#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class SampleFinderAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    juce::Label title, status;
    juce::TextButton addLibraryButton { "ADD LIBRARY" };
    juce::TextButton loadReferenceButton { "LOAD REFERENCE" };
    juce::ComboBox searchMode;
    juce::TextButton searchButton { "SEARCH" };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleFinderAudioProcessorEditor)
};