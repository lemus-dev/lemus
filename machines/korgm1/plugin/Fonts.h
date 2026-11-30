// Fonts for the bar, help and tooltips (IBM Plex Mono), and the panel's legends
// (Liberation Sans Bold, Helvetica's metrics, for the M1's Helvetica-style print). Both SIL OFL.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace korgm1fonts {

enum class Weight { Regular, Medium, SemiBold };

juce::Font mono(float size, Weight w = Weight::Regular);
juce::Font ui(float size, bool bold = false);
// the panel print at a cap height of `cap` px
juce::Font legend(float cap);

} // namespace korgm1fonts
