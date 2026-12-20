# The RY30's core tools (no JUCE), included by machine.cmake.

# Runs the unit headless from a script: keys, pads, sliders, MIDI, the LCD, renders (tools/seq).
add_executable(ry30seq ${RY30_DIR}/tools/seq/main.cpp)
target_link_libraries(ry30seq PRIVATE lemus_ry30core)

# The firmware in the ROM, run without the board: vectors, tables (tools/probe).
add_executable(ry30probe ${RY30_DIR}/tools/probe/probe.cpp)
target_link_libraries(ry30probe PRIVATE lemus_ry30core)

# The workloads: cost, golden renders, checks against them (tools/bench).
add_executable(ry30bench ${RY30_DIR}/tools/bench/main.cpp)
target_link_libraries(ry30bench PRIVATE lemus_ry30core)
