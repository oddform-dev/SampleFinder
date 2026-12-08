#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <vector>
#include <functional>

class WaveformView final : public juce::Component
{
public:
    void setFile(const juce::File& file);
    void setWaveformColour(juce::Colour colour) { waveformColour = colour; repaint(); }
    void paint(juce::Graphics& g) override;
private:
    std::vector<float> peaks;
    juce::Colour waveformColour { 0xffffcc36 };
    juce::String fileName;
};

class SampleResultButton final : public juce::TextButton
{
public:
    void setSamplePath(const juce::String& path) { samplePath = path; }
    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (!dragStarted && event.getDistanceFromDragStart() > 6 && samplePath.isNotEmpty())
        {
            const juce::File file(samplePath);
            if (file.existsAsFile())
                dragStarted = juce::DragAndDropContainer::performExternalDragDropOfFiles(
                    juce::StringArray(file.getFullPathName()), false, this);
        }
        juce::TextButton::mouseDrag(event);
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        dragStarted = false;
        juce::TextButton::mouseDown(event);
    }
private:
    juce::String samplePath;
    bool dragStarted = false;
};

class SampleResultRow final : public juce::Component
{
public:
    SampleResultRow(std::function<void()> onPlay);
    void setResult(const LibraryManager::SearchResult& result, int rank);
    void paint(juce::Graphics& g) override;
    void resized() override;
    SampleResultButton playButton;
private:
    juce::Label filename, tags, score;
    WaveformView waveform;
    bool selected = false;
};

class SampleFinderAudioProcessorEditor final : public juce::AudioProcessorEditor,
    private juce::Timer, public juce::FileDragAndDropTarget
{
public:
    explicit SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor&);
    ~SampleFinderAudioProcessorEditor() override = default;
    void paint(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    void refreshLibraryStatus();
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    static constexpr int maxResults = 20;
    void loadReference(const juce::File& file);
    void runSearch();
    void playResult(int index);
    void refreshResults();
    SampleFinderAudioProcessor& getProcessor() const;

    juce::Label title, status, rootsLabel, referenceLabel, resultsHeading, libraryHeading, indexedLabel;
    juce::TextButton addLibraryButton { "+  ADD LIBRARY" };
    juce::TextButton scanButton { "SCAN LIBRARY" };
    juce::TextButton loadReferenceButton { "LOAD REFERENCE" };
    juce::TextButton referencePlayButton { "PLAY" };
    juce::TextButton stopButton { "STOP" };
    juce::ComboBox searchMode;
    juce::TextButton searchButton { "FIND SIMILAR SAMPLES" };
    juce::ProgressBar searchProgressBar { progressValue };
    double progressValue = 0.0;
    uint64_t displayedSearchRevision = 0;
    juce::Array<LibraryManager::SearchResult> displayedResults;
    juce::Viewport resultsViewport;
    juce::Component resultsContent;
    std::vector<std::unique_ptr<SampleResultRow>> resultRows;
    WaveformView referenceWaveform;
    std::unique_ptr<juce::FileChooser> folderChooser, referenceChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleFinderAudioProcessorEditor)
};
