// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "tr606/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<TR606Processor &>(machine);
	Hands h;
	h.power = [&p](bool on) { p.setPower(on); };
	return h;
}
