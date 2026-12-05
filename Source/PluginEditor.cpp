#include "PluginEditor.h"

SampleFinderAudioProcessorEditor::SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor& p)
    : AudioProcessorEditor(&p)
{
    setSize(760, 700);

    title.setText("SAMPLE FINDER", juce::dontSendNotification);
    title.setFont(juce::Font(juce::FontOptions(25.0f, juce::Font::bold)));
    title.setColour(juce::Label::textColourId, juce::Colour(0xfff0f0f0));
    addAndMakeVisible(title);

    status.setFont(juce::Font(juce::FontOptions(11.0f)));
    status.setColour(juce::Label::textColourId, juce::Colour(0xffa0a0a0));
    addAndMakeVisible(status);

    addAndMakeVisible(addLibraryButton);
    addAndMakeVisible(rootsLabel);
    addAndMakeVisible(scanButton);
    addAndMakeVisible(loadReferenceButton);
    addAndMakeVisible(searchMode);
    addAndMakeVisible(searchButton);

    rootsLabel.setFont(juce::Font(juce::FontOptions(11.0f)));
    rootsLabel.setColour(juce::Label::textColourId, juce::Colour(0xffc7c9cc));
    rootsLabel.setJustificationType(juce::Justification::topLeft);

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
                    static_cast<SampleFinderAudioProcessor&>(*getAudioProcessor()).getLibraryManager().addRoot(folder);
                refreshLibraryStatus();
            });
    };

    scanButton.onClick = [this]
    {
        auto& library = static_cast<SampleFinderAudioProcessor&>(*getAudioProcessor()).getLibraryManager();
        if (library.getSnapshot().scanning)
            library.cancelScan();
        else
            library.startScan();
        refreshLibraryStatus();
    };

    loadReferenceButton.setEnabled(false);
    searchButton.setEnabled(false);
    loadReferenceButton.setTooltip("Reference loading is planned for the next milestone.");
    searchButton.setTooltip("Search is planned for the next milestone.");

    testHeading.setText("CLASSIFIER TEST BENCH", juce::dontSendNotification);
    testHeading.setFont(juce::Font(juce::FontOptions(16.0f, juce::Font::bold)));
    testHeading.setColour(juce::Label::textColourId, juce::Colour(0xffffd23f));
    addAndMakeVisible(testHeading);

    sampleInfo.setFont(juce::Font(juce::FontOptions(12.0f)));
    sampleInfo.setColour(juce::Label::textColourId, juce::Colour(0xffe0e0e0));
    sampleInfo.setJustificationType(juce::Justification::topLeft);
    sampleInfo.setMinimumHorizontalScale(0.8f);
    addAndMakeVisible(sampleInfo);

    reviewStats.setFont(juce::Font(juce::FontOptions(11.0f)));
    reviewStats.setColour(juce::Label::textColourId, juce::Colour(0xffa0a0a0));
    addAndMakeVisible(reviewStats);

    const juce::StringArray categories { "Kick", "Snare", "Clap", "Hi-hat", "Percussion", "Bass", "Tonal / FX", "Unknown" };
    testCategory.addItem("Filter: Kick", 1);
    expectedCategory.addItem("Expected: Kick", 1);
    for (int i = 1; i < categories.size(); ++i)
    {
        testCategory.addItem("Filter: " + categories[i], i + 1);
        expectedCategory.addItem("Expected: " + categories[i], i + 1);
    }
    testCategory.setSelectedId(1);
    expectedCategory.setSelectedId(1);
    addAndMakeVisible(testCategory);
    addAndMakeVisible(expectedCategory);
    addAndMakeVisible(nextSampleButton);
    addAndMakeVisible(openSampleButton);
    addAndMakeVisible(saveReviewButton);

    nextSampleButton.onClick = [this] { loadNextTestSample(); };
    openSampleButton.onClick = [this]
    {
        if (currentTestSample.path.isNotEmpty())
            juce::File(currentTestSample.path).startAsProcess();
    };
    saveReviewButton.onClick = [this]
    {
        if (currentTestSample.path.isEmpty())
            return;
        auto& library = static_cast<SampleFinderAudioProcessor&>(*getAudioProcessor()).getLibraryManager();
        const auto expected = expectedCategory.getText().fromFirstOccurrenceOf(": ", false, false);
        if (library.saveTestReview(currentTestSample.path, expected))
        {
            reviewStats.setText("Review saved. Load the next sample.", juce::dontSendNotification);
            currentTestSample = {};
            sampleInfo.setText("Sample reviewed. Click NEXT SAMPLE.", juce::dontSendNotification);
            refreshLibraryStatus();
        }
        else
        {
            reviewStats.setText("Could not save review. Check the local database.", juce::dontSendNotification);
        }
    };

    refreshLibraryStatus();
    refreshLibraryStatus();
    startTimerHz(3);
}

