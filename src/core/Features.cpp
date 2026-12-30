#include "core/Features.h"
#include <algorithm>
#include <cmath>

namespace duplicity {
namespace {

constexpr int kFingerprintBands = 33;   // gives 32 bits per frame
constexpr int kWideSize = 4096;

float decibels(float amplitude) { return amplitude > 3.2e-8f ? 20.0f * std::log10(amplitude) : -150.0f; }

/* Energy in `count` logarithmically spaced bands between lo and hi Hz. */
void bandEnergies(const std::vector<std::complex<float>>& bins, double lo, double hi, std::vector<float>& out)
{
    const int count = static_cast<int>(out.size());
    const double ratio = std::pow(hi / lo, 1.0 / count);
    double edge = lo;
    for (int b = 0; b < count; ++b) {
        const double next = edge * ratio;
        const double from = edge * kFrameSize / kFeatureRate, to = next * kFrameSize / kFeatureRate;
        float sum = 0;
        for (int k = static_cast<int>(from); k <= static_cast<int>(to) && k < kFrameSize / 2; ++k) {
            const double overlap = std::min<double>(to, k + 1) - std::max<double>(from, k);
            if (overlap > 0) sum += std::norm(bins[static_cast<size_t>(k)]) * static_cast<float>(overlap);
        }
        out[static_cast<size_t>(b)] = sum;
        edge = next;
    }
}

} // namespace

FeatureExtractor::FeatureExtractor(double sampleRate, int channels)
    : rate_(sampleRate),
      channels_(std::max(1, channels)),
      resampler_(sampleRate, kFeatureRate),
      fft_(kFrameSize),
      window_(hannWindow(kFrameSize)),
      clip_(static_cast<size_t>(std::max(1, channels))),
      wideFft_(kWideSize),
      wideWindow_(hannWindow(kWideSize)),
      maxSpectrum_(kWideSize / 2 + 1, 0.0f),
      sumSpectrum_(kWideSize / 2 + 1, 0.0)
{
}

void FeatureExtractor::process(const float* const* data, int frames)
{
    analyseBlock(data, frames);

    std::vector<float> mono(static_cast<size_t>(frames), 0.0f);
    for (int c = 0; c < channels_; ++c)
        for (int i = 0; i < frames; ++i)
            mono[static_cast<size_t>(i)] += data[c][i] / static_cast<float>(channels_);

    widePending_.insert(widePending_.end(), mono.begin(), mono.end());
    size_t used = 0;
    while (widePending_.size() - used >= kWideSize) {
        std::vector<std::complex<float>> bins(kWideSize);
        for (int i = 0; i < kWideSize; ++i)
            bins[static_cast<size_t>(i)] = widePending_[used + static_cast<size_t>(i)] * wideWindow_[static_cast<size_t>(i)];
        wideFft_.forward(bins);
        for (int k = 0; k <= kWideSize / 2; ++k) {
            const float magnitude = std::abs(bins[static_cast<size_t>(k)]) * 4.0f / kWideSize;  // full-scale sine = 1
            maxSpectrum_[static_cast<size_t>(k)] = std::max(maxSpectrum_[static_cast<size_t>(k)], magnitude);
            sumSpectrum_[static_cast<size_t>(k)] += magnitude;
        }
        ++spectra_;
        used += kWideSize / 2;
    }
    widePending_.erase(widePending_.begin(), widePending_.begin() + static_cast<std::ptrdiff_t>(used));

    resampler_.process(mono.data(), frames, pending_);
    consumeFeatureFrames();
}

void FeatureExtractor::analyseBlock(const float* const* data, int frames)
{
    for (int c = 0; c < channels_; ++c) {
        auto& s = clip_[static_cast<size_t>(c)];
        for (int i = 0; i < frames; ++i) {
            const float x = data[c][i];
            const float level = std::abs(x);
            absSum_ += level;
            ++absCount_;
            absMax_ = std::max(absMax_, level);
            if (s.started) {
                const float step = std::abs(x - s.previous);
                if (step > 0.0f) minStep_ = std::min(minStep_, step);
            }
            s.previous = x;
            s.started = true;

            // Clipping: samples stuck at the highest level, from the third of a run onward.
            const float tolerance = (minStep_ < 1.0f ? minStep_ : 0.0f) * 5.0f;
            if (std::abs(s.peak - level) <= tolerance && level > 0.5f) {
                s.peak = std::max(s.peak, level);
                if (++s.run > 2) ++s.clips;
            } else if (level > s.peak) {
                s.peak = level;
                s.run = 1;
                s.clips = 0;
            } else {
                s.run = 0;
            }
        }
    }

    const int blockSize = std::max(1, static_cast<int>(rate_ / 10));
    for (int i = 0; i < frames; ++i) {
        const float x = data[0][i];
        blockPeak_ = std::max(blockPeak_, std::abs(x));
        blockSum_ += static_cast<double>(x) * x;
        if (++blockFill_ == blockSize) {
            blockLevels_.push_back(blockPeak_);
            blockPowers_.push_back(static_cast<float>(blockSum_ / blockSize));
            blockSum_ = 0;
            blockPeak_ = 0;
            blockFill_ = 0;
        }

        // Click: a second difference far above its running level.
        const float second = x - 2.0f * d1_ + d2_;
        d2_ = d1_;
        d1_ = x;
        const double magnitude = std::abs(second);
        if (sampleIndex_ > 2048 && magnitude > 0.25 && magnitude > clickFloor_ * 12.0
            && sampleIndex_ - lastClick_ > static_cast<std::uint64_t>(rate_ / 100)) {
            ++clicks_;
            lastClick_ = sampleIndex_;
        }
        clickFloor_ += (std::min(magnitude, clickFloor_ * 4.0 + 1e-4) - clickFloor_) * 0.002;
        ++sampleIndex_;
    }
}

void FeatureExtractor::consumeFeatureFrames()
{
    size_t used = 0;
    std::vector<std::complex<float>> bins(kFrameSize);
    std::vector<float> narrow(kFingerprintBands), wide(kBands);
    while (pending_.size() - used >= kFrameSize) {
        double power = 0;
        for (int i = 0; i < kFrameSize; ++i) {
            const float v = pending_[used + static_cast<size_t>(i)];
            power += static_cast<double>(v) * v;
            bins[static_cast<size_t>(i)] = v * window_[static_cast<size_t>(i)];
        }
        fft_.forward(bins);
        bandEnergies(bins, 300.0, 2000.0, narrow);
        bandEnergies(bins, 80.0, 5000.0, wide);

        std::uint32_t word = 0;
        if (!previousFingerprintEnergy_.empty())
            for (int b = 0; b < 32; ++b) {
                const auto s = static_cast<size_t>(b);
                const float now = narrow[s] - narrow[s + 1];
                const float before = previousFingerprintEnergy_[s] - previousFingerprintEnergy_[s + 1];
                if (now - before > 0) word |= 1u << b;
            }
        previousFingerprintEnergy_ = narrow;

        const float meanSquare = static_cast<float>(power / kFrameSize);
        if (meanSquare < 1e-6f) word = 0;   // silence carries no identity
        features_.fingerprint.push_back(word);
        frameEnergy_.push_back(meanSquare);
        for (int b = 0; b < kBands; ++b) {
            const float db = 10.0f * std::log10(wide[static_cast<size_t>(b)] + 1e-9f);   // -90 .. +60
            features_.bands.push_back(static_cast<std::uint8_t>(std::clamp((db + 90.0f) * 1.7f, 0.0f, 255.0f)));
        }
        used += kHop;
    }
    pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(std::min(used, pending_.size())));
}

