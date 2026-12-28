// Rack: the size of a 19-inch rack unit's panel, the same on every rack machine (Chris,
// 2026-12-12). 2.6 px/mm, so the 482.6 mm plate, ears included, is 1255 px wide and rack units of
// any height open at the same width with their parts at the same scale. The height is the unit's
// own: its measured plate in mm (1U nominal is 43.66 mm, so 114 px), not a figure for the rack
// height.
#pragma once

namespace lemus::rack {

inline constexpr float kPxPerMm = 2.6f;
inline constexpr float kPlateWidthMm = 482.6f;
inline constexpr int kWidth = 1255;

// The panel's height in px from the plate's measured height in mm.
constexpr int panelHeight(float plateMm) { return int(plateMm * kPxPerMm + 0.5f); }

static_assert(kWidth == panelHeight(kPlateWidthMm));

} // namespace lemus::rack
