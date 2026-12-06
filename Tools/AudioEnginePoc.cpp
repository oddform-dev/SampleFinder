#include <onnxruntime_cxx_api.h>

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <windows.h>
#include <vector>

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
        require(required > 0, "Could not convert the ONNX model path from UTF-8.");
        std::wstring widePath(static_cast<size_t>(required), L'\\0');
        const int converted = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                                   utf8Path, -1, widePath.data(), required);
        require(converted > 0, "Could not convert the ONNX model path from UTF-8.");
        widePath.resize(static_cast<size_t>(converted - 1));
        return widePath;
    }

    void runInferenceSelfTest(const char* modelPathUtf8)
    {
        const auto modelPath = toWidePath(modelPathUtf8);
        Ort::Env environment(ORT_LOGGING_LEVEL_WARNING, "SampleFinderAudioEnginePOC");
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(1);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_BASIC);

        Ort::Session session(environment, modelPath.c_str(), options);
        require(session.GetInputCount() == 1, "Expected exactly one model input.");
        require(session.GetOutputCount() == 1, "Expected exactly one model output.");

        Ort::AllocatorWithDefaultOptions allocator;
        auto inputName = session.GetInputNameAllocated(0, allocator);
        auto outputName = session.GetOutputNameAllocated(0, allocator);
        require(inputName && outputName, "Could not read model input/output names.");

        // The test model is sigmoid(x), with a fixed [3, 4, 5] float tensor.
        constexpr std::array<int64_t, 3> shape{3, 4, 5};
        std::array<float, 60> input{};
        input[0] = 0.0f;
        input[1] = 1.0f;

        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto inputTensor = Ort::Value::CreateTensor<float>(
            memoryInfo, input.data(), input.size(), shape.data(), shape.size());

        const std::array<const char*, 1> inputNames{inputName.get()};
        const std::array<const char*, 1> outputNames{outputName.get()};
        auto outputs = session.Run(
            Ort::RunOptions{nullptr},
            inputNames.data(), &inputTensor, inputNames.size(),
            outputNames.data(), outputNames.size());

        require(outputs.size() == 1 && outputs[0].IsTensor(),
                "Inference did not return one tensor.");

        const auto outputInfo = outputs[0].GetTensorTypeAndShapeInfo();
        require(outputInfo.GetElementCount() == input.size(),
                "Unexpected inference output tensor size.");

        const float* values = outputs[0].GetTensorData<float>();
        require(values != nullptr, "Inference returned a null output buffer.");
        require(std::fabs(values[0] - 0.5f) < 1.0e-5f,
                "Unexpected sigmoid(0) result.");
        require(std::fabs(values[1] - 0.7310586f) < 1.0e-5f,
                "Unexpected sigmoid(1) result.");

        std::cout << "Model: sigmoid.onnx\n";
        std::cout << "Input: " << inputName.get() << " [3, 4, 5] float32\n";
        std::cout << "Output: " << outputName.get() << " [3, 4, 5] float32\n";
        std::cout << "Inference: PASS (sigmoid(0)=" << values[0]
                  << ", sigmoid(1)=" << values[1] << ")\n";
    }
}

int main(int argc, char** argv)
{
    const bool selfTest = argc > 1 && std::string(argv[1]) == "--self-test";
    try
    {
        const OrtApiBase* apiBase = OrtGetApiBase();
        const char* version = apiBase != nullptr ? apiBase->GetVersionString() : nullptr;
        require(version != nullptr && std::string(version).size() > 0,
                "ONNX Runtime returned an empty version string.");

        std::cout << "SampleFinder Audio Engine POC\n";
        std::cout << "ONNX Runtime: " << version << "\n";
        std::cout << "Execution provider: CPU (default)\n";

        if (selfTest)
        {
            require(argc >= 3, "Usage: samplefinder_engine_poc.exe --self-test <model.onnx>");
            runInferenceSelfTest(argv[2]);
            std::cout << "SELF-TEST: PASS\n";
        }
        else
        {
            std::cout << "Runtime initialized. Run with --self-test <model.onnx> to execute inference.\n";
        }

        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Audio engine test failed: " << exception.what() << "\n";
        return 1;
    }
}
