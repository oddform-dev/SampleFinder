#include <onnxruntime_cxx_api.h>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv)
{
    const bool selfTest = argc > 1 && std::string(argv[1]) == "--self-test";
    try
    {
        Ort::Env environment(ORT_LOGGING_LEVEL_WARNING, "SampleFinderAudioEnginePOC");
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(1);
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_BASIC);

        const OrtApiBase* apiBase = OrtGetApiBase();
        const char* version = apiBase != nullptr ? apiBase->GetVersionString() : nullptr;
        if (version == nullptr || std::string(version).empty())
            throw std::runtime_error("ONNX Runtime returned an empty version string.");

        std::cout << "SampleFinder Audio Engine POC\n";
        std::cout << "ONNX Runtime: " << version << "\n";
        std::cout << "Execution provider: CPU (default)\n";
        std::cout << "Session options: initialized\n";
        std::cout << "Model inference: not wired yet; this is the runtime integration smoke test.\n";

        if (selfTest)
            std::cout << "SELF-TEST: PASS\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Audio engine initialization failed: " << exception.what() << "\n";
        return 1;
    }
}
