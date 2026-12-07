#pragma once
#include <JuceHeader.h>
#include "LibraryManager.h"
#include <atomic>

class SampleFinderAudioProcessor final : public juce::AudioProcessor, private juce::Thread
{
public:
    SampleFinderAudioProcessor();
    ~SampleFinderAudioProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    struct SearchSnapshot {
        juce::File referenceFile;
        juce::Array<LibraryManager::SearchResult> results;
        juce::String error;
        int processedSamples = 0, totalSamples = 0;
        uint64_t revision = 0;
        bool running = false, finished = false;
    };
    LibraryManager& getLibraryManager() noexcept { return libraryManager; }
    void setSearchReference(const juce::File& file);
    bool startSearch(bool similarVibe, int limit);
    SearchSnapshot getSearchSnapshot() const;
    bool loadPreviewFile(const juce::File& file);
    void stopPreview();
    bool isPreviewPlaying() const noexcept { return previewTransport.isPlaying(); }
private:
    LibraryManager libraryManager;
    mutable juce::CriticalSection searchLock;
    juce::File searchReference, pendingReference;
    juce::Array<LibraryManager::SearchResult> searchResults;
    juce::String searchError;
    std::atomic<int> processedSamples { 0 }, totalSamples { 0 };
    int searchLimit = 20;
    bool searchSimilarVibe = false, searchRunning = false, searchFinished = false;
    uint64_t searchRevision = 0;
    void run() override;
    void runPreviewLoader();
    class PreviewLoaderThread final : public juce::Thread
    {
    public:
        explicit PreviewLoaderThread(SampleFinderAudioProcessor& p) : juce::Thread("SampleFinder preview loader"), owner(p) {}
        void run() override;
    private:
        SampleFinderAudioProcessor& owner;
    };
    juce::AudioFormatManager previewFormats;
    juce::TimeSliceThread previewReadThread { "SampleFinder preview read" }; // must outlive previewTransport
    juce::AudioTransportSource previewTransport;
    std::unique_ptr<juce::AudioFormatReaderSource> previewReaderSource;
    juce::AudioBuffer<float> previewBuffer;
    PreviewLoaderThread previewLoaderThread;
    juce::CriticalSection previewRequestLock;
    juce::WaitableEvent previewRequestEvent;
    juce::File pendingPreviewFile;
    bool previewRequestPending = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleFinderAudioProcessor)
};