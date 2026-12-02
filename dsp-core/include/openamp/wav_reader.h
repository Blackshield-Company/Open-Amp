#pragma once

// Bounds-checked WAV reader shared by IRLoader and CabinetSimulator.
//
// IR files usually come from the internet, so every size and offset in the
// file is treated as untrusted: chunk sizes are clamped to the bytes that are
// really there, odd-sized chunks honour the RIFF pad byte, and fmt fields are
// validated before any division or allocation.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace openamp {

struct WavData {
    uint32_t sampleRate = 0;
    uint16_t numChannels = 0;
    uint16_t bitsPerSample = 0;
    std::vector<float> samples;  // interleaved
};

// IRs are small; 64 MiB is several minutes of 48 kHz stereo float.
constexpr uint64_t kMaxWavFileBytes = 64ull * 1024ull * 1024ull;

inline bool readWav(const std::string& path, WavData& out, std::string& error) {
    out = WavData{};

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        error = "Cannot open file: " + path;
        return false;
    }
    const std::streamoff len = file.tellg();
    if (len < 12) {
        error = "Not a valid WAV file (too short)";
        return false;
    }
    if (static_cast<uint64_t>(len) > kMaxWavFileBytes) {
        error = "WAV file is too large for an impulse response";
        return false;
    }
    std::vector<uint8_t> d(static_cast<size_t>(len));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(d.data()), len)) {
        error = "Cannot read file: " + path;
        return false;
    }

    auto u16 = [&d](uint64_t o) {
        return static_cast<uint16_t>(d[o] | (d[o + 1] << 8));
    };
    auto u32 = [&d](uint64_t o) {
        return static_cast<uint32_t>(d[o]) | (static_cast<uint32_t>(d[o + 1]) << 8) |
               (static_cast<uint32_t>(d[o + 2]) << 16) | (static_cast<uint32_t>(d[o + 3]) << 24);
    };

    if (std::memcmp(d.data(), "RIFF", 4) != 0) {
        error = "Not a valid WAV file (no RIFF header)";
        return false;
    }
    if (std::memcmp(d.data() + 8, "WAVE", 4) != 0) {
        error = "Not a valid WAV file (no WAVE format)";
        return false;
    }

    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    uint64_t dataOff = 0, dataLen = 0;
    bool haveFmt = false, haveData = false;

    const uint64_t size = d.size();
    uint64_t pos = 12;
    while (pos + 8 <= size && !(haveFmt && haveData)) {
        const uint64_t chunkSize = u32(pos + 4);
        const uint64_t body = pos + 8;
        const uint64_t avail = std::min(chunkSize, size - body);

        if (std::memcmp(d.data() + pos, "fmt ", 4) == 0) {
            if (avail < 16) {
                error = "Invalid WAV file (fmt chunk too short)";
                return false;
            }
            format = u16(body);
            channels = u16(body + 2);
            rate = u32(body + 4);
            bits = u16(body + 14);
            if (format == 0xFFFE) {  // WAVE_FORMAT_EXTENSIBLE: SubFormat GUID at +24
                if (avail < 26) {
                    error = "Invalid WAV file (extensible fmt chunk too short)";
                    return false;
                }
                format = u16(body + 24);
            }
            haveFmt = true;
        } else if (std::memcmp(d.data() + pos, "data", 4) == 0) {
            dataOff = body;
            dataLen = avail;  // a truncated file keeps the bytes that are there
            haveData = true;
        }
        pos = body + chunkSize + (chunkSize & 1);  // chunks are word aligned
    }

    if (!haveFmt || !haveData) {
        error = "Invalid WAV file structure";
        return false;
    }
    if (channels == 0 || rate == 0) {
        error = "Invalid WAV file (zero channels or sample rate)";
        return false;
    }
    const bool isFloat = (format == 3);
    if (format != 1 && !isFloat) {
        error = "Only PCM and 32-bit float WAV files are supported (not compressed)";
        return false;
    }
    if ((isFloat && bits != 32) || (!isFloat && bits != 16 && bits != 24 && bits != 32)) {
        error = "Unsupported bit depth: " + std::to_string(bits);
        return false;
    }

    const uint64_t bytesPerSample = bits / 8;
    const uint64_t frames = dataLen / (bytesPerSample * channels);
    if (frames == 0) {
        error = "WAV file has no audio data";
        return false;
    }
    const uint64_t count = frames * channels;
    out.samples.resize(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t o = dataOff + i * bytesPerSample;
        float v;
        if (bits == 16) {
            v = static_cast<int16_t>(u16(o)) / 32768.0f;
        } else if (bits == 24) {
            int32_t s = d[o] | (d[o + 1] << 8) | (d[o + 2] << 16);
            if (s & 0x800000) s |= ~0xFFFFFF;  // sign extend
            v = s / 8388608.0f;
        } else if (isFloat) {
            const uint32_t raw = u32(o);
            std::memcpy(&v, &raw, sizeof v);
            if (!std::isfinite(v)) v = 0.0f;
        } else {
            v = static_cast<float>(static_cast<int32_t>(u32(o)) / 2147483648.0);
        }
        out.samples[static_cast<size_t>(i)] = v;
    }

    out.sampleRate = rate;
    out.numChannels = channels;
    out.bitsPerSample = bits;
    return true;
}

// Average interleaved channels down to one.
inline void downmixToMono(std::vector<float>& samples, uint16_t channels) {
    if (channels <= 1) return;
    const size_t frames = samples.size() / channels;
    std::vector<float> mono(frames);
    for (size_t f = 0; f < frames; ++f) {
        float sum = 0.0f;
        for (uint16_t c = 0; c < channels; ++c) sum += samples[f * channels + c];
        mono[f] = sum / channels;
    }
    samples = std::move(mono);
}

}  // namespace openamp
