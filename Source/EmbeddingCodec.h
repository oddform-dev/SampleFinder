#pragma once
// Compact storage for 512-d CLAP embeddings (no JUCE dependency, so it is unit-testable).
// Format version 2: float32 scale followed by int8[512]. Legacy float32[512] remains readable.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace embedding_codec
{
    constexpr size_t dimensions = 512;
    constexpr size_t quantizedBytes = sizeof(float) + dimensions;
    constexpr size_t legacyFloatBytes = sizeof(float) * dimensions;

    inline bool encode(const float* values, size_t count, std::uint8_t* out)
    {
        if (values == nullptr || out == nullptr || count != dimensions)
            return false;
        float maxAbs = 0.0f;
        for (size_t i = 0; i < count; ++i)
        {
            if (!std::isfinite(values[i]))
                return false;
            maxAbs = std::max(maxAbs, std::abs(values[i]));
        }
        if (!(maxAbs > 1.0e-12f))
            return false;
        const float scale = maxAbs / 127.0f;
        std::memcpy(out, &scale, sizeof(float));
        for (size_t i = 0; i < count; ++i)
        {
            const long q = std::lround(values[i] / scale);
            out[sizeof(float) + i] = static_cast<std::uint8_t>(static_cast<std::int8_t>(std::clamp(q, -127L, 127L)));
        }
        return true;
    }

    inline bool cosine(const float* reference, double referenceNorm,
                       const void* blob, size_t bytes, double& result)
    {
        if (reference == nullptr || blob == nullptr || !(referenceNorm > 1.0e-8))
            return false;
        double dot = 0.0, normSquared = 0.0;
        if (bytes == quantizedBytes)
        {
            float scale = 0.0f;
            std::memcpy(&scale, blob, sizeof(float));
            if (!std::isfinite(scale) || !(scale > 0.0f))
                return false;
            const auto* q = static_cast<const std::uint8_t*>(blob) + sizeof(float);
            for (size_t i = 0; i < dimensions; ++i)
            {
                const double v = static_cast<std::int8_t>(q[i]);
                dot += static_cast<double>(reference[i]) * v;
                normSquared += v * v;
            }
            dot *= scale;
            normSquared *= static_cast<double>(scale) * scale;
        }
        else if (bytes == legacyFloatBytes)
        {
            const auto* raw = static_cast<const std::uint8_t*>(blob);
            for (size_t i = 0; i < dimensions; ++i)
            {
                float v = 0.0f;
                std::memcpy(&v, raw + i * sizeof(float), sizeof(float));
                dot += static_cast<double>(reference[i]) * v;
                normSquared += static_cast<double>(v) * v;
            }
        }
        else
            return false;
        if (!(normSquared > 1.0e-16))
            return false;
        result = std::clamp(dot / (referenceNorm * std::sqrt(normSquared)), -1.0, 1.0);
        return true;
    }
}
