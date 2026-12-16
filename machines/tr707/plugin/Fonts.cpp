#include "Fonts.h"

#include "TR707Fonts.h"

namespace tr707::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(TR707Fonts::IBMPlexMonoRegular_ttf, TR707Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(TR707Fonts::IBMPlexMonoMedium_ttf, TR707Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(TR707Fonts::IBMPlexMonoSemiBold_ttf, TR707Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

} // namespace tr707::fonts
