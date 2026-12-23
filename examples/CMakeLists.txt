set(EXAMPLES
  simple
  font_renderer
  image_renderer
  gui_renderer
  simple_renderer
  input
)
if(UNIX AND NOT APPLE)
  list(APPEND EXAMPLES transparency)
endif()

foreach(EXAMPLE ${EXAMPLES})
  add_executable(${EXAMPLE} ${EXAMPLE}.cpp)
  target_compile_features(${EXAMPLE} PRIVATE cxx_std_23)
  target_link_libraries(${EXAMPLE} PRIVATE auroreengine::auroreengine)
  set_target_properties(${EXAMPLE} PROPERTIES CXX_SCAN_FOR_MODULES ON)
endforeach()

if(TARGET transparency)
  target_link_libraries(transparency PRIVATE X11)
endif()
