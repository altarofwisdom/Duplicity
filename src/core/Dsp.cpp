#include "core/Dsp.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace duplicity {

Fft::Fft(int size) : n_(size), twiddle_(static_cast<size_t>(size / 2)), reverse_(static_cast<size_t>(size))
{
    for (int i = 0; i < size / 2; ++i) {
        const float a = -2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(size);
        twiddle_[static_cast<size_t>(i)] = { std::cos(a), std::sin(a) };
    }
    int bits = 0;
    while ((1 << bits) < size) ++bits;
    for (int i = 0; i < size; ++i) {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        reverse_[static_cast<size_t>(i)] = r;
    }
}

void Fft::forward(std::vector<std::complex<float>>& d) const
{
    for (int i = 0; i < n_; ++i) {
        const int j = reverse_[static_cast<size_t>(i)];
        if (j > i) std::swap(d[static_cast<size_t>(i)], d[static_cast<size_t>(j)]);
    }
    for (int len = 2; len <= n_; len <<= 1) {
        const int half = len / 2, stride = n_ / len;
        for (int start = 0; start < n_; start += len)
            for (int k = 0; k < half; ++k) {
                const auto a = d[static_cast<size_t>(start + k)];
                const auto b = d[static_cast<size_t>(start + k + half)] * twiddle_[static_cast<size_t>(k * stride)];
                d[static_cast<size_t>(start + k)] = a + b;
                d[static_cast<size_t>(start + k + half)] = a - b;
            }
    }
}

std::vector<float> hannWindow(int size)
{
    std::vector<float> w(static_cast<size_t>(size));
    for (int i = 0; i < size; ++i)
        w[static_cast<size_t>(i)] = 0.5f - 0.5f * std::cos(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(size));
    return w;
}

Resampler::Resampler(double sourceRate, double targetRate)
    : step_(sourceRate / targetRate),
      cutoff_(std::min(1.0, targetRate / sourceRate) * 0.95),
      half_(static_cast<int>(std::ceil(8.0 / cutoff_))),
      buffer_(static_cast<size_t>(half_), 0.0f),
      position_(half_)
{
}

void Resampler::process(const float* input, int count, std::vector<float>& output)
{
    buffer_.insert(buffer_.end(), input, input + count);
    emit(output, false);
}

void Resampler::flush(std::vector<float>& output)
{
    buffer_.insert(buffer_.end(), static_cast<size_t>(half_), 0.0f);
    emit(output, true);
}

void Resampler::emit(std::vector<float>& output, bool)
{
    const int size = static_cast<int>(buffer_.size());
    while (static_cast<int>(position_) + half_ < size) {
        const int centre = static_cast<int>(position_);
        const double frac = position_ - centre;
        double sum = 0;
        for (int k = -half_ + 1; k <= half_; ++k) {
            const double t = k - frac;
            const double x = std::numbers::pi * cutoff_ * t;
            const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(x) / x;
            const double window = 0.5 + 0.5 * std::cos(std::numbers::pi * t / half_);
            sum += buffer_[static_cast<size_t>(centre + k)] * sinc * window;
        }
        output.push_back(static_cast<float>(sum * cutoff_));
        position_ += step_;
    }
    const int drop = static_cast<int>(position_) - half_;
    if (drop > 0 && drop <= size) {
        buffer_.erase(buffer_.begin(), buffer_.begin() + drop);
        position_ -= drop;
    }
}

} // namespace duplicity
