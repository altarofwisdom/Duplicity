#pragma once
#include "core/Types.h"

namespace duplicity {

enum class Depth { basic, advanced };

/* Frame i of `a` corresponds to frame i + offset of `b`. */
struct Alignment { int offset = 0; float bitError = 1.0f; int overlap = 0; };

/* Best alignment near the offset suggested by the index. */
Alignment align(const Features& a, const Features& b, int suggestedOffset, int radius = 3);

/* Searches every offset; used when the index suggested none. */
Alignment alignAnywhere(const Features& a, const Features& b);

/* Content score 0..99 from the stored spectra (REQ-AUD-002). */
float contentScore(const Features& a, const Features& b, const Alignment& alignment);

} // namespace duplicity
