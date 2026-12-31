# Alesis HR-16:B: the HR-16's code (machines/hr16) with the HR-16:B's ROMs: its own driver, plugin
# and host test here, everything else there.

set(HR16_DIR ${CMAKE_CURRENT_LIST_DIR}/../hr16)
get_filename_component(HR16_DIR ${HR16_DIR} ABSOLUTE)
set(HR16B_DIR ${CMAKE_CURRENT_LIST_DIR})
include(${HR16_DIR}/tools/cmake/plugin.cmake)

lemus_machine(hr16b instrument)
lemus_plugin(hr16b NAME "al-drums-16b" CODE A16b VERSION 0.1.7 STAGE beta STANDALONE MIDI_OUT SEQUENCER sync
  DESCRIPTION "Emulation of the Alesis HR-16:B. Not affiliated with Alesis.")
function(lemus_add_hr16b target)
  target_sources(${target} PRIVATE ${HR16B_DIR}/hr16b.cpp)
  hr16_add_plugin_code(${target})
endfunction()
