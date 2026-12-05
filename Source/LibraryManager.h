#pragma once
#include <JuceHeader.h>

class LibraryManager final : private juce::Thread
{
public:
    struct Snapshot
    {
        juce::StringArray roots;
        juce::String status;
        int filesFound = 0;
        int foldersVisited = 0;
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

private:
    void run() override;
    static bool isSupportedAudioFile(const juce::File& file);

    mutable juce::CriticalSection lock;
    juce::StringArray roots;
    juce::String statusText { "No library folders added" };
    int filesFound = 0;
    int foldersVisited = 0;
    bool scanning = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LibraryManager)
};
