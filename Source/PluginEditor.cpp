#include "PluginEditor.h"

namespace
{
    const juce::Colour bg       { 0xff101316 };
    const juce::Colour panel    { 0xff191e23 };
    const juce::Colour panel2   { 0xff20272d };
    const juce::Colour border  { 0xff343d45 };
    const juce::Colour text    { 0xffedf0f2 };
    const juce::Colour muted   { 0xff929da6 };
    const juce::Colour accent  { 0xffffcc36 };
    const juce::Colour green   { 0xff79d66f };

    void styleButton(juce::TextButton& button, bool highlighted = false)
    {
        button.setColour(juce::TextButton::buttonColourId, highlighted ? accent : panel2);
        button.setColour(juce::TextButton::buttonOnColourId, accent);
        button.setColour(juce::TextButton::textColourOffId, highlighted ? bg : text);
        button.setColour(juce::TextButton::textColourOnId, bg);
        button.setColour(juce::TextButton::buttonColourId, highlighted ? accent : panel2);
    }
}

void WaveformView::setFile(const juce::File& file)
{
    peaks.clear();
    fileName = file.existsAsFile() ? file.getFileName() : juce::String();
    if (!file.existsAsFile())
    {
        repaint();
        return;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0)
    {
        repaint();
        return;
    }

    constexpr int bucketCount = 240;
    const auto samplesToRead = (int) juce::jmin<int64>(
        reader->lengthInSamples, (int64) (reader->sampleRate * 4.0));
    if (samplesToRead <= 0)
    {
        repaint();
        return;
    }

    juce::AudioBuffer<float> audio((int) juce::jmin<unsigned int>(2, reader->numChannels), samplesToRead);
    if (!reader->read(&audio, 0, samplesToRead, 0, true, true))
    {
        repaint();
        return;
    }

    const int channels = audio.getNumChannels();
    peaks.resize(bucketCount, 0.0f);
    for (int bucket = 0; bucket < bucketCount; ++bucket)
    {
        const int start = bucket * samplesToRead / bucketCount;
        const int end = juce::jmax(start + 1, (bucket + 1) * samplesToRead / bucketCount);
        float peak = 0.0f;
        for (int channel = 0; channel < channels; ++channel)
            for (int sample = start; sample < juce::jmin(end, samplesToRead); ++sample)
                peak = juce::jmax(peak, std::abs(audio.getSample(channel, sample)));
        peaks[(size_t) bucket] = juce::jlimit(0.025f, 1.0f, peak);
    }
    repaint();
}

void WaveformView::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff11161a));
    g.fillRoundedRectangle(bounds, 7.0f);
    g.setColour(border);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 7.0f, 1.0f);
    const float centre = bounds.getCentreY();
    g.setColour(juce::Colour(0xff3a4249));
    g.drawHorizontalLine((int) centre, bounds.getX() + 8.0f, bounds.getRight() - 8.0f);

    if (peaks.empty())
    {
        g.setColour(muted);
        g.setFont(11.0f);
        g.drawFittedText(fileName.isNotEmpty() ? "Waveform unavailable" : "Load an audio reference",
                         getLocalBounds().reduced(10), juce::Justification::centred, 1);
        return;
    }

    const float usableWidth = juce::jmax(1.0f, bounds.getWidth() - 18.0f);
    const float step = usableWidth / (float) peaks.size();
    g.setGradientFill(juce::ColourGradient(waveformColour.brighter(0.18f), bounds.getX(), centre,
                                           waveformColour.darker(0.18f), bounds.getRight(), centre, false));
    for (size_t i = 0; i < peaks.size(); ++i)
    {
        const float x = bounds.getX() + 9.0f + (float) i * step;
        const float halfHeight = peaks[i] * (bounds.getHeight() * 0.43f);
        g.drawLine(x, centre - halfHeight, x, centre + halfHeight, juce::jmax(1.0f, step * 0.68f));
    }
}

