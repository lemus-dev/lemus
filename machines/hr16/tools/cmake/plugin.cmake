# The HR-16's plugin code (processor, editor, panel), shared by hr16 and hr16b: hr16_add_plugin_code
# adds it to a target once, whichever of the two machines asks first.
include(${HR16_DIR}/tools/cmake/core.cmake)
if(NOT TARGET lemus_hr16_fonts)
  juce_add_binary_data(lemus_hr16_fonts HEADER_NAME HR16Fonts.h NAMESPACE HR16Fonts SOURCES
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Regular.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-Medium.ttf
    ${LEMUS_FONTS_DIR}/IBMPlexMono-SemiBold.ttf
  )
  juce_add_binary_data(lemus_hr16_panel HEADER_NAME HR16Panel.h NAMESPACE HR16Panel SOURCES ${HR16_DIR}/docs/panel.json)
  set(HR16_PLUGIN_SOURCES
    ${HR16_DIR}/plugin/PluginProcessor.cpp
    ${HR16_DIR}/plugin/PluginEditor.cpp
    ${HR16_DIR}/plugin/HardwareView.cpp
    ${HR16_DIR}/plugin/Fonts.cpp
    CACHE INTERNAL "")
  set(HR16_PLUGIN_INCLUDES ${HR16_DIR}/plugin ${LEMUS_ROOT_DIR} ${LEMUS_MACHINES_DIR} CACHE INTERNAL "")
  set_source_files_properties(${HR16_PLUGIN_SOURCES} PROPERTIES INCLUDE_DIRECTORIES "${HR16_PLUGIN_INCLUDES}")
endif()
function(hr16_add_plugin_code target)
  get_property(_done TARGET ${target} PROPERTY HR16_PLUGIN_CODE)
  if(NOT _done)
    target_sources(${target} PRIVATE ${HR16_PLUGIN_SOURCES})
    target_link_libraries(${target} PRIVATE lemus_hr16core lemus_hr16_fonts lemus_hr16_panel)
    set_property(TARGET ${target} PROPERTY HR16_PLUGIN_CODE ON)
  endif()
endfunction()
