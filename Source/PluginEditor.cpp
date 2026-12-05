#include "PluginEditor.h"

SampleFinderAudioProcessorEditor::SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor& p)
    : AudioProcessorEditor(&p)
{
    setSize(760, 850);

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
    referenceLabel.setText("No reference loaded", juce::dontSendNotification);
    addAndMakeVisible(referenceLabel);

    resultsHeading.setText("SEARCH RESULTS", juce::dontSendNotification);
    resultsHeading.setFont(juce::Font(juce::FontOptions(15.0f, juce::Font::bold)));
    resultsHeading.setColour(juce::Label::textColourId, juce::Colour(0xffffd23f));
    addAndMakeVisible(resultsHeading);

    addAndMakeVisible(addLibraryButton);
    addAndMakeVisible(scanButton);
    addAndMakeVisible(loadReferenceButton);
    addAndMakeVisible(referencePlayButton);
    addAndMakeVisible(stopButton);
    addAndMakeVisible(searchMode);
    addAndMakeVisible(searchButton);

    searchMode.addItem("Exact Match", 1);
    searchMode.addItem("Similar Vibe", 2);
    searchMode.setSelectedId(1);

    addLibraryButton.onClick = [this]
    {
        folderChooser = std::make_unique<juce::FileChooser>(
            "Select a sample library folder", juce::File::getSpecialLocation(juce::File::userMusicDirectory), "*");
        folderChooser->launchAsync(juce::FileBrowserComponent::openMode
                                       | juce::FileBrowserComponent::canSelectDirectories,
            [this](const juce::FileChooser& chooser)
            {
                const auto folder = chooser.getResult();
                if (folder.isDirectory())
                    getProcessor().getLibraryManager().addRoot(folder);
                refreshLibraryStatus();
            });
    };

    scanButton.onClick = [this]
    {
        auto& library = getProcessor().getLibraryManager();
        if (library.getSnapshot().scanning)
            library.cancelScan();
        else
            library.startScan();
        refreshLibraryStatus();
    };

    loadReferenceButton.onClick = [this]
    {
        referenceChooser = std::make_unique<juce::FileChooser>(
            "Choose reference audio", juce::File(), "*.wav;*.wave;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        referenceChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& chooser)
            {
                const auto file = chooser.getResult();
                if (file.existsAsFile())
                    loadReference(file);
            });
    };

    referencePlayButton.onClick = [this]
    {
        if (referenceFile.existsAsFile())
            getProcessor().loadPreviewFile(referenceFile);
    };
    stopButton.onClick = [this] { getProcessor().stopPreview(); };
    searchButton.onClick = [this] { runSearch(); };

    for (int i = 0; i < 10; ++i)
    {
        auto button = std::make_unique<juce::TextButton>("");
        button->setJustificationType(juce::Justification::centredLeft);
        button->setEnabled(false);
        button->onClick = [this, i] { playResult(i); };
        addAndMakeVisible(*button);
        resultButtons.push_back(std::move(button));
    }

    refreshLibraryStatus();
    startTimerHz(3);
}

SampleFinderAudioProcessor& SampleFinderAudioProcessorEditor::getProcessor() const
{
    return *static_cast<SampleFinderAudioProcessor*>(getAudioProcessor());
}

void SampleFinderAudioProcessorEditor::timerCallback()
{
    refreshLibraryStatus();
}

void SampleFinderAudioProcessorEditor::refreshLibraryStatus()
{
    const auto snapshot = getProcessor().getLibraryManager().getSnapshot();
    status.setText(snapshot.status, juce::dontSendNotification);

    juce::String rootsText;
    for (int i = 0; i < snapshot.roots.size(); ++i)
        rootsText << juce::String(i + 1) << ". " << snapshot.roots[i] << "\n";
    if (rootsText.isEmpty())
        rootsText = "No folders selected yet.";
    rootsText << "\nIndexed records: " << juce::String(snapshot.indexedFiles);
    rootsText << "\nDatabase: " << getProcessor().getLibraryManager().getDatabaseFile().getFullPathName();
    rootsLabel.setText(rootsText, juce::dontSendNotification);
    scanButton.setButtonText(snapshot.scanning ? "CANCEL SCAN" : "SCAN LIBRARY");
    scanButton.setEnabled(!snapshot.roots.isEmpty() || snapshot.scanning);
    searchButton.setEnabled(referenceFile.existsAsFile() && !snapshot.scanning && !snapshot.roots.isEmpty());
    referencePlayButton.setEnabled(referenceFile.existsAsFile());
}

void SampleFinderAudioProcessorEditor::loadReference(const juce::File& file)
{
    referenceFile = file;
    referenceLabel.setText(file.getFileName() + "   |   " + juce::String(file.getSize() / 1024) + " KB",
                           juce::dontSendNotification);
    searchResults.clear();
    refreshResults();
    refreshLibraryStatus();
}

void SampleFinderAudioProcessorEditor::runSearch()
{
    if (!referenceFile.existsAsFile())
        return;

    searchButton.setEnabled(false);
    status.setText("Analysing reference and searching local index...", juce::dontSendNotification);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(1);

    searchResults = getProcessor().getLibraryManager().searchSimilar(referenceFile, searchMode.getSelectedId() == 2, 10);
    refreshResults();
    status.setText("Search complete. " + juce::String(searchResults.size()) + " results.", juce::dontSendNotification);
    refreshLibraryStatus();
}

void SampleFinderAudioProcessorEditor::playResult(int index)
{
    if (!juce::isPositiveAndBelow(index, searchResults.size()))
        return;
    getProcessor().loadPreviewFile(juce::File(searchResults.getReference(index).path));
}

void SampleFinderAudioProcessorEditor::refreshResults()
{
    for (int i = 0; i < (int) resultButtons.size(); ++i)
    {
        if (i < searchResults.size())
        {
            const auto& result = searchResults.getReference(i);
            resultButtons[(size_t)i]->setButtonText("▶  " + result.filename + "     "
                + juce::String(result.score, 1) + "%     " + result.category);
            resultButtons[(size_t)i]->setEnabled(true);
        }
        else
        {
            resultButtons[(size_t)i]->setButtonText("");
            resultButtons[(size_t)i]->setEnabled(false);
        }
    }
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
    rootsLabel.setBounds(area.removeFromTop(92));
    area.removeFromTop(8);
    scanButton.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(14);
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
    area.removeFromTop(16);
    resultsHeading.setBounds(area.removeFromTop(26));
    area.removeFromTop(6);
    for (auto& button : resultButtons)
    {
        button->setBounds(area.removeFromTop(34));
        area.removeFromTop(4);
    }
}
