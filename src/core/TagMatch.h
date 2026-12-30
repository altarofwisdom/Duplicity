#pragma once
#include "core/Types.h"

namespace duplicity {

/* Lower case, no accents, no punctuation, no track number, no "original mix". */
std::string normalise(const std::string& utf8);

/* Tag similarity 0..100 (REQ-AUD-001). */
float tagScore(const Track& a, const Track& b);

/* Words of the title (or file name) used to find tag candidates. */
std::vector<std::string> titleWords(const Track& t);

std::string fileStem(const std::string& path);

} // namespace duplicity
