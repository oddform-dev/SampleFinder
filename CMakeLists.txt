cmake_minimum_required(VERSION 3.22)
project(SampleFinder VERSION 0.1.0 LANGUAGES C CXX)

option(SAMPLEFINDER_BUILD_PLUGIN "Build the SampleFinder VST3 plugin" ON)
include(CTest)

if(SAMPLEFINDER_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)

    FetchContent_Declare(sqlite_amalgamation
        URL https://www.sqlite.org/2025/sqlite-amalgamation-3500400.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_GetProperties(sqlite_amalgamation)
    if(NOT sqlite_amalgamation_POPULATED)
        FetchContent_Populate(sqlite_amalgamation)
    endif()

    # ONNX Runtime powers the integrated CLAP audio encoder.
    set(ONNXRUNTIME_VERSION "1.22.0" CACHE STRING "ONNX Runtime version")
    FetchContent_Declare(onnxruntime
        URL https://www.nuget.org/api/v2/package/Microsoft.ML.OnnxRuntime/${ONNXRUNTIME_VERSION}
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_GetProperties(onnxruntime)
    if(NOT onnxruntime_POPULATED)
        FetchContent_Populate(onnxruntime)
    endif()

    find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h
        PATHS "${onnxruntime_SOURCE_DIR}/build/native/include" NO_DEFAULT_PATH REQUIRED)
    find_library(ONNXRUNTIME_LIBRARY onnxruntime
        PATHS "${onnxruntime_SOURCE_DIR}/runtimes/win-x64/native" NO_DEFAULT_PATH REQUIRED)
    find_file(ONNXRUNTIME_DLL onnxruntime.dll
        PATHS "${onnxruntime_SOURCE_DIR}/runtimes/win-x64/native" NO_DEFAULT_PATH REQUIRED)

    add_library(onnxruntime_imported SHARED IMPORTED GLOBAL)
    set_target_properties(onnxruntime_imported PROPERTIES
        IMPORTED_IMPLIB "${ONNXRUNTIME_LIBRARY}"
        IMPORTED_LOCATION "${ONNXRUNTIME_DLL}"
        INTERFACE_INCLUDE_DIRECTORIES "${ONNXRUNTIME_INCLUDE_DIR}")

    add_library(samplefinder_sqlite STATIC ${sqlite_amalgamation_SOURCE_DIR}/sqlite3.c)
    target_include_directories(samplefinder_sqlite PUBLIC ${sqlite_amalgamation_SOURCE_DIR})
    target_compile_definitions(samplefinder_sqlite PRIVATE SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION=1)

    juce_add_plugin(SampleFinder
        COMPANY_NAME "oddform-dev"
        BUNDLE_ID "dev.oddform.samplefinder"
        PLUGIN_MANUFACTURER_CODE Oddf
        PLUGIN_CODE Smf1
        FORMATS VST3
        PRODUCT_NAME "SampleFinder"
        DESCRIPTION "Local one-shot sample similarity search"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    juce_generate_juce_header(SampleFinder)
    target_sources(SampleFinder PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/LibraryManager.cpp Source/AudioClassifier.cpp Source/ClapEngine.cpp)
    target_compile_features(SampleFinder PRIVATE cxx_std_17)
    target_compile_definitions(SampleFinder PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    if(MSVC)
        # Load ONNX Runtime from the VST3 bundle explicitly. FL Studio does not
        # guarantee that a plugin bundle directory is in the process DLL search path.
        target_link_options(SampleFinder PRIVATE "/DELAYLOAD:onnxruntime.dll")
        target_link_libraries(SampleFinder PRIVATE delayimp)
        target_link_options(SampleFinder_VST3 PRIVATE "/DELAYLOAD:onnxruntime.dll")
        target_link_libraries(SampleFinder_VST3 PRIVATE delayimp)
    endif()
    target_link_libraries(SampleFinder PRIVATE samplefinder_sqlite onnxruntime_imported juce::juce_dsp juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
    add_custom_command(TARGET SampleFinder_VST3 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ONNXRUNTIME_DLL}" "$<TARGET_FILE_DIR:SampleFinder_VST3>"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:SampleFinder_VST3>/../Resources/clap"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_BINARY_DIR}/clap/audio_model.onnx" "$<TARGET_FILE_DIR:SampleFinder_VST3>/../Resources/clap/audio_model.onnx"
        VERBATIM)

endif()


# Dependency-free unit tests (no JUCE / ONNX needed).
option(SAMPLEFINDER_BUILD_TESTS "Build the embedding codec unit test" ON)
if(SAMPLEFINDER_BUILD_TESTS)
    add_executable(samplefinder_embedding_codec_test Tools/EmbeddingCodecTest.cpp)
    target_include_directories(samplefinder_embedding_codec_test PRIVATE Source)
    target_compile_features(samplefinder_embedding_codec_test PRIVATE cxx_std_17)
    add_test(NAME embedding_codec COMMAND samplefinder_embedding_codec_test)

    add_executable(samplefinder_search_ranking_test Tools/SearchRankingTest.cpp)
    target_include_directories(samplefinder_search_ranking_test PRIVATE Source)
    target_compile_features(samplefinder_search_ranking_test PRIVATE cxx_std_17)
    add_test(NAME search_ranking COMMAND samplefinder_search_ranking_test)
endif()

# Experimental local audio-engine proof of concept.
option(SAMPLEFINDER_BUILD_ENGINE_POC "Build the ONNX Runtime audio-engine smoke test" OFF)
if(SAMPLEFINDER_BUILD_ENGINE_POC)
    include(FetchContent)
    set(ONNXRUNTIME_VERSION "1.22.0" CACHE STRING "ONNX Runtime version for the audio-engine POC")
    FetchContent_Declare(onnxruntime
        URL https://www.nuget.org/api/v2/package/Microsoft.ML.OnnxRuntime/${ONNXRUNTIME_VERSION}
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_GetProperties(onnxruntime)
    if(NOT onnxruntime_POPULATED)
        FetchContent_Populate(onnxruntime)
    endif()

    find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h
        PATHS "${onnxruntime_SOURCE_DIR}/build/native/include" NO_DEFAULT_PATH REQUIRED)
    find_library(ONNXRUNTIME_LIBRARY onnxruntime
        PATHS "${onnxruntime_SOURCE_DIR}/runtimes/win-x64/native" NO_DEFAULT_PATH REQUIRED)
    find_file(ONNXRUNTIME_DLL onnxruntime.dll
        PATHS "${onnxruntime_SOURCE_DIR}/runtimes/win-x64/native" NO_DEFAULT_PATH REQUIRED)

    add_library(onnxruntime_imported SHARED IMPORTED GLOBAL)
    set_target_properties(onnxruntime_imported PROPERTIES
        IMPORTED_IMPLIB "${ONNXRUNTIME_LIBRARY}"
        IMPORTED_LOCATION "${ONNXRUNTIME_DLL}"
        INTERFACE_INCLUDE_DIRECTORIES "${ONNXRUNTIME_INCLUDE_DIR}")

    add_executable(samplefinder_engine_poc Tools/AudioEnginePoc.cpp)
    target_compile_features(samplefinder_engine_poc PRIVATE cxx_std_17)
    target_link_libraries(samplefinder_engine_poc PRIVATE onnxruntime_imported)
    add_custom_command(TARGET samplefinder_engine_poc POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${ONNXRUNTIME_DLL}" "$<TARGET_FILE_DIR:samplefinder_engine_poc>")
    add_test(NAME audio_engine_inference COMMAND samplefinder_engine_poc --self-test "${CMAKE_BINARY_DIR}/sigmoid.onnx")
endif()
