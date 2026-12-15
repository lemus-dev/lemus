#include "Fonts.h"

#include <La2aFonts.h>

namespace la2a::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size)
{
	return juce::Typeface::createSystemTypefaceFor(data, size_t(size));
}
} // namespace

juce::Font mono(float size, Weight w)
{
	static const auto regular = load(La2aFonts::IBMPlexMonoRegular_ttf, La2aFonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(La2aFonts::IBMPlexMonoMedium_ttf, La2aFonts::IBMPlexMonoMedium_ttfSize);
	static const auto semi = load(La2aFonts::IBMPlexMonoSemiBold_ttf, La2aFonts::IBMPlexMonoSemiBold_ttfSize);
	const auto &face = w == Weight::SemiBold ? semi : w == Weight::Medium ? medium : regular;
	return juce::Font(juce::FontOptions(face).withHeight(size));
}

juce::Font ui(float size, bool bold)
{
	return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

} // namespace la2a::fonts
