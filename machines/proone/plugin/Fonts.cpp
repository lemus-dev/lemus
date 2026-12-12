#include "Fonts.h"

#include "ProOneFonts.h"

namespace proone::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(ProOneFonts::IBMPlexMonoRegular_ttf, ProOneFonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(ProOneFonts::IBMPlexMonoMedium_ttf, ProOneFonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(ProOneFonts::IBMPlexMonoSemiBold_ttf, ProOneFonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

} // namespace proone::fonts
