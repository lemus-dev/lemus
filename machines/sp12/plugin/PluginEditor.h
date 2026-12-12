#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class SP12Editor : public juce::AudioProcessorEditor {
public:
	explicit SP12Editor(SP12Processor &);
	~SP12Editor() override = default;

	void resized() override;
	sp12::HardwareView &viewForTests() { return m_view; }

private:
	SP12Processor &m_proc;
	sp12::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SP12Editor)
};
