#include "Fonts.h"

#include "RY30Fonts.h"

namespace ry30::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(RY30Fonts::IBMPlexMonoRegular_ttf, RY30Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(RY30Fonts::IBMPlexMonoMedium_ttf, RY30Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(RY30Fonts::IBMPlexMonoSemiBold_ttf, RY30Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

} // namespace ry30::fonts
