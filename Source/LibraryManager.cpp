#include "LibraryManager.h"

LibraryManager::LibraryManager() : juce::Thread("SampleFinder library scan") {}

LibraryManager::~LibraryManager()
{
    signalThreadShouldExit();
    stopThread(5000);
}

bool LibraryManager::addRoot(const juce::File& folder)
{
    if (!folder.isDirectory())
        return false;

    const auto canonical = folder.getFullPathName();
    {
        const juce::ScopedLock guard(lock);
        if (roots.contains(canonical))
            return false;
        roots.add(canonical);
        statusText = "Library folder added. Ready to scan.";
    }
    startScan();
    return true;
}

void LibraryManager::setRoots(const juce::StringArray& newRoots)
{
    const juce::ScopedLock guard(lock);
    roots.clear();
    for (const auto& path : newRoots)
    {
        const juce::File folder(path);
        if (folder.isDirectory() && !roots.contains(folder.getFullPathName()))
            roots.add(folder.getFullPathName());
    }
    statusText = roots.isEmpty() ? "No library folders added" : "Library folders restored. Ready to scan.";
}

juce::StringArray LibraryManager::getRoots() const
{
    const juce::ScopedLock guard(lock);
    return roots;
}

LibraryManager::Snapshot LibraryManager::getSnapshot() const
{
    const juce::ScopedLock guard(lock);
    return { roots, statusText, filesFound, foldersVisited, scanning };
}

void LibraryManager::startScan()
{
    {
        const juce::ScopedLock guard(lock);
        if (scanning || roots.isEmpty())
            return;
        scanning = true;
        filesFound = 0;
        foldersVisited = 0;
        statusText = "Scanning selected folders...";
    }
    startThread();
}

void LibraryManager::cancelScan()
{
    signalThreadShouldExit();
}

bool LibraryManager::isSupportedAudioFile(const juce::File& file)
{
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".wave" || ext == ".aif" || ext == ".aiff"
        || ext == ".flac" || ext == ".mp3" || ext == ".ogg";
}

void LibraryManager::run()
{
    juce::StringArray rootCopy;
    {
        const juce::ScopedLock guard(lock);
        rootCopy = roots;
    }

    juce::StringArray visitedPaths;
    int found = 0;
    int visited = 0;

    for (const auto& rootPath : rootCopy)
    {
        if (threadShouldExit())
            break;

        juce::Array<juce::File> pending;
        pending.add(juce::File(rootPath));

        while (!pending.isEmpty() && !threadShouldExit())
        {
            const auto folder = pending.removeAndReturn(pending.size() - 1);
            const auto canonical = folder.getFullPathName();
            if (visitedPaths.contains(canonical))
                continue;

            visitedPaths.add(canonical);
            ++visited;

            juce::Array<juce::File> children;
            folder.findChildFiles(children, juce::File::findFilesAndDirectories, false);

            for (const auto& child : children)
            {
                if (threadShouldExit())
                    break;

                // Do not follow symbolic links or Windows junctions.
                if (child.isSymbolicLink())
                    continue;

                if (child.isDirectory())
                    pending.add(child);
                else if (isSupportedAudioFile(child))
                    ++found;
            }

            {
                const juce::ScopedLock guard(lock);
                filesFound = found;
                foldersVisited = visited;
                statusText = "Scanning... " + juce::String(found) + " audio files in "
                    + juce::String(visited) + " folders";
            }
        }
    }

    {
        const juce::ScopedLock guard(lock);
        filesFound = found;
        foldersVisited = visited;
        scanning = false;
        statusText = threadShouldExit()
            ? "Scan cancelled. Found " + juce::String(found) + " audio files."
            : "Scan complete. Found " + juce::String(found) + " audio files in "
                + juce::String(visited) + " folders.";
    }
}
