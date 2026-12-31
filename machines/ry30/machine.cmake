# Yamaha RY30: the HD6303Y running the unit's own firmware (core/hd6303y.*), the board, the tone
# generator and the audio path after it (core/, no JUCE), the driver and editor (ry30.cpp, plugin/),
# the tools.

set(RY30_DIR ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(RY30_ROMS ${LEMUS_PRIVATE_DIR}/roms ABSOLUTE)

if(NOT TARGET lemus_ry30core)
  set(_ry ${RY30_DIR}/core)
  add_library(lemus_ry30core STATIC ${_ry}/hd6303y.cpp ${_ry}/board.cpp ${_ry}/tg.cpp ${_ry}/analog.cpp ${_ry}/machine.cpp)
  get_filename_component(_ry_machines ${RY30_DIR}/.. ABSOLUTE)
  target_include_directories(lemus_ry30core PUBLIC ${_ry_machines} ${_ry})
  target_compile_features(lemus_ry30core PUBLIC cxx_std_17)
  set_target_properties(lemus_ry30core PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(lemus_ry30core PRIVATE /O2 /W3)
  else()
    target_compile_options(lemus_ry30core PRIVATE -O3 -Wall -Wextra)
  endif()
  target_compile_definitions(lemus_ry30core PUBLIC LEMUS_RY30_PRIVATE_ROMS="${RY30_ROMS}")
endif()

# The core's tools (seq, bench, corners, probe): tools/cmake/tools.cmake.
include(${RY30_DIR}/tools/cmake/tools.cmake)

# The plugin: the processor, the editor and its panel (plugin/), with its fonts and docs/panel.json
# built in.
if(NOT TARGET lemus_ry30_fonts)
  juce_add_binary_data(lemus_ry30_fonts HEADER_NAME RY30Fonts.h NAMESPACE RY30Fonts SOURCES
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  )
  juce_add_binary_data(lemus_ry30_panel HEADER_NAME RY30Panel.h NAMESPACE RY30Panel SOURCES ${RY30_DIR}/docs/panel.json)
  set(RY30_PLUGIN_SOURCES
    ${RY30_DIR}/plugin/PluginProcessor.cpp
    ${RY30_DIR}/plugin/PluginEditor.cpp
    ${RY30_DIR}/plugin/HardwareView.cpp
    ${RY30_DIR}/plugin/Fonts.cpp
    CACHE INTERNAL "")
  set(RY30_PLUGIN_INCLUDES ${RY30_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR} CACHE INTERNAL "")
  set_source_files_properties(${RY30_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${RY30_PLUGIN_INCLUDES}")
endif()

lemus_machine(ry30 instrument)
lemus_plugin(ry30 NAME "ya-drums-30" CODE Y30d VERSION 0.1.4 STAGE beta STANDALONE MIDI_OUT SEQUENCER sync
  DESCRIPTION "Emulation of the Yamaha RY30. Not affiliated with Yamaha.")
function(lemus_add_ry30 target)
  get_property(_done TARGET ${target} PROPERTY RY30_PLUGIN_CODE)
  if(NOT _done)
    target_sources(${target} PRIVATE ${RY30_DIR}/ry30.cpp ${RY30_PLUGIN_SOURCES})
    target_link_libraries(${target} PRIVATE lemus_ry30core lemus_ry30_fonts lemus_ry30_panel)
    set_property(TARGET ${target} PROPERTY RY30_PLUGIN_CODE ON)
  endif()
endfunction()

# Headless test of the processor (tools/plugintest; --panel renders the editor too).
juce_add_console_app(ry30plugintest PRODUCT_NAME "ry30plugintest")
target_sources(ry30plugintest PRIVATE ${RY30_DIR}/tools/plugintest/main.cpp ${LEMUS_ROOT_DIR}/host/Roms.cpp ${RY30_PLUGIN_SOURCES})
target_include_directories(ry30plugintest PRIVATE ${RY30_PLUGIN_INCLUDES})
target_compile_definitions(ry30plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 RY30_ROMS="${RY30_ROMS}" LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(ry30plugintest PRIVATE lemus_ry30core lemus_ry30_fonts lemus_ry30_panel juce::juce_audio_utils juce::juce_audio_processors
  juce::juce_recommended_config_flags)
