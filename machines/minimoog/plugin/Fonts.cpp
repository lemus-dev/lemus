#include "Fonts.h"

#include <MinimoogFonts.h>

namespace minimoog::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size)
{
	return juce::Typeface::createSystemTypefaceFor(data, size_t(size));
}
} // namespace

juce::Font mono(float size, Weight w)
{
	static const auto regular = load(MinimoogFonts::IBMPlexMonoRegular_ttf, MinimoogFonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(MinimoogFonts::IBMPlexMonoMedium_ttf, MinimoogFonts::IBMPlexMonoMedium_ttfSize);
	static const auto semi = load(MinimoogFonts::IBMPlexMonoSemiBold_ttf, MinimoogFonts::IBMPlexMonoSemiBold_ttfSize);
	const auto &face = w == Weight::SemiBold ? semi : w == Weight::Medium ? medium : regular;
	return juce::Font(juce::FontOptions(face).withHeight(size));
}

juce::Font jost(bool medium)
{
	static const auto mediumFace = load(MinimoogFonts::JostMedium_ttf, MinimoogFonts::JostMedium_ttfSize);
	static const auto bold = load(MinimoogFonts::JostBold_ttf, MinimoogFonts::JostBold_ttfSize);
	return juce::Font(juce::FontOptions(medium ? mediumFace : bold).withHeight(10.0f));
}

} // namespace minimoog::fonts
