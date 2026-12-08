#pragma once

#include <algorithm>
#include <cmath>

namespace search_ranking
{
    struct Features
    {
        float lowRatio = 0.0f;
        float midRatio = 0.0f;
        float highRatio = 0.0f;
        float durationSeconds = 0.0f;
        float crestFactor = 0.0f;
        float zeroCrossingRate = 0.0f;
        float attackTimeSeconds = 0.0f;
        float tailEnergyRatio = 0.0f;
        float spectralCentroid = 0.0f;
        float spectralFlatness = 0.0f;
    };

    struct DistanceBreakdown
    {
        float band = 0.0f;
        float duration = 0.0f;
        float transient = 0.0f;
        float noise = 0.0f;
        float attack = 0.0f;
        float tail = 0.0f;
        float brightness = 0.0f;
        float texture = 0.0f;
        float total = 0.0f;
    };

    inline float clamp01(float value)
    {
        return std::clamp(value, 0.0f, 1.0f);
    }

    // CLAP supplies broad timbral similarity; DSP retains attack and envelope detail.
    inline float combineWithClap(float dspDistance, float clapDistance)
    {
        constexpr float clapWeight = 0.65f;
        return clapWeight * clamp01(clapDistance) + (1.0f - clapWeight) * clamp01(dspDistance);
    }

    // The three band ratios form an energy distribution. Their L1 distance
    // ranges from 0 to 2, so divide by 2 to normalize it to [0, 1].
    inline DistanceBreakdown calculateDistance(const Features& reference,
                                               const Features& candidate,
                                               bool similarVibe)
    {
        DistanceBreakdown d;
        d.band = clamp01((std::abs(candidate.lowRatio - reference.lowRatio)
                        + std::abs(candidate.midRatio - reference.midRatio)
                        + std::abs(candidate.highRatio - reference.highRatio)) * 0.5f);
        d.duration = std::min(1.0f, std::abs(std::log1p(candidate.durationSeconds)
                        - std::log1p(reference.durationSeconds)) / 2.0f);
        d.transient = std::min(1.0f, std::abs(candidate.crestFactor - reference.crestFactor) / 8.0f);
        d.noise = std::min(1.0f, std::abs(candidate.zeroCrossingRate - reference.zeroCrossingRate) * 4.0f);
        d.attack = std::min(1.0f, std::abs(candidate.attackTimeSeconds - reference.attackTimeSeconds) / 0.08f);
        d.tail = std::min(1.0f, std::abs(candidate.tailEnergyRatio - reference.tailEnergyRatio));
        d.brightness = std::min(1.0f, std::abs(candidate.spectralCentroid - reference.spectralCentroid) * 2.0f);
        d.texture = std::min(1.0f, std::abs(candidate.spectralFlatness - reference.spectralFlatness));

        d.total = similarVibe
            ? 0.30f * d.band + 0.12f * d.duration + 0.12f * d.transient
                + 0.06f * d.noise + 0.12f * d.attack + 0.08f * d.tail
                + 0.10f * d.brightness + 0.10f * d.texture
            : 0.40f * d.band + 0.12f * d.duration + 0.12f * d.transient
                + 0.05f * d.noise + 0.12f * d.attack + 0.05f * d.tail
                + 0.07f * d.brightness + 0.07f * d.texture;
        return d;
    }
}
