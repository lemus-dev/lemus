#include "Fonts.h"

#include "H3000Fonts.h"

namespace h3000::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(H3000Fonts::IBMPlexMonoRegular_ttf, H3000Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(H3000Fonts::IBMPlexMonoMedium_ttf, H3000Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(H3000Fonts::IBMPlexMonoSemiBold_ttf, H3000Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

juce::Font keypad(float size)
{
	static const auto face = load(H3000Fonts::MichromaRegular_ttf, H3000Fonts::MichromaRegular_ttfSize);
	return juce::Font(juce::FontOptions(face).withHeight(size));
}

} // namespace h3000::fonts
