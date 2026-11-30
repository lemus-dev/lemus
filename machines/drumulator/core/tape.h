// A Drumulator data cassette from a recording of it (a WAV), as the unit's CLK/CASS IN reads it.
//
// The unit saves its memory as half-cycles timed by the CTC (docs/firmware.md, "Cassette"): a bit
// cell of about 390 us is one long half or two short ones, and LOAD takes a half under 300 us as
// short. A recording of a tape is uneven (dropouts, a wandering baseline after a long half), so
// it is read once into its halves and played back clean: the same bits, each half 390 or 195 us,
// as a good tape deck would give them.
#pragma once

#include <cstdint>
#include <vector>

namespace drumulator::tape {

// A 16-bit PCM WAV (mono or stereo; a stereo one's channels aligned and averaged) read through a
// comparator with hysteresis into half-cycles: true for a long one. The longest stretch that keeps
// the format (short halves in pairs, none over 600 us); empty if there is none of 2000 halves or
// more (not a Drumulator tape, or one too damaged to read).
std::vector<bool> halves(const std::vector<uint8_t> &wav);

// The clean half-cycles in microseconds.
constexpr double kLongUs = 390.0, kShortUs = 195.0;

} // namespace drumulator::tape