SampleResultRow::SampleResultRow(std::function<void()> onPlay)
{
    addAndMakeVisible(playButton);
    playButton.setButtonText("PLAY");
    playButton.onClick = std::move(onPlay);
    styleButton(playButton);
    waveform.setWaveformColour(juce::Colour(0xffffa9c2));
    addAndMakeVisible(waveform);
    addAndMakeVisible(filename);
    addAndMakeVisible(tags);
    addAndMakeVisible(score);
    filename.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    filename.setColour(juce::Label::textColourId, text);
    tags.setFont(juce::Font(juce::FontOptions(11.0f)));
    tags.setColour(juce::Label::textColourId, muted);
    tags.setMinimumHorizontalScale(0.8f);
    score.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    score.setColour(juce::Label::textColourId, accent);
    score.setJustificationType(juce::Justification::centred);
}

void SampleResultRow::setResult(const LibraryManager::SearchResult& result, int rank)
{
    filename.setText(juce::String(rank) + ".  " + result.filename, juce::dontSendNotification);
    tags.setText(result.category + "   |   " + juce::String(result.durationSeconds, 2) + " s",
                 juce::dontSendNotification);
    score.setText(juce::String(result.score, 1) + "%", juce::dontSendNotification);
    playButton.setSamplePath(result.path);
    waveform.setFile(juce::File(result.path));
    repaint();
}

void SampleResultRow::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff171d22));
    g.fillRoundedRectangle(r, 9.0f);
    g.setColour(border);
    g.drawRoundedRectangle(r.reduced(0.5f), 9.0f, 1.0f);
}

void SampleResultRow::resized()
{
    auto area = getLocalBounds().reduced(10, 7);
    playButton.setBounds(area.removeFromLeft(38).withHeight(38).withY(getHeight() / 2 - 19));
    area.removeFromLeft(10);
    waveform.setBounds(area.removeFromLeft(juce::jmin(250, area.getWidth() / 2)).withHeight(46).withY(getHeight() / 2 - 23));
    area.removeFromLeft(12);
    auto right = area;
    score.setBounds(right.removeFromRight(76));
    right.removeFromRight(8);
    filename.setBounds(right.removeFromTop(25));
    tags.setBounds(right.removeFromTop(21));
}

