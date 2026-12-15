#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio;
// the scale is saved with the state.
class La2aEditor : public juce::AudioProcessorEditor {
public:
	explicit La2aEditor(La2aProcessor &);
	~La2aEditor() override;

	void resized() override;

private:
	void runSnapshotIfAsked();

	La2aProcessor &m_proc;
	la2a::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(La2aEditor)
};
