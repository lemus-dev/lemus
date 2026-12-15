# Lexicon Vortex: firmware v1.1 on an ADSP-2105 (MAME's ADSP-21xx instruction set, ported), the board,
# the CS4216's converters and the analog stages (core/, no JUCE), the driver and editor (vortex.cpp,
# plugin/), and the development tools.

set(VORTEX_DIR ${CMAKE_CURRENT_LIST_DIR})
set(VORTEX_ROM ${LEMUS_PRIVATE_DIR}/roms/vortex/vortex_u5_v1.1.bin)
include(${VORTEX_DIR}/tools/cmake/core.cmake)

juce_add_binary_data(lemus_vortex_fonts HEADER_NAME VortexFonts.h NAMESPACE VortexFonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
)

juce_add_binary_data(lemus_vortex_panel HEADER_NAME VortexPanel.h NAMESPACE VortexPanel SOURCES ${VORTEX_DIR}/docs/panel.json)

set(VORTEX_PLUGIN_SOURCES
  ${VORTEX_DIR}/plugin/PluginProcessor.cpp
  ${VORTEX_DIR}/plugin/PluginEditor.cpp
  ${VORTEX_DIR}/plugin/HardwareView.cpp
  ${VORTEX_DIR}/plugin/Fonts.cpp
)
set(VORTEX_PLUGIN_INCLUDES ${VORTEX_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${VORTEX_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${VORTEX_PLUGIN_INCLUDES}")

lemus_machine(vortex fx)
lemus_plugin(vortex NAME "lx-fx-v" CODE Lvfx VERSION 0.1.1 STAGE beta
  DESCRIPTION "Emulation of the Lexicon Vortex. Not affiliated with Lexicon.")
function(lemus_add_vortex target)
  target_sources(${target} PRIVATE ${VORTEX_DIR}/vortex.cpp ${VORTEX_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_vortexcore lemus_vortex_fonts lemus_vortex_panel)
endfunction()

# The board headless: boot, the panel, knobs and buttons.
add_executable(vortexrun ${VORTEX_DIR}/tools/vortexrun/vortexrun.cpp)
target_link_libraries(vortexrun PRIVATE lemus_vortexcore)

# The ADSP-21xx disassembler over the EPROM's pages and the live program memory.
add_executable(vortexdasm ${VORTEX_DIR}/tools/dasm/vortexdasm.cpp)
target_link_libraries(vortexdasm PRIVATE lemus_vortexcore)

# The analog stages' responses as the model runs them, for tools/spice/ac.py.
add_executable(vortexanalog ${VORTEX_DIR}/tools/analog/main.cpp)
target_link_libraries(vortexanalog PRIVATE lemus_vortexcore)

# The service manual's audio tests (tools/service/check.py runs it): vortexservice ROM
add_executable(vortexservice ${VORTEX_DIR}/tools/service/vortexservice.cpp)
target_link_libraries(vortexservice PRIVATE lemus_vortexcore)

# The firmware checked against the owner's and service manuals: vortexfirmware ROM
add_executable(vortexfirmware ${VORTEX_DIR}/tools/checks/firmware.cpp)
target_link_libraries(vortexfirmware PRIVATE lemus_vortexcore)

# The controls' extremes: bounds, silence, runaway (tools/corners): vortexcorners ROM [--quick]
add_executable(vortexcorners ${VORTEX_DIR}/tools/corners/main.cpp)
target_link_libraries(vortexcorners PRIVATE lemus_vortexcore)

# A render through the unit at the host's rate (WAV in, WAV out).
add_executable(vortexrender ${VORTEX_DIR}/tools/render/vortexrender.cpp)
target_link_libraries(vortexrender PRIVATE lemus_vortexcore)

# Headless test of the machine's processor. Needs the ROM from the private folder.
juce_add_console_app(vortexplugintest PRODUCT_NAME "vortexplugintest")
target_sources(vortexplugintest PRIVATE ${VORTEX_DIR}/tools/plugintest/main.cpp ${VORTEX_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(vortexplugintest PRIVATE ${VORTEX_PLUGIN_INCLUDES})
target_compile_definitions(vortexplugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 VORTEX_ROM="${VORTEX_ROM}")
target_link_libraries(vortexplugintest PRIVATE lemus_vortexcore lemus_vortex_fonts lemus_vortex_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)

# The workloads every round measures: cost, golden renders, checks against them.
add_executable(vortexbench ${VORTEX_DIR}/tools/bench/main.cpp)
target_link_libraries(vortexbench PRIVATE lemus_vortexcore)
