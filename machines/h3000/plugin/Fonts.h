#pragma once

#include <juce_graphics/juce_graphics.h>

namespace h3000::fonts {

// IBM Plex Mono for the bar: size in px, weight 0 regular, 1 medium, 2 semibold.
juce::Font mono(float size, int weight = 0);

// Michroma (SIL OFL, fonts/OFL-michroma.txt), a squared, extended face like the keypad's figures:
// size in px.
juce::Font keypad(float size);

} // namespace h3000::fonts
