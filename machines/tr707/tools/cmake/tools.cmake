# The TR-707's core tools (no JUCE), included by machine.cmake.

# Runs the unit headless from a script: keys, sliders, MIDI, the LCD, the triggers (tools/seq).
add_executable(tr707seq ${TR707_DIR}/tools/seq/main.cpp)
target_link_libraries(tr707seq PRIVATE lemus_tr707core)

# Every sound as a one-shot through the voicing board alone (tools/hits).
add_executable(tr707hits ${TR707_DIR}/tools/hits/main.cpp)
target_link_libraries(tr707hits PRIVATE lemus_tr707core)

# The voicing board's nonlinear blocks alone, for tools/spice/suite.py.
add_executable(tr707spicerun ${TR707_DIR}/tools/spice/run/main.cpp)
target_link_libraries(tr707spicerun PRIVATE lemus_tr707core)

# CPU on fixed workloads, golden renders and their check (tools/bench).
add_executable(tr707bench ${TR707_DIR}/tools/bench/main.cpp)
target_link_libraries(tr707bench PRIVATE lemus_tr707core)

# The controls' extremes: finite, in range, converged, asleep after (tools/corners).
add_executable(tr707corners ${TR707_DIR}/tools/corners/main.cpp)
target_link_libraries(tr707corners PRIVATE lemus_tr707core)
