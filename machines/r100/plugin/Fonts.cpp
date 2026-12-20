#include "Fonts.h"

#include "R100Fonts.h"

namespace r100::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(R100Fonts::IBMPlexMonoRegular_ttf, R100Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(R100Fonts::IBMPlexMonoMedium_ttf, R100Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(R100Fonts::IBMPlexMonoSemiBold_ttf, R100Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

} // namespace r100::fonts
