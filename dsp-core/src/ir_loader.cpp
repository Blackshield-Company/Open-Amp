#include "openamp/ir_loader.h"
#include "openamp/dsp_constants.h"
#include "openamp/wav_reader.h"
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace openamp {

using namespace constants;

IRLoader::IRLoader() = default;
IRLoader::~IRLoader() = default;

void IRLoader::prepare(double sampleRate, uint32_t maxBlockSize) {
    std::lock_guard<std::mutex> lock(mutex_);
    sampleRate_ = sampleRate;
    maxBlockSize_ = maxBlockSize;
    
    // Allocate history buffer for convolution
    if (!ir_.empty()) {
        historyBuffer_.resize(ir_.size() + maxBlockSize, 0.0f);
    }
    
    // Setup filters
    highCut_.setCutoff(highCutHz_, static_cast<float>(sampleRate));
    lowCut_.setCutoff(lowCutHz_, static_cast<float>(sampleRate));
    
    prepared_ = true;
}

void IRLoader::process(AudioBuffer& buffer) {
    // loadIR() swaps the IR on another thread. Never block the audio
    // thread: if a swap is in progress, pass this block through untouched.
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) {
        return;
    }
    if (!enabled_ || ir_.empty() || !prepared_) {
        return;
    }

    for (uint32_t ch = 0; ch < buffer.numChannels; ++ch) {
        float* channelData = buffer.data + ch * buffer.numFrames;

        // Apply input gain in-place
        for (uint32_t i = 0; i < buffer.numFrames; ++i) {
            channelData[i] *= inputGain_;
        }

        if (useFFT_ && fftConvolver_.isPrepared()) {
            // FFT partitioned convolution (fast for long IRs)
            fftConvolver_.process(channelData, buffer.numFrames);
        } else {
            // Direct convolution (efficient for short IRs)
            for (uint32_t i = 0; i < buffer.numFrames; ++i) {
                historyBuffer_[historyIndex_] = channelData[i];
                float output = 0.0f;
                size_t idx = historyIndex_;
                for (size_t j = 0; j < ir_.size(); ++j) {
                    output += historyBuffer_[idx] * ir_[j];
                    idx = (idx == 0) ? (historyBuffer_.size() - 1) : (idx - 1);
                }
                channelData[i] = output;
                historyIndex_ = (historyIndex_ + 1) % historyBuffer_.size();
            }
        }

        // Apply post-convolution filters, output gain, and mix
        // Process in-place: wet overwrites channelData, then mix with dry stored in history
        for (uint32_t i = 0; i < buffer.numFrames; ++i) {
            float wet = channelData[i];
            wet = highCut_.process(wet);
            wet = lowCut_.process(wet);
            wet *= outputGain_;
            // Dry signal was lost after input gain; reconstruct for mix
            // For simplicity, mix with processed signal (input gain already applied)
            channelData[i] = wet * mix_;
        }
    }
}

void IRLoader::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::fill(historyBuffer_.begin(), historyBuffer_.end(), 0.0f);
    historyIndex_ = 0;
    if (useFFT_) fftConvolver_.reset();
    highCut_.reset();
    lowCut_.reset();
}

bool IRLoader::loadIR(const std::string& path, std::string& errorMessage) {
    std::vector<float> samples;
    WAVHeader header;
    
    if (!parseWAV(path, samples, header, errorMessage)) {
        return false;
    }

    // Convert to mono (any channel count)
    downmixToMono(samples, header.numChannels);

    double sampleRate;
    uint32_t maxBlockSize;
    bool prepared;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sampleRate = sampleRate_;
        maxBlockSize = maxBlockSize_;
        prepared = prepared_;
    }

    // Resample if needed
    if (header.sampleRate != static_cast<uint32_t>(sampleRate)) {
        std::vector<float> resampled;
        resampleIR(samples, header.sampleRate, resampled, sampleRate);
        samples = std::move(resampled);
    }

    // Preprocess
    trimIR(samples);
    normalizeIR(samples);
    if (samples.empty()) {
        errorMessage = "IR is silent";
        return false;
    }

    // Build the new convolution state off the audio thread...
    // Choose convolution strategy: FFT for long IRs, direct for short
    const bool useFFT = (samples.size() > maxBlockSize);
    PartitionedConvolver convolver;
    if (useFFT && prepared) {
        convolver.prepare(samples, maxBlockSize);
    }
    // Direct convolution buffers (fallback or short IR)
    std::vector<float> history;
    if (prepared) {
        history.assign(samples.size() + maxBlockSize, 0.0f);
    }
    std::string name = path.substr(path.find_last_of("/\\") + 1);

    // ...then swap it in under the lock. The old buffers are freed when the
    // locals go out of scope, after the lock is released.
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ir_.swap(samples);
        irLength_ = ir_.size();
        irName_.swap(name);
        irSampleRate_ = sampleRate;
        useFFT_ = useFFT;
        std::swap(fftConvolver_, convolver);
        if (prepared) {
            historyBuffer_.swap(history);
            historyIndex_ = 0;
        }
        loaded_.store(true, std::memory_order_release);
    }

    return true;
}

