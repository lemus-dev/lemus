#include "Fonts.h"

#include <Bbe362Fonts.h>

namespace bbe362::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size)
{
	return juce::Typeface::createSystemTypefaceFor(data, size_t(size));
}
} // namespace

juce::Font mono(float size, Weight w)
{
	static const auto regular = load(Bbe362Fonts::IBMPlexMonoRegular_ttf, Bbe362Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(Bbe362Fonts::IBMPlexMonoMedium_ttf, Bbe362Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semi = load(Bbe362Fonts::IBMPlexMonoSemiBold_ttf, Bbe362Fonts::IBMPlexMonoSemiBold_ttfSize);
	const auto &face = w == Weight::SemiBold ? semi : w == Weight::Medium ? medium : regular;
	return juce::Font(juce::FontOptions(face).withHeight(size));
}

juce::Font ui(float size, bool bold)
{
	return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

} // namespace bbe362::fonts
