#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <complex>
#include <filesystem>
#include <iterator>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace clap_frontend
{
    constexpr int sampleRate = 48000;
    constexpr int clipSamples = 480000;
    constexpr int fftSize = 1024;
    constexpr int hopSize = 480;
    constexpr int melBins = 64;
    constexpr int frames = 1001;
    inline bool repeatPadShortClips = true;

    inline void check(bool ok, const std::string& message)
    {
        if (!ok) throw std::runtime_error(message);
    }

    inline uint16_t u16(const unsigned char* p)
    {
        return static_cast<uint16_t>(p[0] | (p[1] << 8));
    }

    inline uint32_t u32(const unsigned char* p)
    {
        return static_cast<uint32_t>(p[0]) |
               (static_cast<uint32_t>(p[1]) << 8) |
               (static_cast<uint32_t>(p[2]) << 16) |
               (static_cast<uint32_t>(p[3]) << 24);
    }

    struct WavData { int rate = 0; int channels = 0; std::vector<float> mono; };

    inline WavData readWav(const std::string& path)
    {
        std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
        check(in.good(), "Cannot open WAV file: " + path);
        std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), {});
        check(bytes.size() >= 44 && std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
              std::memcmp(bytes.data() + 8, "WAVE", 4) == 0, "Not a valid RIFF/WAVE file.");

        uint16_t format = 0, channels = 0, bits = 0;
        uint32_t rate = 0, dataSize = 0;
        size_t dataOffset = 0;
        for (size_t p = 12; p + 8 <= bytes.size();)
        {
            const uint32_t size = u32(bytes.data() + p + 4);
            const size_t body = p + 8;
            check(body + size <= bytes.size(), "Corrupt WAV chunk.");
            if (std::memcmp(bytes.data() + p, "fmt ", 4) == 0)
            {
                check(size >= 16, "Invalid WAV fmt chunk.");
                format = u16(bytes.data() + body);
                channels = u16(bytes.data() + body + 2);
                rate = u32(bytes.data() + body + 4);
                bits = u16(bytes.data() + body + 14);
            }
            else if (std::memcmp(bytes.data() + p, "data", 4) == 0)
            {
                dataOffset = body;
                dataSize = size;
            }
            p = body + size + (size & 1u);
        }

        check(dataOffset != 0 && dataSize > 0, "WAV has no audio data.");
        check(channels >= 1 && channels <= 8 && rate >= 8000 && rate <= 384000,
              "Unsupported WAV channel count or sample rate.");
        check((format == 1 && (bits == 16 || bits == 24 || bits == 32)) ||
              (format == 3 && bits == 32), "Supported WAV formats: PCM 16/24/32-bit and IEEE float32.");

        const int bytesPerSample = bits / 8;
        const size_t count = dataSize / (static_cast<size_t>(channels) * bytesPerSample);
        check(count > 0, "WAV contains no complete samples.");
        WavData result;
        result.rate = static_cast<int>(rate);
        result.channels = channels;
        result.mono.resize(count);

        for (size_t i = 0; i < count; ++i)
        {
            double sum = 0.0;
            for (int c = 0; c < channels; ++c)
            {
                const auto* p = bytes.data() + dataOffset + (i * channels + c) * bytesPerSample;
                float value = 0.0f;
                if (format == 3)
                    std::memcpy(&value, p, sizeof(float));
                else if (bits == 16)
                    value = static_cast<float>(static_cast<int16_t>(u16(p))) / 32768.0f;
                else if (bits == 24)
                {
                    int32_t v = static_cast<int32_t>(p[0] | (p[1] << 8) | (p[2] << 16));
                    if (v & 0x800000) v |= ~0xFFFFFF;
                    value = static_cast<float>(v / 8388608.0);
                }
                else
                    value = static_cast<float>(static_cast<int32_t>(u32(p)) / 2147483648.0);
                check(std::isfinite(value), "WAV contains NaN or infinity.");
                sum += std::clamp(value, -1.0f, 1.0f);
            }
            result.mono[i] = static_cast<float>(sum / channels);
        }
        return result;
    }

    inline std::vector<float> resampleAndPad(const WavData& wav)
    {
        const size_t targetCount = static_cast<size_t>(
            std::llround(static_cast<double>(wav.mono.size()) * sampleRate / wav.rate));
        check(targetCount > 0, "Audio is empty.");
        std::vector<float> resampled(targetCount);
        for (size_t i = 0; i < targetCount; ++i)
        {
            const double sourcePos = static_cast<double>(i) * wav.rate / sampleRate;
            const size_t left = std::min(static_cast<size_t>(sourcePos), wav.mono.size() - 1);
            const size_t right = std::min(left + 1, wav.mono.size() - 1);
            const float fraction = static_cast<float>(sourcePos - left);
            resampled[i] = wav.mono[left] + (wav.mono[right] - wav.mono[left]) * fraction;
        }

        // Compare repeat-padding (default) with zero-padding for short one-shots.
        if (resampled.size() < clipSamples)
        {
            const auto original = resampled;
            resampled.resize(clipSamples);
            if (repeatPadShortClips)
                for (size_t i = original.size(); i < resampled.size(); ++i)
                    resampled[i] = original[i % original.size()];
        }
        else if (resampled.size() > clipSamples)
            resampled.resize(clipSamples);

        // LAION's waveform loader quantizes through signed 16-bit PCM.
        for (auto& x : resampled)
        {
            const auto q = static_cast<int16_t>(std::lrint(std::clamp(x, -1.0f, 1.0f) * 32767.0f));
            x = static_cast<float>(q) / 32767.0f;
        }
        return resampled;
    }

    inline double hzToMel(double hz) { return 2595.0 * std::log10(1.0 + hz / 700.0); }
    inline double melToHz(double mel) { return 700.0 * (std::pow(10.0, mel / 2595.0) - 1.0); }

    inline void fft(std::array<std::complex<double>, fftSize>& a)
    {
        for (unsigned i = 1, j = 0; i < fftSize; ++i)
        {
            unsigned bit = fftSize >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        for (unsigned len = 2; len <= fftSize; len <<= 1)
        {
            const double angle = -2.0 * 3.14159265358979323846 / len;
            const std::complex<double> root(std::cos(angle), std::sin(angle));
            for (unsigned i = 0; i < fftSize; i += len)
            {
                std::complex<double> w(1.0, 0.0);
                for (unsigned j = 0; j < len / 2; ++j)
                {
                    const auto u = a[i + j];
                    const auto v = a[i + j + len / 2] * w;
                    a[i + j] = u + v;
                    a[i + j + len / 2] = u - v;
                    w *= root;
                }
            }
        }
    }

    inline std::vector<float> makeLogMel(const std::vector<float>& audio)
    {
        check(audio.size() == clipSamples, "Internal CLAP waveform must be exactly 480000 samples.");
        std::array<double, fftSize> window{};
        for (int i = 0; i < fftSize; ++i)
            window[i] = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * i / fftSize);

        const double melLow = hzToMel(50.0);
        const double melHigh = hzToMel(14000.0);
        std::array<double, melBins + 2> melPoints{};
        for (int i = 0; i < melBins + 2; ++i)
            melPoints[i] = melToHz(melLow + (melHigh - melLow) * i / (melBins + 1));

        std::array<std::array<double, fftSize / 2 + 1>, melBins> filters{};
        for (int m = 0; m < melBins; ++m)
            for (int k = 0; k <= fftSize / 2; ++k)
            {
                const double hz = static_cast<double>(k) * sampleRate / fftSize;
                const double left = (hz - melPoints[m]) / (melPoints[m + 1] - melPoints[m]);
                const double right = (melPoints[m + 2] - hz) / (melPoints[m + 2] - melPoints[m + 1]);
                filters[m][k] = std::max(0.0, std::min(left, right));
            }

        std::vector<float> features(static_cast<size_t>(frames * melBins));
        std::array<std::complex<double>, fftSize> spectrum{};
        for (int frame = 0; frame < frames; ++frame)
        {
            const int64_t center = static_cast<int64_t>(frame) * hopSize;
            for (int n = 0; n < fftSize; ++n)
            {
                int64_t index = center + n - fftSize / 2;
                // Reflect padding at the boundaries, matching centered STFT behavior.
                if (index < 0) index = -index;
                if (index >= clipSamples) index = 2LL * clipSamples - index - 2;
                index = std::clamp<int64_t>(index, 0, clipSamples - 1);
                spectrum[n] = std::complex<double>(audio[static_cast<size_t>(index)] * window[n], 0.0);
            }
            fft(spectrum);
            std::array<double, fftSize / 2 + 1> power{};
            for (int k = 0; k <= fftSize / 2; ++k)
                power[k] = std::norm(spectrum[k]);
            for (int m = 0; m < melBins; ++m)
            {
                double energy = 0.0;
                for (int k = 0; k <= fftSize / 2; ++k)
                    energy += power[k] * filters[m][k];
                const double logValue = 10.0 * std::log10(std::max(energy, 1.0e-10));
                features[static_cast<size_t>(frame * melBins + m)] = static_cast<float>(logValue);
            }
        }
        return features;
    }
}
