#pragma once
#include <complex>
#include <vector>

namespace duplicity {

/* In-place radix-2 FFT; size must be a power of two. */
class Fft {
public:
    explicit Fft(int size);
    int size() const { return n_; }
    void forward(std::vector<std::complex<float>>& data) const;

private:
    int n_;
    std::vector<std::complex<float>> twiddle_;
    std::vector<int> reverse_;
};

std::vector<float> hannWindow(int size);

/* Streaming windowed-sinc resampler (mono). */
class Resampler {
public:
    Resampler(double sourceRate, double targetRate);
    void process(const float* input, int count, std::vector<float>& output);
    void flush(std::vector<float>& output);

private:
    void emit(std::vector<float>& output, bool atEnd);
    double step_;             // input samples per output sample
    double cutoff_;
    int half_;                // filter half width in input samples
    std::vector<float> buffer_;
    double position_;         // next output position, in buffer_ coordinates
};

} // namespace duplicity
