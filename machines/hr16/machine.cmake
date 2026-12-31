# Alesis HR-16: the 80C31 running the unit's own firmware, the DM3AG sample player and the audio
# path after it (core/, no JUCE), the driver and editor (hr16.cpp, plugin/), the tools. The HR-16:B
# (machines/hr16b) is the same code with its own ROMs.

set(HR16_DIR ${CMAKE_CURRENT_LIST_DIR})
set(HR16_ROMS ${LEMUS_PRIVATE_DIR}/roms)
include(${HR16_DIR}/tools/cmake/plugin.cmake)

lemus_machine(hr16 instrument)
lemus_plugin(hr16 NAME "al-drums-16" CODE A16d VERSION 0.1.7 STAGE beta STANDALONE MIDI_OUT SEQUENCER sync
  DESCRIPTION "Emulation of the Alesis HR-16. Not affiliated with Alesis.")
function(lemus_add_hr16 target)
  target_sources(${target} PRIVATE ${HR16_DIR}/hr16.cpp)
  hr16_add_plugin_code(${target})
endfunction()

# Runs the unit headless from a script: keys, pads, slider, MIDI, renders (tools/seq).
add_executable(hr16seq ${HR16_DIR}/tools/seq/main.cpp)
target_link_libraries(hr16seq PRIVATE lemus_hr16core)

# Headless test of the processor, both models (tools/plugintest; --panel renders the editor too).
juce_add_console_app(hr16plugintest PRODUCT_NAME "hr16plugintest")
target_sources(hr16plugintest PRIVATE ${HR16_DIR}/tools/plugintest/main.cpp ${LEMUS_ROOT_DIR}/host/Roms.cpp)
hr16_add_plugin_code(hr16plugintest)
target_include_directories(hr16plugintest PRIVATE ${HR16_PLUGIN_INCLUDES})
target_compile_definitions(hr16plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 HR16_ROMS="${HR16_ROMS}" LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(hr16plugintest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

# The output stage as the model builds it, for tools/spice/suite.py.
add_executable(hr16circuitrun ${HR16_DIR}/tools/circuitrun/main.cpp)
target_link_libraries(hr16circuitrun PRIVATE lemus_hr16core)

# The workloads: cost, golden renders, checks against them (tools/bench).
add_executable(hr16bench ${HR16_DIR}/tools/bench/main.cpp)
target_link_libraries(hr16bench PRIVATE lemus_hr16core)

# The controls' extremes, every rate (tools/corners).
add_executable(hr16corners ${HR16_DIR}/tools/corners/main.cpp)
target_link_libraries(hr16corners PRIVATE lemus_hr16core)
