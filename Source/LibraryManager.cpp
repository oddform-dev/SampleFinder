#include "LibraryManager.h"

namespace
{
    constexpr int databaseSchemaVersion = 1;
    constexpr int batchSize = 500;

    juce::String sqliteError(sqlite3* db, const juce::String& operation)
    {
        return operation + ": " + (db != nullptr ? sqlite3_errmsg(db) : "SQLite unavailable");
    }

    bool execute(sqlite3* db, const char* sql, juce::String& error)
    {
        char* message = nullptr;
        const auto result = sqlite3_exec(db, sql, nullptr, nullptr, &message);
        if (result == SQLITE_OK)
            return true;
        error = message != nullptr ? juce::String::fromUTF8(message) : sqliteError(db, "SQLite error");
        sqlite3_free(message);
        return false;
    }

    class Statement
    {
    public:
        Statement(sqlite3* database, const char* sql) : db(database)
        {
            result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);
        }
        ~Statement() { if (statement != nullptr) sqlite3_finalize(statement); }
        bool valid() const { return result == SQLITE_OK && statement != nullptr; }
        sqlite3_stmt* get() const { return statement; }
        void reset() { sqlite3_reset(statement); sqlite3_clear_bindings(statement); }
    private:
        sqlite3* db = nullptr;
        sqlite3_stmt* statement = nullptr;
        int result = SQLITE_ERROR;
    };
}

LibraryManager::LibraryManager() : juce::Thread("SampleFinder library index")
{
    databaseFile = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile("oddform-dev").getChildFile("SampleFinder")
                       .getChildFile("library.sqlite");
}

LibraryManager::~LibraryManager()
{
    signalThreadShouldExit();
    stopThread(10000);
}

juce::File LibraryManager::getDatabaseFile() const
{
    return databaseFile;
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
        statusText = "Library folder added. Ready to index.";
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
    statusText = roots.isEmpty() ? "No library folders added" : "Library folders restored. Ready to index.";
}

juce::StringArray LibraryManager::getRoots() const
{
    const juce::ScopedLock guard(lock);
    return roots;
}

LibraryManager::Snapshot LibraryManager::getSnapshot() const
{
    const juce::ScopedLock guard(lock);
    return { roots, statusText, filesFound, foldersVisited, indexedFiles, scanning };
}

