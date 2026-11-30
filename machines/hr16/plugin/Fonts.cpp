#include "Fonts.h"

#include "HR16Fonts.h"

namespace hr16::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(HR16Fonts::IBMPlexMonoRegular_ttf, HR16Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(HR16Fonts::IBMPlexMonoMedium_ttf, HR16Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(HR16Fonts::IBMPlexMonoSemiBold_ttf, HR16Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

} // namespace hr16::fonts