void SampleFinderAudioProcessorEditor::timerCallback()
{
    refreshLibraryStatus();
}

void SampleFinderAudioProcessorEditor::refreshLibraryStatus()
{
    const auto snapshot = static_cast<SampleFinderAudioProcessor&>(*getAudioProcessor()).getLibraryManager().getSnapshot();
    status.setText(snapshot.status, juce::dontSendNotification);

    juce::String rootsText;
    for (int i = 0; i < snapshot.roots.size(); ++i)
        rootsText << juce::String(i + 1) << ". " << snapshot.roots[i] << "\n";

    if (rootsText.isEmpty())
        rootsText = "No folders selected yet.";

    rootsText << "\\nIndexed records: " << juce::String(snapshot.indexedFiles);
    if (snapshot.classificationSummary.isNotEmpty())
        rootsText << "\\nCategories: " << snapshot.classificationSummary;
    rootsText << "\\nDatabase: " << static_cast<SampleFinderAudioProcessor&>(*getAudioProcessor())
                                      .getLibraryManager().getDatabaseFile().getFullPathName();
    rootsLabel.setText(rootsText, juce::dontSendNotification);
    scanButton.setButtonText(snapshot.scanning ? "CANCEL SCAN" : "SCAN LIBRARY");
    scanButton.setEnabled(!snapshot.roots.isEmpty() || snapshot.scanning);
    const auto stats = static_cast<SampleFinderAudioProcessor&>(*getAudioProcessor()).getLibraryManager().getReviewStats();
    reviewStats.setText("Manually reviewed: " + juce::String(stats.reviewed)
        + "   |   Matches: " + juce::String(stats.correct), juce::dontSendNotification);
    const bool hasSample = currentTestSample.path.isNotEmpty();
    openSampleButton.setEnabled(hasSample);
    saveReviewButton.setEnabled(hasSample);
}

void SampleFinderAudioProcessorEditor::loadNextTestSample()
{
    auto& library = static_cast<SampleFinderAudioProcessor&>(*getAudioProcessor()).getLibraryManager();
    const auto category = testCategory.getText().fromFirstOccurrenceOf(": ", false, false);
    currentTestSample = library.getRandomTestSample(category);
    if (currentTestSample.path.isEmpty())
    {
        sampleInfo.setText("No unreviewed samples left in this category. Try another category or rescan.", juce::dontSendNotification);
        openSampleButton.setEnabled(false);
        saveReviewButton.setEnabled(false);
        return;
    }

    sampleInfo.setText("AUTO LABEL: " + currentTestSample.category
        + "   |   SCORE: " + juce::String(currentTestSample.confidence * 100.0f, 1) + "%"
        + "\\nFILE: " + currentTestSample.filename
        + "\\nPATH: " + currentTestSample.path, juce::dontSendNotification);
    expectedCategory.setSelectedId(testCategory.getSelectedId(), juce::dontSendNotification);
    openSampleButton.setEnabled(true);
    saveReviewButton.setEnabled(true);
}

void SampleFinderAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff111214));
    g.setColour(juce::Colour(0xff242629));
    g.fillRoundedRectangle(18.0f, 18.0f, (float)getWidth() - 36.0f, (float)getHeight() - 36.0f, 12.0f);
    g.setColour(juce::Colour(0xffffd23f));
    g.fillRoundedRectangle(34.0f, 34.0f, 5.0f, 28.0f, 2.0f);
}

void SampleFinderAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(38);
    title.setBounds(area.removeFromTop(44));
    status.setBounds(area.removeFromTop(30));

    area.removeFromTop(12);
    addLibraryButton.setBounds(area.removeFromTop(36).removeFromLeft(180));
    area.removeFromTop(8);
    rootsLabel.setBounds(area.removeFromTop(150));
    area.removeFromTop(8);
    scanButton.setBounds(area.removeFromTop(36).removeFromLeft(180));
    area.removeFromTop(16);
    loadReferenceButton.setBounds(area.removeFromTop(36).removeFromLeft(180));
    area.removeFromTop(12);
    searchMode.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(18);
    searchButton.setBounds(area.removeFromTop(36).removeFromLeft(180));

    area.removeFromTop(18);
    testHeading.setBounds(area.removeFromTop(26));
    area.removeFromTop(6);
    testCategory.setBounds(area.removeFromTop(32).removeFromLeft(210));
    area.removeFromTop(6);
    nextSampleButton.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(8);
    sampleInfo.setBounds(area.removeFromTop(78));
    area.removeFromTop(8);
    openSampleButton.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(8);
    expectedCategory.setBounds(area.removeFromTop(32).removeFromLeft(210));
    area.removeFromTop(8);
    saveReviewButton.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(8);
    reviewStats.setBounds(area.removeFromTop(24));
}