SampleFinderAudioProcessorEditor::SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor& p)
    : AudioProcessorEditor(&p)
{
    setSize(1120, 760);
    setResizable(true, true);
    setResizeLimits(850, 620, 1600, 1200);

    title.setText("SAMPLE FINDER", juce::dontSendNotification);
    title.setFont(juce::Font(juce::FontOptions(24.0f, juce::Font::bold)));
    title.setColour(juce::Label::textColourId, text);
    addAndMakeVisible(title);

    libraryHeading.setText("YOUR LIBRARY", juce::dontSendNotification);
    libraryHeading.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    libraryHeading.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(libraryHeading);

    status.setFont(juce::Font(juce::FontOptions(11.0f)));
    status.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(status);

    rootsLabel.setFont(juce::Font(juce::FontOptions(11.0f)));
    rootsLabel.setColour(juce::Label::textColourId, muted);
    rootsLabel.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(rootsLabel);

    indexedLabel.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    indexedLabel.setColour(juce::Label::textColourId, green);
    addAndMakeVisible(indexedLabel);

    referenceLabel.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
    referenceLabel.setColour(juce::Label::textColourId, text);
    referenceLabel.setText("Drop a sample here or load reference", juce::dontSendNotification);
    addAndMakeVisible(referenceLabel);
    addAndMakeVisible(referenceWaveform);

    resultsHeading.setText("SEARCH RESULTS", juce::dontSendNotification);
    resultsHeading.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    resultsHeading.setColour(juce::Label::textColourId, accent);
    addAndMakeVisible(resultsHeading);
    addAndMakeVisible(resultsViewport);
    resultsViewport.setViewedComponent(&resultsContent, false);
    resultsViewport.setScrollBarsShown(true, false);
    resultsViewport.setScrollOnDragEnabled(true);

    for (auto* button : { &addLibraryButton, &scanButton, &loadReferenceButton, &referencePlayButton, &stopButton, &searchButton })
    {
        addAndMakeVisible(*button);
        styleButton(*button, button == &searchButton);
    }
    addAndMakeVisible(searchMode);
    searchMode.addItem("Exact Match", 1);
    searchMode.addItem("Similar Vibe", 2);
    searchMode.setSelectedId(1);
    searchMode.setColour(juce::ComboBox::backgroundColourId, panel2);
    searchMode.setColour(juce::ComboBox::textColourId, text);
    searchMode.setColour(juce::ComboBox::outlineColourId, border);

    addAndMakeVisible(searchProgressBar);
    searchProgressBar.setTextToDisplay("SEARCHING");
    searchProgressBar.setVisible(false);

    addLibraryButton.onClick = [this]
    {
        folderChooser = std::make_unique<juce::FileChooser>("Select a sample library folder",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory), "*");
        folderChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& chooser)
            {
                const auto folder = chooser.getResult();
                if (folder.isDirectory()) getProcessor().getLibraryManager().addRoot(folder);
                refreshLibraryStatus();
            });
    };
    scanButton.onClick = [this]
    {
        auto& library = getProcessor().getLibraryManager();
        if (library.getSnapshot().scanning) library.cancelScan(); else library.startScan();
        refreshLibraryStatus();
    };
    loadReferenceButton.onClick = [this]
    {
        referenceChooser = std::make_unique<juce::FileChooser>("Choose reference audio", juce::File(),
            "*.wav;*.wave;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        referenceChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult();
                if (file.existsAsFile()) loadReference(file);
            });
    };
    referencePlayButton.onClick = [this]
    {
        const auto s = getProcessor().getSearchSnapshot();
        if (s.referenceFile.existsAsFile()) getProcessor().loadPreviewFile(s.referenceFile);
    };
    stopButton.onClick = [this] { getProcessor().stopPreview(); };
    searchButton.onClick = [this] { runSearch(); };

    for (int i = 0; i < maxResults; ++i)
    {
        auto row = std::make_unique<SampleResultRow>([this, i] { playResult(i); });
        row->setVisible(false);
        resultsContent.addAndMakeVisible(*row);
        resultRows.push_back(std::move(row));
    }

    const auto initialSearch = getProcessor().getSearchSnapshot();
    displayedSearchRevision = initialSearch.revision;
    if (initialSearch.referenceFile.existsAsFile())
    {
        referenceLabel.setText(initialSearch.referenceFile.getFileName(), juce::dontSendNotification);
        referenceWaveform.setFile(initialSearch.referenceFile);
    }
    displayedResults = initialSearch.results;
    resized();
    refreshResults();
    refreshLibraryStatus();
    timerCallback();
    startTimerHz(8);
}

SampleFinderAudioProcessor& SampleFinderAudioProcessorEditor::getProcessor() const
{
    return *static_cast<SampleFinderAudioProcessor*>(getAudioProcessor());
}

bool SampleFinderAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& path : files)
    {
        const auto ext = juce::File(path).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".wave" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext == ".ogg")
            return true;
    }
    return false;
}

void SampleFinderAudioProcessorEditor::filesDropped(const juce::StringArray& files, int, int)
{
    for (const auto& path : files)
    {
        const juce::File file(path);
        if (file.existsAsFile() && isInterestedInFileDrag({ path }))
        {
            loadReference(file);
            break;
        }
    }
}

