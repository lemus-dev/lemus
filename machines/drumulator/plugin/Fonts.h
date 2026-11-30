#pragma once

#include <juce_graphics/juce_graphics.h>

namespace drumulator::fonts {

// IBM Plex Mono for the bar: size in px, weight 0 regular, 1 medium, 2 semibold.
juce::Font mono(float size, int weight = 0);
// The panel's print (a Helvetica bold): Liberation Sans Bold, metric-compatible, size in px.
juce::Font legend(float size);

} // namespace drumulator::fonts