void LibraryManager::setStatus(const juce::String& text, int found, int folders, int indexed)
{
    const juce::ScopedLock guard(lock);
    statusText = text;
    filesFound = found;
    foldersVisited = folders;
    indexedFiles = indexed;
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
        indexedFiles = 0;
        statusText = "Opening local index...";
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

bool LibraryManager::openDatabase(juce::String& error)
{
    if (!databaseFile.getParentDirectory().createDirectory())
    {
        error = "Cannot create SampleFinder data folder: " + databaseFile.getParentDirectory().getFullPathName();
        return false;
    }

    sqlite3* db = nullptr;
    const auto result = sqlite3_open_v2(databaseFile.getFullPathName().toRawUTF8(), &db,
                                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                        nullptr);
    if (result != SQLITE_OK)
    {
        error = sqliteError(db, "Cannot open local SQLite index");
        if (db != nullptr) sqlite3_close(db);
        return false;
    }

    sqlite3_busy_timeout(db, 5000);
    if (!initialiseSchema(error))
    {
        sqlite3_close(db);
        return false;
    }

    activeDatabase = db;
    return true;
}

bool LibraryManager::initialiseSchema(juce::String& error)
{
    auto* db = activeDatabase;
    juce::ignoreUnused(db);
    return true;
}

void LibraryManager::run()
{
    juce::StringArray rootCopy;
    {
        const juce::ScopedLock guard(lock);
        rootCopy = roots;
    }

    sqlite3* db = nullptr;
    const auto openResult = sqlite3_open_v2(databaseFile.getFullPathName().toRawUTF8(), &db,
                                            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                                            nullptr);
    if (openResult != SQLITE_OK)
    {
        const auto message = sqliteError(db, "Cannot open local SQLite index");
        if (db != nullptr) sqlite3_close(db);
        setStatus(message, 0, 0, 0);
        const juce::ScopedLock guard(lock);
        scanning = false;
        return;
    }

    sqlite3_busy_timeout(db, 5000);
    juce::String error;
    const bool schemaOk =
        execute(db, "PRAGMA foreign_keys=ON;", error)
        && execute(db, "CREATE TABLE IF NOT EXISTS library_roots (id INTEGER PRIMARY KEY, canonical_path TEXT NOT NULL UNIQUE, added_at INTEGER NOT NULL);", error)
        && execute(db, "CREATE TABLE IF NOT EXISTS samples (id INTEGER PRIMARY KEY, root_id INTEGER NOT NULL REFERENCES library_roots(id) ON DELETE CASCADE, file_path TEXT NOT NULL UNIQUE, filename TEXT NOT NULL, extension TEXT NOT NULL, file_size INTEGER NOT NULL, modified_time INTEGER NOT NULL, duration_frames INTEGER NOT NULL DEFAULT 0, sample_rate REAL NOT NULL DEFAULT 0, channels INTEGER NOT NULL DEFAULT 0, scan_state INTEGER NOT NULL DEFAULT 0, last_seen_scan TEXT NOT NULL);", error)
        && execute(db, "CREATE INDEX IF NOT EXISTS idx_samples_root ON samples(root_id);", error)
        && execute(db, "CREATE INDEX IF NOT EXISTS idx_samples_filename ON samples(filename);", error)
        && execute(db, "PRAGMA user_version=1;", error);

    if (!schemaOk)
    {
        setStatus("SQLite schema error: " + error, 0, 0, 0);
        sqlite3_close(db);
        const juce::ScopedLock guard(lock);
        scanning = false;
        return;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    int totalFound = 0, totalFolders = 0, totalIndexed = 0;
    const auto scanToken = juce::Uuid().toString();

    for (const auto& rootPath : rootCopy)
    {
        if (threadShouldExit())
            break;

        const auto root = juce::File(rootPath);
        if (!root.isDirectory())
            continue;

        Statement rootInsert(db, "INSERT OR IGNORE INTO library_roots(canonical_path, added_at) VALUES(?1, ?2);");
        Statement rootQuery(db, "SELECT id FROM library_roots WHERE canonical_path=?1;");
        if (!rootInsert.valid() || !rootQuery.valid())
        {
            error = sqliteError(db, "Cannot prepare root statements");
            break;
        }

        sqlite3_bind_text(rootInsert.get(), 1, rootPath.toRawUTF8(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(rootInsert.get(), 2, juce::Time::currentTimeMillis());
        if (sqlite3_step(rootInsert.get()) != SQLITE_DONE)
        {
            error = sqliteError(db, "Cannot register library root");
            break;
        }

        sqlite3_bind_text(rootQuery.get(), 1, rootPath.toRawUTF8(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(rootQuery.get()) != SQLITE_ROW)
        {
            error = sqliteError(db, "Cannot read library root");
            break;
        }
        const auto rootId = sqlite3_column_int64(rootQuery.get(), 0);

        Statement lookup(db, "SELECT file_size, modified_time FROM samples WHERE file_path=?1;");
        Statement upsert(db, "INSERT INTO samples(root_id,file_path,filename,extension,file_size,modified_time,duration_frames,sample_rate,channels,scan_state,last_seen_scan) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11) ON CONFLICT(file_path) DO UPDATE SET root_id=excluded.root_id,filename=excluded.filename,extension=excluded.extension,file_size=excluded.file_size,modified_time=excluded.modified_time,duration_frames=excluded.duration_frames,sample_rate=excluded.sample_rate,channels=excluded.channels,scan_state=excluded.scan_state,last_seen_scan=excluded.last_seen_scan;");
        Statement seen(db, "UPDATE samples SET last_seen_scan=?1 WHERE file_path=?2;");
        if (!lookup.valid() || !upsert.valid() || !seen.valid())
        {
            error = sqliteError(db, "Cannot prepare sample statements");
            break;
        }

        if (!execute(db, "BEGIN IMMEDIATE;", error))
            break;

        juce::Array<juce::File> pending;
        pending.add(root);
        juce::StringArray visitedPaths;
        int rootFound = 0, rootIndexed = 0, rootFolders = 0;
        bool rootComplete = true;

        while (!pending.isEmpty() && !threadShouldExit())
        {
            const auto folder = pending.removeAndReturn(pending.size() - 1);
            const auto canonical = folder.getFullPathName();
            if (visitedPaths.contains(canonical))
                continue;
            visitedPaths.add(canonical);
            ++rootFolders;

            juce::Array<juce::File> children;
            folder.findChildFiles(children, juce::File::findFilesAndDirectories, false);

            for (const auto& child : children)
            {
                if (threadShouldExit())
                    break;
                if (child.isSymbolicLink())
                    continue;
                if (child.isDirectory())
                {
                    pending.add(child);
                    continue;
                }
                if (!isSupportedAudioFile(child))
                    continue;

                ++rootFound;
                const auto path = child.getFullPathName();
                const auto size = child.getSize();
                const auto modified = child.getLastModificationTime().toMilliseconds();

                lookup.reset();
                sqlite3_bind_text(lookup.get(), 1, path.toRawUTF8(), -1, SQLITE_TRANSIENT);
                const auto lookupResult = sqlite3_step(lookup.get());
                const bool unchanged = lookupResult == SQLITE_ROW
                    && sqlite3_column_int64(lookup.get(), 0) == size
                    && sqlite3_column_int64(lookup.get(), 1) == modified;

                if (unchanged)
                {
                    seen.reset();
                    sqlite3_bind_text(seen.get(), 1, scanToken.toRawUTF8(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(seen.get(), 2, path.toRawUTF8(), -1, SQLITE_TRANSIENT);
                    if (sqlite3_step(seen.get()) != SQLITE_DONE)
                    {
                        error = sqliteError(db, "Cannot update sample scan timestamp");
                        rootComplete = false;
                        break;
                    }
                    ++rootIndexed;
                }
                else
                {
                    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(child));
                    const auto duration = reader != nullptr ? reader->lengthInSamples : 0;
                    const auto sampleRate = reader != nullptr ? reader->sampleRate : 0.0;
                    const auto channels = reader != nullptr ? (int) reader->numChannels : 0;
                    const auto filename = child.getFileName();
                    const auto extension = child.getFileExtension().toLowerCase();
                    const auto state = reader != nullptr ? 1 : 2;

                    upsert.reset();
                    sqlite3_bind_int64(upsert.get(), 1, rootId);
                    sqlite3_bind_text(upsert.get(), 2, path.toRawUTF8(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(upsert.get(), 3, filename.toRawUTF8(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_text(upsert.get(), 4, extension.toRawUTF8(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_int64(upsert.get(), 5, size);
                    sqlite3_bind_int64(upsert.get(), 6, modified);
                    sqlite3_bind_int64(upsert.get(), 7, duration);
                    sqlite3_bind_double(upsert.get(), 8, sampleRate);
                    sqlite3_bind_int(upsert.get(), 9, channels);
                    sqlite3_bind_int(upsert.get(), 10, state);
                    sqlite3_bind_text(upsert.get(), 11, scanToken.toRawUTF8(), -1, SQLITE_TRANSIENT);

                    if (sqlite3_step(upsert.get()) != SQLITE_DONE)
                    {
                        error = sqliteError(db, "Cannot write sample metadata");
                        rootComplete = false;
                        break;
                    }
                    ++rootIndexed;
                }

                if ((rootFound % batchSize) == 0)
                {
                    totalFound += batchSize;
                    totalFolders = totalFolders + rootFolders;
                    totalIndexed += rootIndexed;
                    setStatus("Indexing... " + juce::String(rootFound) + " files in " + root.getFileName(),
                              totalFound, totalFolders, totalIndexed);
                }
            }
        }

        if (threadShouldExit())
            rootComplete = false;

        if (rootComplete)
        {
            Statement removeMissing(db, "DELETE FROM samples WHERE root_id=?1 AND last_seen_scan<>?2;");
            if (!removeMissing.valid())
            {
                error = sqliteError(db, "Cannot prepare stale-file cleanup");
                rootComplete = false;
            }
            else
            {
                sqlite3_bind_int64(removeMissing.get(), 1, rootId);
                sqlite3_bind_text(removeMissing.get(), 2, scanToken.toRawUTF8(), -1, SQLITE_TRANSIENT);
                if (sqlite3_step(removeMissing.get()) != SQLITE_DONE)
                {
                    error = sqliteError(db, "Cannot remove missing files");
                    rootComplete = false;
                }
            }
        }

        if (rootComplete)
            execute(db, "COMMIT;", error);
        else
            execute(db, "ROLLBACK;", error);

        totalFound += rootFound % batchSize;
        totalFolders += rootFolders;
        totalIndexed += rootIndexed;

        if (!rootComplete)
            break;
    }

    sqlite3_close(db);

    const bool cancelled = threadShouldExit();
    juce::String finalStatus;
    if (error.isNotEmpty())
        finalStatus = "Index error: " + error;
    else if (cancelled)
        finalStatus = "Index cancelled. Indexed " + juce::String(totalIndexed) + " files.";
    else
        finalStatus = "Index complete. " + juce::String(totalFound) + " audio files, "
            + juce::String(totalIndexed) + " indexed. Database: " + databaseFile.getFileName();

    setStatus(finalStatus, totalFound, totalFolders, totalIndexed);
    const juce::ScopedLock guard(lock);
    scanning = false;
}
