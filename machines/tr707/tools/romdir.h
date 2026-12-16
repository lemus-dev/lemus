// The tools' ROM loader for the plugin's tools: MAME's tr707 set from a folder, by its names.
#pragma once

#include <juce_core/juce_core.h>

namespace tr707::tools {

// The program ROM (IC13), the voices (IC34, IC35), the crash (IC19) and the ride (IC22). False if any
// is missing.
inline bool loadRoms(const juce::File &dir, juce::MemoryBlock &program, juce::MemoryBlock &voices1, juce::MemoryBlock &voices2, juce::MemoryBlock &crash,
                     juce::MemoryBlock &ride)
{
	return dir.getChildFile("os_rom_firmware.ic13").loadFileAsData(program) && dir.getChildFile("hn61256p_c71_15179694.ic34").loadFileAsData(voices1) &&
	       dir.getChildFile("hn61256p_c72_15179695.ic35").loadFileAsData(voices2) && dir.getChildFile("hn61256p_c73_15179696.ic19").loadFileAsData(crash) &&
	       dir.getChildFile("hn61256p_c74_15179697.ic22").loadFileAsData(ride);
}

} // namespace tr707::tools
