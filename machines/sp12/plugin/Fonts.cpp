#include "Fonts.h"

#include "SP12Fonts.h"

namespace sp12::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(SP12Fonts::IBMPlexMonoRegular_ttf, SP12Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(SP12Fonts::IBMPlexMonoMedium_ttf, SP12Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(SP12Fonts::IBMPlexMonoSemiBold_ttf, SP12Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

juce::Font sans(float size, bool bold)
{
	static const auto regular = load(SP12Fonts::NimbusSansRegular_ttf, SP12Fonts::NimbusSansRegular_ttfSize);
	static const auto heavy = load(SP12Fonts::NimbusSansBold_ttf, SP12Fonts::NimbusSansBold_ttfSize);
	return juce::Font(juce::FontOptions(bold ? heavy : regular).withHeight(size));
}

juce::Font serif(float size)
{
	static const auto roman = load(SP12Fonts::P052Roman_ttf, SP12Fonts::P052Roman_ttfSize);
	return juce::Font(juce::FontOptions(roman).withHeight(size));
}

} // namespace sp12::fonts
