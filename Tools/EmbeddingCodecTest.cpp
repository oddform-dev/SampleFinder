#include "EmbeddingCodec.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

int main()
{
    using namespace embedding_codec;
    std::vector<float> input(dimensions);
    for (size_t i = 0; i < dimensions; ++i)
        input[i] = std::sin(static_cast<float>(i) * 0.17f);

    double normSquared = 0.0;
    for (float v : input) normSquared += static_cast<double>(v) * v;
    const double inputNorm = std::sqrt(normSquared);

    std::vector<std::uint8_t> encoded(quantizedBytes);
    if (!encode(input.data(), input.size(), encoded.data()))
        return 1;

    double score = 0.0;
    if (!cosine(input.data(), inputNorm, encoded.data(), encoded.size(), score))
        return 2;
    if (score < 0.999)
        return 3;

    // Legacy float32 blobs remain readable.
    if (!cosine(input.data(), inputNorm, input.data(), legacyFloatBytes, score))
        return 4;
    if (std::abs(score - 1.0) > 1.0e-6)
        return 5;

    std::puts("EMBEDDING CODEC TEST: PASS");
    return 0;
}
