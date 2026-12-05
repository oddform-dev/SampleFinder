#include "PluginEditor.h"

SampleFinderAudioProcessorEditor::SampleFinderAudioProcessorEditor(SampleFinderAudioProcessor& p)
    : AudioProcessorEditor(&p)
{
    setSize(620, 420);
    title.setText("SAMPLE FINDER", juce::dontSendNotification);
    title.setFont(juce::Font(juce::FontOptions(25.0f, juce::Font::bold)));
    title.setColour(juce::Label::textColourId, juce::Colour(0xfff0f0f0));
    addAndMakeVisible(title);
    status.setText("FOUNDATION BUILD / SEARCH NOT IMPLEMENTED", juce::dontSendNotification);
    status.setFont(juce::Font(juce::FontOptions(11.0f)));
    status.setColour(juce::Label::textColourId, juce::Colour(0xffa0a0a0));
    addAndMakeVisible(status);
    addAndMakeVisible(addLibraryButton);
    addAndMakeVisible(loadReferenceButton);
    addAndMakeVisible(searchMode);
    addAndMakeVisible(searchButton);
    searchMode.addItem("Exact Match", 1);
    searchMode.addItem("Similar Vibe", 2);
    searchMode.setSelectedId(1);
    addLibraryButton.setEnabled(false);
    loadReferenceButton.setEnabled(false);
    searchButton.setEnabled(false);
    addLibraryButton.setTooltip("Library management is planned for Phase 1.");
    loadReferenceButton.setTooltip("Reference loading is planned for Phase 2.");
    searchButton.setTooltip("Search is planned for Phase 2.");
}
void SampleFinderAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff111214));
    g.setColour(juce::Colour(0xff242629));
    g.fillRoundedRectangle(18.0f, 18.0f, (float)getWidth()-36.0f, (float)getHeight()-36.0f, 12.0f);
    g.setColour(juce::Colour(0xffffd23f));
    g.fillRoundedRectangle(34.0f, 34.0f, 5.0f, 28.0f, 2.0f);
}
void SampleFinderAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(38);
    title.setBounds(area.removeFromTop(44));
    status.setBounds(area.removeFromTop(30));
    area.removeFromTop(28);
    addLibraryButton.setBounds(area.removeFromTop(36).removeFromLeft(180));
    area.removeFromTop(12);
    loadReferenceButton.setBounds(area.removeFromTop(36).removeFromLeft(180));
    area.removeFromTop(12);
    searchMode.setBounds(area.removeFromTop(34).removeFromLeft(180));
    area.removeFromTop(18);
    searchButton.setBounds(area.removeFromTop(42).removeFromLeft(180));
}