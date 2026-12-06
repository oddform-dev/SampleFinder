#pragma once
#include <JuceHeader.h>
#include "LibraryManager.h"

class SampleFinderAudioProcessor final : public juce::AudioProcessor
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
    LibraryManager& getLibraryManager() noexcept { return libraryManager; }
    bool loadPreviewFile(const juce::File& file);
    void stopPreview();
    bool isPreviewPlaying() const noexcept { return previewTransport.isPlaying(); }
private:
    LibraryManager libraryManager;
    juce::AudioFormatManager previewFormats;
    juce::TimeSliceThread previewReadThread { "SampleFinder preview read" }; // must outlive previewTransport
    juce::AudioTransportSource previewTransport;
    std::unique_ptr<juce::AudioFormatReaderSource> previewReaderSource;
    juce::AudioBuffer<float> previewBuffer;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SampleFinderAudioProcessor)
};