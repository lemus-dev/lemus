#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio;
// the scale is saved with the state.
class Bbe362Editor : public juce::AudioProcessorEditor {
public:
	explicit Bbe362Editor(Bbe362Processor &);
	~Bbe362Editor() override;

	void resized() override;

private:
	void runSnapshotIfAsked();

	Bbe362Processor &m_proc;
	bbe362::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Bbe362Editor)
};
