#include "core/Grouping.h"
#include <algorithm>
#include <set>
#include <tuple>

namespace duplicity {
namespace {

/* Higher is better. Lossless beats lossy; FLAC, WAV, AIFF and ALAC of equal resolution tie. */
std::tuple<int, int, int> quality(const Track& t)
{
    if (t.info.lossless) return { 1, t.info.sampleRate, t.info.bitDepth };
    return { 0, t.info.bitrate, 0 };
}

} // namespace

std::vector<Group> buildGroups(const TrackMap& tracks, const std::vector<Pair>& pairs)
{
    std::map<int, std::map<int, Pair>> links;
    for (const auto& p : pairs) {
        if (!tracks.count(p.a) || !tracks.count(p.b)) continue;
        links[p.a][p.b] = p;
        links[p.b][p.a] = p;
    }
    std::vector<int> order;
    for (const auto& entry : links) order.push_back(entry.first);
    std::stable_sort(order.begin(), order.end(), [&](int x, int y) {
        const auto qx = quality(*tracks.at(x)), qy = quality(*tracks.at(y));
        if (qx != qy) return qx > qy;
        return links.at(x).size() > links.at(y).size();
    });

    std::set<int> used;
    std::vector<Group> groups;
    for (const int base : order) {
        if (used.count(base)) continue;
        Group group { base, {} };
        for (const auto& [other, pair] : links.at(base))
            if (!used.count(other)) group.members.push_back({ other, pair.content, pair.tags });
        if (group.members.empty()) continue;
        used.insert(base);
        for (const auto& m : group.members) used.insert(m.id);
        groups.push_back(std::move(group));
    }
    // A file left over matches only files already grouped: it joins the first one it matches.
    for (const int id : order) {
        if (used.count(id)) continue;
        const auto& [other, pair] = *links.at(id).begin();
        groups.push_back({ other, { { id, pair.content, pair.tags } } });
        used.insert(id);
    }
    return groups;
}

std::vector<int> lowerQualityCopies(const Group& group, const TrackMap& tracks, float sameRecording, bool extraCopies)
{
    std::vector<int> copies { group.base };
    for (const auto& m : group.members)
        if (m.content >= sameRecording) copies.push_back(m.id);

    auto best = quality(*tracks.at(copies.front()));
    for (const int id : copies) best = std::max(best, quality(*tracks.at(id)));

    std::set<std::string> kept;
    std::vector<int> marked;
    for (const int id : copies) {
        const Track& t = *tracks.at(id);
        if (quality(t) < best) { marked.push_back(id); continue; }
        if (!extraCopies) continue;
        // One copy per lossless format; one lossy copy in all.
        if (!kept.insert(t.info.lossless ? t.info.format : std::string("lossy")).second) marked.push_back(id);
    }
    return marked;
}

} // namespace duplicity
