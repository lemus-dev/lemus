# The Matrix-1000's core library (no JUCE): the processor board with the real firmware, the six
# CEM3396 voices, the CV path and the output section.
if(NOT TARGET lemus_matrix1000core)
  set(_m1k ${MATRIX1000_DIR}/core)
  add_library(lemus_matrix1000core STATIC ${_m1k}/m6809/m6809.cpp ${_m1k}/pit8254.cpp ${_m1k}/board.cpp
    ${_m1k}/blep.cpp ${_m1k}/decimator.cpp ${_m1k}/cem3396.cpp ${_m1k}/machine.cpp ${_m1k}/warm.cpp)
  get_filename_component(_m1k_machines ${MATRIX1000_DIR}/.. ABSOLUTE)
  target_include_directories(lemus_matrix1000core PUBLIC ${_m1k_machines})
  target_compile_features(lemus_matrix1000core PUBLIC cxx_std_17)
  set_target_properties(lemus_matrix1000core PROPERTIES POSITION_INDEPENDENT_CODE ON)
  if(MSVC)
    target_compile_options(lemus_matrix1000core PRIVATE /O2 /W3)
  else()
    target_compile_options(lemus_matrix1000core PRIVATE -O3 -Wall -Wextra)
  endif()
endif()
