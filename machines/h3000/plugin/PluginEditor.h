#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace h3000 {

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class H3000Editor : public juce::AudioProcessorEditor {
public:
	explicit H3000Editor(H3000Processor &);
	~H3000Editor() override = default;

	void resized() override;

private:
	H3000Processor &m_proc;
	HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(H3000Editor)
};

} // namespace h3000