void SampleFinderAudioProcessorEditor::timerCallback()
{
    const auto search = getProcessor().getSearchSnapshot();
    if (search.revision != displayedSearchRevision)
    {
        displayedSearchRevision = search.revision;
        if (search.referenceFile.existsAsFile())
        {
            referenceLabel.setText(search.referenceFile.getFileName(), juce::dontSendNotification);
            referenceWaveform.setFile(search.referenceFile);
        }
        else referenceLabel.setText("Drop a sample here or load reference", juce::dontSendNotification);
        displayedResults = search.results;
        refreshResults();
        if (search.finished)
            status.setText(search.error.isNotEmpty() ? "Search error: " + search.error
                : "Search complete  |  " + juce::String(search.results.size()) + " matches", juce::dontSendNotification);
    }

    if (search.running)
    {
        progressValue = search.totalSamples > 0 ? (double) search.processedSamples / (double) search.totalSamples : 0.0;
        searchProgressBar.setVisible(true);
        status.setText(search.totalSamples > 0
            ? "Searching  " + juce::String(search.processedSamples) + " / " + juce::String(search.totalSamples)
            : "Analysing reference and opening index...", juce::dontSendNotification);
    }
    else
    {
        searchProgressBar.setVisible(false);
        if (search.finished)
            status.setText(search.error.isNotEmpty() ? "Search error: " + search.error
                : "Search complete  •  " + juce::String(search.results.size()) + " matches", juce::dontSendNotification);
    }
    refreshLibraryStatus();
}

void SampleFinderAudioProcessorEditor::refreshLibraryStatus()
{
    const auto snapshot = getProcessor().getLibraryManager().getSnapshot();
    const auto search = getProcessor().getSearchSnapshot();
    if (!search.running && !search.finished && search.error.isEmpty())
        status.setText(snapshot.status, juce::dontSendNotification);

    juce::String rootsText;
    for (int i = 0; i < snapshot.roots.size(); ++i)
        rootsText << juce::String(i + 1) << ". " << juce::File(snapshot.roots[i]).getFileName() << "\n";
    if (rootsText.isEmpty()) rootsText = "No folders added yet";
    rootsLabel.setText(rootsText, juce::dontSendNotification);
    indexedLabel.setText(juce::String(snapshot.indexedFiles) + " files indexed", juce::dontSendNotification);
    scanButton.setButtonText(snapshot.scanning ? "CANCEL SCAN" : "SCAN LIBRARY");
    scanButton.setEnabled(!snapshot.roots.isEmpty() || snapshot.scanning);
    searchButton.setEnabled(search.referenceFile.existsAsFile() && !search.running && !snapshot.roots.isEmpty());
    referencePlayButton.setEnabled(search.referenceFile.existsAsFile());
}

void SampleFinderAudioProcessorEditor::loadReference(const juce::File& file)
{
    getProcessor().setSearchReference(file);
    timerCallback();
}

void SampleFinderAudioProcessorEditor::runSearch()
{
    const auto library = getProcessor().getLibraryManager().getSnapshot();
    if (library.scanning)
    {
        status.setText("Wait for the library scan to finish.", juce::dontSendNotification);
        return;
    }
    if (!getProcessor().startSearch(searchMode.getSelectedId() == 2, maxResults)) return;
    const auto search = getProcessor().getSearchSnapshot();
    displayedSearchRevision = search.revision;
    displayedResults = search.results;
    progressValue = 0.0;
    searchProgressBar.setVisible(true);
    searchButton.setEnabled(false);
    refreshResults();
}

void SampleFinderAudioProcessorEditor::playResult(int index)
{
    if (!juce::isPositiveAndBelow(index, displayedResults.size())) return;
    getProcessor().loadPreviewFile(juce::File(displayedResults.getReference(index).path));
}

void SampleFinderAudioProcessorEditor::refreshResults()
{
    constexpr int rowHeight = 68;
    constexpr int rowGap = 7;
    const int contentWidth = juce::jmax(1, resultsViewport.getWidth());
    const int contentHeight = juce::jmax(resultsViewport.getHeight(),
        (int) resultRows.size() * (rowHeight + rowGap));
    resultsContent.setSize(contentWidth, contentHeight);

    for (int i = 0; i < (int) resultRows.size(); ++i)
    {
        auto& row = *resultRows[(size_t) i];
        row.setBounds(0, i * (rowHeight + rowGap), contentWidth, rowHeight);
        if (i < displayedResults.size())
        {
            row.setResult(displayedResults.getReference(i), i + 1);
            row.setVisible(true);
        }
        else row.setVisible(false);
    }
    resultsContent.resized();
    resultsContent.repaint();
    resultsViewport.repaint();
}

void SampleFinderAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(bg);
    auto area = getLocalBounds();
    g.setColour(panel);
    g.fillRoundedRectangle(10.0f, 10.0f, (float) area.getWidth() - 20.0f, (float) area.getHeight() - 20.0f, 13.0f);
    g.setColour(border);
    g.drawRoundedRectangle(10.5f, 10.5f, (float) area.getWidth() - 21.0f, (float) area.getHeight() - 21.0f, 13.0f, 1.0f);

    g.setColour(accent);
    g.fillRoundedRectangle(22.0f, 24.0f, 4.0f, 30.0f, 2.0f);
    g.setColour(border);
    g.drawVerticalLine(246, 78.0f, (float) getHeight() - 24.0f);

    g.setColour(panel2);
    g.fillRoundedRectangle(22.0f, 100.0f, 208.0f, 120.0f, 10.0f);
    g.setColour(border);
    g.drawRoundedRectangle(22.5f, 100.5f, 207.0f, 119.0f, 10.0f, 1.0f);
}

void SampleFinderAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced(22);
    auto header = bounds.removeFromTop(52);
    title.setBounds(header.removeFromLeft(300));
    status.setBounds(header);

    auto sidebar = bounds.removeFromLeft(210);
    sidebar.removeFromTop(12);
    libraryHeading.setBounds(sidebar.removeFromTop(24));
    sidebar.removeFromTop(12);
    addLibraryButton.setBounds(sidebar.removeFromTop(38));
    sidebar.removeFromTop(12);
    rootsLabel.setBounds(sidebar.removeFromTop(100));
    indexedLabel.setBounds(sidebar.removeFromTop(28));
    scanButton.setBounds(sidebar.removeFromTop(36));
    sidebar.removeFromTop(12);
    sidebar.removeFromTop(20);

    bounds.removeFromLeft(18);
    auto main = bounds;
    auto referenceHeader = main.removeFromTop(28);
    referenceLabel.setBounds(referenceHeader);
    main.removeFromTop(8);
    auto referenceArea = main.removeFromTop(124);
    auto transport = referenceArea.removeFromLeft(108);
    referencePlayButton.setBounds(transport.removeFromTop(34).reduced(0, 1));
    stopButton.setBounds(transport.removeFromTop(30).reduced(0, 1));
    loadReferenceButton.setBounds(transport.removeFromTop(30).reduced(0, 1));
    referenceArea.removeFromLeft(10);
    referenceWaveform.setBounds(referenceArea);
    main.removeFromTop(12);

    auto controls = main.removeFromTop(42);
    searchMode.setBounds(controls.removeFromLeft(190));
    controls.removeFromLeft(12);
    searchButton.setBounds(controls.removeFromLeft(260));
    main.removeFromTop(8);
    searchProgressBar.setBounds(main.removeFromTop(18));
    main.removeFromTop(10);

    auto resultsHeader = main.removeFromTop(28);
    resultsHeading.setBounds(resultsHeader.removeFromLeft(220));
    main.removeFromTop(6);
    resultsViewport.setBounds(main);
    const int rowHeight = 68;
    const int rowGap = 7;
    resultsContent.setSize(main.getWidth(), juce::jmax(main.getHeight(), maxResults * (rowHeight + rowGap)));
    for (int i = 0; i < (int) resultRows.size(); ++i)
        resultRows[(size_t) i]->setBounds(0, i * (rowHeight + rowGap), resultsContent.getWidth(), rowHeight);
}
