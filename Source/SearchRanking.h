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
    };

    struct DistanceBreakdown
    {
        float band = 0.0f;
        float duration = 0.0f;
        float transient = 0.0f;
        float noise = 0.0f;
        float attack = 0.0f;
        float tail = 0.0f;
        float total = 0.0f;
    };

    inline float clamp01(float value)
    {
        return std::clamp(value, 0.0f, 1.0f);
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

        d.total = similarVibe
            ? 0.34f * d.band + 0.16f * d.duration + 0.16f * d.transient
                + 0.08f * d.noise + 0.16f * d.attack + 0.10f * d.tail
            : 0.46f * d.band + 0.14f * d.duration + 0.14f * d.transient
                + 0.06f * d.noise + 0.14f * d.attack + 0.06f * d.tail;
        return d;
    }
}
