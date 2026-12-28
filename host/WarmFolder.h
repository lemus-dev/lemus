// Where a machine keeps what its first start worked out (its tuning), so that the next starts are quick.
#pragma once

#include <juce_core/juce_core.h>

namespace lemus {

// Another folder than the user's, for tests: set while no machine is there.
inline juce::File &warmFolderOverride()
{
	static juce::File folder;
	return folder;
}

inline juce::File warmFolder(const juce::String &machine)
{
	if (warmFolderOverride() != juce::File())
		return warmFolderOverride().getChildFile(machine);
	return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
	    .getChildFile("Application Support")
#endif
	    .getChildFile("Lemus")
	    .getChildFile(machine);
}

} // namespace lemus
