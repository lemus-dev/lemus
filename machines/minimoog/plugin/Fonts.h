// Fonts for the plugin bar, help and tooltips (IBM Plex Mono), and the panel legends where Futura
// isn't installed (Jost, a Futura revival). Both are bundled (SIL OFL).
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace minimoog::fonts {

enum class Weight { Regular, Medium, SemiBold };

juce::Font mono(float size, Weight w = Weight::Regular);
juce::Font jost(bool medium); // 10 px: Medium, else Bold

} // namespace minimoog::fonts
