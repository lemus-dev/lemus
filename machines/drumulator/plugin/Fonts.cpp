#include "Fonts.h"

#include "DrumulatorFonts.h"

namespace drumulator::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(DrumulatorFonts::IBMPlexMonoRegular_ttf, DrumulatorFonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(DrumulatorFonts::IBMPlexMonoMedium_ttf, DrumulatorFonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(DrumulatorFonts::IBMPlexMonoSemiBold_ttf, DrumulatorFonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

juce::Font legend(float size)
{
	static const auto bold = load(DrumulatorFonts::LiberationSansBold_ttf, DrumulatorFonts::LiberationSansBold_ttfSize);
	return juce::Font(juce::FontOptions(bold).withHeight(size));
}

} // namespace drumulator::fonts
