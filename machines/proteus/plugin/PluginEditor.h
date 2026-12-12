#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window; the window keeps the view's aspect ratio and the
// scale is saved with the state.
class ProteusEditor : public juce::AudioProcessorEditor {
public:
	explicit ProteusEditor(ProteusProcessor &);
	~ProteusEditor() override = default;

	void resized() override;

private:
	ProteusProcessor &m_proc;
	proteus::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProteusEditor)
};
