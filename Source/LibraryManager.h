#pragma once
#include <JuceHeader.h>
#include <sqlite3.h>

class LibraryManager final : private juce::Thread
{
public:
    struct Snapshot
    {
        juce::StringArray roots;
        juce::String status;
        int filesFound = 0;
        int foldersVisited = 0;
        int indexedFiles = 0;
        bool scanning = false;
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

private:
    void run() override;
    bool openDatabase(juce::String& error);
    bool initialiseSchema(juce::String& error);
    bool scanRoot(const juce::File& root, juce::AudioFormatManager& formats,
                  sqlite3* database, const juce::String& scanToken);
    static bool isSupportedAudioFile(const juce::File& file);
    void setStatus(const juce::String& text, int found, int folders, int indexed);

    mutable juce::CriticalSection lock;
    juce::StringArray roots;
    juce::String statusText { "No library folders added" };
    int filesFound = 0;
    int foldersVisited = 0;
    int indexedFiles = 0;
    bool scanning = false;
    juce::File databaseFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LibraryManager)
};
