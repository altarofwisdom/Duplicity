#pragma once
#include <vector>

namespace duplicity {

/* Similarity of two recordings from their waveforms (mono, 11025 Hz).
   `lagHint` is the expected position in `b` of the start of `a`, in samples.

   The distance is the energy of the difference relative to the signal, averaged second by
   second, a logarithmic quantity: D = 10 log10(mean ratio) dB. The result is 1 - 10^(D/20),
   so -40 dB gives 0.99, -30 dB 0.97, -18 dB 0.87, -10 dB 0.68, 0 dB 0.
   Exactly 1 only when every second differs by -60 dB or less: the same sound throughout. */
float waveformMatch(const std::vector<float>& a, const std::vector<float>& b, long lagHint);

} // namespace duplicity
