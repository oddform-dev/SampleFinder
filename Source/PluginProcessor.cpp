#include "PluginProcessor.h"
#include "PluginEditor.h"

SampleFinderAudioProcessor::SampleFinderAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    previewFormats.registerBasicFormats();
    previewReadThread.startThread();
}

SampleFinderAudioProcessor::~SampleFinderAudioProcessor()
{
    previewTransport.stop();
    previewTransport.setSource(nullptr);
    previewReadThread.stopThread(2000);
    previewReaderSource.reset();
}

void SampleFinderAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    previewTransport.prepareToPlay(samplesPerBlock, sampleRate);
    previewBuffer.setSize(2, juce::jmax(samplesPerBlock, 65536), false, false, true);
}

void SampleFinderAudioProcessor::releaseResources()
{
    previewTransport.releaseResources();
}

void SampleFinderAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (previewTransport.isPlaying())
    {
        if (buffer.getNumSamples() > previewBuffer.getNumSamples())
            return;
        previewBuffer.clear(0, buffer.getNumSamples());
        juce::AudioSourceChannelInfo info(&previewBuffer, 0, buffer.getNumSamples());
        previewTransport.getNextAudioBlock(info);
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            buffer.addFrom(channel, 0, previewBuffer, juce::jmin(channel, previewBuffer.getNumChannels() - 1), 0, buffer.getNumSamples());
    }
}

bool SampleFinderAudioProcessor::loadPreviewFile(const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader(previewFormats.createReaderFor(file));
    if (reader == nullptr)
        return false;

    previewTransport.stop();
    previewTransport.setSource(nullptr);
    previewReaderSource.reset();
    const auto sourceSampleRate = reader->sampleRate;
    previewReaderSource = std::make_unique<juce::AudioFormatReaderSource>(reader.release(), true);
    // Read-ahead on a background thread: the audio callback never touches the disk.
    previewTransport.setSource(previewReaderSource.get(), 32768, &previewReadThread, sourceSampleRate);
    previewTransport.setPosition(0.0);
    previewTransport.start();
    return true;
}

void SampleFinderAudioProcessor::stopPreview()
{
    previewTransport.stop();
    previewTransport.setPosition(0.0);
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