#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class TR707Editor : public juce::AudioProcessorEditor {
public:
	explicit TR707Editor(TR707Processor &);
	~TR707Editor() override = default;

	void resized() override;
	tr707::HardwareView &viewForTests() { return m_view; }

private:
	TR707Processor &m_proc;
	tr707::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TR707Editor)
};
