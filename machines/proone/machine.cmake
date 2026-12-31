# Sequential Circuits Pro-One: the CPU board with our own firmware (no dump of the 8021's ROM exists)
# and the analog board (core/, no JUCE), the driver and editor (proone.cpp, plugin/), the tools.

set(PROONE_DIR ${CMAKE_CURRENT_LIST_DIR})
include(${PROONE_DIR}/tools/cmake/core.cmake)

juce_add_binary_data(lemus_proone_fonts HEADER_NAME ProOneFonts.h NAMESPACE ProOneFonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  ${PROONE_DIR}/fonts/Michroma-Regular.ttf
)
juce_add_binary_data(lemus_proone_panel HEADER_NAME ProOnePanel.h NAMESPACE ProOnePanel SOURCES ${PROONE_DIR}/docs/panel.json)

set(PROONE_PLUGIN_SOURCES
  ${PROONE_DIR}/plugin/PluginProcessor.cpp
  ${PROONE_DIR}/plugin/PluginEditor.cpp
  ${PROONE_DIR}/plugin/HardwareView.cpp
  ${PROONE_DIR}/plugin/Fonts.cpp
)
set(PROONE_PLUGIN_INCLUDES ${PROONE_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${PROONE_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${PROONE_PLUGIN_INCLUDES}")

lemus_machine(proone instrument)
lemus_plugin(proone NAME "se-mono-p1" CODE Sp1m VERSION 0.1.6 STAGE beta STANDALONE SEQUENCER sync
  DESCRIPTION "Emulation of the Sequential Circuits Pro-One. Not affiliated with Sequential.")
function(lemus_add_proone target)
  target_sources(${target} PRIVATE ${PROONE_DIR}/proone.cpp ${PROONE_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_proonecore lemus_proone_fonts lemus_proone_panel)
endfunction()

# Renders a scripted performance headless (tools/render).
add_executable(proonerender ${PROONE_DIR}/tools/render/main.cpp)
target_link_libraries(proonerender PRIVATE lemus_proonecore)

# The firmware against the manuals (docs/firmware.md).
add_executable(proonefwcheck ${PROONE_DIR}/tools/fwcheck/main.cpp)
target_link_libraries(proonefwcheck PRIVATE lemus_proonecore)

# The CEM3320 model alone: cutoff law, response, resonance onset.
add_executable(proonevcfcheck ${PROONE_DIR}/tools/vcfcheck/main.cpp)
target_link_libraries(proonevcfcheck PRIVATE lemus_proonecore)

# The workloads: cost, golden renders, checks against them.
add_executable(proonebench ${PROONE_DIR}/tools/bench/main.cpp)
target_link_libraries(proonebench PRIVATE lemus_proonecore)

# Headless test of the machine's processor (tools/plugintest; --panel opens the editor too).
juce_add_console_app(prooneplugintest PRODUCT_NAME "prooneplugintest")
target_sources(prooneplugintest PRIVATE ${PROONE_DIR}/tools/plugintest/main.cpp ${PROONE_PLUGIN_SOURCES})
target_include_directories(prooneplugintest PRIVATE ${PROONE_PLUGIN_INCLUDES})
target_compile_definitions(prooneplugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(prooneplugintest PRIVATE lemus_proonecore lemus_proone_fonts lemus_proone_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

# The controls' extremes: unconverged solves, noise where nothing makes it (tools/corners).
juce_add_console_app(proonecorners PRODUCT_NAME "proonecorners")
target_sources(proonecorners PRIVATE ${PROONE_DIR}/tools/corners/main.cpp ${PROONE_PLUGIN_SOURCES})
target_include_directories(proonecorners PRIVATE ${PROONE_PLUGIN_INCLUDES})
target_compile_definitions(proonecorners PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(proonecorners PRIVATE lemus_proonecore lemus_proone_fonts lemus_proone_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

# The model's blocks alone, held against ngspice by tools/spice/suite.py.
add_executable(proonecircuitrun ${PROONE_DIR}/tools/circuitrun/main.cpp)
target_link_libraries(proonecircuitrun PRIVATE lemus_proonecore)
