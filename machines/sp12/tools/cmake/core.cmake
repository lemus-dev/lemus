# The SP-12's core library (no JUCE): the Z-80 (MAME's core, BSD-3-Clause), the CTC and SIO, the
# board and its µC, the analog path, the unit.
if(NOT TARGET lemus_sp12core)
  set(_s ${SP12_DIR}/core)
  add_library(lemus_sp12core STATIC ${_s}/z80/z80.cpp ${_s}/board.cpp ${_s}/analog.cpp ${_s}/sampling.cpp ${_s}/voicemode.cpp ${_s}/unit.cpp)
  get_filename_component(_s_machines ${SP12_DIR}/.. ABSOLUTE)
  target_include_directories(lemus_sp12core PUBLIC ${_s_machines})
  target_compile_features(lemus_sp12core PUBLIC cxx_std_17)
  set_target_properties(lemus_sp12core PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(lemus_sp12core PRIVATE /O2 /W3)
  else()
    target_compile_options(lemus_sp12core PRIVATE -O3 -Wall -Wextra)
    # MAME's opcode bodies leave a few fields unused
    set_source_files_properties(${_s}/z80/z80.cpp PROPERTIES COMPILE_OPTIONS "-Wno-unused-private-field;-Wno-unused-parameter")
  endif()
endif()
