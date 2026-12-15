# Alesis QuadraVerb 2: firmware 2.01 on an 80C31 (MAME's mcs51 core) with the DSP1 effects processor
# as decoded from it and the converters' and analog stages' models (core/, no JUCE), the driver and
# editor (qv2.cpp, plugin/), and the development tools.

set(QV2_DIR ${CMAKE_CURRENT_LIST_DIR})
set(QV2_ROM ${LEMUS_PRIVATE_DIR}/roms/qv2/qv2_v201e.bin)
set(QV2_LCD_ROM ${LEMUS_PRIVATE_DIR}/roms/qv2/hd44780_a00.bin)
include(${QV2_DIR}/tools/cmake/core.cmake)

juce_add_binary_data(lemus_qv2_fonts HEADER_NAME QV2Fonts.h NAMESPACE QV2Fonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
)

juce_add_binary_data(lemus_qv2_panel HEADER_NAME QV2Panel.h NAMESPACE QV2Panel SOURCES ${QV2_DIR}/docs/panel.json)

set(QV2_PLUGIN_SOURCES
  ${QV2_DIR}/plugin/PluginProcessor.cpp
  ${QV2_DIR}/plugin/PluginEditor.cpp
  ${QV2_DIR}/plugin/HardwareView.cpp
  ${QV2_DIR}/plugin/Fonts.cpp
)
set(QV2_PLUGIN_INCLUDES ${QV2_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${QV2_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${QV2_PLUGIN_INCLUDES}")

lemus_machine(qv2 fx)
lemus_plugin(qv2 NAME "al-fx-quad2" CODE Aqub VERSION 0.1.1 STAGE beta MIDI_OUT
  DESCRIPTION "Emulation of the Alesis QuadraVerb 2. Not affiliated with Alesis.")
function(lemus_add_qv2 target)
  target_sources(${target} PRIVATE ${QV2_DIR}/qv2.cpp ${QV2_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_qv2core lemus_qv2_fonts lemus_qv2_panel)
endfunction()

# The board headless: boot, the LCD, keys and the wheel, DSP1's programs, a render at 48 kHz.
add_executable(qv2run ${QV2_DIR}/tools/qv2run/main.cpp)
target_link_libraries(qv2run PRIVATE lemus_qv2core)

# Headless test of the machine's processor. Needs the ROMs from the private folder.
juce_add_console_app(qv2plugintest PRODUCT_NAME "qv2plugintest")
target_sources(qv2plugintest PRIVATE ${QV2_DIR}/tools/plugintest/main.cpp ${QV2_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(qv2plugintest PRIVATE ${QV2_PLUGIN_INCLUDES})
target_compile_definitions(qv2plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 QV2_ROM="${QV2_ROM}" QV2_LCD_ROM="${QV2_LCD_ROM}")
target_link_libraries(qv2plugintest PRIVATE lemus_qv2core lemus_qv2_fonts lemus_qv2_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)

# The workloads every round measures: cost, golden renders, checks against them.
add_executable(qv2bench ${QV2_DIR}/tools/bench/main.cpp)
target_link_libraries(qv2bench PRIVATE lemus_qv2core)
