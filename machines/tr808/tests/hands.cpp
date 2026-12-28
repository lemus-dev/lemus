// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "tr808/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<TR808Processor &>(machine);
	Hands h;
	h.cable = [&p](const auto &) {
		p.setCable(tr808::Voice::BD, true);
		return 1;
	};
	h.power = [&p](bool on) { p.setPower(on); };
	return h;
}
