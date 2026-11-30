#include "Fonts.h"

#include <RatFonts.h>

namespace rat::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size)
{
	return juce::Typeface::createSystemTypefaceFor(data, size_t(size));
}
} // namespace

juce::Font mono(float size, Weight w)
{
	static const auto regular = load(RatFonts::IBMPlexMonoRegular_ttf, RatFonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(RatFonts::IBMPlexMonoMedium_ttf, RatFonts::IBMPlexMonoMedium_ttfSize);
	static const auto semi = load(RatFonts::IBMPlexMonoSemiBold_ttf, RatFonts::IBMPlexMonoSemiBold_ttfSize);
	const auto &face = w == Weight::SemiBold ? semi : w == Weight::Medium ? medium : regular;
	return juce::Font(juce::FontOptions(face).withHeight(size));
}

juce::Font ui(float size, bool bold)
{
	return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

} // namespace rat::fonts
