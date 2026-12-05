#pragma once
#include <JuceHeader.h>
#include <sqlite3.h>

class LibraryManager final : private juce::Thread
{
public:
    struct TestSample
    {
        juce::String path;
        juce::String filename;
        juce::String category;
        float confidence = 0.0f;
        juce::String manualCategory;
        bool reviewed = false;
    };

    struct ReviewStats
    {
        int reviewed = 0;
        int correct = 0;
    };

    struct Snapshot
    {
        juce::StringArray roots;
        juce::String status;
        int filesFound = 0;
        int foldersVisited = 0;
        int indexedFiles = 0;
        bool scanning = false;
        juce::String classificationSummary;
    };

    LibraryManager();
    ~LibraryManager() override;

    bool addRoot(const juce::File& folder);
    void setRoots(const juce::StringArray& roots);
    juce::StringArray getRoots() const;
    Snapshot getSnapshot() const;
    void startScan();
    void cancelScan();
    juce::File getDatabaseFile() const;
    TestSample getRandomTestSample(const juce::String& category) const;
    bool saveTestReview(const juce::String& path, const juce::String& expectedCategory) const;
    ReviewStats getReviewStats() const;

private:
    void run() override;
    bool scanRoot(const juce::File& root, juce::AudioFormatManager& formats,
                  sqlite3* database, const juce::String& scanToken);
    static bool isSupportedAudioFile(const juce::File& file);
    void setStatus(const juce::String& text, int found, int folders, int indexed);
    void loadSavedRoots();
    void saveRoots() const;
    juce::File getRootsFile() const;

    mutable juce::CriticalSection lock;
    juce::StringArray roots;
    juce::String statusText { "No library folders added" };
    int filesFound = 0;
    int foldersVisited = 0;
    int indexedFiles = 0;
    bool scanning = false;
    juce::String classificationSummary;
    juce::File databaseFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LibraryManager)
};
