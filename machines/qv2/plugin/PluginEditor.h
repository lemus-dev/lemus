#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window. The window keeps the view's aspect ratio; the
// scale is saved with the state.
class QV2Editor : public juce::AudioProcessorEditor {
public:
	explicit QV2Editor(QV2Processor &);
	~QV2Editor() override = default;

	void resized() override;

private:
	QV2Processor &m_proc;
	qv2::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(QV2Editor)
};
