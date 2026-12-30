#include "core/Waveform.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace duplicity {
namespace {

constexpr long kRate = 11025;
constexpr double kSilent = 1e-6;     // mean square, -60 dB
constexpr double kIdentical = 1e-6;  // difference/signal energy of one second, -60 dB

/* b shifted by a fraction of a sample (windowed sinc). */
std::vector<float> shifted(const std::vector<float>& b, double fraction)
{
    if (std::abs(fraction) < 1e-9) return b;
    constexpr int half = 8;
    double taps[2 * half];
    for (int k = -half + 1; k <= half; ++k) {
        const double t = k - fraction, x = std::numbers::pi * t;
        const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(x) / x;
        taps[k + half - 1] = sinc * (0.5 + 0.5 * std::cos(std::numbers::pi * t / half));
    }
    const long n = static_cast<long>(b.size());
    std::vector<float> out(b.size(), 0.0f);
    for (long i = half; i + half < n; ++i) {
        double sum = 0;
        for (int k = -half + 1; k <= half; ++k) sum += b[static_cast<size_t>(i + k)] * taps[k + half - 1];
        out[static_cast<size_t>(i)] = static_cast<float>(sum);
    }
    return out;
}

double correlation(const std::vector<float>& a, const std::vector<float>& b, long from, long length, long lag, long stride)
{
    double xy = 0, xx = 0, yy = 0;
    const long na = static_cast<long>(a.size()), nb = static_cast<long>(b.size());
    for (long i = from; i < from + length && i < na; i += stride) {
        const long j = i + lag;
        if (j < 0 || j >= nb) continue;
        const double x = a[static_cast<size_t>(i)], y = b[static_cast<size_t>(j)];
        xy += x * y;
        xx += x * x;
        yy += y * y;
    }
    return xy / std::sqrt(xx * yy + 1e-20);
}

double meanSquare(const std::vector<float>& v, long from, long length)
{
    double sum = 0;
    for (long i = from; i < from + length; ++i) sum += static_cast<double>(v[static_cast<size_t>(i)]) * v[static_cast<size_t>(i)];
    return sum / static_cast<double>(length);
}

} // namespace

float waveformMatch(const std::vector<float>& a, const std::vector<float>& b, long lagHint)
{
    const long na = static_cast<long>(a.size()), nb = static_cast<long>(b.size());
    if (na < kRate || nb < kRate) return 0.0f;

    // The loudest of a few places gives the most reliable alignment.
    const long length = std::min(4 * kRate, na);
    long from = 0;
    double loudest = -1;
    for (int part = 1; part <= 7; ++part) {
        const long start = std::min(na - length, na * part / 8);
        const double power = meanSquare(a, start, length);
        if (power > loudest) { loudest = power; from = start; }
    }
    long lag = lagHint;
    double best = -2;
    for (long candidate = lagHint - 3072; candidate <= lagHint + 3072; ++candidate) {
        const double c = correlation(a, b, from, length, candidate, 5);
        if (c > best) { best = c; lag = candidate; }
    }
    const long coarse = lag;
    best = -2;
    for (long candidate = coarse - 6; candidate <= coarse + 6; ++candidate) {
        const double c = correlation(a, b, from, length, candidate, 1);
        if (c > best) { best = c; lag = candidate; }
    }
    // Encoders and trims can shift the signal by part of a sample.
    const long begin = std::max(0L, from + lag - 16);
    const long end = std::min(nb, from + length + lag + 16);
    double fraction = 0;
    if (end - begin > kRate) {
        const std::vector<float> excerpt(b.begin() + begin, b.begin() + end);
        for (int step = -8; step <= 8; ++step) {
            const auto moved = shifted(excerpt, step / 16.0);
            const double c = correlation(a, moved, from, length, lag - begin, 1);
            if (c > best + 1e-9) { best = c; fraction = step / 16.0; }
        }
    }
    const auto aligned = shifted(b, fraction);

    long compared = 0;
    double distance = 0;                 // sum of difference/signal energy, one term per second
    bool all = true;
    for (long s = 0; s + kRate / 2 <= na; s += kRate) {
        const long size = std::min(kRate, na - s);
        const long first = std::max(s, -lag), last = std::min(s + size, nb - lag);
        const double power = meanSquare(a, s, size);
        if (last - first < size / 2) {            // `b` has nothing here
            if (power > kSilent) { ++compared; distance += 1.0; all = false; }
            continue;
        }
        double xx = 0, xy = 0, yy = 0;
        for (long i = first; i < last; ++i) {
            const double x = a[static_cast<size_t>(i)], y = aligned[static_cast<size_t>(i + lag)];
            xx += x * x;
            xy += x * y;
            yy += y * y;
        }
        const auto count = static_cast<double>(last - first);
        if (xx / count <= kSilent && yy / count <= kSilent) continue;   // silent on both sides
        ++compared;
        const double gain = yy > 0 ? xy / yy : 0;
        const double residual = std::max(0.0, xx - gain * xy);
        const double ratio = xx > 0 ? std::min(1.0, residual / xx) : 1.0;
        distance += ratio;
        if (ratio > kIdentical) all = false;
    }
    long other = 0;                                // seconds of sound in `b`
    for (long s = 0; s + kRate / 2 <= nb; s += kRate)
        if (meanSquare(b, s, std::min(kRate, nb - s)) > kSilent) ++other;
    const long total = std::max(compared, other - 1);   // one second of slack for the edges
    if (total <= 0) return 0.0f;
    if (all && other - compared <= 1) return 1.0f;
    // Seconds that only one file has count as entirely different.
    const double mean = (distance + static_cast<double>(total - compared)) / static_cast<double>(total);
    return static_cast<float>(std::min(0.999, 1.0 - std::sqrt(mean)));
}

} // namespace duplicity
