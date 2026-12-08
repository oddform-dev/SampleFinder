#include "LibraryManager.h"
#include "AudioClassifier.h"
#include "EmbeddingCodec.h"
#include "SearchRanking.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <array>

namespace
{
    constexpr int databaseSchemaVersion = 7;
    constexpr int clapEmbeddingVersion = 2; // 2: int8 + scale blob (see EmbeddingCodec.h); 1 was raw float32
    static_assert(embedding_codec::dimensions == ClapEngine::embeddingDimensions, "embedding size mismatch");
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

    // Splits on non-alphanumerics, letter/digit boundaries and camelCase, then lower-cases.
    juce::StringArray tokenise(const juce::String& text)
    {
        juce::StringArray tokens;
        juce::String current;
        auto flush = [&]
        {
            if (current.isNotEmpty())
            {
                tokens.add(current.toLowerCase());
                current.clear();
            }
        };

        juce::juce_wchar previous = 0;
        for (auto c : text)
        {
            if (!juce::CharacterFunctions::isLetterOrDigit(c))
            {
                flush();
                previous = 0;
                continue;
            }
            if (previous != 0)
            {
                const bool digitBoundary = juce::CharacterFunctions::isDigit(c) != juce::CharacterFunctions::isDigit(previous);
                const bool camelBoundary = juce::CharacterFunctions::isLowerCase(previous) && juce::CharacterFunctions::isUpperCase(c);
                if (digitBoundary || camelBoundary)
                    flush();
            }
            current += juce::String::charToString(c);
            previous = c;
        }
        flush();
        return tokens;
    }

    // Whole-token match (optionally plural). Prefix matching is only for long, unambiguous stems.
    bool hasWord(const juce::StringArray& tokens, const juce::String& word, bool allowPrefix = false)
    {
        for (const auto& token : tokens)
        {
            if (token == word || token == word + "s")
                return true;
            if (allowPrefix && token.startsWith(word))
                return true;
        }
        return false;
    }

    juce::String inferCategoryFromText(const juce::String& text, const juce::String& stored)
    {
        const auto tokens = tokenise(text);
        if (hasWord(tokens, "kick", true)) return "Kick";
        if (hasWord(tokens, "snare", true)) return "Snare";
        if (hasWord(tokens, "clap", true)) return "Clap";
        if (hasWord(tokens, "hat") || hasWord(tokens, "hihat")) return "Hi-hat";
        if (hasWord(tokens, "bass") || hasWord(tokens, "808") || hasWord(tokens, "sub")) return "Bass";
        if (hasWord(tokens, "perc", true) || hasWord(tokens, "rim") || hasWord(tokens, "tom")) return "Percussion";
        if (hasWord(tokens, "fx") || hasWord(tokens, "sfx") || hasWord(tokens, "impact") || hasWord(tokens, "riser")) return "Tonal / FX";
        return stored.isNotEmpty() ? stored : juce::String("Unknown");
    }

    // Tunable. Added to the distance when the labels differ, instead of excluding the sample.
    constexpr float categoryMismatchPenalty = 0.15f;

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
    // Initialize the bundled CLAP encoder; failed initialization keeps DSP fallback available.
    clapEngine = std::make_unique<ClapEngine>(ClapEngine::getBundledModelFile(), true);
    databaseFile = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                       .getChildFile("oddform-dev").getChildFile("SampleFinder")
                       .getChildFile("library.sqlite");
    loadSavedRoots();
}

juce::File LibraryManager::getRootsFile() const
{
    return databaseFile.getSiblingFile("library-roots.xml");
}

