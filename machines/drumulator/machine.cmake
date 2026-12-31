# E-mu Drumulator: the Z-80 board running the unit's own OS, the sound generator (register file
# controller, sound ROMs, companding DAC, level DAC) and the analog board (core/, no JUCE), the
# driver and editor (drumulator.cpp, plugin/), the tools.

set(DRUMULATOR_DIR ${CMAKE_CURRENT_LIST_DIR})
include(${DRUMULATOR_DIR}/tools/cmake/core.cmake)

juce_add_binary_data(lemus_drumulator_fonts HEADER_NAME DrumulatorFonts.h NAMESPACE DrumulatorFonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  ${DRUMULATOR_DIR}/fonts/LiberationSans-Bold.ttf
)
juce_add_binary_data(lemus_drumulator_panel HEADER_NAME DrumulatorPanel.h NAMESPACE DrumulatorPanel SOURCES ${DRUMULATOR_DIR}/docs/panel.json ${DRUMULATOR_DIR}/docs/board.json)

set(DRUMULATOR_PLUGIN_SOURCES
  ${DRUMULATOR_DIR}/plugin/PluginProcessor.cpp
  ${DRUMULATOR_DIR}/plugin/PluginEditor.cpp
  ${DRUMULATOR_DIR}/plugin/HardwareView.cpp
  ${DRUMULATOR_DIR}/plugin/HardwareService.cpp
  ${DRUMULATOR_DIR}/plugin/Fonts.cpp
)
set(DRUMULATOR_PLUGIN_INCLUDES ${DRUMULATOR_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${DRUMULATOR_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${DRUMULATOR_PLUGIN_INCLUDES}")

lemus_machine(drumulator instrument)
lemus_plugin(drumulator NAME "em-drums-d" CODE Eddr VERSION 0.1.8 STAGE beta STANDALONE SEQUENCER sync
  DESCRIPTION "Emulation of the E-mu Drumulator. Not affiliated with E-mu Systems.")
function(lemus_add_drumulator target)
  target_sources(${target} PRIVATE ${DRUMULATOR_DIR}/drumulator.cpp ${DRUMULATOR_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_drumulatorcore lemus_drumulator_fonts lemus_drumulator_panel)
endfunction()

# Runs the unit headless from a script: keys, slider, MIDI, renders (tools/seq).
add_executable(drumulatorseq ${DRUMULATOR_DIR}/tools/seq/main.cpp)
target_link_libraries(drumulatorseq PRIVATE lemus_drumulatorcore)

# The Z-80 and CTC against ZEXDOC/ZEXALL and their own checks (tools/z80test).
add_executable(drumulatorz80test ${DRUMULATOR_DIR}/tools/z80test/main.cpp)
target_link_libraries(drumulatorz80test PRIVATE lemus_drumulatorcore)

# Headless test of the machine's processor (tools/plugintest; --panel renders the editor too).
juce_add_console_app(drumulatorplugintest PRODUCT_NAME "drumulatorplugintest")
target_sources(drumulatorplugintest PRIVATE ${DRUMULATOR_DIR}/tools/plugintest/main.cpp ${DRUMULATOR_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(drumulatorplugintest PRIVATE ${DRUMULATOR_PLUGIN_INCLUDES})
target_compile_definitions(drumulatorplugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(drumulatorplugintest PRIVATE lemus_drumulatorcore lemus_drumulator_fonts lemus_drumulator_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

# The workloads: cost, golden renders, checks against them (tools/bench).
add_executable(drumulatorbench ${DRUMULATOR_DIR}/tools/bench/main.cpp)
target_link_libraries(drumulatorbench PRIVATE lemus_drumulatorcore)

# The analog board's linear networks for tools/spice/suite.py.
add_executable(drumulatorcircuitrun ${DRUMULATOR_DIR}/tools/circuitrun/main.cpp)
target_link_libraries(drumulatorcircuitrun PRIVATE lemus_drumulatorcore)

# The controls' extremes, every rate (tools/corners).
add_executable(drumulatorcorners ${DRUMULATOR_DIR}/tools/corners/main.cpp)
target_link_libraries(drumulatorcorners PRIVATE lemus_drumulatorcore)
