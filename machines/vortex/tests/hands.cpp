// What a hand does on the unit, for the shared tests (tests/hands.h).
#include "hands.h"
#include "vortex/plugin/PluginProcessor.h"

lemus::test::Hands lemus::test::handsOn(juce::AudioProcessor &machine)
{
	auto &p = dynamic_cast<vortex::VortexProcessor &>(machine);
	Hands h;
	h.power = [&p](bool on) { p.setPowered(on); };
	return h;
}
