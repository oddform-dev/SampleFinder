#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <vector>

class SampleFinderAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void refreshLibraryStatus();

private:
    void loadReference(const juce::File& file);
    void runSearch();
    void playResult(int index);
    void refreshResults();
    SampleFinderAudioProcessor& getProcessor() const;

    juce::Label title, status, rootsLabel, referenceLabel, resultsHeading;
    juce::TextButton addLibraryButton { "ADD LIBRARY" };
    juce::TextButton scanButton { "SCAN LIBRARY" };
    juce::TextButton loadReferenceButton { "LOAD REFERENCE" };
    juce::TextButton referencePlayButton { "PLAY REFERENCE" };
    juce::TextButton stopButton { "STOP" };
    juce::ComboBox searchMode;
    juce::TextButton searchButton { "FIND SIMILAR SAMPLES" };
    std::vector<std::unique_ptr<juce::TextButton>> resultButtons;
    juce::Array<LibraryManager::SearchResult> searchResults;
    juce::File referenceFile;
    std::unique_ptr<juce::FileChooser> folderChooser, referenceChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleFinderAudioProcessorEditor)
};
