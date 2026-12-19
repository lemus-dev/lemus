# Eventide H3000-SE: OS 2.16 on the 68A09 (MAME's m6809 core) with the three TMS32010 PELs (MAME's
# tms32010 core), the delay memory, the converters and the analog stages' models (core/, no JUCE),
# the driver and editor (h3000.cpp, plugin/), and the development tools.

set(H3000_DIR ${CMAKE_CURRENT_LIST_DIR})
set(H3000_ROM_DIR ${LEMUS_PRIVATE_DIR}/roms/h3000)
include(${H3000_DIR}/tools/cmake/core.cmake)

juce_add_binary_data(lemus_h3000_fonts HEADER_NAME H3000Fonts.h NAMESPACE H3000Fonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  ${H3000_DIR}/fonts/Michroma-Regular.ttf
)

juce_add_binary_data(lemus_h3000_panel HEADER_NAME H3000Panel.h NAMESPACE H3000Panel SOURCES ${H3000_DIR}/docs/panel.json)

set(H3000_PLUGIN_SOURCES
  ${H3000_DIR}/plugin/PluginProcessor.cpp
  ${H3000_DIR}/plugin/PluginEditor.cpp
  ${H3000_DIR}/plugin/HardwareView.cpp
  ${H3000_DIR}/plugin/Fonts.cpp
)
set(H3000_PLUGIN_INCLUDES ${H3000_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${H3000_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${H3000_PLUGIN_INCLUDES}")

lemus_machine(h3000 fx)
lemus_plugin(h3000 NAME "ev-fx-3000" CODE E300 VERSION 0.1.0 STAGE beta MIDI_OUT
  DESCRIPTION "Emulation of the Eventide H3000. Not affiliated with Eventide.")
function(lemus_add_h3000 target)
  target_sources(${target} PRIVATE ${H3000_DIR}/h3000.cpp ${H3000_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_h3000core lemus_h3000_fonts lemus_h3000_panel)
endfunction()

# The board headless: boot, the LCD, keys and the knob, the PELs' I/O (bring-up).
add_executable(h3000boot ${H3000_DIR}/tools/h3000boot.cpp)
target_link_libraries(h3000boot PRIVATE lemus_h3000core)

# The whole unit headless: the factory reinitialization, a sine or a WAV through a program.
add_executable(h3000render ${H3000_DIR}/tools/h3000render.cpp)
target_link_libraries(h3000render PRIVATE lemus_h3000core)

# Headless test of the machine's processor. Needs the ROMs from the private folder.
juce_add_console_app(h3000plugintest PRODUCT_NAME "h3000plugintest")
target_sources(h3000plugintest PRIVATE ${H3000_DIR}/tools/plugintest/main.cpp ${H3000_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(h3000plugintest PRIVATE ${H3000_PLUGIN_INCLUDES})
target_compile_definitions(h3000plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 H3000_ROM_DIR="${H3000_ROM_DIR}")
target_link_libraries(h3000plugintest PRIVATE lemus_h3000core lemus_h3000_fonts lemus_h3000_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)

# The workloads every round measures: cost, golden renders, checks against them.
add_executable(h3000bench ${H3000_DIR}/tools/bench/main.cpp)
target_link_libraries(h3000bench PRIVATE lemus_h3000core)
target_compile_definitions(h3000bench PRIVATE H3000_ROM_DIR="${H3000_ROM_DIR}")
