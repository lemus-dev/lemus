#include "Fonts.h"

#include "Matrix1000Fonts.h"

namespace matrix1000::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(Matrix1000Fonts::IBMPlexMonoRegular_ttf, Matrix1000Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(Matrix1000Fonts::IBMPlexMonoMedium_ttf, Matrix1000Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(Matrix1000Fonts::IBMPlexMonoSemiBold_ttf, Matrix1000Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

juce::Typeface::Ptr legend()
{
	static const auto bold = load(Matrix1000Fonts::LiberationSansBold_ttf, Matrix1000Fonts::LiberationSansBold_ttfSize);
	return bold;
}

} // namespace matrix1000::fonts
