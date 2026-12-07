#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <vector>
#include <atomic>

class SampleFinderAudioProcessorEditor final : public juce::AudioProcessorEditor,
    private juce::Timer, private juce::Thread, public juce::FileDragAndDropTarget
{
public:
    explicit SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor&);
    ~SampleFinderAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void refreshLibraryStatus();
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    static constexpr int maxResults = 20; // rows created and returned by the search
    void run() override;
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
    juce::ProgressBar searchProgressBar { progressValue };
    double progressValue = 0.0;
    std::atomic<int> processedSamples { 0 };
    std::atomic<int> totalSamples { 0 };
    bool searchWasRunning = false;
    bool searchFinished = false;
    juce::String searchError;
    juce::File searchReference;
    bool searchSimilarVibe = false;
    juce::Array<LibraryManager::SearchResult> searchResults;
    juce::Viewport resultsViewport;
    juce::Component resultsContent;
    std::vector<std::unique_ptr<juce::TextButton>> resultButtons;
    juce::File referenceFile;
    juce::File pendingReference; // chosen while a search was running; applied when it finishes
    std::unique_ptr<juce::FileChooser> folderChooser, referenceChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleFinderAudioProcessorEditor)
};
