#pragma once
#include "core/Matcher.h"
#include <map>

namespace duplicity {

struct Member { int id; float content; float tags; };
struct Group { int base; std::vector<Member> members; };

using TrackMap = std::map<int, std::shared_ptr<const Track>>;

/* Groups around a base file; every member is a duplicate of the base (REQ-RES-003). */
std::vector<Group> buildGroups(const TrackMap& tracks, const std::vector<Pair>& pairs);

/* Files to mark for deletion in one group (REQ-MARK-004). With `extraCopies` false, only the files whose quality
   is strictly lower than the best one of the group: the extra copies of a format are left alone. */
std::vector<int> lowerQualityCopies(const Group& group, const TrackMap& tracks, float sameRecording = 95.0f, bool extraCopies = true);

} // namespace duplicity