void FeatureExtractor::finish(Features& features, Measures& measures)
{
    resampler_.flush(pending_);
    // Pad so that even very short files produce frames.
    pending_.resize(pending_.size() + kFrameSize - kHop, 0.0f);
    consumeFeatureFrames();

    const int frames = features_.frames();
    int first = 0, last = frames;
    while (first < frames && frameEnergy_[static_cast<size_t>(first)] < 1e-6f) ++first;
    while (last > first && frameEnergy_[static_cast<size_t>(last - 1)] < 1e-6f) --last;
    features_.firstFrame = first;
    features_.lastFrame = last;
    features = std::move(features_);

    measures = {};
    for (const auto& s : clip_) measures.clipping += s.clips;
    measures.absMean = absCount_ ? static_cast<float>(absSum_ / static_cast<double>(absCount_)) : 0.0f;
    measures.minStep = minStep_ < 1.0f ? minStep_ : 0.0f;
    measures.absMax = absMax_;
    measures.clicks = clicks_;

    if (blockFill_ > 0) {
        blockLevels_.push_back(blockPeak_);
        blockPowers_.push_back(static_cast<float>(blockSum_ / blockFill_));
    }
    const auto quiet = [](float level) { return level < 0.001f; };   // -60 dB
    size_t head = 0;
    while (head < blockLevels_.size() && quiet(blockLevels_[head])) ++head;
    size_t tail = 0;
    while (tail < blockLevels_.size() - head && quiet(blockLevels_[blockLevels_.size() - 1 - tail])) ++tail;
    measures.silence = static_cast<int>(head + tail);

    // Waveform: peak and RMS of each segment, both relative to the highest peak (40 dB range).
    const float highest = std::max(absMax_, 1e-9f);
    const auto scale = [](float ratioDb) { return static_cast<std::uint8_t>(std::clamp((ratioDb + 40.0f) / 40.0f * 255.0f, 0.0f, 255.0f)); };
    for (size_t segment = 0; segment < measures.wavePeak.size() && !blockPowers_.empty(); ++segment) {
        const size_t from = segment * blockPowers_.size() / measures.wavePeak.size();
        const size_t to = std::min(blockPowers_.size(), std::max(from + 1, (segment + 1) * blockPowers_.size() / measures.wavePeak.size()));
        double sum = 0;
        float peak = 0;
        for (size_t i = from; i < to; ++i) { sum += blockPowers_[i]; peak = std::max(peak, blockLevels_[i]); }
        const float rms = static_cast<float>(std::sqrt(sum / static_cast<double>(to - from)));
        measures.wavePeak[segment] = scale(20.0f * std::log10(peak / highest + 1e-9f));
        measures.waveRms[segment] = scale(20.0f * std::log10(rms / highest + 1e-9f));
    }

    const float top = *std::max_element(maxSpectrum_.begin(), maxSpectrum_.end());
    const float floor = std::max(top * 3.2e-4f, 3.2e-5f);   // 70 dB below the strongest bin
    for (int k = kWideSize / 2; k > 0; --k)
        if (maxSpectrum_[static_cast<size_t>(k)] > floor) {
            measures.maxFreq = static_cast<float>(k * rate_ / kWideSize);
            break;
        }
    for (int band = 0; band < 32; ++band) {
        const int from = band * (kWideSize / 2) / 32, to = (band + 1) * (kWideSize / 2) / 32;
        double sum = 0;
        for (int k = from; k < to; ++k) sum += sumSpectrum_[static_cast<size_t>(k)];
        const float average = spectra_ ? static_cast<float>(sum / static_cast<double>(spectra_) / (to - from)) : 0.0f;
        measures.spectrum[static_cast<size_t>(band)] =
            static_cast<std::uint8_t>(std::clamp((decibels(average) + 150.0f) / 150.0f * 255.0f, 0.0f, 255.0f));
    }
}

} // namespace duplicity
