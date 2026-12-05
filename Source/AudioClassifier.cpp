#include "AudioClassifier.h"
#include <cmath>
#include <vector>
#include <algorithm>

namespace
{
    constexpr int maxAnalysisSamples = 88200; // 2 seconds at 44.1 kHz

    float clamp01(float x) { return juce::jlimit(0.0f, 1.0f, x); }
}

AudioClassification AudioClassifier::analyse(juce::AudioFormatReader& reader)
{
    AudioClassification result;
    if (reader.lengthInSamples == 0 || reader.sampleRate <= 0.0 || reader.numChannels == 0)
        return result;

    const int count = (int) juce::jmin<int64>(maxAnalysisSamples,
        (int64) std::ceil(reader.lengthInSamples * (44100.0 / reader.sampleRate)));
    if (count < 128)
        return result;

    juce::AudioBuffer<float> buffer(1, count);
    buffer.clear();
    const int sourceCount = (int) juce::jmin<int64>(reader.lengthInSamples,
        (int64) std::ceil(count * (reader.sampleRate / 44100.0)));
    if (!reader.read(&buffer, 0, count, 0, true, true))
        return result;

    const auto* x = buffer.getReadPointer(0);
    double total = 0.0, lowEnergy = 0.0, midEnergy = 0.0, highEnergy = 0.0;
    float peak = 0.0f;
    int crossings = 0;
    float low = 0.0f, mid = 0.0f;
    const float lowAlpha = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * 150.0f / 44100.0f);
    const float midAlpha = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * 2500.0f / 44100.0f);
    float previous = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        const float sample = x[i];
        const float magnitude = std::abs(sample);
        peak = juce::jmax(peak, magnitude);
        total += (double) sample * sample;
        low += lowAlpha * (sample - low);
        const float high = sample - mid;
        mid += midAlpha * (sample - mid);
        const float upper = sample - mid;
        lowEnergy += (double) low * low;
        midEnergy += (double) (mid - low) * (mid - low);
        highEnergy += (double) upper * upper;
        if ((sample >= 0.0f) != (previous >= 0.0f)) ++crossings;
        previous = sample;
    }

    const double energy = lowEnergy + midEnergy + highEnergy;
    if (energy <= 1.0e-12)
        return result;

    result.durationSeconds = (float) (reader.lengthInSamples / reader.sampleRate);
    result.lowRatio = (float) (lowEnergy / energy);
    result.midRatio = (float) (midEnergy / energy);
    result.highRatio = (float) (highEnergy / energy);
    const float rms = (float) std::sqrt(total / count);
    result.crestFactor = rms > 1.0e-6f ? peak / rms : 0.0f;
    result.zeroCrossingRate = (float) crossings / (float) count;
    result.analysed = true;

    const float low = result.lowRatio;
    const float mid = result.midRatio;
    const float high = result.highRatio;
    const float duration = result.durationSeconds;
    const float zcr = result.zeroCrossingRate;
    const float crest = result.crestFactor;

    // Conservative rule-based v1. Scores are heuristic confidence, not calibrated probabilities.
    if (low > 0.62f && duration < 2.5f && crest > 2.0f)
    {
        result.category = "Kick";
        result.confidence = clamp01(0.52f + (low - 0.62f) * 0.8f + juce::jlimit(0.0f, 0.12f, (crest - 2.0f) * 0.025f));
    }
    else if (high > 0.48f && zcr > 0.08f && duration < 1.5f)
    {
        result.category = "Hi-hat";
        result.confidence = clamp01(0.50f + (high - 0.48f) * 0.55f + juce::jlimit(0.0f, 0.12f, (zcr - 0.08f) * 0.8f));
    }
    else if (high > 0.30f && mid > 0.30f && zcr > 0.045f && duration < 2.0f)
    {
        result.category = "Clap";
        result.confidence = clamp01(0.48f + (high + mid - 0.60f) * 0.35f + juce::jlimit(0.0f, 0.10f, (zcr - 0.045f) * 0.7f));
    }
    else if (mid > 0.38f && high > 0.18f && duration < 2.0f)
    {
        result.category = "Snare";
        result.confidence = clamp01(0.48f + (mid - 0.38f) * 0.45f + (high - 0.18f) * 0.2f);
    }
    else if (high > 0.40f && duration < 4.0f)
    {
        result.category = "Percussion";
        result.confidence = clamp01(0.45f + (high - 0.40f) * 0.45f);
    }
    else if (low > 0.45f && duration < 8.0f)
    {
        result.category = "Bass";
        result.confidence = clamp01(0.45f + (low - 0.45f) * 0.4f);
    }
    else if (duration < 8.0f && (mid + high) > 0.55f)
    {
        result.category = "Tonal / FX";
        result.confidence = 0.42f;
    }
    else
    {
        result.category = "Unknown";
        result.confidence = 0.25f;
    }
    return result;
}