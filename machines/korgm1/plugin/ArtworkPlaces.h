// The M1's artwork places (the brand marks, from the user): one file per place in artwork/korgm1/
// of the ROM folder, each the box docs/panel.json measures for it. The panel draws them at up to
// 6 px/mm (the whole unit at 1.5 px/mm, a window twice the size, a Retina screen; the close-up
// shows none of them).
#pragma once

#include "host/Roms.h"

namespace korgm1 {

inline lemus::ArtworkSpec artworkSpec()
{
	return {"korgm1.svg", nullptr,
	        {{"maker", "korg", "KORG logo", 31.8f, 11.1f}, {"name", "m1", "M1 logo", 49.8f, 31.3f},
	         {"badge", "music_workstation", "MUSIC WORKSTATION badge", 79.9f, 12.9f},
	         {"rear_name", "rear_m1", "M1 (rear)", 105.3f, 54.8f},
	         {"rear_maker", "rear_korg", "KORG logo (rear)", 189.0f, 54.8f}},
	        6.0f, "ko-digital-1"};
}

} // namespace korgm1
