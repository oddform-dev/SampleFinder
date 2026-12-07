#include "ClapEngine.h"
#include "../Tools/ClapAudioFrontend.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include <iterator>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace
{
#if JUCE_WINDOWS
    void clapModuleAnchor() {}
    HMODULE onnxRuntimeModule = nullptr; // Keep the explicitly loaded runtime alive for the process lifetime.
#endif
}

juce::File ClapEngine::getBundledRuntimeFile()
{
#if JUCE_WINDOWS
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&clapModuleAnchor), &module))
    {
        wchar_t modulePath[32768] {};
        const auto length = GetModuleFileNameW(module, modulePath, static_cast<DWORD>(std::size(modulePath)));
        if (length > 0 && length < std::size(modulePath))
            return juce::File(modulePath).getParentDirectory().getChildFile("onnxruntime.dll");
    }
#endif
    return {};
}

juce::File ClapEngine::getBundledModelFile()
{
    const auto runtimeFile = getBundledRuntimeFile();
    if (runtimeFile == juce::File()) return {};
    return runtimeFile.getParentDirectory().getParentDirectory()
        .getChildFile("Resources").getChildFile("clap").getChildFile("audio_model.onnx");
}

ClapEngine::ClapEngine(const juce::File& modelFile, bool initializeEnvironment)
{
    try
    {
        const auto runtimeFile = getBundledRuntimeFile();
        if (!runtimeFile.existsAsFile())
            throw std::runtime_error("ONNX Runtime DLL not found: " + runtimeFile.getFullPathName().toStdString());
#if JUCE_WINDOWS
        if (onnxRuntimeModule == nullptr)
        {
            onnxRuntimeModule = LoadLibraryW(runtimeFile.getFullPathName().toWideCharPointer());
            if (onnxRuntimeModule == nullptr)
                throw std::runtime_error("Cannot load ONNX Runtime DLL. Windows error: " + std::to_string(GetLastError()));
        }
#endif
        runtimeLoaded = true;
        // Stage 1 deliberately stops after LoadLibrary succeeds. Do not call any ONNX
        // Runtime API yet: this isolates DLL loading from Ort::Env initialization.
        if (!initializeEnvironment)
        {
            lastError = "ONNX Runtime DLL loaded; Ort::Env and CLAP session are disabled for staged validation.";
            return;
        }

        environment = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "SampleFinder");

        if (!modelFile.existsAsFile())
            throw std::runtime_error("CLAP model not found: " + modelFile.getFullPathName().toStdString());
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(2);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        session = std::make_unique<Ort::Session>(*environment, modelFile.getFullPathName().toWideCharPointer(), options);

        if (session->GetInputCount() != 1 || session->GetOutputCount() < 1)
            throw std::runtime_error("Unexpected CLAP model input/output signature.");
    }
    catch (const std::exception& e)
    {
        lastError = e.what();
        session.reset();
    }
}

bool ClapEngine::encode(const juce::AudioBuffer<float>& audio, double sourceSampleRate,
                        std::array<float, embeddingDimensions>& embedding)
{
    if (!session)
    {
        lastError = "CLAP engine is not initialized.";
        return false;
    }
    if (audio.getNumSamples() <= 0 || audio.getNumChannels() <= 0
        || sourceSampleRate < 8000.0 || sourceSampleRate > 384000.0)
    {
        lastError = "Invalid audio buffer or sample rate.";
        return false;
    }

    try
    {
        clap_frontend::WavData wav;
        wav.rate = static_cast<int>(std::llround(sourceSampleRate));
        wav.channels = audio.getNumChannels();
        wav.mono.resize(static_cast<size_t>(audio.getNumSamples()));
        for (int sample = 0; sample < audio.getNumSamples(); ++sample)
        {
            double sum = 0.0;
            for (int channel = 0; channel < audio.getNumChannels(); ++channel)
                sum += audio.getReadPointer(channel)[sample];
            wav.mono[static_cast<size_t>(sample)] = static_cast<float>(sum / audio.getNumChannels());
        }

        const auto waveform = clap_frontend::resampleAndPad(wav);
        const auto features = clap_frontend::makeLogMel(waveform);
        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = session->GetInputNameAllocated(0, allocator);
        auto outputName = session->GetOutputNameAllocated(0, allocator);
        constexpr std::array<int64_t, 4> shape { 1, 1, 1001, 64 };
        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto inputTensor = Ort::Value::CreateTensor<float>(
            memoryInfo, const_cast<float*>(features.data()), features.size(), shape.data(), shape.size());
        const char* inputNames[] = { inputName.get() };
        const char* outputNames[] = { outputName.get() };
        auto outputs = session->Run(Ort::RunOptions { nullptr }, inputNames, &inputTensor, 1, outputNames, 1);
        if (outputs.empty() || !outputs[0].IsTensor()
            || outputs[0].GetTensorTypeAndShapeInfo().GetElementCount() != embeddingDimensions)
            throw std::runtime_error("CLAP returned an unexpected embedding shape.");

        const float* values = outputs[0].GetTensorData<float>();
        double normSquared = 0.0;
        for (size_t i = 0; i < embeddingDimensions; ++i)
        {
            if (!std::isfinite(values[i]))
                throw std::runtime_error("CLAP embedding contains NaN or infinity.");
            embedding[i] = values[i];
            normSquared += static_cast<double>(values[i]) * values[i];
        }
        if (normSquared <= 1.0e-16)
            throw std::runtime_error("CLAP returned an empty embedding.");
        lastError.clear();
        return true;
    }
    catch (const std::exception& e)
    {
        lastError = e.what();
        return false;
    }
}
