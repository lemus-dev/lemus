# Teletronix LA-2A (drawing S-1014-1J, 1966): the circuit model (core/, no JUCE; core/netlists/), the
# processor and editor (plugin/), the driver (la2a.cpp) and the development tools. No CPU, no ROM.

set(LA2A_DIR ${CMAKE_CURRENT_LIST_DIR})

# The netlists, as string literals in generated/la2a/netlists.h.
file(GLOB LA2A_NETLISTS CONFIGURE_DEPENDS ${LA2A_DIR}/core/netlists/*.cir)
set(LA2A_NETLIST_NAMES "")
foreach(f ${LA2A_NETLISTS})
  get_filename_component(n ${f} NAME_WE)
  list(APPEND LA2A_NETLIST_NAMES ${n})
endforeach()
set(LA2A_GENERATED ${CMAKE_BINARY_DIR}/generated/la2a/netlists.h)
string(REPLACE ";" "\;" LA2A_NAMES_ARG "${LA2A_NETLIST_NAMES}")
add_custom_command(OUTPUT ${LA2A_GENERATED}
  COMMAND ${CMAKE_COMMAND} -DDIR=${LA2A_DIR}/core/netlists -DOUT=${LA2A_GENERATED} "-DNAMES=${LA2A_NAMES_ARG}"
          -P ${LA2A_DIR}/tools/cmake/netlists.cmake
  DEPENDS ${LA2A_NETLISTS} ${LA2A_DIR}/tools/cmake/netlists.cmake
  COMMENT "LA-2A netlists")

add_library(lemus_la2acore STATIC
  ${LA2A_DIR}/core/circuit.cpp
  ${LA2A_DIR}/core/oversampler.cpp
  ${LA2A_DIR}/core/unit.cpp
  ${LA2A_GENERATED}
)
target_include_directories(lemus_la2acore PUBLIC ${CMAKE_BINARY_DIR}/generated)
target_include_directories(lemus_la2acore PUBLIC ${LEMUS_MACHINES_DIR})
target_compile_features(lemus_la2acore PUBLIC cxx_std_17)
if(MSVC)
  target_compile_options(lemus_la2acore PRIVATE /O2 /W3)
else()
  target_compile_options(lemus_la2acore PRIVATE -O3 -Wall -Wextra)
  set_source_files_properties(${LA2A_DIR}/core/circuit.cpp PROPERTIES COMPILE_OPTIONS "-fno-builtin-memcpy;-fno-builtin-memmove")
endif()
set_target_properties(lemus_la2acore PROPERTIES POSITION_INDEPENDENT_CODE ON)
set(LA2A_TOOL_FLAGS $<IF:$<BOOL:${MSVC}>,/O2;/W3,-O3;-Wall;-Wextra>)

# The editor's fonts (fonts/README.md): the legends' URW Gothic Book and Demi, the bar's IBM Plex Mono.
juce_add_binary_data(lemus_la2a_fonts HEADER_NAME La2aFonts.h NAMESPACE La2aFonts SOURCES
  ${LA2A_DIR}/fonts/URWGothic-Book.ttf
  ${LA2A_DIR}/fonts/URWGothic-Demi.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
)

set(LA2A_PLUGIN_SOURCES
  ${LA2A_DIR}/plugin/PluginProcessor.cpp
  ${LA2A_DIR}/plugin/PluginEditor.cpp
  ${LA2A_DIR}/plugin/HardwareView.cpp
  ${LA2A_DIR}/plugin/Fonts.cpp
)
set(LA2A_PLUGIN_INCLUDES ${LA2A_DIR}/plugin ${LEMUS_ROOT_DIR})
set_source_files_properties(${LA2A_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${LA2A_PLUGIN_INCLUDES}")

lemus_machine(la2a fx)
lemus_plugin(la2a NAME "te-comp-2a" CODE T2ac VERSION 0.1.1 STAGE beta
  DESCRIPTION "Emulation of the Teletronix LA-2A leveling amplifier (1966). Not affiliated with Universal Audio.")
function(lemus_add_la2a target)
  target_sources(${target} PRIVATE ${LA2A_DIR}/la2a.cpp ${LA2A_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_la2acore lemus_la2a_fonts)
endfunction()

# A netlist through the solver, and as an ngspice deck (tools/spice/compare_circuit.py).
add_executable(la2acircuitrun ${LA2A_DIR}/tools/circuitrun/main.cpp)
target_compile_options(la2acircuitrun PRIVATE ${LA2A_TOOL_FLAGS})
target_link_libraries(la2acircuitrun PRIVATE lemus_la2acore)

# The model from the command line: files, sines, the response, a benchmark.
add_executable(la2arender ${LA2A_DIR}/tools/la2arender/main.cpp)
target_compile_options(la2arender PRIVATE ${LA2A_TOOL_FLAGS})
target_link_libraries(la2arender PRIVATE lemus_la2acore)

# The cell's constants fitted to the SignalTrain excerpts (tools/fit/; private data, research.md).
add_executable(la2afit ${LA2A_DIR}/tools/fit/la2afit.cpp)
target_compile_options(la2afit PRIVATE ${LA2A_TOOL_FLAGS})
target_compile_definitions(la2afit PRIVATE LA2A_PRIVATE_DIR="${LA2A_DIR}/private")
target_link_libraries(la2afit PRIVATE lemus_la2acore)

# Workloads: CPU, golden renders and checks against them (tools/la2abench).
add_executable(la2abench ${LA2A_DIR}/tools/la2abench/main.cpp)
target_compile_options(la2abench PRIVATE ${LA2A_TOOL_FLAGS})
target_link_libraries(la2abench PRIVATE lemus_la2acore)

# The controls' extremes: unconverged solves, bounds, silence (tools/corners).
add_executable(la2acorners ${LA2A_DIR}/tools/corners/main.cpp)
target_compile_options(la2acorners PRIVATE ${LA2A_TOOL_FLAGS})
target_link_libraries(la2acorners PRIVATE lemus_la2acore)

# Headless test of the machine's processor: sleep, POWER, knobs and meter, stress, rates, mono, a long
# run, state; a PNG of the view (tools/plugintest).
juce_add_console_app(la2aplugintest PRODUCT_NAME "la2aplugintest")
target_sources(la2aplugintest PRIVATE ${LA2A_DIR}/tools/plugintest/main.cpp ${LA2A_PLUGIN_SOURCES})
target_include_directories(la2aplugintest PRIVATE ${LA2A_PLUGIN_INCLUDES})
target_compile_definitions(la2aplugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Teletronix LA-2A")
target_link_libraries(la2aplugintest PRIVATE lemus_la2acore lemus_la2a_fonts
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