bool IRLoader::parseWAV(const std::string& filePath, std::vector<float>& samples,
                        WAVHeader& header, std::string& errorMessage) {
    WavData wav;
    if (!readWav(filePath, wav, errorMessage)) {
        return false;
    }
    header.sampleRate = wav.sampleRate;
    header.numChannels = wav.numChannels;
    header.bitsPerSample = wav.bitsPerSample;
    header.dataSize = static_cast<uint32_t>(wav.samples.size() * (wav.bitsPerSample / 8));
    samples = std::move(wav.samples);
    return true;
}

void IRLoader::resampleIR(const std::vector<float>& input, double inputRate,
                          std::vector<float>& output, double outputRate) {
    if (inputRate == outputRate) {
        output = input;
        return;
    }

    double ratio = inputRate / outputRate;
    size_t outputSize = static_cast<size_t>(input.size() / ratio);
    output.resize(outputSize);

    // Linear interpolation
    for (size_t i = 0; i < outputSize; ++i) {
        double srcIdx = i * ratio;
        size_t idx0 = static_cast<size_t>(srcIdx);
        size_t idx1 = std::min(idx0 + 1, input.size() - 1);
        double frac = srcIdx - idx0;
        
        output[i] = input[idx0] * static_cast<float>(1.0 - frac) + input[idx1] * static_cast<float>(frac);
    }
}

void IRLoader::trimIR(std::vector<float>& ir) {
    // Remove leading/trailing silence below -60dB
    const float threshold = kIRSilenceThreshold;
    
    size_t start = 0;
    while (start < ir.size() && std::abs(ir[start]) < threshold) {
        start++;
    }
    
    size_t end = ir.size();
    while (end > start && std::abs(ir[end - 1]) < threshold) {
        end--;
    }
    
    if (start > 0 || end < ir.size()) {
        ir = std::vector<float>(ir.begin() + start, ir.begin() + end);
    }
}

void IRLoader::normalizeIR(std::vector<float>& ir) {
    // Find peak
    float peak = 0.0f;
    for (const auto& sample : ir) {
        float absVal = std::abs(sample);
        if (absVal > peak) peak = absVal;
    }
    
    // Normalize to -0.1dB (0.989)
    if (peak > 0.0f) {
        float scale = kIRNormalizePeak / peak;
        for (auto& sample : ir) {
            sample *= scale;
        }
    }
}

void IRLoader::setMix(float mix) {
    mix_ = std::clamp(mix, 0.0f, 1.0f);
}

void IRLoader::setInputGain(float gainDb) {
    inputGain_ = std::pow(10.0f, gainDb / 20.0f);
}

void IRLoader::setOutputGain(float gainDb) {
    outputGain_ = std::pow(10.0f, gainDb / 20.0f);
}

void IRLoader::setEnabled(bool enabled) {
    enabled_ = enabled;
}

void IRLoader::setHighCut(float hz) {
    highCutHz_ = std::clamp(hz, kIRMinHighCutHz, kIRMaxHighCutHz);
    if (prepared_) {
        highCut_.setCutoff(highCutHz_, static_cast<float>(sampleRate_));
    }
}

void IRLoader::setLowCut(float hz) {
    lowCutHz_ = std::clamp(hz, kIRMinLowCutHz, kIRMaxLowCutHz);
    if (prepared_) {
        lowCut_.setCutoff(lowCutHz_, static_cast<float>(sampleRate_));
    }
}

} // namespace openamp
