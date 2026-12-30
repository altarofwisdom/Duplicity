#include "core/Compare.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace duplicity {
namespace {

Alignment measure(const Features& a, const Features& b, int offset)
{
    const int from = std::max(a.firstFrame, b.firstFrame - offset);
    const int to = std::min(a.lastFrame, b.lastFrame - offset);
    Alignment result { offset, 1.0f, std::max(0, to - from) };
    long errors = 0, counted = 0;
    for (int i = from; i < to; ++i) {
        const auto x = a.fingerprint[static_cast<size_t>(i)];
        const auto y = b.fingerprint[static_cast<size_t>(i + offset)];
        if (x == 0 && y == 0) continue;
        errors += std::popcount(x ^ y);
        counted += 32;
    }
    if (counted > 0) result.bitError = static_cast<float>(errors) / static_cast<float>(counted);
    return result;
}

/* Share of the longer track whose spectrum is the same, second by second.
   Calibrated on real files: a re-encoded copy differs by less than 1.2 dB in every second,
   a version with added or different material by 2 to 10 dB where it differs. */
float sameSeconds(const Features& a, const Features& b, int offset)
{
    constexpr int kSecond = 11;              // frames
    constexpr float kSame = 1.2f, kDifferent = 2.2f;   // dB
    constexpr float kUnitsPerDb = 1.7f;
    const int from = std::max(a.firstFrame, b.firstFrame - offset) + 1;
    const int to = std::min(a.lastFrame, b.lastFrame - offset) - 2;
    if (to - from < 4) return 0.0f;

    float best = 0.0f;
    // The two files rarely start on the same frame boundary: try fractions of a frame.
    for (int step = -6; step <= 6; ++step) {
        const float shift = static_cast<float>(step) / 8.0f;
        const int whole = static_cast<int>(std::floor(shift));
        const float part = shift - static_cast<float>(whole);
        const auto other = [&](int frame, int band) {
            const int j = frame + offset + whole;
            return b.bands[static_cast<size_t>(j * kBands + band)] * (1.0f - part)
                   + b.bands[static_cast<size_t>((j + 1) * kBands + band)] * part;
        };
        // Overall level difference: the median over the track.
        std::array<int, 1024> histogram {};
        int count = 0;
        for (int i = from; i < to; i += 3)
            for (int k = 0; k < kBands; ++k) {
                const float d = a.bands[static_cast<size_t>(i * kBands + k)] - other(i, k);
                ++histogram[static_cast<size_t>(std::clamp(static_cast<int>(std::lround(d)) + 512, 0, 1023))];
                ++count;
            }
        int level = 0, seen = 0;
        while (level < 1023 && (seen += histogram[static_cast<size_t>(level)]) <= count / 2) ++level;
        const float gain = static_cast<float>(level - 512);

        float matched = 0.0f;
        for (int start = from; start < to; start += kSecond) {
            const int end = std::min(to, start + kSecond);
            float sum = 0.0f;
            int cells = 0;
            for (int i = start; i < end; ++i) {
                int top = 0;
                for (int k = 0; k < kBands; ++k) top = std::max<int>(top, a.bands[static_cast<size_t>(i * kBands + k)]);
                for (int k = 0; k < kBands; ++k) {
                    const float x = a.bands[static_cast<size_t>(i * kBands + k)], y = other(i, k) + gain;
                    if (std::max(x, y) < static_cast<float>(top) - 30.0f * kUnitsPerDb) continue;   // inaudible
                    sum += std::abs(x - y);
                    ++cells;
                }
            }
            const float db = cells ? sum / static_cast<float>(cells) / kUnitsPerDb : 0.0f;
            matched += std::clamp((kDifferent - db) / (kDifferent - kSame), 0.0f, 1.0f) * static_cast<float>(end - start);
        }
        best = std::max(best, matched);
    }
    const int longest = std::max(a.contentFrames(), b.contentFrames()) - 4;   // edges are not compared
    return longest > 0 ? std::min(1.0f, best / static_cast<float>(longest)) : 0.0f;
}

} // namespace

Alignment align(const Features& a, const Features& b, int suggested, int radius)
{
    Alignment best { suggested, 1.0f, 0 };
    const int needed = std::max(4, std::min(a.contentFrames(), b.contentFrames()) / 4);
    for (int offset = suggested - radius; offset <= suggested + radius; ++offset) {
        const auto candidate = measure(a, b, offset);
        if (candidate.overlap >= needed && candidate.bitError < best.bitError) best = candidate;
    }
    return best;
}

Alignment alignAnywhere(const Features& a, const Features& b)
{
    // Coarse search around equal starts: covers different leading silence and short trims.
    const int base = b.firstFrame - a.firstFrame;
    return align(a, b, base, 40);
}

float contentScore(const Features& a, const Features& b, const Alignment& alignment)
{
    if (alignment.overlap <= 0) return 0.0f;
    // Unrelated audio gives about 50 % differing fingerprint bits; a transcode under 20 %.
    const float gate = std::clamp((0.45f - alignment.bitError) / 0.30f * 2.0f, 0.0f, 1.0f);
    if (gate <= 0.0f) return 0.0f;
    // 100 is reserved for files proven identical sample by sample (see waveformMatch).
    return std::min(99.0f, std::floor(100.0f * gate * sameSeconds(a, b, alignment.offset)));
}

} // namespace duplicity
