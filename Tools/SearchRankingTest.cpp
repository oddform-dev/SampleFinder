#include "SearchRanking.h"

#include <cmath>
#include <iostream>

namespace
{
    bool near(float actual, float expected, float tolerance = 1.0e-5f)
    {
        return std::abs(actual - expected) <= tolerance;
    }

    int fail(const char* message)
    {
        std::cerr << message << '\n';
        return 1;
    }
}

int main()
{
    using search_ranking::Features;

    const Features reference { 1.0f, 0.0f, 0.0f, 0.5f, 4.0f, 0.1f, 0.01f, 0.2f };
    const auto identical = search_ranking::calculateDistance(reference, reference, false);
    if (!near(identical.total, 0.0f))
        return fail("Identical feature vectors must have zero distance.");

    Features oppositeBands = reference;
    oppositeBands.lowRatio = 0.0f;
    oppositeBands.midRatio = 1.0f;
    const auto bandDistance = search_ranking::calculateDistance(reference, oppositeBands, false);
    if (!near(bandDistance.band, 1.0f))
        return fail("Maximum L1 distance between band distributions must normalize to 1.");

    Features halfwayBands = reference;
    halfwayBands.lowRatio = 0.5f;
    halfwayBands.midRatio = 0.5f;
    const auto halfway = search_ranking::calculateDistance(reference, halfwayBands, false);
    if (!near(halfway.band, 0.5f))
        return fail("Halfway band redistribution must have normalized distance 0.5.");

    Features veryDifferent = reference;
    veryDifferent.durationSeconds = 100.0f;
    veryDifferent.crestFactor = 100.0f;
    veryDifferent.zeroCrossingRate = 1.0f;
    veryDifferent.attackTimeSeconds = 1.0f;
    veryDifferent.tailEnergyRatio = 1.0f;
    const auto capped = search_ranking::calculateDistance(reference, veryDifferent, true);
    if (capped.duration > 1.0f || capped.transient > 1.0f || capped.noise > 1.0f
        || capped.attack > 1.0f || capped.tail > 1.0f || capped.band > 1.0f
        || capped.brightness > 1.0f || capped.texture > 1.0f)
        return fail("Every component distance must stay in [0, 1].");

    if (!near(search_ranking::calculateDistance(reference, oppositeBands, false).total, 0.40f))
        return fail("Exact Match weights must preserve the configured 0.40 band contribution.");
    if (!near(search_ranking::calculateDistance(reference, oppositeBands, true).total, 0.30f))
        return fail("Similar Vibe weights must preserve the configured 0.30 band contribution.");

    Features differentSpectrum = reference;
    differentSpectrum.spectralCentroid = 0.5f;
    differentSpectrum.spectralFlatness = 1.0f;
    const auto spectral = search_ranking::calculateDistance(reference, differentSpectrum, false);
    if (!near(spectral.brightness, 1.0f) || !near(spectral.texture, 1.0f))
        return fail("Spectral brightness and texture distances must be independently normalized.");

    if (!near(search_ranking::combineWithClap(0.8f, 0.2f), 0.41f))
        return fail("Hybrid ranking must combine CLAP 65% and DSP 35%.");
    if (!near(search_ranking::combineWithClap(-1.0f, 2.0f), 0.65f))
        return fail("Hybrid ranking inputs must be clamped to [0, 1].");

    std::cout << "Search ranking normalization tests passed.\n";
    return 0;
}
