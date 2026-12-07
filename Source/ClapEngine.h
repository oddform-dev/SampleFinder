#pragma once

#include <JuceHeader.h>
#include <onnxruntime_cxx_api.h>
#include <array>
#include <memory>

class ClapEngine final
{
public:
    static constexpr size_t embeddingDimensions = 512;

    static juce::File getBundledModelFile();
    static juce::File getBundledRuntimeFile();
    explicit ClapEngine(const juce::File& modelFile, bool initializeEnvironment = false);
    ~ClapEngine() = default;

    // True once the ONNX Runtime DLL is loaded (Ort::Env / session may still be disabled).
    bool isRuntimeReady() const noexcept { return runtimeLoaded; }
    bool isReady() const noexcept { return session != nullptr; }
    juce::String getLastError() const { return lastError; }
    bool encode(const juce::AudioBuffer<float>& audio, double sourceSampleRate,
                std::array<float, embeddingDimensions>& embedding);

private:
    bool runtimeLoaded = false;
    std::unique_ptr<Ort::Env> environment;
    std::unique_ptr<Ort::Session> session;
    juce::String lastError;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ClapEngine)
};
