#include <onnxruntime_cxx_api.h>
#include "ClapAudioFrontend.h"

#include <array>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace
{
    void require(bool condition, const std::string& message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    std::wstring toWidePath(const char* utf8Path)
    {
        const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8Path, -1, nullptr, 0);
        require(required > 0, "Could not convert the model path from UTF-8.");
        std::wstring widePath(static_cast<size_t>(required), L'\0');
        const int converted = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                                   utf8Path, -1, widePath.data(), required);
        require(converted > 0, "Could not convert the model path from UTF-8.");
        widePath.resize(static_cast<size_t>(converted - 1));
        return widePath;
    }

    Ort::Env makeEnvironment()
    {
        return Ort::Env(ORT_LOGGING_LEVEL_WARNING, "SampleFinderAudioEnginePOC");
    }

    void runSigmoidSelfTest(const char* modelPathUtf8)
    {
        auto environment = makeEnvironment();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(1);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_BASIC);
        const auto modelPath = toWidePath(modelPathUtf8);
        Ort::Session session(environment, modelPath.c_str(), options);
        require(session.GetInputCount() == 1 && session.GetOutputCount() == 1,
                "Expected one model input and one output.");

        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = session.GetInputNameAllocated(0, allocator);
        auto outputName = session.GetOutputNameAllocated(0, allocator);
        constexpr std::array<int64_t, 3> shape{3, 4, 5};
        std::array<float, 60> input{};
        input[0] = 0.0f;
        input[1] = 1.0f;
        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto inputTensor = Ort::Value::CreateTensor<float>(memoryInfo, input.data(), input.size(), shape.data(), shape.size());
        const char* inputNames[] = { inputName.get() };
        const char* outputNames[] = { outputName.get() };
        auto outputs = session.Run(Ort::RunOptions{nullptr}, inputNames, &inputTensor, 1, outputNames, 1);
        const float* values = outputs[0].GetTensorData<float>();
        require(std::fabs(values[0] - 0.5f) < 1.0e-5f, "Unexpected sigmoid(0) result.");
        require(std::fabs(values[1] - 0.7310586f) < 1.0e-5f, "Unexpected sigmoid(1) result.");
        std::cout << "Sigmoid inference: PASS (" << values[0] << ", " << values[1] << ")\\n";
    }

    void runClapWavSelfTest(const char* modelPathUtf8, const char* wavPathUtf8)
    {
        const auto wavPath = std::string(wavPathUtf8);
        const auto wav = clap_frontend::readWav(wavPath);
        const auto waveform = clap_frontend::resampleAndPad(wav);
        const auto features = clap_frontend::makeLogMel(waveform);

        auto environment = makeEnvironment();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const auto modelPath = toWidePath(modelPathUtf8);
        std::cout << "Loading CLAP encoder...\\n";
        Ort::Session session(environment, modelPath.c_str(), options);
        require(session.GetInputCount() == 1 && session.GetOutputCount() >= 1,
                "Unexpected CLAP model input/output count.");

        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = session.GetInputNameAllocated(0, allocator);
        auto outputName = session.GetOutputNameAllocated(0, allocator);
        require(inputName && outputName, "Could not read CLAP input/output names.");

        constexpr std::array<int64_t, 4> shape{1, 1, 1001, 64};
        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto inputTensor = Ort::Value::CreateTensor<float>(
            memoryInfo, const_cast<float*>(features.data()), features.size(), shape.data(), shape.size());
        const char* inputNames[] = { inputName.get() };
        const char* outputNames[] = { outputName.get() };
        std::cout << "Running inference on real WAV audio...\\n";
        auto outputs = session.Run(Ort::RunOptions{nullptr}, inputNames, &inputTensor, 1, outputNames, 1);
        require(!outputs.empty() && outputs[0].IsTensor(), "CLAP returned no tensor.");
        const auto count = outputs[0].GetTensorTypeAndShapeInfo().GetElementCount();
        require(count == 512, "Expected 512 embedding values, got " + std::to_string(count));
        const float* embedding = outputs[0].GetTensorData<float>();
        double normSquared = 0.0;
        for (size_t i = 0; i < count; ++i)
        {
            require(std::isfinite(embedding[i]), "Embedding contains NaN or infinity.");
            normSquared += static_cast<double>(embedding[i]) * embedding[i];
        }
        const double norm = std::sqrt(normSquared);
        require(norm > 1.0e-8, "Embedding is all zero.");

        std::cout << "WAV: " << wavPath << "\\n";
        std::cout << "Source: " << wav.rate << " Hz, " << wav.channels << " channel(s), "
                  << wav.mono.size() << " samples\\n";
        std::cout << "Prepared waveform: 48000 Hz mono, 480000 samples\\n";
        std::cout << "Features: log-mel [1, 1, 1001, 64]\\n";
        std::cout << "Embedding: 512 values, L2 norm " << norm << "\\n";
        std::cout << "CLAP WAV INFERENCE: PASS\\n";
    }


    std::string csvEscape(const std::string& value)
    {
        std::string result = "\"";
        for (const char c : value)
        {
            if (c == '"') result += "\"\"";
            else result += c;
        }
        result += '"';
        return result;
    }

    std::vector<float> encodeWav(Ort::Session& session, const std::string& path)
    {
        const auto wav = clap_frontend::readWav(path);
        const auto waveform = clap_frontend::resampleAndPad(wav);
        const auto features = clap_frontend::makeLogMel(waveform);
        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = session.GetInputNameAllocated(0, allocator);
        auto outputName = session.GetOutputNameAllocated(0, allocator);
        constexpr std::array<int64_t, 4> shape{1, 1, 1001, 64};
        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto inputTensor = Ort::Value::CreateTensor<float>(
            memoryInfo, const_cast<float*>(features.data()), features.size(), shape.data(), shape.size());
        const char* inputNames[] = { inputName.get() };
        const char* outputNames[] = { outputName.get() };
        auto outputs = session.Run(Ort::RunOptions{nullptr}, inputNames, &inputTensor, 1, outputNames, 1);
        require(!outputs.empty() && outputs[0].IsTensor(), "CLAP returned no embedding for: " + path);
        const auto count = outputs[0].GetTensorTypeAndShapeInfo().GetElementCount();
        require(count == 512, "Expected 512 embedding values for: " + path);
        const float* values = outputs[0].GetTensorData<float>();
        std::vector<float> embedding(values, values + count);
        for (const auto value : embedding)
            require(std::isfinite(value), "Embedding contains NaN or infinity: " + path);
        return embedding;
    }

    double cosineSimilarity(const std::vector<float>& a, const std::vector<float>& b)
    {
        require(a.size() == b.size() && !a.empty(), "Embedding dimensions do not match.");
        double dot = 0.0, normA = 0.0, normB = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            dot += static_cast<double>(a[i]) * b[i];
            normA += static_cast<double>(a[i]) * a[i];
            normB += static_cast<double>(b[i]) * b[i];
        }
        require(normA > 1.0e-16 && normB > 1.0e-16, "Cannot compare a zero embedding.");
        return dot / std::sqrt(normA * normB);
    }

    void runClapFolderSearch(const char* modelPathUtf8, const char* referencePathUtf8,
                             const char* folderPathUtf8, int limit, const char* csvPathUtf8)
    {
        const auto root = std::filesystem::u8path(folderPathUtf8);
        require(std::filesystem::exists(root) && std::filesystem::is_directory(root),
                "Candidate folder does not exist or is not a directory.");

        std::vector<std::filesystem::path> files;
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it(root,
                 std::filesystem::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec))
        {
            if (ec) { ec.clear(); continue; }
            if (!it->is_regular_file(ec)) continue;
            auto extension = it->path().extension().u8string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (extension == ".wav") files.push_back(it->path());
        }
        std::sort(files.begin(), files.end());
        require(!files.empty(), "No WAV files found in candidate folder.");

        auto environment = makeEnvironment();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const auto modelPath = toWidePath(modelPathUtf8);
        std::cout << "Loading CLAP encoder once for batch search...\n";
        Ort::Session session(environment, modelPath.c_str(), options);

        const auto reference = encodeWav(session, referencePathUtf8);
        std::cout << "Reference embedding: 512 dimensions\n";
        std::vector<std::pair<double, std::string>> ranked;
        const auto referenceCanonical = std::filesystem::weakly_canonical(
            std::filesystem::u8path(referencePathUtf8), ec);
        int processed = 0, failed = 0;
        const int maxFiles = std::max(1, limit);
        for (const auto& file : files)
        {
            if (processed >= maxFiles) break;
            const auto candidateCanonical = std::filesystem::weakly_canonical(file, ec);
            if (!ec && candidateCanonical == referenceCanonical) { ec.clear(); continue; }
            ec.clear();
            const auto path = file.u8string();
            try
            {
                const auto candidate = encodeWav(session, path);
                ranked.emplace_back(cosineSimilarity(reference, candidate), path);
                ++processed;
            }
            catch (const std::exception& e)
            {
                ++failed;
                std::cerr << "SKIP: " << path << " (" << e.what() << ")\n";
            }
            if ((processed + failed) % 10 == 0)
                std::cout << "Processed " << (processed + failed) << " / " << std::min<int>(maxFiles, static_cast<int>(files.size())) << "\n";
        }
        require(!ranked.empty(), "No candidate WAV files could be analyzed.");
        std::sort(ranked.begin(), ranked.end(),
                  [](const auto& a, const auto& b) { return a.first > b.first; });

        std::ofstream csv(std::filesystem::u8path(csvPathUtf8), std::ios::binary);
        require(csv.good(), "Cannot create CSV report.");
        csv << "rank,cosine_similarity,file\n";
        const int shown = std::min<int>(30, static_cast<int>(ranked.size()));
        std::cout << "\nTop " << shown << " matches (cosine similarity):\n";
        for (int i = 0; i < static_cast<int>(ranked.size()); ++i)
        {
            csv << (i + 1) << ',' << std::fixed << std::setprecision(7)
                << ranked[i].first << ',' << csvEscape(ranked[i].second) << "\n";
            if (i < shown)
                std::cout << std::setw(2) << (i + 1) << ". "
                          << std::fixed << std::setprecision(5) << ranked[i].first
                          << "  " << ranked[i].second << "\n";
        }
        csv.close();
        std::cout << "\nAnalyzed: " << processed << ", skipped: " << failed
                  << ", WAV files discovered: " << files.size() << "\n";
        std::cout << "CSV report: " << csvPathUtf8 << "\n";
        std::cout << "NOTE: scores are cosine similarity, not calibrated probabilities.\n";
        std::cout << "CLAP FOLDER SEARCH: PASS\n";
    }


    std::string categoryFor(const std::filesystem::path& file, const std::filesystem::path& root)
    {
        const auto relative = std::filesystem::relative(file, root);
        auto it = relative.begin();
        if (it == relative.end()) return "Unknown";
        std::string category = it->u8string();
        std::transform(category.begin(), category.end(), category.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return category;
    }

    void runClapBenchmark(const char* modelPathUtf8, const char* folderPathUtf8,
                          const char* csvPathUtf8)
    {
        const auto root = std::filesystem::u8path(folderPathUtf8);
        require(std::filesystem::exists(root) && std::filesystem::is_directory(root),
                "Benchmark dataset root does not exist or is not a directory.");

        std::vector<std::filesystem::path> files;
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it(root,
                 std::filesystem::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec))
        {
            if (ec) { ec.clear(); continue; }
            if (!it->is_regular_file(ec)) continue;
            auto extension = it->path().extension().u8string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (extension == ".wav") files.push_back(it->path());
        }
        std::sort(files.begin(), files.end());
        require(files.size() >= 2, "Benchmark needs at least two WAV files.");

        auto environment = makeEnvironment();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const auto modelPath = toWidePath(modelPathUtf8);
        std::cout << "Loading CLAP encoder once for benchmark...\n";
        Ort::Session session(environment, modelPath.c_str(), options);

        struct Item { std::string path; std::string category; std::vector<float> embedding; };
        std::vector<Item> items;
        items.reserve(files.size());
        int failed = 0;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const auto path = files[i].u8string();
            try
            {
                items.push_back({path, categoryFor(files[i], root), encodeWav(session, path)});
            }
            catch (const std::exception& e)
            {
                ++failed;
                std::cerr << "SKIP: " << path << " (" << e.what() << ")\n";
            }
            if ((i + 1) % 10 == 0 || i + 1 == files.size())
                std::cout << "Encoded " << (i + 1) << " / " << files.size() << "\n";
        }
        require(items.size() >= 2, "Fewer than two WAV files could be encoded.");

        std::ofstream csv(std::filesystem::u8path(csvPathUtf8), std::ios::binary);
        require(csv.good(), "Cannot create benchmark CSV report.");
        csv << "reference,reference_category,rank,candidate,candidate_category,cosine_similarity,same_category\n";

        double precision5Sum = 0.0, precision10Sum = 0.0;
        int top1Correct = 0, evaluated = 0;
        std::map<std::string, std::pair<int, int>> categoryCounts;
        std::map<std::string, std::map<std::string, int>> confusion;
        struct CategoryMetrics { int queries = 0; int top1Hits = 0; double precision5 = 0.0; };
        std::map<std::string, CategoryMetrics> categoryMetrics;
        for (const auto& item : items) ++categoryCounts[item.category].first;

        for (size_t q = 0; q < items.size(); ++q)
        {
            if (categoryCounts[items[q].category].first < 2) continue;
            std::vector<std::pair<double, size_t>> ranked;
            ranked.reserve(items.size() - 1);
            for (size_t c = 0; c < items.size(); ++c)
            {
                if (c == q) continue;
                ranked.emplace_back(cosineSimilarity(items[q].embedding, items[c].embedding), c);
            }
            std::sort(ranked.begin(), ranked.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first; });

            const int k5 = std::min<int>(5, static_cast<int>(ranked.size()));
            const int k10 = std::min<int>(10, static_cast<int>(ranked.size()));
            int hits5 = 0, hits10 = 0;
            for (int r = 0; r < static_cast<int>(ranked.size()); ++r)
            {
                const auto& candidate = items[ranked[r].second];
                const bool same = candidate.category == items[q].category;
                if (r < k5 && same) ++hits5;
                if (r < k10 && same) ++hits10;
                if (r < 10)
                    csv << csvEscape(items[q].path) << ',' << csvEscape(items[q].category) << ','
                        << (r + 1) << ',' << csvEscape(candidate.path) << ','
                        << csvEscape(candidate.category) << ',' << std::fixed << std::setprecision(7)
                        << ranked[r].first << ',' << (same ? 1 : 0) << "\n";
            }
            const bool top1Same = !ranked.empty()
                && items[ranked.front().second].category == items[q].category;
            precision5Sum += static_cast<double>(hits5) / k5;
            precision10Sum += static_cast<double>(hits10) / k10;
            if (top1Same) ++top1Correct;
            ++evaluated;
            ++categoryCounts[items[q].category].second;
            auto& metrics = categoryMetrics[items[q].category];
            ++metrics.queries;
            if (top1Same) ++metrics.top1Hits;
            metrics.precision5 += static_cast<double>(hits5) / k5;
            if (!ranked.empty())
                ++confusion[items[q].category][items[ranked.front().second].category];
        }
        csv.close();
        require(evaluated > 0, "No benchmark queries had another sample in the same category.");

        std::cout << "\nCLAP CATEGORY BENCHMARK\n";
        std::cout << "WAV discovered: " << files.size() << ", encoded: " << items.size()
                  << ", skipped: " << failed << "\n";
        std::cout << "Evaluated references: " << evaluated << "\n";
        std::cout << "Top-1 category accuracy: " << std::fixed << std::setprecision(1)
                  << (100.0 * top1Correct / evaluated) << "%\n";
        std::cout << "Precision@5: " << (100.0 * precision5Sum / evaluated) << "%\n";
        std::cout << "Precision@10: " << (100.0 * precision10Sum / evaluated) << "%\n";
        std::cout << "Per-category metrics (queries / Top-1 / Precision@5):\\n";
        for (const auto& entry : categoryMetrics)
        {
            const auto& m = entry.second;
            if (m.queries > 0)
                std::cout << "  " << entry.first << ": " << m.queries << " / "
                          << std::fixed << std::setprecision(1)
                          << (100.0 * m.top1Hits / m.queries) << "% / "
                          << (100.0 * m.precision5 / m.queries) << "%\\n";
        }

        std::vector<std::string> categories;
        for (const auto& entry : categoryCounts)
            if (entry.second.first > 0) categories.push_back(entry.first);
        const std::filesystem::path reportPath = std::filesystem::u8path(csvPathUtf8);
        const auto matrixPath = reportPath.parent_path() / "clap_confusion_matrix.csv";
        std::ofstream matrix(matrixPath, std::ios::binary);
        require(matrix.good(), "Cannot create confusion matrix CSV.");
        matrix << "actual\\predicted";
        for (const auto& category : categories) matrix << ',' << csvEscape(category);
        matrix << "\\n";
        std::cout << "Top-1 confusion matrix (rows=actual, columns=predicted):\\n";
        for (const auto& actual : categories)
        {
            matrix << csvEscape(actual);
            std::cout << "  " << actual << ": ";
            for (size_t j = 0; j < categories.size(); ++j)
            {
                const int count = confusion[actual][categories[j]];
                matrix << ',' << count;
                if (j) std::cout << " | ";
                std::cout << categories[j] << '=' << count;
            }
            matrix << "\\n";
            std::cout << "\\n";
        }
        matrix.close();
        std::cout << "Detailed CSV report: " << csvPathUtf8 << "\\n";
        std::cout << "Confusion matrix CSV: " << matrixPath.u8string() << "\\n";
        std::cout << "NOTE: folder names are used as ground-truth labels; this measures category retrieval, not subjective sound similarity.\n";
        std::cout << "CLAP BENCHMARK: PASS\n";
    }


    void runClapMixedBenchmark(const char* modelPathUtf8, const char* folderPathUtf8,
                               const char* csvPathUtf8)
    {
        const auto root = std::filesystem::u8path(folderPathUtf8);
        require(std::filesystem::exists(root) && std::filesystem::is_directory(root),
                "Mixed benchmark root does not exist or is not a directory.");

        std::vector<std::filesystem::path> files;
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it(root,
                 std::filesystem::directory_options::skip_permission_denied, ec), end;
             it != end; it.increment(ec))
        {
            if (ec) { ec.clear(); continue; }
            if (!it->is_regular_file(ec)) continue;
            auto extension = it->path().extension().u8string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (extension == ".wav") files.push_back(it->path());
        }
        std::sort(files.begin(), files.end());
        require(files.size() >= 2, "Mixed benchmark needs at least two WAV files.");

        auto environment = makeEnvironment();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const auto modelPath = toWidePath(modelPathUtf8);
        std::cout << "Loading CLAP encoder once for unlabeled mixed-library benchmark...\n";
        Ort::Session session(environment, modelPath.c_str(), options);

        struct Item { std::string path; std::vector<float> embedding; };
        std::vector<Item> items;
        items.reserve(files.size());
        int failed = 0;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const auto path = files[i].u8string();
            try
            {
                items.push_back({path, encodeWav(session, path)});
            }
            catch (const std::exception& e)
            {
                ++failed;
                std::cerr << "SKIP: " << path << " (" << e.what() << ")\n";
            }
            if ((i + 1) % 10 == 0 || i + 1 == files.size())
                std::cout << "Encoded " << (i + 1) << " / " << files.size() << "\n";
        }
        require(items.size() >= 2, "Fewer than two WAV files could be encoded.");

        std::ofstream csv(std::filesystem::u8path(csvPathUtf8), std::ios::binary);
        require(csv.good(), "Cannot create mixed benchmark CSV report.");
        csv << "reference,rank,candidate,cosine_similarity\n";

        std::vector<double> top1Scores;
        double top5MeanSum = 0.0, top10MeanSum = 0.0;
        int evaluated = 0, top1Above90 = 0, top1Above95 = 0;
        for (size_t q = 0; q < items.size(); ++q)
        {
            std::vector<std::pair<double, size_t>> ranked;
            ranked.reserve(items.size() - 1);
            for (size_t candidate = 0; candidate < items.size(); ++candidate)
            {
                if (candidate == q) continue;
                ranked.emplace_back(cosineSimilarity(items[q].embedding, items[candidate].embedding), candidate);
            }
            std::sort(ranked.begin(), ranked.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first; });

            const int k5 = std::min<int>(5, static_cast<int>(ranked.size()));
            const int k10 = std::min<int>(10, static_cast<int>(ranked.size()));
            double mean5 = 0.0, mean10 = 0.0;
            for (int rank = 0; rank < static_cast<int>(ranked.size()); ++rank)
            {
                const double score = ranked[rank].first;
                if (rank < k5) mean5 += score;
                if (rank < k10) mean10 += score;
                if (rank < 10)
                    csv << csvEscape(items[q].path) << ',' << (rank + 1) << ','
                        << csvEscape(items[ranked[rank].second].path) << ','
                        << std::fixed << std::setprecision(7) << score << "\n";
            }
            mean5 /= k5;
            mean10 /= k10;
            const double top1 = ranked.front().first;
            top1Scores.push_back(top1);
            top5MeanSum += mean5;
            top10MeanSum += mean10;
            if (top1 >= 0.90) ++top1Above90;
            if (top1 >= 0.95) ++top1Above95;
            ++evaluated;
        }
        csv.close();

        std::sort(top1Scores.begin(), top1Scores.end());
        const double medianTop1 = top1Scores[top1Scores.size() / 2];
        const double meanTop1 = std::accumulate(top1Scores.begin(), top1Scores.end(), 0.0) / top1Scores.size();

        std::cout << "\nCLAP MIXED LIBRARY BENCHMARK (UNLABELED)\n";
        std::cout << "WAV discovered: " << files.size() << ", encoded: " << items.size()
                  << ", skipped: " << failed << "\n";
        std::cout << "Evaluated references: " << evaluated << "\n";
        std::cout << std::fixed << std::setprecision(4);
        std::cout << "Mean Top-1 cosine similarity: " << meanTop1 << "\n";
        std::cout << "Median Top-1 cosine similarity: " << medianTop1 << "\n";
        std::cout << "Mean Top-5 cosine similarity: " << (top5MeanSum / evaluated) << "\n";
        std::cout << "Mean Top-10 cosine similarity: " << (top10MeanSum / evaluated) << "\n";
        std::cout << "References with Top-1 >= 0.90: " << top1Above90 << " / " << evaluated
                  << " (" << (100.0 * top1Above90 / evaluated) << "%)\n";
        std::cout << "References with Top-1 >= 0.95: " << top1Above95 << " / " << evaluated
                  << " (" << (100.0 * top1Above95 / evaluated) << "%)\n";
        std::cout << "Detailed nearest-neighbor CSV (Top-10 per reference): " << csvPathUtf8 << "\n";
        std::cout << "NOTE: no folder labels are used. These are embedding-neighborhood diagnostics, "
                     "not category accuracy or proof of perceptual quality.\n";
        std::cout << "CLAP MIXED BENCHMARK: PASS\n";
    }

    void runClapEncoderSelfTest(const char* modelPathUtf8)
    {
        auto environment = makeEnvironment();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const auto modelPath = toWidePath(modelPathUtf8);

        std::cout << "Loading CLAP HTSAT audio encoder (this may take a moment)...\\n";
        Ort::Session session(environment, modelPath.c_str(), options);
        require(session.GetInputCount() == 1, "CLAP encoder must expose exactly one input.");
        require(session.GetOutputCount() >= 1, "CLAP encoder exposes no outputs.");

        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = session.GetInputNameAllocated(0, allocator);
        auto outputName = session.GetOutputNameAllocated(0, allocator);
        require(inputName && outputName, "Could not read CLAP input/output names.");

        // The published encoder expects precomputed log-mel features:
        // [batch, channel, frames, mel_bins] = [1, 1, 1001, 64].
        constexpr std::array<int64_t, 4> shape{1, 1, 1001, 64};
        std::vector<float> features(static_cast<size_t>(1001 * 64));
        for (size_t i = 0; i < features.size(); ++i)
        {
            const float phase = static_cast<float>(i % 257) / 257.0f;
            features[i] = -4.0f + 0.15f * std::sin(phase * 6.28318530718f);
        }

        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto inputTensor = Ort::Value::CreateTensor<float>(
            memoryInfo, features.data(), features.size(), shape.data(), shape.size());

        const char* inputNames[] = { inputName.get() };
        const char* outputNames[] = { outputName.get() };
        std::cout << "Running CLAP encoder inference...\\n";
        auto outputs = session.Run(Ort::RunOptions{nullptr}, inputNames, &inputTensor, 1, outputNames, 1);
        require(!outputs.empty() && outputs[0].IsTensor(), "CLAP encoder returned no tensor.");

        const auto outputInfo = outputs[0].GetTensorTypeAndShapeInfo();
        const auto elementCount = outputInfo.GetElementCount();
        require(elementCount == 512, "Expected a 512-dimensional CLAP embedding, got "
                                     + std::to_string(elementCount) + " values.");

        const float* embedding = outputs[0].GetTensorData<float>();
        require(embedding != nullptr, "CLAP encoder returned a null embedding.");
        double squaredNorm = 0.0;
        for (size_t i = 0; i < elementCount; ++i)
        {
            require(std::isfinite(embedding[i]), "CLAP embedding contains NaN or infinity.");
            squaredNorm += static_cast<double>(embedding[i]) * embedding[i];
        }
        const double norm = std::sqrt(squaredNorm);
        require(norm > 1.0e-8, "CLAP encoder returned an all-zero embedding.");

        std::cout << "Model: LAION CLAP HTSAT audio encoder\\n";
        std::cout << "Input: " << inputName.get() << " [1, 1, 1001, 64] float32\\n";
        std::cout << "Output: " << outputName.get() << " (" << elementCount << " values)\\n";
        std::cout << "Embedding L2 norm: " << norm << "\\n";
        std::cout << "CLAP ENCODER SELF-TEST: PASS\\n";
    }
}

