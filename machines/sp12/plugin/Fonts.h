#pragma once

#include <juce_graphics/juce_graphics.h>

namespace sp12::fonts {

// IBM Plex Mono for the panel's stand-in legends and the bar: size in px, weight 0 regular, 1
// medium, 2 semibold.
juce::Font mono(float size, int weight = 0);

// The panel's printed faces, built in: Nimbus Sans for its Helvetica legends (bold on the top
// panel, regular on the rear plate), P052 for the section titles' light old-style serif (URW's
// base 35 fonts). Size in px.
juce::Font sans(float size, bool bold);
juce::Font serif(float size);

} // namespace sp12::fonts
