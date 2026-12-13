#include "Fonts.h"

#include <A3630Fonts.h>

namespace a3630::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size)
{
	return juce::Typeface::createSystemTypefaceFor(data, size_t(size));
}
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(A3630Fonts::IBMPlexMonoRegular_ttf, A3630Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(A3630Fonts::IBMPlexMonoMedium_ttf, A3630Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semi = load(A3630Fonts::IBMPlexMonoSemiBold_ttf, A3630Fonts::IBMPlexMonoSemiBold_ttfSize);
	const auto &face = weight >= 2 ? semi : weight == 1 ? medium : regular;
	return juce::Font(juce::FontOptions(face).withHeight(size));
}

juce::Font legend(float height)
{
	static const auto face = load(A3630Fonts::MichromaRegular_ttf, A3630Fonts::MichromaRegular_ttfSize);
	return juce::Font(juce::FontOptions(face).withHeight(height));
}

juce::Font narrow(float height)
{
	static const auto face = load(A3630Fonts::NimbusSansNarrowBold_ttf, A3630Fonts::NimbusSansNarrowBold_ttfSize);
	return juce::Font(juce::FontOptions(face).withHeight(height));
}

} // namespace a3630::fonts
