#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the scale
// is saved with the state.
class A3630Editor : public juce::AudioProcessorEditor {
public:
	explicit A3630Editor(A3630Processor &);
	~A3630Editor() override;

	void resized() override;
	a3630::HardwareView &view() { return m_view; }

private:
	void runSnapshotIfAsked();

	A3630Processor &m_proc;
	a3630::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(A3630Editor)
};
