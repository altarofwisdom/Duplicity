#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace duplicity {

struct AudioInfo {
    double duration = 0;      // seconds
    int sampleRate = 0;
    int channels = 0;
    int bitDepth = 0;
    int bitrate = 0;          // kbit/s
    std::string format;       // FLAC, WAV, AIFF, ALAC, MP3, AAC, Ogg, Opus, WavPack
    bool lossless = false;
};

struct Tags {
    std::string title, artist, album, year, track, genre, comment;
    std::string key;          // musical key as written in the file (INITIALKEY, TKEY, KEY)
    float bpm = 0;            // 0 = none
    int rating = 0;           // stars 0..5, 0 = none (RATING, then FMPS_RATING, then POPM)
    int energy = 0;           // ENERGYLEVEL, 0 = none
    bool current = true;      // false for a cache entry written before these fields existed: its tags are read again
};

/* Signal measurements of REQ-ANA-002. */
struct Measures {
    int clipping = 0;
    int silence = 0;          // silent 100 ms blocks at the start and end
    float absMean = 0;
    float minStep = 0;
    float absMax = 0;
    float maxFreq = 0;        // Hz
    int clicks = 0;
    std::array<std::uint8_t, 32> spectrum{};  // 0 = -150 dB, 255 = 0 dB
    // Peak and RMS level of each 1/96 of the track: 255 = the track's highest peak, 0 = 40 dB below it.
    std::array<std::uint8_t, 96> wavePeak{};
    std::array<std::uint8_t, 96> waveRms{};
};

constexpr int kBands = 32;

struct Features {
    std::vector<std::uint32_t> fingerprint;   // one word per frame
    std::vector<std::uint8_t> bands;          // kBands values per frame
    int firstFrame = 0, lastFrame = 0;        // non-silent range [first, last)
    int frames() const { return static_cast<int>(fingerprint.size()); }
    int contentFrames() const { return lastFrame - firstFrame; }
};

struct Track {
    std::string path;         // UTF-8, absolute
    std::int64_t size = 0;
    std::int64_t mtime = 0;   // milliseconds
    AudioInfo info;
    Tags tags;
    Measures measures;
    Features features;
};

} // namespace duplicity
