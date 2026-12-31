# Korg M1: the Rev 19 OS on the V50 (MAME's NEC core, core/nec/), the board, the custom chips as
# they are decoded (the MDE effect DSP first: docs/mde.md), and the development tools.

set(KORGM1_DIR ${CMAKE_CURRENT_LIST_DIR})

if(NOT TARGET lemus_korgm1core)
  set(_k ${KORGM1_DIR}/core)
  add_library(lemus_korgm1core STATIC ${_k}/nec/nec.cpp ${_k}/v50.cpp ${_k}/tg.cpp ${_k}/vdf.cpp ${_k}/mde.cpp ${_k}/board.cpp
    ${_k}/machine.cpp ${_k}/preload.cpp)
  get_filename_component(_k_machines ${KORGM1_DIR}/.. ABSOLUTE)
  target_include_directories(lemus_korgm1core PUBLIC ${_k_machines})
  target_compile_features(lemus_korgm1core PUBLIC cxx_std_17)
  set_target_properties(lemus_korgm1core PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(lemus_korgm1core PRIVATE /O2 /W3)
  else()
    target_compile_options(lemus_korgm1core PRIVATE -O3 -Wall -Wextra)
    # MAME's instruction code, kept as MAME has it
    set_source_files_properties(${_k}/nec/nec.cpp PROPERTIES COMPILE_OPTIONS "-Wno-sign-compare;-Wno-unused-parameter")
  endif()
endif()

juce_add_binary_data(lemus_korgm1_fonts HEADER_NAME KorgM1Fonts.h NAMESPACE BinaryData SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  ${KORGM1_DIR}/fonts/LiberationSans-Bold.ttf
)
# The panel as docs/panel.json measures it (tools/panel/measure.py), built in.
juce_add_binary_data(lemus_korgm1_panel HEADER_NAME KorgM1Panel.h NAMESPACE KorgM1Panel SOURCES ${KORGM1_DIR}/docs/panel.json)

set(KORGM1_PLUGIN_SOURCES
  ${KORGM1_DIR}/plugin/PluginProcessor.cpp
  ${KORGM1_DIR}/plugin/PluginEditor.cpp
  ${KORGM1_DIR}/plugin/HardwareView.cpp
  ${KORGM1_DIR}/plugin/Fonts.cpp
)
set(KORGM1_PLUGIN_INCLUDES ${KORGM1_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${KORGM1_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${KORGM1_PLUGIN_INCLUDES}")

lemus_machine(korgm1 instrument)
lemus_plugin(korgm1 NAME "ko-digital-1" CODE K1di VERSION 0.1.7 STAGE beta STANDALONE MIDI_OUT SEQUENCER sync
  DESCRIPTION "Emulation of the Korg M1 music workstation (1988). Not affiliated with Korg.")
function(lemus_add_korgm1 target)
  target_sources(${target} PRIVATE ${KORGM1_DIR}/korgm1.cpp ${KORGM1_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_korgm1core lemus_korgm1_fonts lemus_korgm1_panel)
endfunction()

# The board headless: boot, the LCD as it changes, the custom chips' I/O (tools/m1run).
add_executable(korgm1run ${KORGM1_DIR}/tools/m1run/main.cpp)
target_link_libraries(korgm1run PRIVATE lemus_korgm1core)

# The check set (docs/improvements.md): workloads, cost and golden renders.
add_executable(korgm1bench ${KORGM1_DIR}/tools/bench/main.cpp)
target_link_libraries(korgm1bench PRIVATE lemus_korgm1core)
target_include_directories(korgm1bench PRIVATE ${LEMUS_MACHINES_DIR})
add_executable(korgm1mdegain ${KORGM1_DIR}/tools/mdegain/main.cpp)
target_link_libraries(korgm1mdegain PRIVATE lemus_korgm1core)
target_include_directories(korgm1mdegain PRIVATE ${LEMUS_MACHINES_DIR})

# The processor headless: boot, MIDI, sessions, sleep, stress, the panel (--snapshot).
juce_add_console_app(korgm1plugintest PRODUCT_NAME "korgm1plugintest")
target_sources(korgm1plugintest PRIVATE ${KORGM1_DIR}/tools/plugintest/main.cpp ${KORGM1_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(korgm1plugintest PRIVATE ${KORGM1_PLUGIN_INCLUDES})
target_compile_definitions(korgm1plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 LEMUS_PRIVATE_DIR="${LEMUS_PRIVATE_DIR}" LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
target_link_libraries(korgm1plugintest PRIVATE lemus_korgm1core lemus_korgm1_fonts lemus_korgm1_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
add_executable(korgm1corners ${KORGM1_DIR}/tools/corners/main.cpp)
target_link_libraries(korgm1corners PRIVATE lemus_korgm1core)
target_include_directories(korgm1corners PRIVATE ${LEMUS_MACHINES_DIR})
