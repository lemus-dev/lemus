# Roland TR-707: the HD6303X running the unit's own firmware (MAME's core, BSD-3), the board and
# the voicing board's address counter (core/board.*), the analog voices and the mixer (core/), the
# driver and editor (tr707.cpp, plugin/), the tools.

set(TR707_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(TR707_ROMS ${LEMUS_PRIVATE_DIR}/roms ABSOLUTE)

if(NOT TARGET lemus_tr707core)
  set(_t7 ${TR707_DIR}/core)
  add_library(lemus_tr707core STATIC ${_t7}/hd6303x.cpp ${_t7}/board.cpp ${_t7}/voices.cpp ${_t7}/machine.cpp)
  get_filename_component(_t7_machines ${TR707_DIR}/.. ABSOLUTE)
  target_include_directories(lemus_tr707core PUBLIC ${_t7_machines} ${_t7})
  target_compile_features(lemus_tr707core PUBLIC cxx_std_17)
  set_target_properties(lemus_tr707core PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(lemus_tr707core PRIVATE /O2 /W3)
  else()
    target_compile_options(lemus_tr707core PRIVATE -O3 -Wall -Wextra)
  endif()
  target_compile_definitions(lemus_tr707core PUBLIC LEMUS_TR707_PRIVATE_ROMS="${TR707_ROMS}")
endif()

# The core's tools (seq, hits, bench, ...): tools/cmake/tools.cmake.
include(${TR707_DIR}/tools/cmake/tools.cmake)

# The plugin: the processor, the editor and its panel (plugin/), with its fonts, docs/panel.json and
# docs/boards.json (SERVICE's voicing board) built in.
if(NOT TARGET lemus_tr707_fonts)
  juce_add_binary_data(lemus_tr707_fonts HEADER_NAME TR707Fonts.h NAMESPACE TR707Fonts SOURCES
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  )
  juce_add_binary_data(lemus_tr707_panel HEADER_NAME TR707Panel.h NAMESPACE TR707Panel SOURCES ${TR707_DIR}/docs/panel.json
    ${TR707_DIR}/docs/boards.json)
  set(TR707_PLUGIN_SOURCES
    ${TR707_DIR}/plugin/PluginProcessor.cpp
    ${TR707_DIR}/plugin/PluginEditor.cpp
    ${TR707_DIR}/plugin/HardwareView.cpp
    ${TR707_DIR}/plugin/HardwareService.cpp
    ${TR707_DIR}/plugin/Fonts.cpp
    CACHE INTERNAL "")
  set(TR707_PLUGIN_INCLUDES ${TR707_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR} CACHE INTERNAL "")
  set_source_files_properties(${TR707_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${TR707_PLUGIN_INCLUDES}")
endif()

lemus_machine(tr707 instrument)
lemus_plugin(tr707 NAME "ro-drums-707" CODE R707 VERSION 0.1.5 STAGE beta STANDALONE MIDI_OUT SEQUENCER sync
  DESCRIPTION "Emulation of the Roland TR-707. Not affiliated with Roland.")
function(lemus_add_tr707 target)
  get_property(_done TARGET ${target} PROPERTY TR707_PLUGIN_CODE)
  if(NOT _done)
    target_sources(${target} PRIVATE ${TR707_DIR}/tr707.cpp ${TR707_PLUGIN_SOURCES})
    target_link_libraries(${target} PRIVATE lemus_tr707core lemus_tr707_fonts lemus_tr707_panel)
    set_property(TARGET ${target} PROPERTY TR707_PLUGIN_CODE ON)
  endif()
endfunction()

# Headless test of the processor (tools/plugintest; --panel renders the editor too).
juce_add_console_app(tr707plugintest PRODUCT_NAME "tr707plugintest")
target_sources(tr707plugintest PRIVATE ${TR707_DIR}/tools/plugintest/main.cpp ${LEMUS_ROOT_DIR}/host/Roms.cpp ${TR707_PLUGIN_SOURCES})
target_include_directories(tr707plugintest PRIVATE ${TR707_PLUGIN_INCLUDES})
target_compile_definitions(tr707plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 TR707_ROMS="${TR707_ROMS}"
  LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(tr707plugintest PRIVATE lemus_tr707core lemus_tr707_fonts lemus_tr707_panel juce::juce_audio_utils juce::juce_audio_processors
  juce::juce_recommended_config_flags)
