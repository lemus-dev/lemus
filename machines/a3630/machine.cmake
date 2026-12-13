# Alesis 3630 compressor/limiter with gate (main PCB rev C, Service Manual 1.00 with ECOs 6.11-6.13):
# the circuit model (core/, no JUCE), the processor and editor (plugin/), the driver (a3630.cpp) and
# the development tools. No CPU, no ROM.

set(A3630_DIR ${CMAKE_CURRENT_LIST_DIR})

add_library(lemus_a3630core STATIC
  ${A3630_DIR}/core/oversampler.cpp
  ${A3630_DIR}/core/unit.cpp
)
target_include_directories(lemus_a3630core PUBLIC ${LEMUS_MACHINES_DIR})
target_compile_features(lemus_a3630core PUBLIC cxx_std_17)
if(MSVC)
  target_compile_options(lemus_a3630core PRIVATE /O2 /W3)
else()
  target_compile_options(lemus_a3630core PRIVATE -O3 -Wall -Wextra)
endif()
set_target_properties(lemus_a3630core PROPERTIES POSITION_INDEPENDENT_CODE ON)
set(A3630_TOOL_FLAGS $<IF:$<BOOL:${MSVC}>,/O2;/W3,-O3;-Wall;-Wextra>)

# The editor's fonts (fonts/README.md): the front's Michroma, the rear's Nimbus Sans Narrow Bold, the bar's
# IBM Plex Mono; the panel's
# measurements (docs/panel.json).
juce_add_binary_data(lemus_a3630_fonts HEADER_NAME A3630Fonts.h NAMESPACE A3630Fonts SOURCES
  ${A3630_DIR}/fonts/Michroma-Regular.ttf
  ${A3630_DIR}/fonts/NimbusSansNarrow-Bold.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
)
juce_add_binary_data(lemus_a3630_panel HEADER_NAME A3630Panel.h NAMESPACE A3630Panel SOURCES ${A3630_DIR}/docs/panel.json)

set(A3630_PLUGIN_SOURCES
  ${A3630_DIR}/plugin/PluginProcessor.cpp
  ${A3630_DIR}/plugin/PluginEditor.cpp
  ${A3630_DIR}/plugin/HardwareView.cpp
  ${A3630_DIR}/plugin/Scales.cpp
  ${A3630_DIR}/plugin/Fonts.cpp
)
set(A3630_PLUGIN_INCLUDES ${A3630_DIR}/plugin ${LEMUS_ROOT_DIR})
set_source_files_properties(${A3630_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${A3630_PLUGIN_INCLUDES}")

lemus_machine(a3630 fx)
lemus_plugin(a3630 NAME "al-comp-3630" CODE A363 VERSION 0.1.0 STAGE beta
  DESCRIPTION "Emulation of the Alesis 3630 compressor/limiter with gate (1991). Not affiliated with Alesis.")
function(lemus_add_a3630 target)
  target_sources(${target} PRIVATE ${A3630_DIR}/a3630.cpp ${A3630_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_a3630core lemus_a3630_fonts lemus_a3630_panel)
endfunction()

# The model from the command line: files, sines, the static curve, the response, noise, the gate.
add_executable(a3630render ${A3630_DIR}/tools/a3630render/main.cpp)
target_compile_options(a3630render PRIVATE ${A3630_TOOL_FLAGS})
target_link_libraries(a3630render PRIVATE lemus_a3630core)

# Workloads: CPU, golden renders and checks against them (tools/a3630bench).
add_executable(a3630bench ${A3630_DIR}/tools/a3630bench/main.cpp)
target_compile_options(a3630bench PRIVATE ${A3630_TOOL_FLAGS})
target_link_libraries(a3630bench PRIVATE lemus_a3630core)

# The controls' extremes: bounds, silence, POWER (tools/corners).
add_executable(a3630corners ${A3630_DIR}/tools/corners/main.cpp)
target_compile_options(a3630corners PRIVATE ${A3630_TOOL_FLAGS})
target_link_libraries(a3630corners PRIVATE lemus_a3630core)

# Headless test of the machine's processor and a PNG of the view (tools/plugintest).
juce_add_console_app(a3630plugintest PRODUCT_NAME "a3630plugintest")
target_sources(a3630plugintest PRIVATE ${A3630_DIR}/tools/plugintest/main.cpp ${A3630_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(a3630plugintest PRIVATE ${A3630_PLUGIN_INCLUDES})
target_compile_definitions(a3630plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Alesis 3630")
target_link_libraries(a3630plugintest PRIVATE lemus_a3630core lemus_a3630_fonts lemus_a3630_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

# The model's stages one at a time, for tools/spice/suite.py (against ngspice).
add_executable(a3630stages ${A3630_DIR}/tools/stages/main.cpp)
target_compile_options(a3630stages PRIVATE ${A3630_TOOL_FLAGS})
target_link_libraries(a3630stages PRIVATE lemus_a3630core)

# The service manual's QC procedure and the reference manual's specifications (tools/service/check.py).
add_executable(a3630service ${A3630_DIR}/tools/service/main.cpp)
target_compile_options(a3630service PRIVATE ${A3630_TOOL_FLAGS})
target_link_libraries(a3630service PRIVATE lemus_a3630core)
