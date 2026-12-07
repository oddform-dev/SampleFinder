#include "PluginProcessor.h"
#include "PluginEditor.h"

SampleFinderAudioProcessor::SampleFinderAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread("SampleFinder search")
{
    previewFormats.registerBasicFormats();
    previewReadThread.startThread();
}

SampleFinderAudioProcessor::~SampleFinderAudioProcessor()
{
    signalThreadShouldExit();
    if (!stopThread(10000))
        stopThread(-1);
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
void SampleFinderAudioProcessor::setSearchReference(const juce::File& file)
{
    if (!file.existsAsFile()) return;
    const juce::ScopedLock guard(searchLock);
    if (searchRunning) { pendingReference = file; return; }
    searchReference = file;
    searchResults.clear();
    searchError.clear();
    searchFinished = false;
    ++searchRevision;
}

bool SampleFinderAudioProcessor::startSearch(bool similarVibe, int limit)
{
    {
        const juce::ScopedLock guard(searchLock);
        if (searchRunning || isThreadRunning() || !searchReference.existsAsFile()) return false;
        searchSimilarVibe = similarVibe;
        searchLimit = juce::jmax(1, limit);
        searchResults.clear();
        searchError.clear();
        processedSamples.store(0);
        totalSamples.store(0);
        searchFinished = false;
        searchRunning = true;
        ++searchRevision;
    }
    if (!startThread())
    {
        const juce::ScopedLock guard(searchLock);
        searchRunning = false;
        searchFinished = true;
        searchError = "Could not start the search worker thread.";
        ++searchRevision;
        return false;
    }
    return true;
}

SampleFinderAudioProcessor::SearchSnapshot SampleFinderAudioProcessor::getSearchSnapshot() const
{
    const juce::ScopedLock guard(searchLock);
    SearchSnapshot s;
    s.referenceFile = searchReference;
    s.results = searchResults;
    s.error = searchError;
    s.processedSamples = processedSamples.load();
    s.totalSamples = totalSamples.load();
    s.revision = searchRevision;
    s.running = searchRunning;
    s.finished = searchFinished;
    return s;
}

void SampleFinderAudioProcessor::run()
{
    juce::File reference;
    bool similarVibe = false;
    int limit = 20;
    {
        const juce::ScopedLock guard(searchLock);
        reference = searchReference;
        similarVibe = searchSimilarVibe;
        limit = searchLimit;
    }
    juce::String error;
    auto results = libraryManager.searchSimilar(reference, similarVibe, limit,
        [this](int done, int total) { processedSamples.store(done); totalSamples.store(total); },
        error, [this] { return threadShouldExit(); });
    const juce::ScopedLock guard(searchLock);
    searchResults = std::move(results);
    searchError = error;
    searchRunning = false;
    searchFinished = true;
    if (pendingReference.existsAsFile())
    {
        searchReference = pendingReference;
        pendingReference = juce::File();
        searchResults.clear();
        searchError.clear();
        searchFinished = false;
    }
    ++searchRevision;
}

juce::AudioProcessorEditor* SampleFinderAudioProcessor::createEditor() { return new SampleFinderAudioProcessorEditor(*this); }
void SampleFinderAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    auto state = std::make_unique<juce::XmlElement>("SampleFinderState");
    for (const auto& root : libraryManager.getRoots())
        state->createNewChildElement("ROOT")->setAttribute("path", root);
    const auto search = getSearchSnapshot();
    if (search.referenceFile.existsAsFile()) state->setAttribute("referencePath", search.referenceFile.getFullPathName());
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
    const juce::File restoredReference(state->getStringAttribute("referencePath"));
    if (restoredReference.existsAsFile()) setSearchReference(restoredReference);
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SampleFinderAudioProcessor(); }