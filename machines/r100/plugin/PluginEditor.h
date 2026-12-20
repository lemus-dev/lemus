#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class R100Editor : public juce::AudioProcessorEditor {
public:
	explicit R100Editor(R100Processor &);
	~R100Editor() override = default;

	void resized() override;
	r100::HardwareView &viewForTests() { return m_view; }

private:
	R100Processor &m_proc;
	r100::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(R100Editor)
};
