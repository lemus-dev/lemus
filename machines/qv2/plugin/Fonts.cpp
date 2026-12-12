#include "Fonts.h"

#include "QV2Fonts.h"

namespace qv2::fonts {

namespace {
juce::Typeface::Ptr load(const char *data, int size) { return juce::Typeface::createSystemTypefaceFor(data, size_t(size)); }
} // namespace

juce::Font mono(float size, int weight)
{
	static const auto regular = load(QV2Fonts::IBMPlexMonoRegular_ttf, QV2Fonts::IBMPlexMonoRegular_ttfSize);
	static const auto medium = load(QV2Fonts::IBMPlexMonoMedium_ttf, QV2Fonts::IBMPlexMonoMedium_ttfSize);
	static const auto semibold = load(QV2Fonts::IBMPlexMonoSemiBold_ttf, QV2Fonts::IBMPlexMonoSemiBold_ttfSize);
	return juce::Font(juce::FontOptions(weight == 2 ? semibold : weight == 1 ? medium : regular).withHeight(size));
}

} // namespace qv2::fonts
