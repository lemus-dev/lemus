# E-mu Proteus/1 XR: the v2.30 firmware on a 68000 (Moira, core/moira/, MIT), the MFP, the LCD,
# LSI #1 as MAME's model of it (core/lsi.cpp), the DACs and output filters (core/dacout.cpp), and
# the development tools.

set(PROTEUS_DIR ${CMAKE_CURRENT_LIST_DIR})

if(NOT TARGET lemus_proteuscore)
  set(_p ${PROTEUS_DIR}/core)
  set(_m ${_p}/moira)
  # Moira is C++20 and keeps to its own library: core/cpu.h is the only way in (no Moira header
  # reaches the plugin), and MOIRA_NAMESPACE keeps its names apart from any other copy.
  add_library(lemus_proteus_moira STATIC
    ${_m}/Moira.cpp ${_m}/MoiraCore68000.cpp ${_m}/MoiraCore68010.cpp ${_m}/MoiraCore68020.cpp ${_m}/MoiraDebugger.cpp
    ${_m}/Cache/Cache.cpp
    ${_m}/FPU/FPU.cpp ${_m}/FPU/FpuEnv.cpp ${_m}/FPU/FpuEnvMath.cpp ${_m}/FPU/FpuFormats.cpp ${_m}/FPU/MFloat80.cpp
    ${_m}/MMU/MMU030.cpp ${_m}/MMU/MMU040.cpp
    ${_p}/cpu.cpp)
  set_target_properties(lemus_proteus_moira PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)
  target_compile_definitions(lemus_proteus_moira PRIVATE MOIRA_NAMESPACE=proteus_moira)
  target_include_directories(lemus_proteus_moira PRIVATE ${_m} ${_m}/Cache ${_m}/FPU ${_m}/MMU)
  if(MSVC)
    target_compile_options(lemus_proteus_moira PRIVATE /O2 /wd4100 /wd4201 /wd4324 /wd4458 /wd4127 /wd4702)
    # clang-cl has unsigned __int128 but Windows's runtime lacks its division (__udivti3): Moira's
    # portable 128-bit type instead (only its FPU uses it, which the 68000 never reaches)
    target_compile_definitions(lemus_proteus_moira PRIVATE MOIRA_SOFT_U128)
  else()
    target_compile_options(lemus_proteus_moira PRIVATE -O3 -Wno-unused-parameter -Wno-unused-but-set-parameter
      -Wno-unused-but-set-variable -Wno-missing-field-initializers -Wno-unknown-warning-option)
  endif()

  add_library(lemus_proteuscore STATIC ${_p}/mfp.cpp ${_p}/lsi.cpp ${_p}/hd44780.cpp ${_p}/dacout.cpp ${_p}/board.cpp ${_p}/machine.cpp)
  get_filename_component(_p_machines ${PROTEUS_DIR}/.. ABSOLUTE)
  target_include_directories(lemus_proteuscore PUBLIC ${_p_machines})
  target_compile_features(lemus_proteuscore PUBLIC cxx_std_17)
  set_target_properties(lemus_proteuscore PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_link_libraries(lemus_proteuscore PUBLIC lemus_proteus_moira)
  if(MSVC)
    target_compile_options(lemus_proteuscore PRIVATE /O2 /W3)
  else()
    target_compile_options(lemus_proteuscore PRIVATE -O3 -Wall -Wextra)
  endif()
endif()

juce_add_binary_data(lemus_proteus_fonts HEADER_NAME ProteusFonts.h NAMESPACE BinaryData SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  ${PROTEUS_DIR}/fonts/LiberationSans-Bold.ttf
)

# The panel as docs/panel.json measures it, built in.
juce_add_binary_data(lemus_proteus_panel HEADER_NAME ProteusPanel.h NAMESPACE ProteusPanel SOURCES ${PROTEUS_DIR}/docs/panel.json)

set(PROTEUS_PLUGIN_SOURCES
  ${PROTEUS_DIR}/plugin/PluginProcessor.cpp
  ${PROTEUS_DIR}/plugin/PluginEditor.cpp
  ${PROTEUS_DIR}/plugin/HardwareView.cpp
  ${PROTEUS_DIR}/plugin/Fonts.cpp
)
set(PROTEUS_PLUGIN_INCLUDES ${PROTEUS_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${PROTEUS_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${PROTEUS_PLUGIN_INCLUDES}")

lemus_machine(proteus instrument)
lemus_plugin(proteus NAME "em-digital-p1" CODE Ep1d VERSION 0.1.6 STAGE beta STANDALONE MIDI_OUT SEQUENCER none
  DESCRIPTION "Emulation of the E-mu Proteus/1 XR 16-bit multi-timbral sound module (1989). Not affiliated with E-mu Systems.")
function(lemus_add_proteus target)
  target_sources(${target} PRIVATE ${PROTEUS_DIR}/proteus.cpp ${PROTEUS_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_proteuscore lemus_proteus_fonts lemus_proteus_panel)
endfunction()

# The board headless: boot, panel, MIDI, what the firmware touches, the LCD, a WAV (tools/run).
add_executable(proteusrun ${PROTEUS_DIR}/tools/run/main.cpp)
target_link_libraries(proteusrun PRIVATE lemus_proteuscore)

# The check set (docs/improvements.md): workloads, cost and golden renders.
add_executable(proteusbench ${PROTEUS_DIR}/tools/bench/main.cpp)
target_link_libraries(proteusbench PRIVATE lemus_proteuscore)
target_compile_definitions(proteusbench PRIVATE LEMUS_PRIVATE_DIR="${LEMUS_PRIVATE_DIR}")

# The processor headless: boot, MIDI, sessions, sleep, power, the jacks, the panel (--snapshot).
juce_add_console_app(proteusplugintest PRODUCT_NAME "proteusplugintest")
target_sources(proteusplugintest PRIVATE ${PROTEUS_DIR}/tools/plugintest/main.cpp ${PROTEUS_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(proteusplugintest PRIVATE ${PROTEUS_PLUGIN_INCLUDES})
target_compile_definitions(proteusplugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 LEMUS_PRIVATE_DIR="${LEMUS_PRIVATE_DIR}")
target_link_libraries(proteusplugintest PRIVATE lemus_proteuscore lemus_proteus_fonts lemus_proteus_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
