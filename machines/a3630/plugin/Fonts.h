// Fonts: the front's legends in Michroma (SIL OFL; fonts/README.md: the free face closest to the
// extended square sans the panel is printed in), the rear's in Nimbus Sans Narrow Bold (URW, AGPL), the
// bar, help and tooltips in IBM Plex Mono.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace a3630::fonts {

juce::Font mono(float size, int weight = 0); // 0 regular, 1 medium, 2 semibold
juce::Font legend(float height);
juce::Font narrow(float height); // the rear's condensed bold

} // namespace a3630::fonts
