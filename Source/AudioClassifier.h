#pragma once
#include <JuceHeader.h>

struct AudioClassification
{
    juce::String category { "Unclassified" };
    float confidence = 0.0f;
    float lowRatio = 0.0f;
    float midRatio = 0.0f;
    float highRatio = 0.0f;
    float durationSeconds = 0.0f;
    float crestFactor = 0.0f;
    float zeroCrossingRate = 0.0f;
    float attackTimeSeconds = 0.0f;
    float tailEnergyRatio = 0.0f;
    bool analysed = false;
};

class AudioClassifier final
{
public:
    static constexpr int analysisVersion = 4; // 4: analysis window is 2 s at the file's own sample rate
    static AudioClassification analyse(juce::AudioFormatReader& reader);
};