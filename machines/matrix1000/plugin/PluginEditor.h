#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class Matrix1000Editor : public juce::AudioProcessorEditor {
public:
	explicit Matrix1000Editor(Matrix1000Processor &);
	~Matrix1000Editor() override = default;

	void resized() override;

private:
	Matrix1000Processor &m_proc;
	matrix1000::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Matrix1000Editor)
};
