#include "Fonts.h"

#include <TR606Fonts.h>

namespace tr606::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size)
{
	return juce::Typeface::createSystemTypefaceFor(data, size_t(size));
}
} // namespace

juce::Font mono(float size, Weight w)
{
	static const auto regular = load(TR606Fonts::IBMPlexMonoRegular_ttf, TR606Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(TR606Fonts::IBMPlexMonoMedium_ttf, TR606Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semi = load(TR606Fonts::IBMPlexMonoSemiBold_ttf, TR606Fonts::IBMPlexMonoSemiBold_ttfSize);
	const auto &face = w == Weight::SemiBold ? semi : w == Weight::Medium ? medium : regular;
	return juce::Font(juce::FontOptions(face).withHeight(size));
}

} // namespace tr606::fonts
