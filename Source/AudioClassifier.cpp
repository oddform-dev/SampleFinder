#include "AudioClassifier.h"
#include <cmath>
#include <vector>
#include <algorithm>
#include <juce_dsp/juce_dsp.h>

namespace
{
    constexpr double maxAnalysisSeconds = 2.0; // analysis window, independent of the file's sample rate

    float clamp01(float x) { return juce::jlimit(0.0f, 1.0f, x); }
}

AudioClassification AudioClassifier::analyse(juce::AudioFormatReader& reader)
{
    AudioClassification result;
    if (reader.lengthInSamples == 0 || reader.sampleRate <= 0.0 || reader.numChannels == 0)
        return result;

    const auto maxAnalysisSamples = (int64) std::llround(reader.sampleRate * maxAnalysisSeconds);
    const int count = (int) juce::jmin<int64>(maxAnalysisSamples, reader.lengthInSamples);
    if (count < 128)
        return result;

    juce::AudioBuffer<float> buffer(1, count);
    buffer.clear();
    if (!reader.read(&buffer, 0, count, 0, true, true))
        return result;

    const auto* x = buffer.getReadPointer(0);
    double total = 0.0, lowEnergy = 0.0, midEnergy = 0.0, highEnergy = 0.0;
    float peak = 0.0f;
    int crossings = 0;
    float lowFilter = 0.0f, midFilter = 0.0f;
    const float lowAlpha = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * 150.0f / (float) reader.sampleRate);
    const float midAlpha = 1.0f - std::exp(-2.0f * juce::MathConstants<float>::pi * 2500.0f / (float) reader.sampleRate);
    float previous = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        const float sample = x[i];
        const float magnitude = std::abs(sample);
        peak = juce::jmax(peak, magnitude);
        total += (double) sample * sample;
        lowFilter += lowAlpha * (sample - lowFilter);
        midFilter += midAlpha * (sample - midFilter);
        const float upper = sample - midFilter;
        lowEnergy += (double) lowFilter * lowFilter;
        midEnergy += (double) (midFilter - lowFilter) * (midFilter - lowFilter);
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

    // Spectral centroid (brightness) and flatness (noise-like texture).
    constexpr int fftOrder = 11;
    constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft(fftOrder);
    std::vector<float> spectrum((size_t) fftSize * 2, 0.0f);
    const int fftSamples = juce::jmin(count, fftSize);
    for (int i = 0; i < fftSamples; ++i)
    {
        const float window = 0.5f - 0.5f * std::cos(2.0f * juce::MathConstants<float>::pi
            * (float) i / (float) juce::jmax(1, fftSamples - 1));
        spectrum[(size_t) i] = x[i] * window;
    }
    fft.performFrequencyOnlyForwardTransform(spectrum.data(), true);
    double magnitudeSum = 0.0, weightedMagnitude = 0.0, logMagnitudeSum = 0.0;
    constexpr int bins = fftSize / 2 + 1;
    for (int bin = 1; bin < bins; ++bin)
    {
        const double magnitude = juce::jmax(1.0e-12f, spectrum[(size_t) bin]);
        magnitudeSum += magnitude;
        weightedMagnitude += magnitude * (double) bin;
        logMagnitudeSum += std::log(magnitude);
    }
    if (magnitudeSum > 0.0)
    {
        result.spectralCentroid = clamp01((float) (weightedMagnitude / magnitudeSum / (double) (bins - 1)));
        const double arithmeticMean = magnitudeSum / (double) (bins - 1);
        const double geometricMean = std::exp(logMagnitudeSum / (double) (bins - 1));
        result.spectralFlatness = clamp01((float) (geometricMean / juce::jmax(1.0e-12, arithmeticMean)));
    }

    // Transient envelope: 5 ms RMS windows capture attack timing and tail behaviour.
    const int envelopeWindow = juce::jmax(1, (int) std::round(reader.sampleRate * 0.005));
    const int envelopeCount = (count + envelopeWindow - 1) / envelopeWindow;
    std::vector<float> envelope((size_t) envelopeCount, 0.0f);
    float envelopePeak = 0.0f;
    int peakWindow = 0;
    for (int window = 0; window < envelopeCount; ++window)
    {
        const int begin = window * envelopeWindow;
        const int end = juce::jmin(count, begin + envelopeWindow);
        double windowEnergy = 0.0;
        for (int i = begin; i < end; ++i)
            windowEnergy += (double) x[i] * x[i];
        const float windowRms = (float) std::sqrt(windowEnergy / juce::jmax(1, end - begin));
        envelope[(size_t) window] = windowRms;
        if (windowRms > envelopePeak)
        {
            envelopePeak = windowRms;
            peakWindow = window;
        }
    }

    if (envelopePeak > 1.0e-6f)
    {
        int attackWindow = 0;
        const float attackThreshold = envelopePeak * 0.90f;
        for (int i = 0; i <= peakWindow; ++i)
        {
            if (envelope[(size_t) i] >= attackThreshold)
            {
                attackWindow = i;
                break;
            }
        }
        result.attackTimeSeconds = (float) (attackWindow * envelopeWindow) / (float) reader.sampleRate;

        const int tailStart = juce::jmax(peakWindow + 1, (envelopeCount * 3) / 4);
        double tailEnergy = 0.0;
        int tailWindows = 0;
        for (int i = tailStart; i < envelopeCount; ++i)
        {
            tailEnergy += (double) envelope[(size_t) i] * envelope[(size_t) i];
            ++tailWindows;
        }
        result.tailEnergyRatio = tailWindows > 0
            ? clamp01((float) (std::sqrt(tailEnergy / tailWindows) / envelopePeak))
            : 0.0f;
    }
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