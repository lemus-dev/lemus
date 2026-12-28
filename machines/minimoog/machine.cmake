# Moog Minimoog Model D: the circuit model (core/, no JUCE; the analog blocks run from their
# netlists, core/netlists/, transcribed from the service manual's schematics), the processor and
# editor (plugin/: the measured panel, docs/panel.json, drawn in code), and the development tools.
# The driver comes once the model is checked block by block.

set(MINIMOOG_DIR ${CMAKE_CURRENT_LIST_DIR})

# The netlists, as string literals in generated/minimoog/netlists.h.
file(GLOB MINIMOOG_NETLISTS CONFIGURE_DEPENDS ${MINIMOOG_DIR}/core/netlists/*.cir)
set(MINIMOOG_NETLIST_NAMES "")
foreach(f ${MINIMOOG_NETLISTS})
  get_filename_component(n ${f} NAME_WE)
  list(APPEND MINIMOOG_NETLIST_NAMES ${n})
endforeach()
set(MINIMOOG_GENERATED ${CMAKE_BINARY_DIR}/generated/minimoog/netlists.h)
# commas, not ;: the Visual Studio generator splits a ;-list in a custom command's argument, escaped or not
string(REPLACE ";" "," MINIMOOG_NAMES_ARG "${MINIMOOG_NETLIST_NAMES}")
add_custom_command(OUTPUT ${MINIMOOG_GENERATED}
  COMMAND ${CMAKE_COMMAND} -DDIR=${MINIMOOG_DIR}/core/netlists -DOUT=${MINIMOOG_GENERATED} "-DNAMES=${MINIMOOG_NAMES_ARG}"
          -P ${MINIMOOG_DIR}/tools/cmake/netlists.cmake
  DEPENDS ${MINIMOOG_NETLISTS} ${MINIMOOG_DIR}/tools/cmake/netlists.cmake
  COMMENT "Minimoog netlists")

add_library(lemus_minimoogcore STATIC
  ${MINIMOOG_DIR}/core/circuit.cpp
  ${MINIMOOG_DIR}/core/oversampler.cpp
  ${MINIMOOG_DIR}/core/board.cpp
  ${MINIMOOG_DIR}/core/vco.cpp
  ${MINIMOOG_DIR}/core/sparse_gen.cpp
  ${MINIMOOG_GENERATED}
)
target_include_directories(lemus_minimoogcore PUBLIC ${LEMUS_MACHINES_DIR} ${CMAKE_BINARY_DIR}/generated)
if(MSVC)
  target_compile_options(lemus_minimoogcore PRIVATE /O2 /W3)
else()
  target_compile_options(lemus_minimoogcore PRIVATE -O3 -Wall -Wextra)
  # The solver's per-sample copies are a few doubles: kept inline rather than made memcpy calls.
  set_source_files_properties(${MINIMOOG_DIR}/core/circuit.cpp PROPERTIES COMPILE_OPTIONS "-fno-builtin-memcpy;-fno-builtin-memmove")
endif()
set_target_properties(lemus_minimoogcore PROPERTIES POSITION_INDEPENDENT_CODE ON)

# One netlist through the circuit solver, and its ngspice deck (tools/spice).
add_executable(minimoogcircuitrun ${MINIMOOG_DIR}/tools/circuitrun/main.cpp)
target_link_libraries(minimoogcircuitrun PRIVATE lemus_minimoogcore)

# The analog boards' model playing notes, to WAV (tools/render).
add_executable(minimoogrender ${MINIMOOG_DIR}/tools/render/main.cpp)
target_link_libraries(minimoogrender PRIVATE lemus_minimoogcore)

# The filter board's sparse Newton against the dense DK one over a test set (docs/solver.md).
add_executable(minimoogsolvercheck ${MINIMOOG_DIR}/tools/solvercheck/main.cpp)
target_link_libraries(minimoogsolvercheck PRIVATE lemus_minimoogcore)

# The sparse Newton's straight-line code for every block that uses it (tools/sparsegen), written to
# core/sparse_gen.cpp: run it after a netlist change that moves a block's pattern (a stale pattern
# only falls back to the loops).
add_executable(minimoogsparsegen ${MINIMOOG_DIR}/tools/sparsegen/main.cpp)
target_link_libraries(minimoogsparsegen PRIVATE lemus_minimoogcore)

# Fonts for the plugin bar, help and tooltips (the panel's legends are set in the system's Futura).
juce_add_binary_data(lemus_minimoog_fonts HEADER_NAME MinimoogFonts.h NAMESPACE MinimoogFonts SOURCES
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
  ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  ${MINIMOOG_DIR}/fonts/JostMedium.ttf
  ${MINIMOOG_DIR}/fonts/JostBold.ttf
)

# The panel's measured layout, read by the editor as it is (docs/panel.json).
juce_add_binary_data(lemus_minimoog_panel HEADER_NAME MinimoogPanel.h NAMESPACE MinimoogPanel SOURCES ${MINIMOOG_DIR}/docs/panel.json)

# The processor and editor (plugin/). The editor includes host/Artwork.h (the nameplate's brand
# marks come from the artwork pack at run time).
file(GLOB MINIMOOG_PLUGIN_SOURCES CONFIGURE_DEPENDS ${MINIMOOG_DIR}/plugin/*.cpp)
set(MINIMOOG_PLUGIN_INCLUDES ${MINIMOOG_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR})
set_source_files_properties(${MINIMOOG_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${MINIMOOG_PLUGIN_INCLUDES}")

# Headless test of the machine's processor: notes, sleep, state, CPU; --panel renders the editor.
juce_add_console_app(minimoogplugintest PRODUCT_NAME "minimoogplugintest")
target_sources(minimoogplugintest PRIVATE ${MINIMOOG_DIR}/tools/plugintest/main.cpp ${MINIMOOG_PLUGIN_SOURCES} ${LEMUS_ROOT_DIR}/host/Roms.cpp)
target_include_directories(minimoogplugintest PRIVATE ${MINIMOOG_PLUGIN_INCLUDES})
target_compile_definitions(minimoogplugintest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
# Its own copy of the solver, with the standard library's checks on: a vector read past its end stops the test
# (the VCO's circuit has no capacitors, and an empty matrix for them). Windows' linker takes no second copy.
if(NOT WIN32)
  target_sources(minimoogplugintest PRIVATE ${MINIMOOG_DIR}/core/circuit.cpp ${MINIMOOG_DIR}/core/vco.cpp)
  target_compile_definitions(minimoogplugintest PRIVATE _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST _GLIBCXX_ASSERTIONS)
endif()
target_link_libraries(minimoogplugintest PRIVATE lemus_minimoogcore lemus_minimoog_fonts lemus_minimoog_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

lemus_machine(minimoog instrument)
lemus_plugin(minimoog NAME "mo-mono-mmd" CODE Mmmd VERSION 0.1.4 STAGE beta STANDALONE SEQUENCER none
  DESCRIPTION "Emulation of the Moog Minimoog Model D. Not affiliated with Moog Music.")
function(lemus_add_minimoog target)
  target_sources(${target} PRIVATE ${MINIMOOG_DIR}/minimoog.cpp ${MINIMOOG_PLUGIN_SOURCES})
  target_link_libraries(${target} PRIVATE lemus_minimoogcore lemus_minimoog_fonts lemus_minimoog_panel)
endfunction()

# The controls' extremes: unconverged solves, noise where nothing makes it, output bounds
# (tools/corners).
juce_add_console_app(minimoogcorners PRODUCT_NAME "minimoogcorners")
target_sources(minimoogcorners PRIVATE ${MINIMOOG_DIR}/tools/corners/main.cpp ${MINIMOOG_PLUGIN_SOURCES})
target_include_directories(minimoogcorners PRIVATE ${MINIMOOG_PLUGIN_INCLUDES})
target_compile_definitions(minimoogcorners PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(minimoogcorners PRIVATE lemus_minimoogcore lemus_minimoog_fonts lemus_minimoog_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats juce::juce_recommended_config_flags)
find_package(Threads REQUIRED) # its pool of corner runs
target_link_libraries(minimoogcorners PRIVATE Threads::Threads)

# The workloads every round measures: cost, golden renders, checks against them (tools/bench).
juce_add_console_app(minimoogbench PRODUCT_NAME "minimoogbench")
target_sources(minimoogbench PRIVATE ${MINIMOOG_DIR}/tools/bench/main.cpp ${MINIMOOG_PLUGIN_SOURCES})
target_include_directories(minimoogbench PRIVATE ${MINIMOOG_PLUGIN_INCLUDES})
target_compile_definitions(minimoogbench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(minimoogbench PRIVATE lemus_minimoogcore lemus_minimoog_fonts lemus_minimoog_panel
  juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)
