# Roland TR-606 Drumatix: the CPU board and firmware host, the voice board (every voice's circuit
# run from its netlist, core/netlists/), the driver and editor (tr606.cpp, plugin/), and the
# development tools.

set(TR606_DIR ${CMAKE_CURRENT_LIST_DIR})
set(TR606_ROM_PATH ${LEMUS_PRIVATE_DIR}/roms/tr606/d650c-128.ic4)

# The circuit solver alone, for circuitrun (one netlist through the solver, and its ngspice deck).
add_library(lemus_tr606circuit STATIC ${TR606_DIR}/core/circuit.cpp)
target_include_directories(lemus_tr606circuit PUBLIC ${LEMUS_MACHINES_DIR})
if(NOT MSVC)
  target_compile_options(lemus_tr606circuit PRIVATE -O3 -Wall -Wextra)
  set_source_files_properties(${TR606_DIR}/core/circuit.cpp PROPERTIES COMPILE_OPTIONS "-fno-builtin-memcpy;-fno-builtin-memmove")
endif()
add_executable(tr606circuitrun ${TR606_DIR}/tools/circuitrun/main.cpp)
target_link_libraries(tr606circuitrun PRIVATE lemus_tr606circuit)

# The CPU board alone (the firmware host), and the firmware test driver: script the panel, log
# the trigger pulses and their instrument data (tools/tr606seq).
add_library(lemus_tr606cpu STATIC ${TR606_DIR}/core/ucom43.cpp ${TR606_DIR}/core/machine.cpp
  ${TR606_DIR}/core/factory.cpp)
target_include_directories(lemus_tr606cpu PUBLIC ${LEMUS_MACHINES_DIR})
add_executable(tr606seq ${TR606_DIR}/tools/tr606seq/tr606seq.cpp)
target_link_libraries(tr606seq PRIVATE lemus_tr606cpu)

# The netlists, as string literals in generated/tr606/netlists.h.
file(GLOB TR606_NETLISTS CONFIGURE_DEPENDS ${TR606_DIR}/core/netlists/*.cir)
set(TR606_NETLIST_NAMES "")
foreach(f ${TR606_NETLISTS})
  get_filename_component(n ${f} NAME_WE)
  list(APPEND TR606_NETLIST_NAMES ${n})
endforeach()
set(TR606_GENERATED ${CMAKE_BINARY_DIR}/generated/tr606/netlists.h)
string(REPLACE ";" "," TR606_NAMES_ARG "${TR606_NETLIST_NAMES}")
add_custom_command(OUTPUT ${TR606_GENERATED}
  COMMAND ${CMAKE_COMMAND} -DDIR=${TR606_DIR}/core/netlists -DOUT=${TR606_GENERATED} "-DNAMES=${TR606_NAMES_ARG}"
          -P ${TR606_DIR}/tools/cmake/netlists.cmake
  DEPENDS ${TR606_NETLISTS} ${TR606_DIR}/tools/cmake/netlists.cmake
  COMMENT "TR-606 netlists")

# The voice board (every circuit from its netlist) with the solver and the CPU board.
add_library(lemus_tr606core STATIC
  ${TR606_DIR}/core/voiceboard.cpp
  ${TR606_DIR}/core/oversampler.cpp
  ${TR606_GENERATED}
)
target_include_directories(lemus_tr606core PUBLIC ${LEMUS_MACHINES_DIR} ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(lemus_tr606core PUBLIC lemus_tr606circuit lemus_tr606cpu)
if(MSVC)
  target_compile_options(lemus_tr606core PRIVATE /O2 /W3)
else()
  target_compile_options(lemus_tr606core PRIVATE -O3 -Wall -Wextra)
endif()
foreach(t lemus_tr606circuit lemus_tr606cpu lemus_tr606core)
  set_target_properties(${t} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endforeach()

# The voice board alone: hits to WAV, per-section solver statistics (tools/voicerun).
add_executable(tr606voicerun ${TR606_DIR}/tools/voicerun/main.cpp)
target_link_libraries(tr606voicerun PRIVATE lemus_tr606core)

juce_add_binary_data(lemus_tr606_fonts HEADER_NAME TR606Fonts.h NAMESPACE TR606Fonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
)
# The panel's measured layout, read by the editor as it is (docs/panel.json), and the boards for
# SERVICE (docs/boards.json).
juce_add_binary_data(lemus_tr606_panel HEADER_NAME TR606Panel.h NAMESPACE TR606Panel SOURCES ${TR606_DIR}/docs/panel.json
  ${TR606_DIR}/docs/boards.json)

set(TR606_PLUGIN_SOURCES
  ${TR606_DIR}/plugin/PluginProcessor.cpp
  ${TR606_DIR}/plugin/PluginEditor.cpp
  ${TR606_DIR}/plugin/HardwareView.cpp
  ${TR606_DIR}/plugin/HardwareService.cpp
  ${TR606_DIR}/plugin/Fonts.cpp
)
set(TR606_PLUGIN_INCLUDES ${TR606_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${TR606_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${TR606_PLUGIN_INCLUDES}")

lemus_machine(tr606 instrument)
lemus_plugin(tr606 NAME "ro-drums-606" CODE R606 VERSION 0.1.6 STAGE beta STANDALONE SEQUENCER sync
  DESCRIPTION "Emulation of the Roland TR-606 Drumatix. Not affiliated with Roland.")
function(lemus_add_tr606 target)
  target_sources(${target} PRIVATE ${TR606_DIR}/tr606.cpp ${TR606_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_tr606core lemus_tr606_fonts lemus_tr606_panel)
endfunction()

# Headless tools built on the plugin's processor: the plugin test, the CPU bench and golden renders,
# the controls' extremes.
foreach(tool plugintest bench corners)
  juce_add_console_app(tr606${tool} PRODUCT_NAME "tr606${tool}")
  target_sources(tr606${tool} PRIVATE ${TR606_DIR}/tools/${tool}/main.cpp ${TR606_PLUGIN_SOURCES})
  target_include_directories(tr606${tool} PRIVATE ${TR606_PLUGIN_INCLUDES})
  target_compile_definitions(tr606${tool} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 TR606_ROM_PATH="${TR606_ROM_PATH}"
    LEMUS_ROOT_DIR="${LEMUS_ROOT_DIR}")
  target_link_libraries(tr606${tool} PRIVATE lemus_tr606core lemus_tr606_fonts lemus_tr606_panel
    juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)
endforeach()
