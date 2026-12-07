#include "PluginEditor.h"

SampleFinderAudioProcessorEditor::SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor& p)
    : AudioProcessorEditor(&p), juce::Thread("SampleFinder search")
{
    setSize(700, 780);
    setResizable(true, true);
    setResizeLimits(520, 560, 1400, 1200);

    title.setText("SAMPLE FINDER", juce::dontSendNotification);
    title.setFont(juce::Font(juce::FontOptions(25.0f, juce::Font::bold)));
    title.setColour(juce::Label::textColourId, juce::Colour(0xfff0f0f0));
    addAndMakeVisible(title);

    status.setFont(juce::Font(juce::FontOptions(11.0f)));
    status.setColour(juce::Label::textColourId, juce::Colour(0xffa0a0a0));
    addAndMakeVisible(status);

    rootsLabel.setFont(juce::Font(juce::FontOptions(10.0f)));
    rootsLabel.setColour(juce::Label::textColourId, juce::Colour(0xffbfc2c5));
    rootsLabel.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(rootsLabel);

    referenceLabel.setFont(juce::Font(juce::FontOptions(12.0f)));
    referenceLabel.setColour(juce::Label::textColourId, juce::Colour(0xffeeeeee));
    referenceLabel.setText("Drop a sample here or load reference", juce::dontSendNotification);
    addAndMakeVisible(referenceLabel);

    resultsHeading.setText("SEARCH RESULTS", juce::dontSendNotification);
    resultsHeading.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    resultsHeading.setColour(juce::Label::textColourId, juce::Colour(0xffffd23f));
    addAndMakeVisible(resultsHeading);
    addAndMakeVisible(resultsViewport);
    resultsViewport.setViewedComponent(&resultsContent, false);
    resultsViewport.setScrollBarsShown(true, false);
    resultsViewport.setScrollOnDragEnabled(true);

    addAndMakeVisible(addLibraryButton);
    addAndMakeVisible(scanButton);
    addAndMakeVisible(loadReferenceButton);
    addAndMakeVisible(referencePlayButton);
    addAndMakeVisible(stopButton);
    addAndMakeVisible(searchMode);
    addAndMakeVisible(searchButton);
    addAndMakeVisible(searchProgressBar);
    searchProgressBar.setTextToDisplay("Search progress");
    searchProgressBar.setVisible(false);

    searchMode.addItem("Exact Match", 1);
    searchMode.addItem("Similar Vibe", 2);
    searchMode.setSelectedId(1);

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
        if (library.getSnapshot().scanning) library.cancelScan();
        else library.startScan();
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

    referencePlayButton.onClick = [this] { if (referenceFile.existsAsFile()) getProcessor().loadPreviewFile(referenceFile); };
    stopButton.onClick = [this] { getProcessor().stopPreview(); };
    searchButton.onClick = [this] { runSearch(); };

    for (int i = 0; i < maxResults; ++i)
    {
        auto button = std::make_unique<juce::TextButton>("");
        button->setEnabled(false);
        button->setVisible(false);
        button->onClick = [this, i] { playResult(i); };
        resultsContent.addAndMakeVisible(*button);
        resultButtons.push_back(std::move(button));
    }

    refreshLibraryStatus();
    startTimerHz(10);
}

SampleFinderAudioProcessorEditor::~SampleFinderAudioProcessorEditor()
{
    signalThreadShouldExit();
    stopThread(5000);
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
    refreshLibraryStatus();
    if (isThreadRunning())
    {
        const int total = totalSamples.load();
        const int done = processedSamples.load();
        progressValue = total > 0 ? (double) done / (double) total : 0.0;
        status.setText(total > 0 ? "Searching samples: " + juce::String(done) + " / " + juce::String(total)
                                 : "Analysing reference and opening index...", juce::dontSendNotification);
    }
    else if (searchWasRunning)
    {
        searchWasRunning = false;
        searchFinished = true;
        searchProgressBar.setVisible(false);
        refreshResults();
        if (searchError.isNotEmpty())
            status.setText("Search error: " + searchError, juce::dontSendNotification);
        else
            status.setText("Search complete. " + juce::String(searchResults.size()) + " matches.", juce::dontSendNotification);
        searchButton.setEnabled(referenceFile.existsAsFile());

        if (pendingReference != juce::File())
        {
            const auto next = pendingReference;
            pendingReference = juce::File();
            loadReference(next);
        }
    }
}

void SampleFinderAudioProcessorEditor::refreshLibraryStatus()
{
    const auto snapshot = getProcessor().getLibraryManager().getSnapshot();
    if (!searchWasRunning && !isThreadRunning() && !searchFinished)
        status.setText(snapshot.status, juce::dontSendNotification);

    juce::String rootsText;
    for (int i = 0; i < snapshot.roots.size(); ++i)
        rootsText << juce::String(i + 1) << ". " << snapshot.roots[i] << "\n";
    if (rootsText.isEmpty()) rootsText = "No folders selected yet.";
    rootsText << "\nIndexed records: " << juce::String(snapshot.indexedFiles);
    rootsText << "\nDatabase: " << getProcessor().getLibraryManager().getDatabaseFile().getFullPathName();
    rootsLabel.setText(rootsText, juce::dontSendNotification);
    scanButton.setButtonText(snapshot.scanning ? "CANCEL SCAN" : "SCAN LIBRARY");
    scanButton.setEnabled(!snapshot.roots.isEmpty() || snapshot.scanning);
    searchButton.setEnabled(referenceFile.existsAsFile() && !searchWasRunning && !snapshot.roots.isEmpty());
    referencePlayButton.setEnabled(referenceFile.existsAsFile());
}

