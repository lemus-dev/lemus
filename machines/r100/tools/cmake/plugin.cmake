# The R-100's plugin code (processor, editor, panel): r100_add_plugin_code adds it to a target once.
include(${R100_DIR}/tools/cmake/core.cmake)
if(NOT TARGET lemus_r100_fonts)
  juce_add_binary_data(lemus_r100_fonts HEADER_NAME R100Fonts.h NAMESPACE R100Fonts SOURCES
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  )
  juce_add_binary_data(lemus_r100_panel HEADER_NAME R100Panel.h NAMESPACE R100Panel SOURCES ${R100_DIR}/docs/panel.json ${R100_DIR}/docs/board.json)
  set(R100_PLUGIN_SOURCES
    ${R100_DIR}/plugin/PluginProcessor.cpp
    ${R100_DIR}/plugin/PluginEditor.cpp
    ${R100_DIR}/plugin/HardwareView.cpp
    ${R100_DIR}/plugin/HardwareRear.cpp
    ${R100_DIR}/plugin/HardwareService.cpp
    ${R100_DIR}/plugin/Fonts.cpp
    CACHE INTERNAL "")
  set(R100_PLUGIN_INCLUDES ${R100_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR} CACHE INTERNAL "")
  set_source_files_properties(${R100_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${R100_PLUGIN_INCLUDES}")
endif()
function(r100_add_plugin_code target)
  get_property(_done TARGET ${target} PROPERTY R100_PLUGIN_CODE)
  if(NOT _done)
    target_sources(${target} PRIVATE ${R100_PLUGIN_SOURCES})
    target_link_libraries(${target} PRIVATE lemus_r100core lemus_r100_fonts lemus_r100_panel)
    set_property(TARGET ${target} PROPERTY R100_PLUGIN_CODE ON)
  endif()
endfunction()
