#include "PluginEditor.h"

#include <algorithm>

namespace {

// A new instance opens at 120 % (about 1205 px wide, as the other drum machines), or where the
// screen it opens on hasn't room for that (with the host's bar and a DAW's own window around it),
// at the largest size that fits, never under 100 %.
double defaultScale()
{
	constexpr double w = sp12::HardwareView::kWidth, h = sp12::HardwareView::kHeight, bar = 32;
	const auto &displays = juce::Desktop::getInstance().getDisplays();
	const auto *d = displays.getDisplayForPoint(juce::Desktop::getMousePosition());
	if (d == nullptr)
		d = displays.getPrimaryDisplay();
	if (d == nullptr)
		return 1.0;
	const auto area = d->userArea;
	const double fits = std::min((area.getHeight() * 0.85 - bar) / h, area.getWidth() * 0.9 / w);
	return juce::jlimit(1.0, 1.2, fits);
}

} // namespace

SP12Editor::SP12Editor(SP12Processor &p) : AudioProcessorEditor(&p), m_proc(p), m_view(p)
{
	// Read first: setting the limits resizes the window, which saves its size ("zoom": the
	// session's own, from the first open on).
	const double scale = m_proc.params().state.hasProperty("zoom") ? double(m_proc.params().state.getProperty("zoom")) : defaultScale();
	constexpr int w = sp12::HardwareView::kWidth, h = sp12::HardwareView::kHeight;
	addAndMakeVisible(m_view);
	setResizable(true, true);
	setResizeLimits(w / 2, h / 2, w * 2, h * 2);
	getConstrainer()->setFixedAspectRatio(double(w) / h);
	setSize(juce::roundToInt(w * scale), juce::roundToInt(h * scale));
	m_view.grabKeyboardFocus();
}

void SP12Editor::resized()
{
	if (getWidth() <= 0)
		return;
	const float scale = float(getWidth()) / float(sp12::HardwareView::kWidth);
	m_view.setBounds(0, 0, sp12::HardwareView::kWidth, sp12::HardwareView::kHeight);
	m_view.setTransform(juce::AffineTransform::scale(scale));
	m_proc.params().state.setProperty("zoom", scale, nullptr);
}
