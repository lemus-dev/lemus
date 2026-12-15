# BBE 362 Sonic Maximizer (schematic Rev A, 1993): the chip model (core/, no JUCE), the processor and
# editor (plugin/), the driver (bbe362.cpp) and the development tools. No CPU, no ROM.

set(BBE362_DIR ${CMAKE_CURRENT_LIST_DIR})

add_library(lemus_bbe362core STATIC
  ${BBE362_DIR}/core/oversampler.cpp
  ${BBE362_DIR}/core/xr1071.cpp
  ${BBE362_DIR}/core/unit.cpp
)
target_include_directories(lemus_bbe362core PUBLIC ${LEMUS_MACHINES_DIR})
target_compile_features(lemus_bbe362core PUBLIC cxx_std_17)
if(MSVC)
  target_compile_options(lemus_bbe362core PRIVATE /O2 /W3)
else()
  target_compile_options(lemus_bbe362core PRIVATE -O3 -Wall -Wextra)
endif()
set_target_properties(lemus_bbe362core PROPERTIES POSITION_INDEPENDENT_CODE ON)
set(BBE362_TOOL_FLAGS $<IF:$<BOOL:${MSVC}>,/O2;/W3,-O3;-Wall;-Wextra>)

# The model from the command line: files, sines, the response, hiss, CLIP, FUNCTION, a benchmark.
add_executable(bbe362render ${BBE362_DIR}/tools/bbe362render/main.cpp)
target_compile_options(bbe362render PRIVATE ${BBE362_TOOL_FLAGS})
target_link_libraries(bbe362render PRIVATE lemus_bbe362core)

# Workloads: CPU, golden renders and checks against them (tools/bbe362bench).
add_executable(bbe362bench ${BBE362_DIR}/tools/bbe362bench/main.cpp)
target_compile_options(bbe362bench PRIVATE ${BBE362_TOOL_FLAGS})
target_link_libraries(bbe362bench PRIVATE lemus_bbe362core)

# The controls' extremes: bounds, silence, NaN, the hiss (tools/corners).
add_executable(bbe362corners ${BBE362_DIR}/tools/corners/main.cpp)
target_compile_options(bbe362corners PRIVATE ${BBE362_TOOL_FLAGS})
target_link_libraries(bbe362corners PRIVATE lemus_bbe362core)

# The editor's fonts (fonts/README.md): the legends' Nimbus Sans, the bar's IBM Plex Mono.
juce_add_binary_data(lemus_bbe362_fonts HEADER_NAME Bbe362Fonts.h NAMESPACE Bbe362Fonts SOURCES
  ${BBE362_DIR}/fonts/NimbusSans-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
)

set(BBE362_PLUGIN_SOURCES
  ${BBE362_DIR}/plugin/PluginProcessor.cpp
  ${BBE362_DIR}/plugin/PluginEditor.cpp
  ${BBE362_DIR}/plugin/HardwareView.cpp
  ${BBE362_DIR}/plugin/Fonts.cpp
)
set(BBE362_PLUGIN_INCLUDES ${BBE362_DIR}/plugin ${LEMUS_ROOT_DIR})
set_source_files_properties(${BBE362_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${BBE362_PLUGIN_INCLUDES}")

lemus_machine(bbe362 fx)
lemus_plugin(bbe362 NAME "bb-exciter-362" CODE B362 VERSION 0.1.1 STAGE beta
  DESCRIPTION "Emulation of the BBE 362 Sonic Maximizer (1993). Not affiliated with BBE Sound.")
function(lemus_add_bbe362 target)
  target_sources(${target} PRIVATE ${BBE362_DIR}/bbe362.cpp ${BBE362_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_bbe362core lemus_bbe362_fonts)
endfunction()

# Headless test of the machine's processor: sleep, POWER, FUNCTION, knobs, CLIP, stress, rates, mono,
# a long run, state; PNGs of the view (tools/plugintest).
juce_add_console_app(bbe362plugintest PRODUCT_NAME "bbe362plugintest")
target_sources(bbe362plugintest PRIVATE ${BBE362_DIR}/tools/plugintest/main.cpp ${BBE362_PLUGIN_SOURCES})
target_include_directories(bbe362plugintest PRIVATE ${BBE362_PLUGIN_INCLUDES})
target_compile_definitions(bbe362plugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="BBE 362")
target_link_libraries(bbe362plugintest PRIVATE lemus_bbe362core lemus_bbe362_fonts
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