void SampleFinderAudioProcessorEditor::loadReference(const juce::File& file)
{
    // The search thread writes searchResults/searchError until it ends, so do not touch them
    // meanwhile. Remember the choice and apply it from timerCallback() once the thread is done.
    if (isThreadRunning())
    {
        pendingReference = file;
        return;
    }

    referenceFile = file;
    referenceLabel.setText(file.getFileName() + "   |   " + juce::String(file.getSize() / 1024) + " KB",
                           juce::dontSendNotification);
    searchResults.clear();
    refreshResults();
    refreshLibraryStatus();
}

void SampleFinderAudioProcessorEditor::runSearch()
{
    if (!referenceFile.existsAsFile() || isThreadRunning())
        return;
    const auto snapshot = getProcessor().getLibraryManager().getSnapshot();
    if (snapshot.scanning)
    {
        status.setText("Wait for the first library scan to finish.", juce::dontSendNotification);
        return;
    }
    searchReference = referenceFile;
    searchSimilarVibe = searchMode.getSelectedId() == 2;
    processedSamples.store(0);
    totalSamples.store(0);
    progressValue = 0.0;
    searchError.clear();
    searchResults.clear();
    searchWasRunning = true;
    searchFinished = false;
    searchProgressBar.setVisible(true);
    searchButton.setEnabled(false);
    refreshResults();
    startThread();
}

void SampleFinderAudioProcessorEditor::run()
{
    juce::String error;
    auto results = getProcessor().getLibraryManager().searchSimilar(searchReference, searchSimilarVibe, maxResults,
        [this](int done, int total)
        {
            processedSamples.store(done);
            totalSamples.store(total);
        }, error);
    searchResults = std::move(results);
    searchError = error;
}

void SampleFinderAudioProcessorEditor::playResult(int index)
{
    if (!juce::isPositiveAndBelow(index, searchResults.size())) return;
    getProcessor().loadPreviewFile(juce::File(searchResults.getReference(index).path));
}

void SampleFinderAudioProcessorEditor::refreshResults()
{
    for (int i = 0; i < (int) resultButtons.size(); ++i)
    {
        if (i < searchResults.size())
        {
            const auto& result = searchResults.getReference(i);
            resultButtons[(size_t)i]->setButtonText("PLAY  |  " + result.filename + "     "
                + juce::String(result.score, 1) + "%     " + result.category);
            resultButtons[(size_t)i]->setEnabled(true);
            resultButtons[(size_t)i]->setVisible(true);
        }
        else
        {
            resultButtons[(size_t)i]->setButtonText("");
            resultButtons[(size_t)i]->setEnabled(false);
            resultButtons[(size_t)i]->setVisible(false);
        }
    }

    // The search thread finishes independently of the message thread. Explicitly
    // invalidate both the viewed component and viewport so results appear without
    // requiring the user to resize the plugin window.
    resultsContent.repaint();
    resultsViewport.repaint();
}

void SampleFinderAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff111214));
    g.setColour(juce::Colour(0xff242629));
    g.fillRoundedRectangle(18.0f, 18.0f, (float) getWidth() - 36.0f, (float) getHeight() - 36.0f, 12.0f);
    g.setColour(juce::Colour(0xffffd23f));
    g.fillRoundedRectangle(34.0f, 34.0f, 5.0f, 28.0f, 2.0f);
}

void SampleFinderAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(38);
    title.setBounds(area.removeFromTop(42));
    status.setBounds(area.removeFromTop(26));
    area.removeFromTop(6);
    addLibraryButton.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(6);
    rootsLabel.setBounds(area.removeFromTop(66));
    area.removeFromTop(8);
    scanButton.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(8);
    loadReferenceButton.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(6);
    referenceLabel.setBounds(area.removeFromTop(26));
    area.removeFromTop(4);
    auto transportRow = area.removeFromTop(32);
    referencePlayButton.setBounds(transportRow.removeFromLeft(160));
    transportRow.removeFromLeft(8);
    stopButton.setBounds(transportRow.removeFromLeft(90));
    area.removeFromTop(10);
    searchMode.setBounds(area.removeFromTop(32).removeFromLeft(180));
    area.removeFromTop(8);
    searchButton.setBounds(area.removeFromTop(38).removeFromLeft(220));
    area.removeFromTop(8);
    searchProgressBar.setBounds(area.removeFromTop(24));
    area.removeFromTop(12);
    resultsHeading.setBounds(area.removeFromTop(24));
    area.removeFromTop(6);

    // The result buttons live inside the viewport's content component.
    // Give the viewport the remaining editor area and size the content so all
    // result rows are laid out in its own coordinate space (the viewport scrolls).
    resultsViewport.setBounds(area);
    const int rowHeight = 34;
    const int rowGap = 3;
    const int contentHeight = maxResults * (rowHeight + rowGap);
    resultsContent.setSize(area.getWidth(), juce::jmax(area.getHeight(), contentHeight));

    for (int i = 0; i < (int) resultButtons.size(); ++i)
        resultButtons[(size_t)i]->setBounds(0, i * (rowHeight + rowGap),
                                            resultsContent.getWidth(), rowHeight);
}
