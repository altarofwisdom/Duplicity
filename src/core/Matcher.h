#pragma once
#include "core/Compare.h"
#include "core/Types.h"
#include <functional>
#include <memory>
#include <unordered_map>

namespace duplicity {

struct MatchOptions {
    bool tagsOn = true;
    float tags = 75;
    bool contentOn = true;
    float content = 75;
    Depth depth = Depth::advanced;
    bool durationOn = true;
    float duration = 70;     // shorter / longer, percent
    bool exhaustive = false;
    /* Advanced comparison: waveform similarity 0..1 (see waveformMatch), exactly 1
       when identical, or a negative value when it could not run.
       `offsetFrames`: frame i of `a` matches frame i + offsetFrames of `b`. */
    std::function<float(const Track& a, const Track& b, int offsetFrames)> verify;
};

struct Pair {
    int a = 0, b = 0;        // track ids
    float content = -1;      // -1 when not measured
    float tags = -1;
};

/* Incremental matching: each added track is compared with those already there. */
class Matcher {
public:
    explicit Matcher(MatchOptions options) : options_(options) {}

    /* `allowed(other)` rejects pairs excluded by folder groups or the ignore list. */
    std::vector<Pair> add(int id, std::shared_ptr<const Track> track, const std::function<bool(const Track&)>& allowed = {});

private:
    MatchOptions options_;
    std::vector<std::pair<int, std::shared_ptr<const Track>>> tracks_;
    struct Posting { int index; int frame; };
    std::unordered_map<std::uint32_t, std::vector<Posting>> fingerprintIndex_;
    std::unordered_map<std::string, std::vector<int>> wordIndex_;
};

} // namespace duplicity
