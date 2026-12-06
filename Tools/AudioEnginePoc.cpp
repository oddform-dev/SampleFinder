#include <onnxruntime_cxx_api.h>
#include "ClapAudioFrontend.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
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
        else if (argc > 2 && std::string(argv[1]) == "--clap-self-test")
            runClapEncoderSelfTest(argv[2]);
        else if (argc > 2 && std::string(argv[1]) == "--self-test")
            runSigmoidSelfTest(argv[2]);
        else
            std::cout << "Usage: samplefinder_engine_poc.exe --clap-wav-self-test <audio_encoder.onnx> <input.wav>\\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Audio engine test failed: " << exception.what() << "\\n";
        return 1;
    }
}
