#pragma once
#include "core/Dsp.h"
#include "core/Types.h"
#include <memory>

namespace duplicity {

constexpr double kFeatureRate = 11025.0;
constexpr int kFrameSize = 4096;
constexpr int kHop = 1024;   // about 93 ms

/* One pass over the decoded audio producing fingerprint, band spectrum and measurements. */
class FeatureExtractor {
public:
    FeatureExtractor(double sampleRate, int channels);

    /* channels[c][i], `frames` samples per channel. */
    void process(const float* const* channels, int frames);

    void finish(Features& features, Measures& measures);

private:
    void analyseBlock(const float* const* channels, int frames);
    void consumeFeatureFrames();
    void spectrumFrame();

    double rate_;
    int channels_;

    // fingerprint
    Resampler resampler_;
    std::vector<float> pending_;
    Fft fft_;
    std::vector<float> window_;
    std::vector<float> previousFingerprintEnergy_;
    std::vector<float> frameEnergy_;       // mean square per frame, for silence detection
    Features features_;

    // measurements
    struct ClipState { float previous = 0; float peak = 0; int run = 0; int clips = 0; bool started = false; };
    std::vector<ClipState> clip_;
    float minStep_ = 1.0f;
    double absSum_ = 0;
    std::uint64_t absCount_ = 0;
    float absMax_ = 0;

    Fft wideFft_;
    std::vector<float> wideWindow_;
    std::vector<float> widePending_;
    std::vector<float> maxSpectrum_;
    std::vector<double> sumSpectrum_;
    std::uint64_t spectra_ = 0;

    std::vector<float> blockLevels_;       // peak per 100 ms block
    std::vector<float> blockPowers_;       // mean square per 100 ms block
    double blockSum_ = 0;
    float blockPeak_ = 0;
    int blockFill_ = 0;

    float d1_ = 0, d2_ = 0;                // click detector history
    double clickFloor_ = 1e-4;
    std::uint64_t sampleIndex_ = 0, lastClick_ = 0;
    int clicks_ = 0;
};

} // namespace duplicity
