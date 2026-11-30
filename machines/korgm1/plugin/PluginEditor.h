#pragma once

#include "HardwareView.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// Hosts the hardware view, scaled to the window; the window keeps the view's aspect ratio and the
// scale is saved with the state.
class KorgM1Editor : public juce::AudioProcessorEditor {
public:
	explicit KorgM1Editor(KorgM1Processor &);
	~KorgM1Editor() override = default;

	void resized() override;

private:
	KorgM1Processor &m_proc;
	korgm1::HardwareView m_view;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KorgM1Editor)
};
