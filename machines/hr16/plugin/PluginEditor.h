#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class Hr16Editor : public juce::AudioProcessorEditor {
public:
	explicit Hr16Editor(Hr16Processor &);
	~Hr16Editor() override = default;

	void resized() override;
	hr16::HardwareView &viewForTests() { return m_view; }

private:
	Hr16Processor &m_proc;
	hr16::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Hr16Editor)
};
