// The Proteus/1 XR's artwork places (the brand marks, from the user): one file per place in
// artwork/proteus/ of the ROM folder, each the box docs/panel.json measures for it.
#pragma once

#include "host/Roms.h"

namespace proteus {

inline lemus::ArtworkSpec artworkSpec()
{
	// the boxes docs/panel.json measures (logos: maker, name), each mark named as the panel looks it up
	// (its "mark"); the panel draws them at up to 5.2 px/mm
	// (2.6 px/mm, a window twice the size)
	return {"proteus.svg", nullptr, {{"maker", "maker", "E-mu Systems logo", 30.6f, 4.6f}, {"name", "name", "PROTEUS/1 logo", 39.8f, 7.1f}}, 5.2f, "em-digital-p1"};
}

} // namespace proteus
