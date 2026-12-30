#include "core/Matcher.h"
#include "core/TagMatch.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace duplicity {
namespace {

/* Content-defined sampling: the same word is kept or dropped in every file. */
bool indexed(std::uint32_t word) { return word != 0 && ((word * 2654435761u) >> 30) == 0; }

} // namespace

std::vector<Pair> Matcher::add(int id, std::shared_ptr<const Track> track, const std::function<bool(const Track&)>& allowed)
{
    const int self = static_cast<int>(tracks_.size());
    const Features& f = track->features;

    // Candidates by content: votes for (other track, time offset).
    std::map<std::pair<int, int>, int> votes;
    if (options_.contentOn)
        for (int frame = 0; frame < f.frames(); ++frame) {
            const auto word = f.fingerprint[static_cast<size_t>(frame)];
            if (!indexed(word)) continue;
            const auto found = fingerprintIndex_.find(word);
            if (found == fingerprintIndex_.end()) continue;
            for (const auto& posting : found->second)
                ++votes[{ posting.index, posting.frame - frame }];
        }
    std::map<int, std::pair<int, int>> bestOffset;   // other -> (votes, offset)
    for (const auto& [key, count] : votes) {
        auto& slot = bestOffset[key.first];
        if (count > slot.first) slot = { count, key.second };
    }

    std::set<int> candidates;
    for (const auto& [other, best] : bestOffset)
        if (best.first >= 2) candidates.insert(other);

    // Candidates by tags: tracks sharing a word of the title.
    const auto words = titleWords(*track);
    if (options_.tagsOn)
        for (const auto& w : words) {
            const auto found = wordIndex_.find(w);
            if (found != wordIndex_.end()) candidates.insert(found->second.begin(), found->second.end());
        }
    if (options_.exhaustive)
        for (int i = 0; i < self; ++i) candidates.insert(i);

    std::vector<Pair> pairs;
    for (const int other : candidates) {
        const auto& [otherId, o] = tracks_[static_cast<size_t>(other)];
        if (options_.durationOn) {
            const double shorter = std::min(o->info.duration, track->info.duration);
            const double longer = std::max(o->info.duration, track->info.duration);
            if (longer > 0 && shorter / longer * 100.0 < options_.duration - 1e-6) continue;
        }
        if (allowed && !allowed(*o)) continue;

        Pair pair { otherId, id, -1, -1 };
        if (options_.tagsOn) pair.tags = tagScore(*o, *track);
        if (options_.tagsOn && pair.tags < options_.tags) continue;
        if (options_.contentOn) {
            const auto hint = bestOffset.find(other);
            // offset convention: frame i of `track` matches frame i + offset of `o`
            const Alignment alignment = hint != bestOffset.end() && hint->second.first >= 2
                                            ? align(f, o->features, hint->second.second)
                                            : alignAnywhere(f, o->features);
            pair.content = contentScore(f, o->features, alignment);
            // Advanced: the score is the distance between the waveforms, for every
            // pair whose fingerprints are related at all.
            if (options_.depth == Depth::advanced && options_.verify && alignment.bitError < 0.35f) {
                const float similarity = options_.verify(*track, *o, alignment.offset);
                if (similarity >= 1.0f) pair.content = 100.0f;
                else if (similarity >= 0.0f) pair.content = std::min(99.0f, std::floor(similarity * 100.0f));
            }
        }

        // Every enabled method must reach its threshold (REQ-AUD-004); tags were checked above.
        // A threshold of 100 can only be met by files proven identical.
        const bool contentMet = !options_.contentOn || pair.content >= options_.content;
        if ((options_.contentOn || options_.tagsOn) && contentMet) pairs.push_back(pair);
    }

    for (int frame = 0; frame < f.frames(); ++frame) {
        const auto word = f.fingerprint[static_cast<size_t>(frame)];
        if (!indexed(word)) continue;
        auto& list = fingerprintIndex_[word];
        if (list.size() < 256) list.push_back({ self, frame });   // very common words identify nothing
    }
    for (const auto& w : std::set<std::string>(words.begin(), words.end())) wordIndex_[w].push_back(self);
    tracks_.emplace_back(id, std::move(track));
    return pairs;
}

} // namespace duplicity
