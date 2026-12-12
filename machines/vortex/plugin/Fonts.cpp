#include "Fonts.h"

#include "VortexFonts.h"

namespace vortex::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(VortexFonts::IBMPlexMonoRegular_ttf, VortexFonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(VortexFonts::IBMPlexMonoMedium_ttf, VortexFonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(VortexFonts::IBMPlexMonoSemiBold_ttf, VortexFonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

} // namespace vortex::fonts
