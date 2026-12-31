# Kawai R-100: the M50734 running the unit's own firmware, the M60009 PCM chips and the audio path
# after them (core/, no JUCE), the driver and editor (r100.cpp, plugin/), the tools.

set(R100_DIR ${CMAKE_CURRENT_LIST_DIR})
set(R100_ROMS ${LEMUS_PRIVATE_DIR}/roms)
include(${R100_DIR}/tools/cmake/plugin.cmake)

lemus_machine(r100 instrument)
lemus_plugin(r100 NAME "ka-drums-100" CODE K100 VERSION 0.1.5 STAGE beta STANDALONE MIDI_OUT SEQUENCER sync
  DESCRIPTION "Emulation of the Kawai R-100. Not affiliated with Kawai.")
function(lemus_add_r100 target)
  target_sources(${target} PRIVATE ${R100_DIR}/r100.cpp)
  r100_add_plugin_code(${target})
endfunction()

# Runs the unit headless from a script: keys, pads, MIDI, renders (tools/seq).
add_executable(r100seq ${R100_DIR}/tools/seq/main.cpp)
target_link_libraries(r100seq PRIVATE lemus_r100core)

# The CPU core's self-check and a bare boot (tools/cputest).
add_executable(r100cputest ${R100_DIR}/tools/cputest/main.cpp ${R100_DIR}/core/m50734.cpp)
target_include_directories(r100cputest PRIVATE ${R100_DIR}/core)
target_compile_features(r100cputest PRIVATE cxx_std_17)

# Headless test of the processor (tools/plugintest; --panel renders the editor too).
juce_add_console_app(r100plugintest PRODUCT_NAME "r100plugintest")
target_sources(r100plugintest PRIVATE ${R100_DIR}/tools/plugintest/main.cpp ${LEMUS_ROOT_DIR}/host/Roms.cpp)
r100_add_plugin_code(r100plugintest)
target_include_directories(r100plugintest PRIVATE ${R100_PLUGIN_INCLUDES})
target_compile_definitions(r100plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 R100_ROMS="${R100_ROMS}" LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(r100plugintest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

# The workloads: cost, golden renders, checks against them (tools/bench).
add_executable(r100bench ${R100_DIR}/tools/bench/main.cpp)
target_link_libraries(r100bench PRIVATE lemus_r100core)

# The controls' extremes, every rate (tools/corners).
add_executable(r100corners ${R100_DIR}/tools/corners/main.cpp)
target_link_libraries(r100corners PRIVATE lemus_r100core)
# The analog model's sections, code steps and metronome bursts as JSON for the SPICE suite (tools/circuitrun).
add_executable(r100circuitrun ${R100_DIR}/tools/circuitrun/main.cpp)
target_link_libraries(r100circuitrun PRIVATE lemus_r100core)