int main(int argc, char** argv)
{
    try
    {
        const OrtApiBase* apiBase = OrtGetApiBase();
        const char* version = apiBase != nullptr ? apiBase->GetVersionString() : nullptr;
        require(version != nullptr && std::string(version).size() > 0,
                "ONNX Runtime returned an empty version string.");

        std::cout << "SampleFinder Audio Engine POC\\n";
        std::cout << "ONNX Runtime: " << version << "\\n";
        std::cout << "Execution provider: CPU (default)\\n";

        if (argc > 3 && std::string(argv[1]) == "--clap-wav-self-test")
            runClapWavSelfTest(argv[2], argv[3]);
        else if (argc > 3 && (std::string(argv[1]) == "--clap-benchmark" || std::string(argv[1]) == "--clap-benchmark-silence"))
        {
            clap_frontend::repeatPadShortClips = std::string(argv[1]) != "--clap-benchmark-silence";
            std::cout << "Short-clip padding: " << (clap_frontend::repeatPadShortClips ? "repeat" : "silence") << "\\n";
            runClapBenchmark(argv[2], argv[3], argc > 4 ? argv[4] : "clap_benchmark.csv");
        }
        else if (argc > 3 && std::string(argv[1]) == "--clap-mixed-benchmark")
            runClapMixedBenchmark(argv[2], argv[3], argc > 4 ? argv[4] : "clap_mixed_benchmark.csv");
        else if (argc > 4 && std::string(argv[1]) == "--clap-search")
        {
            const int limit = argc > 5 ? std::max(1, std::atoi(argv[5])) : 50;
            const char* csvPath = argc > 6 ? argv[6] : "clap_similarity.csv";
            runClapFolderSearch(argv[2], argv[3], argv[4], limit, csvPath);
        }
        else if (argc > 2 && std::string(argv[1]) == "--clap-self-test")
            runClapEncoderSelfTest(argv[2]);
        else if (argc > 2 && std::string(argv[1]) == "--self-test")
            runSigmoidSelfTest(argv[2]);
        else
            std::cout << "Usage: samplefinder_engine_poc.exe --clap-benchmark <audio_model.onnx> <dataset_root> [report.csv] | --clap-mixed-benchmark <audio_model.onnx> <mixed_root> [report.csv] | --clap-wav-self-test <audio_model.onnx> <input.wav> | --clap-search <audio_model.onnx> <reference.wav> <folder> [limit] [report.csv]\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Audio engine test failed: " << exception.what() << "\\n";
        return 1;
    }
}