void LibraryManager::loadSavedRoots()
{
    const auto file = getRootsFile();
    if (file.existsAsFile())
    {
        std::unique_ptr<juce::XmlElement> xml(juce::XmlDocument::parse(file));
        if (xml != nullptr && xml->hasTagName("SampleFinderLibraries"))
        {
            for (auto* child : xml->getChildIterator())
            {
                if (!child->hasTagName("ROOT"))
                    continue;
                const juce::File folder(child->getStringAttribute("path"));
                const auto canonical = folder.getFullPathName();
                if (folder.isDirectory() && !roots.contains(canonical))
                    roots.add(canonical);
            }
        }
    }

    // One-time recovery for users upgrading from builds that stored roots only in SQLite / host state.
    if (roots.isEmpty() && databaseFile.existsAsFile())
    {
        sqlite3* db = nullptr;
        if (sqlite3_open_v2(databaseFile.getFullPathName().toRawUTF8(), &db, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK)
        {
            sqlite3_stmt* statement = nullptr;
            if (sqlite3_prepare_v2(db, "SELECT canonical_path FROM library_roots ORDER BY id;", -1, &statement, nullptr) == SQLITE_OK)
            {
                while (sqlite3_step(statement) == SQLITE_ROW)
                {
                    const auto* raw = reinterpret_cast<const char*>(sqlite3_column_text(statement, 0));
                    if (raw == nullptr) continue;
                    const juce::File folder(juce::String::fromUTF8(raw));
                    const auto canonical = folder.getFullPathName();
                    if (folder.isDirectory() && !roots.contains(canonical))
                        roots.add(canonical);
                }
            }
            if (statement != nullptr) sqlite3_finalize(statement);
            sqlite3_close(db);
        }
        if (!roots.isEmpty())
            saveRoots();
    }

    // Ensure the spectral columns exist before the first search. Previously this
    // migration ran only inside run() (the scan thread), while searchSimilar()
    // could be called immediately after opening the plugin against the old DB.
    if (databaseFile.existsAsFile())
    {
        sqlite3* db = nullptr;
        if (sqlite3_open_v2(databaseFile.getFullPathName().toRawUTF8(), &db,
                            SQLITE_OPEN_READWRITE | SQLITE_OPEN_FULLMUTEX, nullptr) == SQLITE_OK)
        {
            auto hasColumn = [db](const char* columnName)
            {
                sqlite3_stmt* statement = nullptr;
                bool found = false;
                if (sqlite3_prepare_v2(db, "PRAGMA table_info(samples);", -1, &statement, nullptr) == SQLITE_OK)
                {
                    while (sqlite3_step(statement) == SQLITE_ROW)
                    {
                        const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
                        if (name != nullptr && juce::String::fromUTF8(name) == columnName)
                        {
                            found = true;
                            break;
                        }
                    }
                }
                if (statement != nullptr)
                    sqlite3_finalize(statement);
                return found;
            };

            juce::String migrationError;
            bool migrationOk = true;
            if (!hasColumn("feature_centroid"))
                migrationOk = execute(db, "ALTER TABLE samples ADD COLUMN feature_centroid REAL NOT NULL DEFAULT 0;", migrationError);
            if (migrationOk && !hasColumn("feature_flatness"))
                migrationOk = execute(db, "ALTER TABLE samples ADD COLUMN feature_flatness REAL NOT NULL DEFAULT 0;", migrationError);
            if (migrationOk)
                migrationOk = execute(db, "PRAGMA user_version=7;", migrationError);

            if (!migrationOk)
                statusText = "SQLite spectral migration error: " + migrationError;
            sqlite3_close(db);
        }
    }

    if (!roots.isEmpty())
        statusText = "Library folders restored. Ready to scan.";

    if (clapEngine == nullptr || !clapEngine->isReady())
        statusText = "CLAP unavailable. DSP search remains available: "
            + (clapEngine != nullptr ? clapEngine->getLastError() : juce::String("engine not created"));
    else
        statusText = "CLAP encoder ready. Scan Library to build perceptual embeddings.";

    // Restore the persisted index summary immediately when the plugin is opened.
    // A new plugin build must not look like an empty library just because no scan ran yet.
    if (databaseFile.existsAsFile())
    {
        sqlite3* db = nullptr;
        if (sqlite3_open_v2(databaseFile.getFullPathName().toRawUTF8(), &db,
                            SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, nullptr) == SQLITE_OK)
        {
            sqlite3_stmt* statement = nullptr;
            if (sqlite3_prepare_v2(db,
                "SELECT COUNT(*) FROM samples WHERE scan_state=1 AND feature_duration>0;",
                -1, &statement, nullptr) == SQLITE_OK)
            {
                if (sqlite3_step(statement) == SQLITE_ROW)
                {
                    indexedFiles = sqlite3_column_int(statement, 0);
                    filesFound = indexedFiles;
                    if (indexedFiles > 0)
                        statusText = "Index ready. " + juce::String(indexedFiles)
                            + " audio files available. Scan only when the library changes.";
                }
            }
            if (statement != nullptr)
                sqlite3_finalize(statement);
            sqlite3_close(db);
        }
    }
}

void LibraryManager::saveRoots() const
{
    auto xml = std::make_unique<juce::XmlElement>("SampleFinderLibraries");
    const auto currentRoots = getRoots();
    for (const auto& path : currentRoots)
        xml->createNewChildElement("ROOT")->setAttribute("path", path);

    const auto file = getRootsFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText(xml->toString());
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

juce::Array<LibraryManager::SearchResult> LibraryManager::searchSimilar(
    const juce::File& referenceFile, bool similarVibe, int limit,
    std::function<void(int, int)> progress, juce::String& error, std::function<bool()> shouldCancel) const
{
    juce::Array<SearchResult> results;
    error.clear();
    if (!referenceFile.existsAsFile()) { error = "Reference file does not exist."; return results; }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(referenceFile));
    if (reader == nullptr) { error = "Cannot decode reference audio."; return results; }

    const auto reference = AudioClassifier::analyse(*reader);
    if (!reference.analysed) { error = "Reference analysis failed: file is silent or too short."; return results; }

    std::array<float, ClapEngine::embeddingDimensions> referenceEmbedding {};
    bool hasReferenceEmbedding = false;
    if (clapEngine != nullptr && clapEngine->isReady())
    {
        const auto sampleCount = static_cast<int>(juce::jmin<int64>(reader->lengthInSamples,
            static_cast<int64>(std::llround(reader->sampleRate * 10.0))));
        const int channels = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));
        juce::AudioBuffer<float> audio(channels, sampleCount);
        hasReferenceEmbedding = sampleCount > 0 && reader->read(&audio, 0, sampleCount, 0, true, channels > 1)
            && clapEngine->encode(audio, reader->sampleRate, referenceEmbedding);
    }

    double referenceNorm = 0.0;
    if (hasReferenceEmbedding)
    {
        for (const auto value : referenceEmbedding)
            referenceNorm += static_cast<double>(value) * value;
        referenceNorm = std::sqrt(referenceNorm);
    }

    // Category hints come from the path relative to the library root (same rule for the
    // reference and for candidates), so the user's own parent folders cannot leak into labels.
    juce::StringArray rootPrefixes;
    for (const auto& rootPath : getRoots())
    {
        auto prefix = juce::File(rootPath).getFullPathName();
        if (!prefix.endsWithChar(juce::File::getSeparatorChar()))
            prefix << juce::File::getSeparatorString();
        rootPrefixes.add(prefix);
    }
    auto labelText = [&rootPrefixes](const juce::String& fullPath) -> juce::String
    {
        for (const auto& prefix : rootPrefixes)
            if (fullPath.startsWithIgnoreCase(prefix))
                return fullPath.substring(prefix.length());
        const juce::File file(fullPath);
        return file.getFileName() + " " + file.getParentDirectory().getFileName();
    };

    const auto referenceCategory = inferCategoryFromText(labelText(referenceFile.getFullPathName()), reference.category);

    sqlite3* db = nullptr;
    const auto openResult = sqlite3_open_v2(databaseFile.getFullPathName().toRawUTF8(), &db,
        SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, nullptr);
    if (openResult != SQLITE_OK)
    {
        error = "Cannot open sample database: " + sqliteError(db, "SQLite");
        if (db != nullptr) sqlite3_close(db);
        return results;
    }
    sqlite3_busy_timeout(db, 5000);

    sqlite3_stmt* countStatement = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM samples WHERE scan_state=1 AND feature_duration>0;", -1, &countStatement, nullptr) != SQLITE_OK)
    {
        error = "Cannot count indexed samples: " + sqliteError(db, "SQLite");
        sqlite3_close(db);
        return results;
    }
    int total = 0;
    if (sqlite3_step(countStatement) == SQLITE_ROW) total = sqlite3_column_int(countStatement, 0);
    sqlite3_finalize(countStatement);

    // Keep one scoring path for the whole library until every eligible row has a current vector.
    int samplesWithoutEmbedding = 0;
    if (sqlite3_prepare_v2(db,
        "SELECT COUNT(*) FROM samples WHERE scan_state=1 AND feature_duration>0 "
        "AND (clap_version<>2 OR clap_embedding IS NULL OR length(clap_embedding)<>516);",
        -1, &countStatement, nullptr) != SQLITE_OK)
    {
        error = "Cannot check CLAP index coverage: " + sqliteError(db, "SQLite");
        sqlite3_close(db);
        return results;
    }
    if (sqlite3_step(countStatement) == SQLITE_ROW)
        samplesWithoutEmbedding = sqlite3_column_int(countStatement, 0);
    sqlite3_finalize(countStatement);
    const bool useClapRanking = hasReferenceEmbedding && samplesWithoutEmbedding == 0;

    sqlite3_stmt* statement = nullptr;
    const char* sql = "SELECT file_path, filename, classification, feature_low, feature_mid, feature_high, feature_duration, feature_crest, feature_zcr, feature_attack, feature_tail, feature_centroid, feature_flatness, clap_embedding FROM samples WHERE scan_state=1 AND feature_duration>0;";
    if (sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) != SQLITE_OK)
    {
        error = "Cannot prepare search query: " + sqliteError(db, "SQLite");
        sqlite3_close(db);
        return results;
    }

    struct Candidate { SearchResult result; float distance = 1.0f; };
    std::vector<Candidate> candidates;
    candidates.reserve((size_t) juce::jmax(0, total));
    const auto referencePath = referenceFile.getFullPathName();
    int processed = 0;
    int stepResult = SQLITE_OK;
    bool cancelled = false;
    while ((stepResult = sqlite3_step(statement)) == SQLITE_ROW)
    {
        if (shouldCancel && shouldCancel())
        {
            cancelled = true;
            break;
        }

        auto str = [statement](int col)
        {
            const auto* v = reinterpret_cast<const char*>(sqlite3_column_text(statement, col));
            return v != nullptr ? juce::String::fromUTF8(v) : juce::String();
        };
        const auto path = str(0);
        ++processed;
        if (path.compareIgnoreCase(referencePath) == 0)
        {
            if (progress && (processed % 256) == 0) progress(processed, total);
            continue;
        }

        const auto candidateCategory = inferCategoryFromText(labelText(path), str(2));
        const bool sameCategory = candidateCategory == referenceCategory;

        const float low = (float) sqlite3_column_double(statement, 3);
        const float mid = (float) sqlite3_column_double(statement, 4);
        const float high = (float) sqlite3_column_double(statement, 5);
        const float duration = (float) sqlite3_column_double(statement, 6);
        const float crest = (float) sqlite3_column_double(statement, 7);
        const float zcr = (float) sqlite3_column_double(statement, 8);
        const float attack = (float) sqlite3_column_double(statement, 9);
        const float tail = (float) sqlite3_column_double(statement, 10);

        const search_ranking::Features referenceFeatures {
            reference.lowRatio, reference.midRatio, reference.highRatio,
            reference.durationSeconds, reference.crestFactor, reference.zeroCrossingRate,
            reference.attackTimeSeconds, reference.tailEnergyRatio, reference.spectralCentroid, reference.spectralFlatness
        };
        const search_ranking::Features candidateFeatures {
            low, mid, high, duration, crest, zcr, attack, tail,
            (float) sqlite3_column_double(statement, 11), (float) sqlite3_column_double(statement, 12)
        };
        const auto featureDistance = search_ranking::calculateDistance(referenceFeatures, candidateFeatures, similarVibe);
        float distance = featureDistance.total;

        if (useClapRanking)
        {
            const void* blob = sqlite3_column_blob(statement, 13);
            const int bytes = sqlite3_column_bytes(statement, 13);
            double cosine = 0.0;
            if (blob != nullptr && bytes > 0
                && embedding_codec::cosine(referenceEmbedding.data(), referenceNorm, blob, (size_t) bytes, cosine))
            {
                const float clapDistance = static_cast<float>((1.0 - cosine) * 0.5);
                distance = search_ranking::combineWithClap(featureDistance.total, clapDistance);
            }
        }

        // Soft category preference: a mislabelled sample is ranked lower, not hidden.
        if (!sameCategory)
            distance += categoryMismatchPenalty;

        Candidate candidate;
        candidate.result.path = path;
        candidate.result.filename = str(1);
        candidate.result.category = candidateCategory;
        candidate.result.durationSeconds = duration;
        candidate.distance = distance;
        candidates.push_back(std::move(candidate));
        if (progress && (processed % 256) == 0) progress(processed, total);
    }
    if (cancelled)
        error = "Search cancelled.";
    else if (stepResult != SQLITE_DONE)
        error = "Search query failed after " + juce::String(processed) + " records: " + sqliteError(db, "SQLite");
    sqlite3_finalize(statement);
    sqlite3_close(db);
    if (error.isNotEmpty()) return results;

    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
    const int count = juce::jmin(limit, (int) candidates.size());
    for (int i = 0; i < count; ++i)
    {
        // Exponential mapping is deliberately conservative; this is a ranking score, not a probability.
        candidates[(size_t)i].result.score = 100.0f * std::exp(-2.2f * candidates[(size_t)i].distance);
        results.add(candidates[(size_t)i].result);
    }
    if (progress) progress(total, total);
    if (total == 0) error = "The index contains no analysed audio samples. Run Scan Library first.";
    else if (results.isEmpty()) error = "No analysed samples were available for ranking.";
    return results;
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
    saveRoots();
    startScan();
    return true;
}

