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

    add_library(samplefinder_sqlite STATIC ${sqlite_amalgamation_SOURCE_DIR}/sqlite-amalgamation-3500400/sqlite3.c)
    target_include_directories(samplefinder_sqlite PUBLIC ${sqlite_amalgamation_SOURCE_DIR}/sqlite-amalgamation-3500400)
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
    target_sources(SampleFinder PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/LibraryManager.cpp)
    target_compile_features(SampleFinder PRIVATE cxx_std_17)
    target_compile_definitions(SampleFinder PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(SampleFinder PRIVATE samplefinder_sqlite juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endif()
