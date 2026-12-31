# E-mu SP-12 Turbo: the original OS 2.6 on a Z-80A (MAME's z80 core), the CTC, SIO, LCD, ADC and key
# matrix, the playback microcontroller and sound memory with the user's factory sound ROMs, the
# analog path from the DAC to MIX OUT (core/, no JUCE), the driver and editor (sp12.cpp, plugin/),
# and the development tools.

set(SP12_DIR ${CMAKE_CURRENT_LIST_DIR})
set(SP12_ROM_DIR ${LEMUS_PRIVATE_DIR}/roms/sp12)
include(${SP12_DIR}/tools/cmake/core.cmake)

juce_add_binary_data(lemus_sp12_fonts HEADER_NAME SP12Fonts.h NAMESPACE SP12Fonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  ${SP12_DIR}/fonts/NimbusSans-Regular.ttf
  ${SP12_DIR}/fonts/NimbusSans-Bold.ttf
  ${SP12_DIR}/fonts/P052-Roman.ttf
)
juce_add_binary_data(lemus_sp12_panel HEADER_NAME SP12Panel.h NAMESPACE SP12Panel SOURCES ${SP12_DIR}/docs/panel.json)

set(SP12_PLUGIN_SOURCES
  ${SP12_DIR}/plugin/PluginProcessor.cpp
  ${SP12_DIR}/plugin/PluginEditor.cpp
  ${SP12_DIR}/plugin/HardwareView.cpp
  ${SP12_DIR}/plugin/Fonts.cpp
)
set(SP12_PLUGIN_INCLUDES ${SP12_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${SP12_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${SP12_PLUGIN_INCLUDES}")

lemus_machine(sp12 instrument)
lemus_plugin(sp12 NAME "em-drums-12" CODE E12d VERSION 0.1.5 STAGE beta STANDALONE MIDI_OUT SEQUENCER sync
  DESCRIPTION "Emulation of the E-mu SP-12 Turbo. Not affiliated with E-mu Systems.")
function(lemus_add_sp12 target)
  target_sources(${target} PRIVATE ${SP12_DIR}/sp12.cpp ${SP12_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_sp12core lemus_sp12_fonts lemus_sp12_panel)
endfunction()

# The Z-80 against the instruction exercisers (zexdoc, zexall: CP/M programs, run as test data).
add_executable(sp12z80test ${SP12_DIR}/tools/z80test/main.cpp)
target_link_libraries(sp12z80test PRIVATE lemus_sp12core)

# The board headless: boot, the LCD and LEDs as they change, keys, sliders, MIDI, port logs.
add_executable(sp12run ${SP12_DIR}/tools/sp12run/main.cpp)
target_link_libraries(sp12run PRIVATE lemus_sp12core)
target_compile_definitions(sp12run PRIVATE SP12_ROM_DIR="${SP12_ROM_DIR}")

# The unit to WAV on a script of pad hits, keys and MIDI.
add_executable(sp12render ${SP12_DIR}/tools/render/main.cpp)
target_link_libraries(sp12render PRIVATE lemus_sp12core)
target_compile_definitions(sp12render PRIVATE SP12_ROM_DIR="${SP12_ROM_DIR}")

# E-mu's debug EPROM on the emulated unit, its tests driven as the service manual says
# (tools/service/check.py).
add_executable(sp12service ${SP12_DIR}/tools/service/main.cpp)
target_link_libraries(sp12service PRIVATE lemus_sp12core)
target_compile_definitions(sp12service PRIVATE SP12_ROM_DIR="${SP12_ROM_DIR}")

# The fixed output filters as discretised, for tools/spice/suite.py (against ngspice).
add_executable(sp12circuitrun ${SP12_DIR}/tools/circuitrun/main.cpp)
target_link_libraries(sp12circuitrun PRIVATE lemus_sp12core)

# The workloads' cost and golden renders (tools/bench).
add_executable(sp12bench ${SP12_DIR}/tools/bench/main.cpp)
target_link_libraries(sp12bench PRIVATE lemus_sp12core)
target_compile_definitions(sp12bench PRIVATE SP12_ROM_DIR="${SP12_ROM_DIR}")

# The extremes: the dynamic filters' unconverged solves, output bounds (tools/corners).
add_executable(sp12corners ${SP12_DIR}/tools/corners/main.cpp)
target_link_libraries(sp12corners PRIVATE lemus_sp12core)
target_compile_definitions(sp12corners PRIVATE SP12_ROM_DIR="${SP12_ROM_DIR}")

# Headless test of the machine's processor (tools/plugintest); --panel renders the editor.
juce_add_console_app(sp12plugintest PRODUCT_NAME "sp12plugintest")
target_sources(sp12plugintest PRIVATE ${SP12_DIR}/tools/plugintest/main.cpp ${SP12_PLUGIN_SOURCES})
target_include_directories(sp12plugintest PRIVATE ${SP12_PLUGIN_INCLUDES})
target_compile_definitions(sp12plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 SP12_ROM_DIR="${SP12_ROM_DIR}" LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(sp12plugintest PRIVATE lemus_sp12core lemus_sp12_fonts lemus_sp12_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)