void LibraryManager::setRoots(const juce::StringArray& newRoots)
{
    {
        const juce::ScopedLock guard(lock);
        // Some hosts briefly restore an empty/default plugin state while opening a project.
        // Do not let that erase the independently persisted library locations.
        if (!newRoots.isEmpty())
        {
            roots.clear();
            for (const auto& path : newRoots)
            {
                const juce::File folder(path);
                if (folder.isDirectory() && !roots.contains(folder.getFullPathName()))
                    roots.add(folder.getFullPathName());
            }
        }
        statusText = roots.isEmpty() ? "No library folders added" : "Library folders restored. Ready to scan.";
    }
    saveRoots();
}

juce::StringArray LibraryManager::getRoots() const
{
    const juce::ScopedLock guard(lock);
    return roots;
}

LibraryManager::Snapshot LibraryManager::getSnapshot() const
{
    const juce::ScopedLock guard(lock);
    return { roots, statusText, filesFound, foldersVisited, indexedFiles, scanning, classificationSummary };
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
        statusText = clapEngine != nullptr && clapEngine->isReady()
            ? "Opening index and preparing CLAP embeddings..."
            : "Opening local index...";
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

    // SQLite can create the database file, but it cannot create missing parent directories.
    // Ensure the per-user application data directory exists before opening the index.
    const auto directoryResult = databaseFile.getParentDirectory().createDirectory();
    if (directoryResult.failed())
    {
        setStatus("Cannot create local index directory: " + directoryResult.getErrorMessage(), 0, 0, 0);
        const juce::ScopedLock guard(lock);
        scanning = false;
        return;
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
        && execute(db, "CREATE INDEX IF NOT EXISTS idx_samples_filename ON samples(filename);", error);

    if (!schemaOk)
    {
        setStatus("SQLite schema error: " + error, 0, 0, 0);
        sqlite3_close(db);
        const juce::ScopedLock guard(lock);
        scanning = false;
        return;
    }

    int currentSchemaVersion = 0;
    {
        Statement versionQuery(db, "PRAGMA user_version;");
        if (versionQuery.valid() && sqlite3_step(versionQuery.get()) == SQLITE_ROW)
            currentSchemaVersion = sqlite3_column_int(versionQuery.get(), 0);
    }
    if (currentSchemaVersion < 2)
    {
        const bool migrationOk =
            execute(db, "ALTER TABLE samples ADD COLUMN classification TEXT NOT NULL DEFAULT 'Unclassified';", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN classification_confidence REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN analysis_version INTEGER NOT NULL DEFAULT 0;", error)
            && execute(db, "PRAGMA user_version=2;", error);
        if (!migrationOk)
        {
            setStatus("SQLite migration error: " + error, 0, 0, 0);
            sqlite3_close(db);
            const juce::ScopedLock guard(lock);
            scanning = false;
            return;
        }
        currentSchemaVersion = 2;
    }
    if (currentSchemaVersion < 3)
    {
        const bool reviewMigrationOk =
            execute(db, "ALTER TABLE samples ADD COLUMN manual_category TEXT NOT NULL DEFAULT '';", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN reviewed INTEGER NOT NULL DEFAULT 0;", error)
            && execute(db, "CREATE INDEX IF NOT EXISTS idx_samples_classification ON samples(classification, reviewed);", error)
            && execute(db, "PRAGMA user_version=3;", error);
        if (!reviewMigrationOk)
        {
            setStatus("SQLite review migration error: " + error, 0, 0, 0);
            sqlite3_close(db);
            const juce::ScopedLock guard(lock);
            scanning = false;
            return;
        }
    }

    if (currentSchemaVersion < 4)
    {
        const bool featureMigrationOk =
            execute(db, "ALTER TABLE samples ADD COLUMN feature_low REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN feature_mid REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN feature_high REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN feature_duration REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN feature_crest REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN feature_zcr REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "PRAGMA user_version=4;", error);
        if (!featureMigrationOk)
        {
            setStatus("SQLite feature migration error: " + error, 0, 0, 0);
            sqlite3_close(db);
            const juce::ScopedLock guard(lock);
            scanning = false;
            return;
        }
    }

    if (currentSchemaVersion < 5)
    {
        const bool envelopeMigrationOk =
            execute(db, "ALTER TABLE samples ADD COLUMN feature_attack REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN feature_tail REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "PRAGMA user_version=5;", error);
        if (!envelopeMigrationOk)
        {
            setStatus("SQLite envelope migration error: " + error, 0, 0, 0);
            sqlite3_close(db);
            const juce::ScopedLock guard(lock);
            scanning = false;
            return;
        }
    }

    if (currentSchemaVersion < 6)
    {
        const bool clapMigrationOk =
            execute(db, "ALTER TABLE samples ADD COLUMN clap_embedding BLOB;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN clap_version INTEGER NOT NULL DEFAULT 0;", error)
            && execute(db, "PRAGMA user_version=6;", error);
        if (!clapMigrationOk)
        {
            setStatus("SQLite CLAP migration error: " + error, 0, 0, 0);
            sqlite3_close(db);
            const juce::ScopedLock guard(lock);
            scanning = false;
            return;
        }
    }

    if (currentSchemaVersion < 7)
    {
        const bool spectralMigrationOk =
            execute(db, "ALTER TABLE samples ADD COLUMN feature_centroid REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "ALTER TABLE samples ADD COLUMN feature_flatness REAL NOT NULL DEFAULT 0;", error)
            && execute(db, "PRAGMA user_version=7;", error);
        if (!spectralMigrationOk)
        {
            setStatus("SQLite spectral migration error: " + error, 0, 0, 0);
            sqlite3_close(db);
            const juce::ScopedLock guard(lock);
            scanning = false;
            return;
        }
        currentSchemaVersion = 7;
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

        Statement lookup(db, "SELECT file_size, modified_time, analysis_version, clap_version FROM samples WHERE file_path=?1;");
        Statement upsert(db, "INSERT INTO samples(root_id,file_path,filename,extension,file_size,modified_time,duration_frames,sample_rate,channels,scan_state,last_seen_scan,classification,classification_confidence,analysis_version,feature_low,feature_mid,feature_high,feature_duration,feature_crest,feature_zcr,feature_attack,feature_tail,feature_centroid,feature_flatness,clap_embedding,clap_version) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18,?19,?20,?21,?22,?23,?24,?25,?26) ON CONFLICT(file_path) DO UPDATE SET root_id=excluded.root_id,filename=excluded.filename,extension=excluded.extension,file_size=excluded.file_size,modified_time=excluded.modified_time,duration_frames=excluded.duration_frames,sample_rate=excluded.sample_rate,channels=excluded.channels,scan_state=excluded.scan_state,last_seen_scan=excluded.last_seen_scan,classification=excluded.classification,classification_confidence=excluded.classification_confidence,analysis_version=excluded.analysis_version,feature_low=excluded.feature_low,feature_mid=excluded.feature_mid,feature_high=excluded.feature_high,feature_duration=excluded.feature_duration,feature_crest=excluded.feature_crest,feature_zcr=excluded.feature_zcr,feature_attack=excluded.feature_attack,feature_tail=excluded.feature_tail,feature_centroid=excluded.feature_centroid,feature_flatness=excluded.feature_flatness,clap_embedding=excluded.clap_embedding,clap_version=excluded.clap_version;");
        Statement seen(db, "UPDATE samples SET last_seen_scan=?1 WHERE file_path=?2;");
        if (!lookup.valid() || !upsert.valid() || !seen.valid())
        {
            error = sqliteError(db, "Cannot prepare sample statements");
            break;
        }

        if (!execute(db, "BEGIN IMMEDIATE;", error))
            break;
        bool inTransaction = true;

        juce::Array<juce::File> pending;
        pending.add(root);
        juce::StringArray visitedPaths;
        int rootFound = 0, rootIndexed = 0, rootFolders = 0;
        bool rootComplete = true;

        while (!pending.isEmpty() && rootComplete && !threadShouldExit())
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
                    && sqlite3_column_int64(lookup.get(), 1) == modified
                    && sqlite3_column_int(lookup.get(), 2) == AudioClassifier::analysisVersion
                    && (clapEngine == nullptr || !clapEngine->isReady()
                        || sqlite3_column_int(lookup.get(), 3) == clapEmbeddingVersion);
                lookup.reset(); // no pending read statement may stay open across a COMMIT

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
                    const auto classification = reader != nullptr ? AudioClassifier::analyse(*reader) : AudioClassification {};
                    const auto filename = child.getFileName();
                    const auto extension = child.getFileExtension().toLowerCase();
                    const auto state = reader != nullptr ? 1 : 2;
                    std::array<float, ClapEngine::embeddingDimensions> embedding {};
                    bool hasEmbedding = false;
                    if (reader != nullptr && clapEngine != nullptr && clapEngine->isReady())
                    {
                        const int sampleCount = static_cast<int>(juce::jmin<int64>(reader->lengthInSamples,
                            static_cast<int64>(std::llround(reader->sampleRate * 10.0))));
                        const int channelCount = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));
                        juce::AudioBuffer<float> audio(channelCount, sampleCount);
                        hasEmbedding = sampleCount > 0
                            && reader->read(&audio, 0, sampleCount, 0, true, channelCount > 1)
                            && clapEngine->encode(audio, reader->sampleRate, embedding);
                    }

                    std::array<std::uint8_t, embedding_codec::quantizedBytes> packedEmbedding {};
                    if (hasEmbedding)
                        hasEmbedding = embedding_codec::encode(embedding.data(), embedding.size(), packedEmbedding.data());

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
                    sqlite3_bind_text(upsert.get(), 12, classification.category.toRawUTF8(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_double(upsert.get(), 13, classification.confidence);
                    sqlite3_bind_int(upsert.get(), 14, reader != nullptr ? AudioClassifier::analysisVersion : 0);
                    sqlite3_bind_double(upsert.get(), 15, classification.lowRatio);
                    sqlite3_bind_double(upsert.get(), 16, classification.midRatio);
                    sqlite3_bind_double(upsert.get(), 17, classification.highRatio);
                    sqlite3_bind_double(upsert.get(), 18, classification.durationSeconds);
                    sqlite3_bind_double(upsert.get(), 19, classification.crestFactor);
                    sqlite3_bind_double(upsert.get(), 20, classification.zeroCrossingRate);
                    sqlite3_bind_double(upsert.get(), 21, classification.attackTimeSeconds);
                    sqlite3_bind_double(upsert.get(), 22, classification.tailEnergyRatio);
                    sqlite3_bind_double(upsert.get(), 23, classification.spectralCentroid);
                    sqlite3_bind_double(upsert.get(), 24, classification.spectralFlatness);
                    if (hasEmbedding)
                        sqlite3_bind_blob(upsert.get(), 25, packedEmbedding.data(), static_cast<int>(packedEmbedding.size()), SQLITE_TRANSIENT);
                    else
                        sqlite3_bind_null(upsert.get(), 25);
                    sqlite3_bind_int(upsert.get(), 26, hasEmbedding ? clapEmbeddingVersion : 0);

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
                    // Commit every batch so a cancel or a crash keeps the work already done.
                    if (!execute(db, "COMMIT;", error))
                    {
                        rootComplete = false;
                        break;
                    }
                    inTransaction = false;
                    if (!execute(db, "BEGIN IMMEDIATE;", error))
                    {
                        rootComplete = false;
                        break;
                    }
                    inTransaction = true;
                    setStatus("Indexing... " + juce::String(rootFound) + " files in " + root.getFileName(),
                              totalFound + rootFound, totalFolders + rootFolders, totalIndexed + rootIndexed);
                }
            }
        }

        // A cancelled scan did not see every file, so it must not delete "missing" ones.
        // Cancel is not an error: the batches written so far are committed below.
        const bool rootCancelled = threadShouldExit();

        if (rootComplete && !rootCancelled)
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

        // On error only the current (uncommitted) batch is rolled back.
        if (inTransaction)
            execute(db, rootComplete ? "COMMIT;" : "ROLLBACK;", error);

        if (rootComplete)
        {
            totalFound += rootFound;
            totalFolders += rootFolders;
            totalIndexed += rootIndexed;
        }

        if (!rootComplete)
            break;
    }

    juce::String summary;
    {
        Statement summaryQuery(db, "SELECT classification, COUNT(*) FROM samples GROUP BY classification ORDER BY COUNT(*) DESC;");
        if (summaryQuery.valid())
        {
            while (sqlite3_step(summaryQuery.get()) == SQLITE_ROW)
            {
                const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(summaryQuery.get(), 0));
                const auto count = sqlite3_column_int64(summaryQuery.get(), 1);
                if (summary.isNotEmpty()) summary << "   |   ";
                summary << (name != nullptr ? juce::String::fromUTF8(name) : "Unknown")
                        << ": " << juce::String((int64) count);
            }
        }
    }
    {
        const juce::ScopedLock guard(lock);
        classificationSummary = summary;
    }

    sqlite3_close(db);

    int embeddedSamples = 0;
    if (clapEngine != nullptr && clapEngine->isReady())
    {
        Statement embeddingCount(db,
            "SELECT COUNT(*) FROM samples WHERE scan_state=1 AND clap_version=2 "
            "AND clap_embedding IS NOT NULL AND length(clap_embedding)=516;");
        if (embeddingCount.valid() && sqlite3_step(embeddingCount.get()) == SQLITE_ROW)
            embeddedSamples = sqlite3_column_int(embeddingCount.get(), 0);
    }

    const bool cancelled = threadShouldExit();
    juce::String finalStatus;
    if (error.isNotEmpty())
        finalStatus = "Index error: " + error;
    else if (cancelled)
        finalStatus = "Index cancelled. Indexed " + juce::String(totalIndexed) + " files.";
    else
        finalStatus = "Index complete. " + juce::String(totalFound) + " audio files, "
            + juce::String(totalIndexed) + " indexed. "
            + (clapEngine != nullptr && clapEngine->isReady()
                ? "CLAP embeddings: " + juce::String(embeddedSamples) + ". "
                : "DSP-only index. ")
            + "Database: " + databaseFile.getFileName();

    setStatus(finalStatus, totalFound, totalFolders, totalIndexed);
    const juce::ScopedLock guard(lock);
    scanning = false;
}
